#include "linkPairing.h"

#include <Arduino.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <components/TextButton.h>
#include <constants/Colors.h>
#include <constants/Sizes.h>
#include <pins.h>
#include <services/display.h>
#include <services/encoder.h>
#include <state/remote.h>

#include "displayUtils.h"
#include "genericPages.h"
#include "menus.h"
#include "services/linkPairing.h"
#include "utils/passkeyEntry.h"
#include "utils/psramTask.h"

const TextPage ossmLinkPairPage = {
    .title = "Pair with OSSM",
    .description =
        "This OSSM works only with a remote paired with it. On the OSSM, "
        "choose Bluetooth Pairing. Then press Pair and type the code the "
        "OSSM shows.",
    .leftButtonText = CANCEL_STRING,
    .rightButtonText = "Pair",
};

const TextPage ossmLinkPairRetryPage = {
    .title = "Not Paired",
    .description =
        "Pairing did not finish. On the OSSM, choose Bluetooth Pairing "
        "again. Then press Pair and type the new code it shows.",
    .leftButtonText = CANCEL_STRING,
    .rightButtonText = "Pair",
};

const TextPage ossmLinkConnectingPage = {
    .title = "Pair with OSSM",
    .description = "Connecting to the OSSM...",
    .leftButtonText = CANCEL_STRING,
};

const TextPage ossmLinkCheckingPage = {
    .title = "Pair with OSSM",
    .description = "Checking the code...",
    .leftButtonText = CANCEL_STRING,
};

const TextPage ossmWifiOnOssmPage = {
    .title = "WiFi Required",
    .description =
        "Your OSSM needs WiFi for this. On the OSSM, choose Wi-Fi Setup and "
        "connect it to your network, then try again. This remote shares its "
        "WiFi only with an OSSM paired with it.",
    .leftButtonText = GO_BACK,
};

using namespace sml;

namespace linkCode {
namespace {

portMUX_TYPE entryLock = portMUX_INITIALIZER_UNLOCKED;
PasskeyEntry entry;

TaskHandle_t pageTaskHandle = nullptr;
volatile bool pageTaskExitRequested = false;

constexpr int16_t kButtonY = Display::HEIGHT - 30;
constexpr int16_t kBoxWidth = 36;
constexpr int16_t kBoxHeight = 46;
constexpr int16_t kBoxGap = 8;
constexpr int16_t kBoxesY = Display::PageY + 72;
constexpr int16_t kBoxesX =
    (Display::WIDTH - (PasskeyEntry::kDigits * kBoxWidth +
                       (PasskeyEntry::kDigits - 1) * kBoxGap)) /
    2;

PasskeyEntry snapshot() {
    portENTER_CRITICAL(&entryLock);
    const PasskeyEntry copy = entry;
    portEXIT_CRITICAL(&entryLock);
    return copy;
}

bool sameEntry(const PasskeyEntry &a, const PasskeyEntry &b) {
    if (a.cursor() != b.cursor()) return false;
    for (int index = 0; index < PasskeyEntry::kDigits; ++index) {
        if (a.digit(index) != b.digit(index)) return false;
    }
    return true;
}

void drawCentered(const char *text, int16_t baseline) {
    int16_t x1, y1;
    uint16_t w, h;
    tft.getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((Display::WIDTH - w) / 2, baseline);
    tft.print(text);
}

void drawHeader() {
    if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(100)) != pdTRUE) return;
    tft.setFont(&FreeSansBold12pt7b);
    tft.setTextColor(Colors::white);
    int16_t x1, y1;
    uint16_t w, h;
    tft.getTextBounds("Enter Code", 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((Display::WIDTH - w) / 2,
                  Display::PageY + Display::Padding::P3 - y1);
    tft.print("Enter Code");
    tft.setFont(&FreeSans9pt7b);
    tft.setTextColor(Colors::lightGray);
    drawCentered("Type the code on the OSSM's screen",
                 Display::PageY + Display::Padding::P3 - y1 + 28);
    xSemaphoreGive(displayMutex);
}

void drawDigits(const PasskeyEntry &shown) {
    if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(50)) != pdTRUE) return;
    tft.setFont(&FreeSansBold12pt7b);
    for (int index = 0; index < PasskeyEntry::kDigits; ++index) {
        const int16_t x = kBoxesX + index * (kBoxWidth + kBoxGap);
        const bool current = index == shown.cursor();
        tft.fillRoundRect(x, kBoxesY, kBoxWidth, kBoxHeight, 5,
                          current ? Colors::textBackground : Colors::bgGray900);
        tft.drawRoundRect(x, kBoxesY, kBoxWidth, kBoxHeight, 5,
                          current ? Colors::white : Colors::bgGray600);
        if (index > shown.cursor()) continue;  // not typed yet
        char text[2] = {static_cast<char>('0' + shown.digit(index)), '\0'};
        int16_t x1, y1;
        uint16_t w, h;
        tft.getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
        tft.setTextColor(current ? Colors::white : Colors::lightGray);
        tft.setCursor(x + (kBoxWidth - w) / 2 - x1,
                      kBoxesY + (kBoxHeight + h) / 2);
        tft.print(text);
    }
    xSemaphoreGive(displayMutex);
}

