#pragma once
// Over-the-air updates from the Worker. The Worker serves /firmware/manifest.json
// ({"version": 3, "url": "/firmware/StickS3-Commute.bin", ...}) and the .bin next to it as static
// assets; a newer version is downloaded into the spare app slot and the Stick restarts into it.
#include <Arduino.h>

#include "settings.h"

namespace ota {

// Checks the manifest and installs a newer build if there is one (and then restarts, so it only
// returns when there was nothing to do or the update failed). progress(0..100) is called while
// downloading. Returns a short message for the screen when something went wrong, "" otherwise.
String checkAndUpdate(const Settings& s, void (*progress)(int percent));

}  // namespace ota
