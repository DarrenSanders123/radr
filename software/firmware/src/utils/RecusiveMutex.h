#ifndef SOFTWARE_RECUSIVEMUTEX_H
#define SOFTWARE_RECUSIVEMUTEX_H

#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <boost/sml.hpp>

#include "waitingLock.h"

/**
 * FreeRTOS primitives for the state machine's lock
 * (sml::thread_safe<ESP32RecursiveMutex> in state/remote.h).
 *
 * An event is never processed without the lock: lock() waits for as long as
 * another task holds it and logs who holds it every five seconds. Waiting
 * without a limit is safe because the NimBLE host task never processes an
 * event itself (its callbacks hand events to the timer task with
 * xTimerPendFunctionCall), and no state machine action waits without a limit
 * for a task that processes events.
 */
struct FreeRtosRecursiveMutexPort {
    using Handle = SemaphoreHandle_t;

    static Handle create() { return xSemaphoreCreateRecursiveMutex(); }

    static void destroy(Handle mutex) {
        if (mutex != nullptr) vSemaphoreDelete(mutex);
    }

    static bool take(Handle mutex, uint32_t waitMs) {
        return xSemaphoreTakeRecursive(mutex, pdMS_TO_TICKS(waitMs)) == pdTRUE;
    }

    // FreeRTOS refuses to give a mutex the calling task does not hold.
    static bool give(Handle mutex) {
        return xSemaphoreGiveRecursive(mutex) == pdTRUE;
    }

    static void waiting(Handle mutex, uint32_t waitedMs) {
        const TaskHandle_t holder = xSemaphoreGetMutexHolder(mutex);
        ESP_LOGE("SM_LOCK", "%s has waited %u ms for the state machine; %.16s holds it",
                 pcTaskGetName(nullptr), static_cast<unsigned>(waitedMs),
                 holder != nullptr ? pcTaskGetName(holder) : "no task");
    }

    static void givenWithoutHolding(Handle) {
        ESP_LOGE("SM_LOCK", "%s released the state machine without holding it",
                 pcTaskGetName(nullptr));
    }
};

using ESP32RecursiveMutex = WaitingRecursiveLock<FreeRtosRecursiveMutexPort>;

#endif // SOFTWARE_RECUSIVEMUTEX_H
