#ifndef LOVENSE_DEVICE_HPP
#define LOVENSE_DEVICE_HPP

#include <Arduino.h>

#include <components/EncoderDial.h>
#include <components/LinearRailGraph.h>
#include <components/TextButton.h>
#include <constants/Sizes.h>
#include <devices/device.h>
#include <freertos/queue.h>

#include "data.hpp"
#include "devices/buttplugio/buttplugIOProtocol.hpp"
#include "lovenseReply.h"
#include "services/display.h"
#include "services/encoder.h"

class LovenseDevice : public Device, public ButtplugIoProtocol {
  public:
    LovenseDevice(const NimBLEAdvertisedDevice *advertisedDevice,
                  const NimBLEUUID &service, const String &configFileName,
                  const JsonObjectConst &characteristicsConfig)
        : Device(advertisedDevice),
          ButtplugIoProtocol(service, configFileName, characteristicsConfig),
          replies(xQueueCreate(1, sizeof(lovense::Reply))) {
        ESP_LOGI("LOVENSE", "LovenseDevice constructor");
        // We assume these characteristics are present.

        // print the characteristics config
        String characteristicsConfigString = "";
        serializeJson(config, characteristicsConfigString);
        ESP_LOGI("LOVENSE", "Characteristics config: %s",
                 characteristicsConfigString.c_str());

        String tx = config["tx"].as<String>();
        String rx = config["rx"].as<String>();

        ESP_LOGI("LOVENSE", "tx: %s", tx.c_str());
        ESP_LOGI("LOVENSE", "rx: %s", rx.c_str());

        characteristics = {
            {"tx", {NimBLEUUID(tx.c_str())}},
            {"rx",
             DeviceCharacteristics{
                 NimBLEUUID(rx.c_str()),
                 nullptr,
                 nullptr,
                 [this](NimBLERemoteCharacteristic *pRemoteCharacteristic,
                        uint8_t *pData, size_t length, bool isNotify) {
                     // Runs on the BLE host task: the reply goes to the
                     // connection task through the queue, newest only.
                     if (replies == nullptr) return;
                     const lovense::Reply reply =
                         lovense::makeReply(pData, length);
                     xQueueOverwrite(replies, &reply);
                     ESP_LOGD("LOVENSE", "Notification received (%u bytes)",
                              static_cast<unsigned>(length));
                 }}}};
    }

    ~LovenseDevice() override {
        // Waits for a notification in progress; later ones never reach the
        // queue.
        notifyGate->close();
        if (replies != nullptr) vQueueDelete(replies);
    }

    void onTeardown() override {
        // RADR is about to drop the link (the user left the device or
        // disconnected it). Nothing guarantees that the toy stops by itself,
        // so stop it first and give the write time to leave the radio.
        if (isConnected && pClient != nullptr && pClient->isConnected()) {
            setVibrate(0);
            vTaskDelay(100 / portTICK_PERIOD_MS);
        }
    }

    float vibrateIntensity = 0;
    int leftFocusedIndex = 0;

    String getIdentifier() override {
        if (replies == nullptr) {
            ESP_LOGW("LOVENSE", "No reply queue; using defaults");
            return "";
        }
        xQueueReset(replies);
        // This is required to parse the config file.
        // Resend "DeviceType;" every 250ms until the toy answers. Give up
        // after a few seconds so a toy that never answers cannot block the
        // connection forever; it is then driven as a plain vibrator.
        const TickType_t checkInterval = 250 / portTICK_PERIOD_MS;
        const TickType_t timeout = 5000 / portTICK_PERIOD_MS;
        const TickType_t startTick = xTaskGetTickCount();
        TickType_t lastSendTick = startTick;
        lovense::Reply reply;

        // Check frequently for a reply.
        while (xQueueReceive(replies, &reply, 50 / portTICK_PERIOD_MS) !=
                   pdTRUE ||
               reply.length == 0) {
            // Every 250ms, resend the command until the toy answers
            TickType_t currentTick = xTaskGetTickCount();
            if ((currentTick - startTick) >= timeout) {
                ESP_LOGW("LOVENSE", "No DeviceType reply; using defaults");
                return "";
            }
            if ((currentTick - lastSendTick) >= checkInterval) {
                send("tx", "DeviceType;");
                lastSendTick = currentTick;
            }
        }

        // "C:11:0082059AD3BD;" is "C"; anything else is "" (defaults).
        return String(
            lovense::identifierFromReply(reply.text, reply.length).c_str());
    }

    void onConnect() override {
        if (protocol.isNull()) {
            String identifier = getIdentifier();
            setProtocol(identifier);
        }

        setVibrate(0);
        isConnected = true;
    }

    // The advertised service the device was listed by, which need not be
    // the first one it advertises.
    NimBLEUUID getServiceUUID() override { return serviceUUID; }

    void drawControls() override {
        leftEncoder.setBoundaries(0, 16);
        leftEncoder.setAcceleration(0);
        leftEncoder.setEncoderValue(this->vibrateIntensity);

        std::map<String, float *> leftParams = {
            {"Vibrate", &this->vibrateIntensity}};
        draw<EncoderDial>(
            EncoderDial::Props{.encoder = &leftEncoder,
                               .parameters = leftParams,
                               .focusedIndex = &this->leftFocusedIndex,
                               .minValue = 0,
                               .maxValue = 16});

        draw<TextButton>("STOP", pins::BTN_UNDER_C, DISPLAY_WIDTH / 2 - 60,
                         DISPLAY_HEIGHT - 30, 120);
    }

    // helper functions
    bool setVibrate(int intensity) {
        intensity = constrain(intensity, 0, 16);
        String intensityStr = String(intensity);
        return send("tx", String("Vibrate:" + intensityStr + ";").c_str());
    }

    bool setPowerOff() {
        isConnected = false;
        return send("tx", "PowerOff;");
    }

    void onLeftEncoderChange(int value) override { setVibrate(value); }

    void onPause() override {
        setVibrate(0);
        vTaskDelay(250 / portTICK_PERIOD_MS);
        setVibrate(0);
    }

    const char *getName() override { return "Lovense"; }

  private:
    // Replies from the toy's "rx" characteristic (lovense::Reply), written
    // by the BLE host task and read by getIdentifier on the connection task.
    QueueHandle_t replies = nullptr;
};

#endif  // LOVENSE_DEVICE_HPP
