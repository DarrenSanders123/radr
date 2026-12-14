#ifndef RADR_WAITING_LOCK_H
#define RADR_WAITING_LOCK_H
#pragma once

#include <cstdint>

// A recursive lock that never lets its caller go on without it. lock() waits
// as long as the lock is held elsewhere and calls Port::waiting() after every
// waitSliceMs that pass without it, so a lock nobody gives back shows in the
// log instead of letting two tasks in at once. unlock() gives back only what
// lock() took.
//
// Port supplies the primitives (RecusiveMutex.h: FreeRTOS; the native test:
// a fake):
//   using Handle = ...;
//   static Handle create();
//   static void destroy(Handle);
//   static bool take(Handle, uint32_t waitMs);  // true once held
//   static bool give(Handle);                   // false if not the holder
//   static void waiting(Handle, uint32_t waitedMs);
//   static void givenWithoutHolding(Handle);
template <class Port, uint32_t waitSliceMs = 5000>
class WaitingRecursiveLock {
  public:
    WaitingRecursiveLock() : handle_(Port::create()) {}
    ~WaitingRecursiveLock() { Port::destroy(handle_); }

    WaitingRecursiveLock(const WaitingRecursiveLock &) = delete;
    WaitingRecursiveLock &operator=(const WaitingRecursiveLock &) = delete;

    void lock() {
        uint32_t waitedMs = 0;
        while (!Port::take(handle_, waitSliceMs)) {
            waitedMs += waitSliceMs;
            Port::waiting(handle_, waitedMs);
        }
    }

    void unlock() {
        if (!Port::give(handle_)) Port::givenWithoutHolding(handle_);
    }

    bool try_lock() { return Port::take(handle_, 0); }

  private:
    typename Port::Handle handle_;
};

#endif  // RADR_WAITING_LOCK_H
