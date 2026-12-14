# Remote - Battery Cover

import { STLViewer } from '/snippets/ossm/stl-render.jsx';

<STLViewer url="https://raw.githubusercontent.com/researchanddesire/Open-Source-Wireless-Remote_RADR/main/hardware/Print%20Files/Remote%20-%20Battery%20Cover.stl" />

## Function

The Battery Cover is the flat door that closes the battery compartment in the Bottom Housing. This component:

- Holds the 800 mAh LiPo battery in its compartment
- Sits flush in the recess on the back of the remote
- Is held by one tri-lobe screw at its top edge, so the battery can be reached without opening the housings

## Print Settings

| Setting | Value |
|---------|-------|
| Layer Height | 0.12mm (for smooth curves) |
| Walls | 4 |
| Supports | None (the part prints flat, about 38 x 45 x 3.3 mm) |

!!! tip
    The cover is on the first plate of the Bambu Studio project, beside the housings and knobs, in a single colour.

## Fasteners

| Fastener | Quantity | Notes |
|----------|----------|-------|
| Tri-lobe thread-forming screw, Shorpioen `BC-0408LTFB` | 1 | The same screw as the housings. Drive it with a T8 bit. |

The remote uses five of these screws in all: two at the back of the housings, two at the front, and one in the battery cover.

## Assembly Notes

### Step 1: Fit the battery

  Place the battery in the compartment of the Bottom Housing, with its wires routed as in the [assembly guide](https://ohai.researchanddesire.com/radr/assembly-guide).

### Step 2: Close the cover

  Lay the cover in its recess and fasten it with one tri-lobe screw at a medium torque setting. The screw is deep enough when the screwdriver ratchets.

  !!! success
The cover sits flush with the housing and does not rattle.

  !!! warning
Do not overtighten. The screw forms its own thread in the printed part.

## Download Files
**[STL File](https://github.com/researchanddesire/Open-Source-Wireless-Remote_RADR/blob/main/hardware/Print%20Files/Remote%20-%20Battery%20Cover.stl)**

Ready to slice

**[STEP File](https://github.com/researchanddesire/Open-Source-Wireless-Remote_RADR/blob/main/hardware/Print%20Files/Remote%20-%20Battery%20Cover.step)**

Download for CAD editing

**[3MF Project](https://github.com/researchanddesire/Open-Source-Wireless-Remote_RADR/blob/main/hardware/Print%20Files/Bambu%20A1%20Remote_V1.01.3mf)**

Bambu Studio project with print settings
