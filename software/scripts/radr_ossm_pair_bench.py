r"""Test Rig check: the RADR pairs with a Paired-mode OSSM by code.

A manual bench session on the shared Test Rig, preemptible like any other. It
holds ossm.lock and radr.lock, keeps the Radar in its ROM loader while the OSSM
boots and homes under the RS-485 guard (as the OSSM's ossm_ble_pair.py does),
writes a development bench image to the Radar's app0 (NVS and the filesystem
are kept), then walks the Radar through the person's path with its
development-only serial hooks (`bench-dial`, `bench-press`, `bench-pick`,
`bench-link`, `bench-disconnect`, `ble-forget`). The OSSM's pairing window is
opened with its staging console command `blepair`, which prints the code there.

Cases: asked to pair (no bond), Pair with the OSSM's pairing closed, a wrong
code, the right code, reconnecting with the bond after a restart, and pairing
again after the remote forgot its pairings. Nothing here raises the speed.
Each case is judged by the Radar's state, its link check and bond, and
whether the OSSM printed a code; the remote's pages are captured from its
framebuffer (capture_screen.py).

At the end the Radar gets the restore image in app0, the OSSM is parked in its
ROM loader and the Radar is reset into its application, as after a rig run.
Nothing printed names a device or a code.

Bench image (development, from software/firmware):

    PLATFORMIO_BUILD_FLAGS="-D RADR_BLE_PAIRING_BENCH_HOOK -D RADR_BENCH_BUTTON_HOOK" \
        pio run -e development -t buildprog

Restore image: `pio run -e staging -t buildprog` of the commit to leave on the
rig. Copy both firmware.bin files, this script and capture_screen.py to one
folder on the rig and run it there with the harness's Python:

    C:\rad-hil\venv\Scripts\python.exe -u radr_ossm_pair_bench.py ^
        --bench-image radr_bench.bin --restore-image radr_staging.bin --output out

The OSSM must run staging firmware with Bluetooth pairing. A pull-request run
on either product preempts this session.
"""
from __future__ import annotations

import argparse
import json
import queue
import re
import sys
import threading
import time
from contextlib import ExitStack
from pathlib import Path

HARNESS = Path(r'C:\rad-hil\harness')
OSSM = 'researchanddesire/OSSM'
RADR = 'researchanddesire/radr'
PASSKEY = re.compile(r'RAD_BLE_PASSKEY (\d{6})\s*$')
OPENED = re.compile(r'RAD_BLE_PAIRING (open|off|unavailable)\b')
LINK = re.compile(r'RADR_BENCH link (.*)$')
CHECKS = {0: 'Ready', 1: 'Failed', 2: 'NeedsPairing', 3: 'PairingFailed', -1: 'none'}


def ble_address(device_id):
    value = (int(device_id, 16) + 2) % (1 << 48)
    text = f'{value:012X}'
    return ':'.join(text[i:i + 2] for i in range(0, 12, 2))


