#pragma once

// Which builds offer the RAD BLE direct OTA channels (application and
// filesystem images sent over Bluetooth).
//
// Release builds (the `staging` and `main` tracks) never offer them: a RADR
// in a customer's hands updates only through the Settings menu's network
// update from the dashboard. Development builds (track `dev`), which are
// flashed over USB, keep them for bench validation of the RAD BLE library.
// Any other or missing track is treated as a release build.
//
// Pure and allocation-free, so native tests cover every decision.

namespace directOta {

constexpr bool sameText(const char* left, const char* right) {
    for (;; ++left, ++right) {
        if (*left != *right) return false;
        if (*left == '\0') return true;
    }
}

constexpr bool offeredOnTrack(const char* track) {
    return track != nullptr && sameText(track, "dev");
}

// Whether a request to begin a transfer of `component` may go ahead on a
// build of `track`. Anything that is not an image transfer (the restart
// preflight, for example) is not decided here.
constexpr bool transferAllowed(const char* track, const char* component) {
    if (component == nullptr) return false;
    const bool imageTransfer = sameText(component, "application") ||
                               sameText(component, "filesystem");
    return !imageTransfer || offeredOnTrack(track);
}

// The release track a direct OTA image must be signed for on a build of
// `track`: a `main` build takes only `main` releases and a `staging` build
// only `staging` ones. Other tracks (development) name none, so any genuine
// R+D release of this product verifies.
constexpr const char* verificationTrack(const char* track) {
    if (track == nullptr) return nullptr;
    if (sameText(track, "main")) return "main";
    if (sameText(track, "staging")) return "staging";
    return nullptr;
}

}  // namespace directOta
