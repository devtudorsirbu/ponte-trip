#pragma once
// Animated Ponte 25 de Abril scene with cars whose density and speed follow the traffic level.
// The direction picks the far shore: Lisbon (the castle, pastel houses, the orange ferry) when
// heading there, Almada and Cristo Rei when heading back. The real sun picks the light: dawn, day,
// dusk or night, with lamps, lit windows and headlights after dark. The weather adds clouds, rain,
// storms or fog over the Tagus, and wind speeds everything up.
// Drawn into an off-screen sprite and pushed whole, so it doesn't flicker.
#include <M5Unified.h>

struct SceneText {
    String header;     // "Home > Work"
    String minutes;    // "26 min", "" to hide
    uint16_t minutesColor;
    String footer;     // "+6 min  Medium"
    String overlay;    // centred message box ("No Wi-Fi"), "" for none
    String note;       // incident, alternating with the footer: "Accident on bridge +6 min"
    bool noteOnBridge = false;  // also flash a warning sign on the bridge
    int temp = -999;   // degrees C under the header, -999 to hide
    int usualMin = -1; // TomTom's usual time for this hour, a dotted line in the graph; -1 for none
    // Today's readings for this direction, oldest first, drawn as a small graph; -1 = gap.
    const int16_t* history = nullptr;
    int historyLen = 0;
};

namespace scene {

enum View { kToLisbon, kToAlmada };
enum Light { kDawn, kDay, kDusk, kNight };
enum Weather { kClear, kCloudy, kRain, kStorm, kFog };

// level: -1 no traffic data, 0 none, 1 light, 2 medium, 3 heavy.
void begin();
void drawFrame(View view, Light light, Weather weather, bool windy, int level, const SceneText& text, uint32_t nowMs);

// Google-Maps-style colour for live / normal time: green, yellow, orange, red, dark red.
uint16_t delayColor(float ratio);

}  // namespace scene