class Console:
    """A device's USB console: a reader thread queues lines and logs them."""

    def __init__(self, port, log_path, decoder_factory=None):
        self.port = port
        self.lines = queue.Queue()
        self.log = log_path.open('a', encoding='utf-8')
        self.decoder_factory = decoder_factory
        self.capture = None  # (decoder, queue) while a screen capture is pending
        self._stop = threading.Event()
        self._thread = threading.Thread(target=self._read, daemon=True)
        self._thread.start()

    def _read(self):
        pending = b''
        while not self._stop.is_set():
            try:
                chunk = self.port.read(4096)
            except Exception:  # port closed under us at shutdown
                return
            if not chunk:
                continue
            pending += chunk
            while b'\n' in pending:
                raw, pending = pending.split(b'\n', 1)
                line = raw.decode('utf-8', 'replace').rstrip('\r')
                capture = self.capture
                if capture is not None and '_SCREEN_' in line:
                    decoder, results = capture
                    try:
                        done = decoder.feed(line)
                    except ValueError as error:
                        results.put(error)
                        continue
                    if done is not None:
                        results.put(done)
                    continue
                if '_SCREEN_' in line:
                    continue
                self.log.write(f'{time.time():.3f} {line}\n')
                self.lines.put(line)

    def send(self, command):
        self.log.write(f'{time.time():.3f} >> {command}\n')
        self.port.write(command.encode('ascii') + b'\n')
        self.port.flush()

    def wait_for(self, parse, timeout, tick=None):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if tick:
                tick()
            try:
                line = self.lines.get(timeout=min(0.5, max(0.01, deadline - time.monotonic())))
            except queue.Empty:
                continue
            value = parse(line)
            if value is not None:
                return value
        return None

    def drain(self, parse=None):
        found = []
        while True:
            try:
                line = self.lines.get_nowait()
            except queue.Empty:
                return found
            if parse is not None:
                value = parse(line)
                if value is not None:
                    found.append(value)

    def close(self):
        self._stop.set()
        self._thread.join(timeout=2)
        self.log.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bench-image', type=Path, required=True)
    parser.add_argument('--restore-image', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--fixture', type=Path, default=Path(r'C:\rad-hil\fixture.json'))
    parser.add_argument('--lock-directory', type=Path, default=Path(r'C:\rad-hil\locks'))
    args = parser.parse_args()
    sys.path.insert(0, str(HARNESS))
    sys.path.insert(0, str(Path(__file__).parent))
    import serial
    from esptool.reset import HardReset
    from monitor import FAULT
    from ossm_guard import GuardWatch
    from run import RadarHold, esptool, find_port, load_fixture, park, policy, rig_lock
    from capture_screen import Decoder, save_frame

    args.output.mkdir(parents=True, exist_ok=True)
    summary = {'cases': [], 'started': time.strftime('%Y-%m-%dT%H:%M:%S%z')}
    owner = 'manual RADR-OSSM pairing bench'

    def event(name, text):
        print(f'{time.strftime("%H:%M:%S")} {name}: {text}', flush=True)

    ossm_devices = load_fixture(args.fixture, OSSM)
    (ossm_variant, ossm_device), = ossm_devices.items()
    ossm_spec = policy(OSSM, ossm_variant)
    radar = next(iter(load_fixture(args.fixture, RADR).values()))
    radar_spec = policy(RADR, 'r8')
    address = ble_address(ossm_device['device_id'])
    blank = args.output / 'otadata_blank.bin'
    blank.write_bytes(b'\xff' * 0x2000)

    def write_app(image, log_name):
        if image.stat().st_size > 0x640000:
            raise RuntimeError('image larger than app0')
        with (args.output / log_name).open('a', encoding='utf-8') as log:
            port = find_port(radar)
            output = esptool(port, radar_spec, ['flash_id'], log)
            macs = re.findall(r'MAC:\s*([0-9a-fA-F:]{17})', output)
            sizes = re.findall(r'Detected flash size:\s*(\d+)MB', output)
            if not macs or macs[-1].replace(':', '').upper() != radar['device_id']:
                raise RuntimeError('Radar factory MAC mismatch; refusing to write')
            if not sizes or int(sizes[-1]) * 1024 * 1024 != radar['flash_bytes']:
                raise RuntimeError('Radar flash capacity mismatch; refusing to write')
            esptool(port, radar_spec, ['write_flash', '--flash_mode', 'keep', '--flash_freq', 'keep',
                                       '--flash_size', 'keep', '0xe000', str(blank), '0x10000', str(image)],
                    log, timeout=240)

    def park_ossm():
        with (args.output / 'ossm-park.log').open('a', encoding='utf-8') as log:
            park(ossm_device, ossm_spec, log)

    with ExitStack() as stack:
        stack.enter_context(rig_lock(args.lock_directory / 'ossm.lock', owner=owner))
        stack.enter_context(rig_lock(args.lock_directory / 'radr.lock', owner=owner))
        guard = GuardWatch(args.fixture.with_name('rs485-guard') / 'status.json', args.output,
                           args.lock_directory / 'ossm-guard.request', owner)
        stack.callback(guard.close)
        hold = RadarHold(radar, ossm_devices, OSSM, args.output, event)
        # Runs last among the device steps: parks the OSSM, then resets the Radar
        # into whatever app0 holds by then (the restore image).
        stack.callback(hold.release)

        restored = {'done': False}

        def restore_radar():
            if restored['done']:
                return
            restored['done'] = True
            try:
                write_app(args.restore_image, 'radar-restore.log')
                event('radr', 'restore image written to app0')
                summary['radar_restored'] = True
            except Exception as error:  # report, keep cleaning up
                summary['radar_restored'] = f'failed: {error}'
                event('radr', f'restore failed: {error}')
        stack.callback(restore_radar)

        hold.hold()
        write_app(args.bench_image, 'radar-bench-write.log')
        event('radr', 'bench image written to app0; held in its ROM loader')
        park_ossm()
        event('ossm', 'parked in its ROM loader')
        guard.require(quiet=park_ossm)
        guard.wait_session_clear()
        event('ossm', 'RS-485 guard ready; homing session clear')

        def open_port(device):
            port = serial.Serial(port=None, baudrate=115200, timeout=.1, write_timeout=1)
            port.dtr = False
            port.rts = False
            port.port = find_port(device)
            port.open()
            try:
                port.set_buffer_size(rx_size=1024 * 1024, tx_size=4096)
            except Exception:
                pass
            stack.callback(port.close)
            return port

        ossm_port = open_port(ossm_device)
        ossm = Console(ossm_port, args.output / 'ossm-console.log')
        stack.callback(ossm.close)
        HardReset(ossm_port, uses_usb=False)()
        event('ossm', 'reset; waiting for it to home under the guard')
        deadline = time.monotonic() + 180
        boot = {}
        while time.monotonic() < deadline:
            guard.check()
            try:
                line = ossm.lines.get(timeout=0.5)
            except queue.Empty:
                continue
            if FAULT.search(line):
                raise RuntimeError('the OSSM reported a crash, watchdog or brownout while starting')
            if 'OSSM_HEALTH ' in line:
                try:
                    record = json.loads(line.split('OSSM_HEALTH ', 1)[1])
                except ValueError:
                    continue
                if record.get('event') == 'boot':
                    boot = {k: record.get(k) for k in ('track', 'build_sha')}
                if record.get('event') == 'heartbeat' and record.get('main_menu') and record.get('homed'):
                    break
        else:
            raise RuntimeError('the OSSM was not homed on its main menu within 180 s')
        summary['ossm_build'] = boot
        event('ossm', f'homed on its main menu ({boot})')

        radr_port = open_port(radar)
        radr = Console(radr_port, args.output / 'radr-console.log')
        stack.callback(radr.close)

        def command(text, reply, timeout=5):
            radr.send(text)
            pattern = re.compile(reply)
            return radr.wait_for(lambda line: pattern.search(line), timeout, guard.check)

        def link():
            match = command('bench-link', r'RADR_BENCH link (.*)$', 5)
            if not match:
                return None
            fields = dict(part.split('=', 1) for part in match.group(1).split())
            fields['check'] = CHECKS.get(int(fields['check']), fields['check'])
            return fields

        def wait_state(wanted, timeout, leave=()):
            """Polls the Radar's state until it is in `wanted` (and not in `leave`)."""
            seen = []
            deadline = time.monotonic() + timeout
            last = None
            while time.monotonic() < deadline:
                guard.check()
                current = link()
                if current and current['state'] != (seen[-1] if seen else None):
                    seen.append(current['state'])
                last = current
                if current and current['state'] in wanted and current['state'] not in leave:
                    return current, seen
                time.sleep(0.3)
            return last, seen

        def press(which):
            match = command(f'bench-press {which}', rf'RADR_BENCH press {which} (\w+)')
            return match.group(1) if match else 'no reply'

        def screenshot(name, timeout=30, delay=1.5):
            # The page task draws after the state changes; a capture taken at
            # once can win the display lock first and show a cleared page.
            time.sleep(delay)
            results = queue.Queue()
            radr.capture = (Decoder('RADR', recover=True), results)
            radr.send('screen')
            try:
                result = results.get(timeout=timeout)
            except queue.Empty:
                result = None
            finally:
                radr.capture = None
            if isinstance(result, tuple):
                return str(save_frame(args.output, name, result).name)
            return f'no capture ({result})'

        def boot_radar():
            HardReset(radr_port, uses_usb=False)()
            current, seen = wait_state({'device_list'}, 60)
            if not current or current['state'] != 'device_list':
                raise RuntimeError(f'the Radar did not reach its device list ({seen})')
            for _ in range(3):
                match = command(f'bench-pick {address}', r'RADR_BENCH pick (.*)$')
                if match and not match.group(1).startswith('none'):
                    return
                press('middle')  # Retry: scan again
                wait_state({'device_list'}, 30, leave=())
            raise RuntimeError('the OSSM was not on the Radar device list')

        def passkeys():
            return ossm.drain(lambda line: PASSKEY.search(line))

        def open_window():
            ossm.drain()
            ossm.send('blepair')
            match = ossm.wait_for(lambda line: OPENED.search(line), 5, guard.check)
            return match.group(1) if match else None

        def type_code(code):
            for index, digit in enumerate(code):
                command(f'bench-dial {digit}', r'RADR_BENCH dial')
                time.sleep(0.3)
                press('right')
                time.sleep(0.3)

        def record(name, expected, **observed):
            ok = observed.pop('ok')
            entry = dict(case=name, expected=expected, result='pass' if ok else 'FAIL', **observed)
            summary['cases'].append(entry)
            event('case', json.dumps(entry))

        try:
            # Start without a bond on the Radar (an earlier run leaves one).
            boot_radar()
            first = link()
            if first and first['bonds'] != '0':
                forgot = command('ble-forget', r'RADR_BENCH ble-forget (\w+)', 10)
                summary['prep_forget'] = forgot.group(1) if forgot else 'no reply'
                boot_radar()

            # 1. A Paired OSSM and no bond: the Radar drops the link and asks to pair.
            event('radr', 'on its device list with the OSSM listed')
            ossm.drain()
            press('right')
            current, seen = wait_state({'ossm_link_pair', 'device_draw_control', 'device_list'}, 40,
                                       leave=())
            codes = passkeys()
            shot = screenshot('1-pair-with-ossm') if current and current['state'] == 'ossm_link_pair' else None
            record('ask to pair', 'Pair with OSSM page, link dropped, no code',
                   ok=bool(current) and current['state'] == 'ossm_link_pair' and current['check'] == 'NeedsPairing'
                   and current['connected'] == '0' and not codes,
                   states=seen, check=current and current['check'], screenshot=shot)
            if not current or current['state'] != 'ossm_link_pair':
                raise RuntimeError('stopping: the Radar did not ask to pair (is the OSSM in Paired mode?)')

            # 2. Pair with the OSSM's window closed: no code, "Not Paired".
            press('right')
            # The press moves the Radar to ossm_link_connecting before it answers, so
            # the first ossm_link_pair seen here is the page it comes back to.
            current, seen = wait_state({'ossm_link_pair', 'device_list', 'device_draw_control', 'ossm_link_code'},
                                       60, leave=())
            codes = passkeys()
            shot = screenshot('2-not-paired') if current and current['state'] == 'ossm_link_pair' else None
            record('Pair with the OSSM window closed', 'Not Paired page, no code, no control',
                   ok=bool(current) and current['state'] == 'ossm_link_pair' and current['check'] == 'PairingFailed'
                   and 'device_draw_control' not in seen and 'ossm_link_code' not in seen and not codes,
                   states=seen, check=current and current['check'], screenshot=shot)
            guard.check()

            # 3. Window open, wrong code: "Not Paired", no bond.
            window = open_window()
            summary['window_3'] = window
            if window != 'open':
                raise RuntimeError(f'stopping: blepair answered {window}')
            bonds_before = link()['bonds']
            press('right')
            code = ossm.wait_for(lambda line: PASSKEY.search(line), 30, guard.check)
            current, seen = wait_state({'ossm_link_code'}, 15)
            if not code or not current or current['state'] != 'ossm_link_code':
                raise RuntimeError(f'stopping: no code entry (code arrived: {bool(code)}, states {seen})')
            code_at = time.monotonic()
            right = code.group(1)
            wrong = str((int(right[0]) + 1) % 10) + right[1:]
            shot_code = screenshot('3-code-entry', timeout=20, delay=0.5)
            type_code(wrong)
            entry_s = round(time.monotonic() - code_at, 1)
            current, more = wait_state({'ossm_link_pair', 'device_list', 'device_draw_control'}, 40)
            seen += more
            after = link()
            record('wrong code', 'Not Paired page, no control, no new bond',
                   ok=bool(current) and current['state'] == 'ossm_link_pair' and current['check'] == 'PairingFailed'
                   and 'device_draw_control' not in seen and after['bonds'] == bonds_before
                   and after['bonded'] == '0',
                   states=seen, check=current and current['check'], bonds=[bonds_before, after['bonds']],
                   code_typed_within_s=entry_s, screenshot=shot_code)

            # 4. Right code: paired, control page, Wi-Fi may be shared over this link.
            press('right')
            code = ossm.wait_for(lambda line: PASSKEY.search(line), 20, guard.check)
            reopened = False
            if not code:
                # The OSSM's window closed after the failed attempt: open it again, as a person would.
                current, _ = wait_state({'ossm_link_pair', 'device_list'}, 60)
                reopened = open_window()
                press('right')
                code = ossm.wait_for(lambda line: PASSKEY.search(line), 30, guard.check)
            current, seen = wait_state({'ossm_link_code'}, 15)
            if not code or not current or current['state'] != 'ossm_link_code':
                raise RuntimeError(f'stopping: no code entry for the right code (states {seen})')
            code_at = time.monotonic()
            type_code(code.group(1))
            entry_s = round(time.monotonic() - code_at, 1)
            current, more = wait_state({'device_draw_control', 'ossm_link_pair', 'device_list'}, 40)
            seen += more
            time.sleep(1.0)
            current = link()
            shot = screenshot('4-paired-control') if current['state'] == 'device_draw_control' else None
            record('right code', 'control page, link Ready, Wi-Fi share allowed, bond stored',
                   ok=current['state'] == 'device_draw_control' and current['check'] == 'Ready'
                   and current['share'] == '1' and current['bonded'] == '1',
                   states=seen, link=current, window_reopened=reopened, code_typed_within_s=entry_s,
                   screenshot=shot)
            command('bench-disconnect', r'RADR_BENCH disconnect')
            wait_state({'main_menu'}, 10)
            guard.check()

            # 5. Restart the Radar: it reconnects with the bond and no code.
            ossm.drain()
            boot_radar()
            press('right')
            current, seen = wait_state({'device_draw_control', 'ossm_link_pair', 'device_list'}, 45)
            time.sleep(1.0)
            current = link()
            codes = passkeys()
            record('reconnect with the bond after a restart', 'control page with no code, Wi-Fi share allowed',
                   ok=current['state'] == 'device_draw_control' and current['share'] == '1'
                   and 'ossm_link_code' not in seen and 'ossm_link_pair' not in seen and not codes,
                   states=seen, link=current)
            command('bench-disconnect', r'RADR_BENCH disconnect')
            wait_state({'main_menu'}, 10)
            guard.check()

            # 6. The remote forgets its pairings: asked to pair again; pairing again works.
            forgot = command('ble-forget', r'RADR_BENCH ble-forget (\w+)', 10)
            boot_radar()
            press('right')
            current, seen = wait_state({'ossm_link_pair', 'device_draw_control', 'device_list'}, 40)
            asked = current
            window = open_window()
            press('right')
            code = ossm.wait_for(lambda line: PASSKEY.search(line), 30, guard.check)
            more_state, more = wait_state({'ossm_link_code'}, 15)
            seen += more
            if code and more_state and more_state['state'] == 'ossm_link_code':
                type_code(code.group(1))
                _, more = wait_state({'device_draw_control', 'ossm_link_pair', 'device_list'}, 40)
                seen += more
            time.sleep(1.0)
            current = link()
            record('pair again after the remote forgot', 'Pair with OSSM page, then code pairing works again',
                   ok=bool(forgot) and forgot.group(1) == 'ok' and asked['state'] == 'ossm_link_pair'
                   and asked['check'] == 'NeedsPairing' and current['state'] == 'device_draw_control'
                   and current['share'] == '1' and current['bonded'] == '1',
                   states=seen, asked=asked and asked['state'], window=window, link=current)
            command('bench-disconnect', r'RADR_BENCH disconnect')
            wait_state({'main_menu'}, 10)
            guard.check()
        except Exception as error:
            summary['stopped'] = f'{type(error).__name__}: {error}'
            event('stopped', summary['stopped'])
            try:
                command('bench-disconnect', r'RADR_BENCH disconnect')
            except Exception:
                pass
        finally:
            summary['finished'] = time.strftime('%Y-%m-%dT%H:%M:%S%z')
            (args.output / 'summary.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')
            # Hold the Radar in its loader again before the restore write.
            radr.close()
            ossm.close()
    print(json.dumps(summary, indent=2), flush=True)


if __name__ == '__main__':
    main()
