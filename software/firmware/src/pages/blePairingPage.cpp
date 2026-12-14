#include "pages/blePairingPage.h"

#include <Adafruit_GFX.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <constants/Colors.h>
#include <constants/Sizes.h>
#include <services/display.h>

#include "ble_pairing_view.h"
#include "pages/displayUtils.h"
#include "pages/genericPages.h"
#include "services/blePairing.h"
#include "utils/psramTask.h"

namespace {

constexpr const char *kTitle = "Bluetooth Pairing";

const TextPage waitingPage = {
    .title = kTitle,
    .description =
        "In the app on your phone or computer, choose this RADR. The code to "
        "type shows here. Pairing stays open for two minutes.",
    .leftButtonText = "Back",
};

const TextPage codePage = {
    .title = kTitle,
    .description = "Type this code on your phone or computer:",
    .leftButtonText = "Back",
};

const TextPage pairedPage = {
    .title = kTitle,
    .description =
        "Paired. This phone or computer can now connect to the RADR. An app "
        "still asks on the RADR before it takes control.",
    .leftButtonText = "Done",
};

const TextPage failedPage = {
    .title = kTitle,
    .description =
        "Pairing did not finish. Try again from the app; a new code shows "
        "here.",
    .leftButtonText = "Back",
};

const TextPage closedPage = {
    .title = kTitle,
    .description =
        "Pairing is closed. Press Pair to open it for two more minutes.",
    .leftButtonText = "Back",
    .rightButtonText = "Pair",
};

const TextPage forgottenPage = {
    .title = "Forget Bluetooth",
    .description =
        "Done. Also remove RADR from the Bluetooth settings of your phones "
        "and computers, then pair them again.",
    .leftButtonText = "Done",
};

const TextPage forgetFailedPage = {
    .title = "Forget Bluetooth",
    .description =
        "The RADR could not forget its paired devices. Restart it and try "
        "again.",
    .leftButtonText = "Back",
};

// The code drawn by drawPasskeyTask; set before the task starts.
char passkeyText[8] = {};

void showPage(const TextPage &page) {
    clearPage();
    createPsramTask(drawPageTask, "drawPageTask", 5 * configMINIMAL_STACK_SIZE,
                    const_cast<TextPage *>(&page), 5, NULL, 1);
}

// Big digits under the description, after the page task has drawn it.
void drawPasskeyTask(void *) {
    vTaskDelay(pdMS_TO_TICKS(150));
    if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
        tft.setFont(&FreeSansBold12pt7b);
        tft.setTextSize(2);
        tft.setTextColor(Colors::white);
        int16_t x1, y1;
        uint16_t width, height;
        tft.getTextBounds(passkeyText, 0, 0, &x1, &y1, &width, &height);
        const int16_t top = Display::HEIGHT - 30 - Display::Padding::P3 -
                            static_cast<int16_t>(height);
        tft.fillRect(0, top - Display::Padding::P1, Display::WIDTH,
                     height + 2 * Display::Padding::P1, Colors::black);
        tft.setCursor((Display::WIDTH - static_cast<int16_t>(width)) / 2 - x1,
                      top - y1);
        tft.print(passkeyText);
        tft.setTextSize(1);
        xSemaphoreGive(displayMutex);
    }
    exitPsramTask();
}

}  // namespace

const TextPage bleForgetPage = {
    .title = "Forget Bluetooth",
    .description =
        "Every phone, computer and OSSM paired with this RADR has to pair "
        "again.",
    .leftButtonText = "Cancel",
    .rightButtonText = "Forget",
};

void drawBlePairingPage() {
    const ble_pairing::View view = blePairingView();
    switch (view.status) {
        case ble_pairing::Status::Waiting:
            showPage(waitingPage);
            return;
        case ble_pairing::Status::ShowingCode:
            ble_pairing::formatPasskey(view.passkey, passkeyText);
            showPage(codePage);
            createPsramTask(drawPasskeyTask, "drawPasskey",
                            5 * configMINIMAL_STACK_SIZE, nullptr, 5, NULL, 1);
            return;
        case ble_pairing::Status::Paired:
            showPage(pairedPage);
            return;
        case ble_pairing::Status::Failed:
            showPage(failedPage);
            return;
        case ble_pairing::Status::Closed:
        default:
            showPage(closedPage);
            return;
    }
}

void drawBleForgetResult(bool forgotten) {
    showPage(forgotten ? forgottenPage : forgetFailedPage);
}