void stopPageTask() {
    if (pageTaskHandle == nullptr) return;
    pageTaskExitRequested = true;
    const TickType_t waitStart = xTaskGetTickCount();
    while (pageTaskHandle != nullptr &&
           (xTaskGetTickCount() - waitStart) < pdMS_TO_TICKS(200)) {
        vTaskDelay(1);
    }
    if (pageTaskHandle != nullptr) {
        TaskHandle_t stuck = pageTaskHandle;
        pageTaskHandle = nullptr;
        vTaskSuspend(stuck);
        deletePsramTask(stuck);
    }
    pageTaskExitRequested = false;
}

void codeTask(void *) {
    clearPage();
    drawHeader();

    TextButton backButton(CANCEL_STRING, pins::BTN_UNDER_L, 20, kButtonY);
    TextButton nextButton("Next", pins::BTN_UNDER_R, Display::WIDTH - 90,
                          kButtonY);

    bool drawn = false;
    PasskeyEntry last;
    long lastCounts = rightEncoder.readEncoder();
    while (stateMachine->is("ossm_link_code"_s) && !pageTaskExitRequested) {
        // The right encoder sets the digit under the cursor.
        const long counts = rightEncoder.readEncoder();
        if (counts != lastCounts) {
            lastCounts = counts;
            portENTER_CRITICAL(&entryLock);
            entry.setDigit(counts);
            portEXIT_CRITICAL(&entryLock);
        }

        const PasskeyEntry shown = snapshot();
        if (!drawn || !sameEntry(shown, last)) {
            drawDigits(shown);
            last = shown;
            drawn = true;
        }
        backButton.setText(shown.cursor() == 0 ? CANCEL_STRING : GO_BACK);
        nextButton.setText(shown.cursor() >= PasskeyEntry::kDigits - 1
                               ? "Pair"
                               : "Next");
        backButton.tick();
        nextButton.tick();
        vTaskDelay(pdMS_TO_TICKS(16));
    }
    pageTaskHandle = nullptr;
    exitPsramTask();
}

// The encoder starts the digit under the cursor from its current value.
void pointEncoderAtCursor() {
    const PasskeyEntry shown = snapshot();
    rightEncoder.setEncoderValue(shown.digit(shown.cursor()));
}

}  // namespace

void enter() {
    stopMenuTask();
    stopPageTask();
    portENTER_CRITICAL(&entryLock);
    entry.reset();
    portEXIT_CRITICAL(&entryLock);
    rightEncoder.setBoundaries(0, 9, true);
    rightEncoder.setAcceleration(0);
    rightEncoder.setEncoderValue(0);
    if (createPsramTask(codeTask, "linkCode", 6 * configMINIMAL_STACK_SIZE,
                        nullptr, 5, &pageTaskHandle, 1) != pdPASS) {
        pageTaskHandle = nullptr;
        updateStatusText("Out of memory: cannot show the code page.");
    }
}

void leave() { stopPageTask(); }

bool onFirstDigit() { return snapshot().cursor() == 0; }

bool onLastDigit() {
    return snapshot().cursor() >= PasskeyEntry::kDigits - 1;
}

void next() {
    portENTER_CRITICAL(&entryLock);
    if (entry.cursor() < PasskeyEntry::kDigits - 1) entry.next();
    portEXIT_CRITICAL(&entryLock);
    pointEncoderAtCursor();
}

void back() {
    portENTER_CRITICAL(&entryLock);
    entry.back();
    portEXIT_CRITICAL(&entryLock);
    pointEncoderAtCursor();
}

bool submit() {
    portENTER_CRITICAL(&entryLock);
    entry.next();
    const bool complete = entry.complete();
    const uint32_t code = entry.value();
    portEXIT_CRITICAL(&entryLock);
    if (!complete) return false;
    return linkPairing::submitCode(code);
}

}  // namespace linkCode
