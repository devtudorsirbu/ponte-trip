#pragma once
// Optional. You can skip this file: on first boot the Stick opens a setup page (Wi-Fi "StickS3-Commute",
// then 192.168.4.1) where you enter Wi-Fi and the Worker URL. To bake defaults into your own build
// instead, copy this to secrets.h (gitignored) and fill it in.

// Add one {"ssid", "password"} line per network; the strongest one in range is joined.
constexpr const char* kWifiNetworks[][2] = {
    {"Home Wi-Fi", "home-password"},
    // {"My Hotspot", "hotspot-password"},
};

// Your deployed Worker, ending in /commute.
constexpr const char* kWorkerUrl = "https://sticks3-commute.YOUR-SUBDOMAIN.workers.dev/commute";

// Must match the Worker's DEVICE_TOKEN secret. Leave "" if you didn't set one.
constexpr const char* kDeviceToken = "change-me";
