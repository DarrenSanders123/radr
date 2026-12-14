#pragma once

#ifndef FORCEGAUGE_H
#define FORCEGAUGE_H

#include <Adafruit_ST77xx.h>
#include <atomic>
#include <memory>

#include "DisplayObject.h"
#include "constants/Colors.h"
#include "force_gauge_logic.h"
#include "services/display.h"

// The force gauge of an OSSM with an OSSM HAT: a bar that fills with the
// OSSM's live force reading, with a tick at the Force Limit. Both are 0-100
// on one scale, so the OSSM backs off where the fill reaches the tick. A
// limit of 100 is off and has no tick.
//
// The reading arrives over BLE (see OSSM::subscribeForceGauge). Until the
// first one arrives the gauge draws nothing, so an OSSM that sends none
// leaves the screen as it was.
class ForceGauge : public DisplayObject {
  private:
    static constexpr int16_t CAPTION_HEIGHT = 8;  // built-in font
    static constexpr int16_t CAPTION_GAP = 5;
    static constexpr int16_t TICK = 3;  // how far the tick passes the frame

    std::shared_ptr<std::atomic<int>> load;  // 0-100, negative: none yet
    float *limit;
    int lastLoad = -1;
    int lastLimit = -1;
    int lastTick = -1;
    bool framed = false;

    int currentLimit() const {
        return limit != nullptr
                   ? force_gauge::clampPercent((int)roundf(*limit))
                   : 100;
    }

  public:
    // x, y, width and height are the bar's frame; the caption sits above it.
    ForceGauge(std::shared_ptr<std::atomic<int>> load, float *limit, int16_t x,
               int16_t y, int16_t width, int16_t height)
        : DisplayObject(x, y, width, height),
          load(std::move(load)),
          limit(limit) {}

    bool shouldDraw() override {
        const int current = load ? load->load() : -1;
        if (current < 0) return false;
        return !framed || current != lastLoad || currentLimit() != lastLimit;
    }

    void draw() override {
        const int current = load ? load->load() : -1;
        if (current < 0) return;  // nothing to show yet (also the first tick)
        if (xSemaphoreTake(displayMutex, pdMS_TO_TICKS(50)) != pdTRUE) return;

        const int currentLimitValue = currentLimit();
        const int inner = width - 2;
        const force_gauge::Bar bar =
            force_gauge::bar(current, currentLimitValue, inner);

        if (!framed) {
            tft.fillRect(x, y - CAPTION_GAP - CAPTION_HEIGHT, width,
                         height + CAPTION_GAP + CAPTION_HEIGHT + TICK,
                         Colors::black);
            tft.drawRect(x, y, width, height, Colors::white);
            tft.setFont(NULL);
            tft.setTextSize(1);
            tft.setTextColor(Colors::lightGray);
            const char *caption = "Force";
            tft.setCursor(x + (width - 6 * (int16_t)strlen(caption)) / 2,
                          y - CAPTION_GAP - CAPTION_HEIGHT);
            tft.print(caption);
            framed = true;
        }

        // Every pixel inside the frame is written once with its final color,
        // so the bar does not flicker as it moves.
        if (bar.fill > 0) {
            tft.fillRect(x + 1, y + 1, bar.fill, height - 2, Colors::force);
        }
        if (bar.fill < inner) {
            tft.fillRect(x + 1 + bar.fill, y + 1, inner - bar.fill, height - 2,
                         Colors::black);
        }

        // The tick is two pixels wide and passes the frame above and below.
        if (lastTick >= 0 && lastTick != bar.tick) {
            tft.fillRect(x + lastTick, y - TICK, 2, TICK, Colors::black);
            tft.fillRect(x + lastTick, y + height, 2, TICK, Colors::black);
            tft.drawRect(x, y, width, height, Colors::white);
        }
        if (bar.tick >= 0) {
            tft.fillRect(x + bar.tick, y - TICK, 2, height + 2 * TICK,
                         Colors::white);
        }

        xSemaphoreGive(displayMutex);
        lastLoad = current;
        lastLimit = currentLimitValue;
        lastTick = bar.tick;
    }
};

#endif  // FORCEGAUGE_H
