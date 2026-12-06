#include "scene.h"

#include <math.h>

namespace {

constexpr int W = 240, H = 135;
constexpr int kHorizon = 95;  // water starts here
constexpr int kDeckY = 77;    // top of the road deck
constexpr int kTrussY = 81;   // the deep lattice girder under the road (trains run inside it)
constexpr int kTrussH = 7;
constexpr int kTowerL = 36, kTowerR = 204, kTowerTop = 34;
constexpr int kLoop = W + 30;  // cars wrap over this length so they enter/leave off-screen

M5Canvas canvas(&M5.Display);

struct Traffic {
    float spacing;  // px between car fronts
    float speed;    // px per second
    bool stopGo;
};
// Index = level 0..3 (no data uses level 0).
constexpr Traffic kTraffic[] = {
    {64, 90, false},
    {38, 55, false},
    {25, 26, false},
    {17, 12, true},
};

struct Rgb {
    uint8_t r, g, b;
};

Rgb lerp(Rgb a, Rgb b, float t) {
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    return {uint8_t(a.r + (b.r - a.r) * t), uint8_t(a.g + (b.g - a.g) * t), uint8_t(a.b + (b.b - a.b) * t)};
}

uint16_t c565(Rgb c) { return canvas.color565(c.r, c.g, c.b); }

// Everything that changes with the time of day.
struct Palette {
    Rgb skyTop, skyMid, skyLow;
    Rgb waterTop, waterLow;
    Rgb steel, steelDark, road, pier;
    Rgb sun;  // the moon at night
    int sunX, sunY, sunR;
    Rgb tint;  // multiplied into the far shore and the boats
    float carShade;
    bool lamps;  // bridge, window and car lights on
    bool stars;
};

// Indexed by scene::Light. sunX is for the sun's side in the Lisbon view; drawFrame mirrors it
// for the Almada view, which faces the other way.
const Palette kPalettes[] = {
    // Dawn: peach sky, the sun just up in the east
    {{58, 70, 128}, {196, 146, 168}, {255, 196, 146},
     {128, 118, 160}, {30, 34, 70},
     {200, 66, 42}, {130, 42, 32}, {56, 52, 64}, {120, 106, 116},
     {255, 226, 170}, 222, 50, 10,
     {236, 196, 190}, 0.9f, true, false},
    // Day
    {{84, 146, 214}, {168, 204, 232}, {255, 214, 160},
     {96, 150, 196}, {34, 74, 124},
     {214, 72, 40}, {150, 48, 30}, {70, 70, 78}, {170, 160, 150},
     {255, 240, 190}, 148, 46, 8,
     {255, 255, 255}, 1.0f, false, false},
    // Dusk: purple-orange sky, the sun setting in the west
    {{22, 18, 58}, {112, 48, 102}, {252, 128, 70},
     {84, 44, 92}, {14, 14, 40},
     {178, 56, 40}, {110, 34, 30}, {40, 36, 50}, {70, 56, 76},
     {255, 176, 96}, 62, 56, 12,
     {190, 130, 150}, 0.85f, true, true},
    // Night
    {{4, 6, 22}, {14, 20, 52}, {34, 40, 82},
     {22, 28, 62}, {4, 6, 20},
     {150, 46, 36}, {84, 28, 24}, {30, 30, 40}, {44, 44, 58},
     {236, 234, 214}, 138, 40, 5,
     {52, 60, 108}, 0.6f, true, true},
};

Rgb tinted(Rgb c, const Palette& p) { return {uint8_t(c.r * p.tint.r / 255), uint8_t(c.g * p.tint.g / 255), uint8_t(c.b * p.tint.b / 255)}; }

const Rgb kCarColors[] = {{230, 57, 70}, {69, 123, 157}, {241, 250, 238}, {255, 183, 3}, {42, 157, 143}, {120, 120, 130}};
const Rgb kWindowLit[] = {{255, 204, 120}, {255, 236, 190}};

uint32_t hash(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352d;
    x ^= x >> 15;
    x *= 0x846ca68b;
    x ^= x >> 16;
    return x;
}

void drawSky(const Palette& p, bool night) {
    for (int y = 0; y < kHorizon; y++) {
        float t = float(y) / kHorizon;
        Rgb c = t < 0.6f ? lerp(p.skyTop, p.skyMid, t / 0.6f) : lerp(p.skyMid, p.skyLow, (t - 0.6f) / 0.4f);
        canvas.drawFastHLine(0, y, W, c565(c));
    }
    Rgb behind = lerp(p.skyTop, p.skyMid, float(p.sunY) / kHorizon / 0.6f);
    if (night) {
        // Crescent moon: a disc with a sky-coloured bite out of it, and a faint halo
        canvas.fillCircle(p.sunX, p.sunY, p.sunR + 3, c565(lerp(behind, p.sun, 0.12f)));
        canvas.fillCircle(p.sunX, p.sunY, p.sunR, c565(p.sun));
        canvas.fillCircle(p.sunX + 3, p.sunY - 2, p.sunR, c565(lerp(behind, p.sun, 0.12f)));
        return;
    }
    // Sun with a soft halo
    canvas.fillCircle(p.sunX, p.sunY, p.sunR + 4, c565(lerp(p.skyLow, p.sun, 0.2f)));
    canvas.fillCircle(p.sunX, p.sunY, p.sunR + 2, c565(lerp(p.skyLow, p.sun, 0.45f)));
    canvas.fillCircle(p.sunX, p.sunY, p.sunR, c565(p.sun));
}

void drawCloud(int x, int y, int s, uint16_t lit, uint16_t shade) {
    canvas.fillRoundRect(x, y + s, s * 5, s + 1, s / 2 + 1, shade);
    canvas.fillCircle(x + s * 1, y + s, s, lit);
    canvas.fillCircle(x + s * 2 + 1, y + s / 2, s + 1, lit);
    canvas.fillCircle(x + s * 3 + 2, y + s, s, lit);
    canvas.fillRect(x + s, y + s, s * 3, s, lit);
}

// A few fair-weather clouds, or (overcast) a heavier deck of them; wind makes them race.
void drawClouds(Rgb lit, Rgb shade, bool overcast, float windFactor, uint32_t nowMs) {
    float t = nowMs / 1000.0f * windFactor;
    struct C {
        int x, y, s;
        float v;
    };
    static const C fair[] = {{20, 40, 3, 2.0f}, {110, 36, 4, 1.4f}, {200, 44, 2, 2.6f}};
    static const C heavy[] = {{0, 30, 5, 1.2f}, {60, 24, 6, 1.0f}, {130, 32, 5, 1.3f}, {190, 26, 6, 0.9f},
                              {30, 44, 4, 1.6f}, {100, 40, 4, 1.5f}, {170, 46, 3, 1.8f}, {230, 38, 4, 1.4f}};
    const C* list = overcast ? heavy : fair;
    int n = overcast ? 8 : 3;
    for (int i = 0; i < n; i++) {
        const C& c = list[i];
        int span = W + c.s * 6;
        int x = int(fmodf(c.x + t * c.v, span)) - c.s * 6;
        drawCloud(x, c.y, c.s, c565(lit), c565(shade));
    }
}

// Falling rain over the whole picture; heavier and slanted by the wind in a storm.
void drawRain(bool heavy, bool windy, bool night, uint32_t nowMs) {
    const int drops = heavy ? 70 : 40, slant = windy || heavy ? 2 : 1;
    const uint16_t c = night ? canvas.color565(110, 120, 160) : canvas.color565(200, 214, 230);
    for (int i = 0; i < drops; i++) {
        uint32_t h = hash(i * 7919 + 3);
        int speed = 120 + (h >> 8) % 60;
        int y = int((nowMs * speed / 1000 + (h >> 4)) % (H + 10)) - 10;
        int x = int((h % (W + 40)) - (y * slant) / 4) % (W + 40);
        if (x < 0) x += W + 40;
        canvas.drawLine(x, y, x - slant, y + 4, c);
    }
}

// Fog drifting across the river: a dithered veil that thickens towards the water, so the
// tower tops stand out of it and the far shore fades.
void drawFog(Rgb color, uint32_t nowMs) {
    const uint16_t c = c565(color);
    int drift = int(nowMs / 400) % 4;
    for (int y = 46; y < kHorizon + 8; y++) {
        int density = y < 60 ? 4 : (y < 76 ? 2 : 1);  // every 4th, 2nd or every pixel
        if (density == 4 && (y % 2)) continue;
        int off = (y + drift) % density;
        for (int x = off; x < W; x += density) canvas.drawPixel(x, y, c);
    }
}

// A storm's lightning: the sky lights up for a moment every few seconds.
bool lightningNow(uint32_t nowMs) {
    uint32_t cycle = nowMs % 7300;
    return cycle < 90 || (cycle > 180 && cycle < 240);
}

void drawStars(uint32_t nowMs, int count) {
    for (int i = 0; i < count; i++) {
        uint32_t h = hash(i * 977 + 13);
        int x = h % W, y = (h >> 9) % 46;
        // Each star twinkles on its own slow cycle
        float tw = 0.5f + 0.5f * sinf(nowMs / 700.0f + (h & 63));
        uint8_t v = uint8_t(120 + 120 * tw);
        canvas.drawPixel(x, y, canvas.color565(v, v, uint8_t(v * 0.9f + 20)));
    }
}

// Hill lines of the two banks, as (x, y) points joined by straight runs.
int hillAt(const int* px, const int* py, int n, int x) {
    for (int i = 1; i < n; i++)
        if (x <= px[i]) return py[i - 1] + (py[i] - py[i - 1]) * (x - px[i - 1]) / (px[i] - px[i - 1]);
    return py[n - 1];
}

// North bank: rolling hills, the castle hill on the right.
int lisbonHill(int x) {
    static const int px[] = {0, 40, 80, 120, 150, 172, 195, 220, 240};
    static const int py[] = {70, 66, 60, 62, 58, 50, 55, 63, 66};
    return hillAt(px, py, 9, x);
}

// South bank: the Almada cliff on the left, dropping towards the ocean on the right.
int almadaHill(int x) {
    static const int px[] = {0, 40, 80, 100, 130, 170, 200, 240};
    static const int py[] = {60, 57, 59, 62, 67, 71, 74, 73};
    return hillAt(px, py, 8, x);
}

// Rows of small houses with roofs stacked down a hillside; at dusk and night their windows light up.
void drawHouses(int (*hill)(int), int rows, const Rgb* walls, int nWalls, Rgb roofColor, const Palette& p, uint32_t nowMs) {
    const uint16_t roof = c565(tinted(roofColor, p));
    for (int row = 0; row < rows; row++) {
        for (int x = (row * 3) % 7; x < W;) {
            uint32_t h = hash(x * 131 + row * 7919);
            int bw = 4 + h % 4, bh = 3 + (h >> 4) % 4;
            int base = hill(x + bw / 2) + 2 + row * 4;
            if (base - bh < kHorizon) {
                canvas.fillRect(x, base - bh, bw, bh, c565(tinted(walls[(h >> 8) % nWalls], p)));
                canvas.drawFastHLine(x, base - bh - 1, bw, roof);
                if (bw > 4) {
                    int wx = x + 1 + (h >> 12) % (bw - 2), wy = base - bh + 1;
                    // Most windows are lit after dark; a few switch on and off
                    bool on = p.lamps && (((h >> 20) % 4) != 0 || ((nowMs / 5000 + x) % 6) == 0);
                    canvas.drawPixel(wx, wy, on ? c565(kWindowLit[(h >> 24) & 1]) : c565(tinted({110, 96, 110}, p)));
                }
            }
            x += bw + ((h >> 16) & 1);
        }
    }
}

// ---- Lisbon, across the river when heading there ----

void drawLisbon(const Palette& p, uint32_t nowMs) {
    const uint16_t ground = c565(tinted({206, 186, 164}, p));
    for (int x = 0; x < W; x++) canvas.drawFastVLine(x, lisbonHill(x), kHorizon - lisbonHill(x), ground);

    static const Rgb walls[] = {{246, 236, 214}, {242, 200, 170}, {250, 222, 140}, {214, 222, 232}, {236, 190, 190}, {255, 248, 240}};
    drawHouses(lisbonHill, 6, walls, 6, {196, 92, 58}, p, nowMs);

    // The castle is floodlit after dark, so they keep a warm version of their daylight colours.
    auto landmark = [&](Rgb c) { return c565(p.lamps ? lerp(c, {255, 190, 120}, 0.25f) : c); };

    // Trees around the castle
    const int cb = lisbonHill(176) + 3;  // castle base
    const uint16_t tree = c565(tinted({96, 136, 86}, p)), treeDark = c565(tinted({70, 110, 70}, p));
    for (int i = 0; i < 12; i++) canvas.fillCircle(159 + i * 3, cb + 1 + (i % 3), 2, i % 2 ? tree : treeDark);

    // Castelo de Sao Jorge: curtain wall with merlons and three square towers
    const uint16_t stone = landmark({214, 196, 166}), stoneDark = landmark({170, 150, 126});
    canvas.fillRect(164, cb - 7, 26, 7, stone);
    canvas.drawFastHLine(164, cb - 1, 26, stoneDark);
    for (int x = 164; x < 190; x += 2) canvas.drawPixel(x, cb - 8, stone);
    for (int tx : {164, 175, 186}) {
        int th = tx == 175 ? 13 : 10;
        canvas.fillRect(tx, cb - th, 5, th, stone);
        canvas.drawFastVLine(tx + 4, cb - th, th, stoneDark);
        canvas.drawPixel(tx, cb - th - 1, stone);
        canvas.drawPixel(tx + 2, cb - th - 1, stone);
        canvas.drawPixel(tx + 4, cb - th - 1, stone);
    }
    // Flag
    canvas.drawFastVLine(177, cb - 20, 6, stoneDark);
    canvas.fillRect(178, cb - 20, 3, 2, canvas.color565(200, 40, 40));
    canvas.drawPixel(178, cb - 19, canvas.color565(30, 120, 60));
}

// Orange-and-white cacilheiro ferry crossing the Tagus
void drawFerry(const Palette& p, uint32_t nowMs) {
    float t = nowMs / 1000.0f;
    int x = int(fmodf(t * 7, W + 40)) - 30;
    int y = 101 + int(roundf(sinf(t * 2.2f) * 0.6f));
    const uint16_t orange = c565(tinted({236, 112, 34}, p)), white = c565(tinted({250, 250, 246}, p));
    canvas.drawFastHLine(x - 6, y + 7, 6, c565(tinted({200, 226, 240}, p)));  // wake
    canvas.fillRect(x, y + 4, 22, 3, orange);
    canvas.drawFastHLine(x + 1, y + 7, 20, canvas.color565(30, 30, 40));
    canvas.fillRect(x + 3, y + 1, 15, 3, white);
    canvas.drawFastHLine(x + 4, y + 2, 13, p.lamps ? c565(kWindowLit[0]) : canvas.color565(90, 120, 150));
    canvas.fillRect(x + 8, y - 2, 6, 3, white);
    canvas.fillRect(x + 10, y - 4, 2, 2, orange);
    if (p.lamps) canvas.drawPixel(x + 21, y + 3, canvas.color565(80, 255, 120));  // starboard light
}

// ---- Almada and Cristo Rei, across the river when heading home ----

void drawAlmada(const Palette& p, uint32_t nowMs) {
    const uint16_t hill = c565(tinted({118, 132, 98}, p));
    for (int x = 0; x < W; x++) canvas.drawFastVLine(x, almadaHill(x), kHorizon - almadaHill(x), hill);

    static const Rgb walls[] = {{246, 240, 228}, {236, 226, 206}, {226, 214, 200}, {250, 230, 190}};
    drawHouses(almadaHill, 4, walls, 4, {186, 96, 66}, p, nowMs);

    // Cristo Rei: a tall tapering pedestal with an archway through its foot, and the statue on top
    // with its arms stretched straight out; floodlit after dark
    const int cx = 98, base = almadaHill(cx) + 1, pt = base - 21;  // pt: top of the pedestal
    const uint16_t lit = p.lamps ? canvas.color565(246, 226, 196) : canvas.color565(238, 234, 226);
    const uint16_t mid = p.lamps ? canvas.color565(200, 168, 142) : canvas.color565(176, 170, 164);
    const uint16_t hillCol = c565(tinted({118, 132, 98}, p));
    for (int y = pt; y < base; y++) {
        int half = 3 + (y - pt) * 3 / (base - pt);  // 3 at the top, 6 at the foot
        canvas.drawFastHLine(cx - half, y, half * 2 + 1, lit);
        canvas.drawFastHLine(cx + 1, y, half, mid);  // shaded side
    }
    canvas.fillRect(cx - 1, base - 7, 3, 7, hillCol);  // archway
    canvas.fillRect(cx - 5, pt - 2, 11, 2, lit);       // capital
    canvas.drawFastHLine(cx + 1, pt - 1, 5, mid);
    for (int y = pt - 11; y < pt - 2; y++) {           // robe, widening towards the feet
        int half = 1 + (y - (pt - 11)) / 4;
        canvas.drawFastHLine(cx - half, y, half * 2 + 1, lit);
        canvas.drawPixel(cx + half, y, mid);
    }
    canvas.fillRect(cx - 8, pt - 11, 17, 2, lit);      // arms straight out
    canvas.drawFastHLine(cx - 8, pt - 10, 17, mid);
    canvas.fillRect(cx - 1, pt - 15, 3, 3, lit);       // head
    canvas.drawPixel(cx + 1, pt - 13, mid);
}

void drawSailboat(const Palette& p, uint32_t nowMs) {
    float t = nowMs / 1000.0f;
    int x = W - int(fmodf(t * 4 + 60, W + 30));
    int y = 104;
    const uint16_t hull = c565(tinted({60, 52, 70}, p));
    canvas.fillRect(x, y + 5, 11, 2, hull);
    canvas.drawPixel(x + 11, y + 5, hull);
    canvas.drawFastVLine(x + 5, y - 7, 12, hull);
    canvas.fillTriangle(x + 6, y - 6, x + 6, y + 4, x + 11, y + 4, c565(tinted({250, 246, 236}, p)));
    canvas.fillTriangle(x + 4, y - 3, x + 4, y + 4, x + 1, y + 4, c565(tinted({220, 214, 204}, p)));
    if (p.lamps) canvas.drawPixel(x + 5, y - 8, canvas.color565(255, 240, 200));  // mast light
}

void drawWater(const Palette& p, bool night, bool sunVisible, bool windy, uint32_t nowMs) {
    for (int y = kHorizon; y < H; y++) canvas.drawFastHLine(0, y, W, c565(lerp(p.waterTop, p.waterLow, float(y - kHorizon) / (H - kHorizon))));
    float t = nowMs / 1000.0f;
    // Sun (or moon) glitter on the water, under it
    for (int k = 0; k < (sunVisible ? 9 : 0); k++) {
        int y = kHorizon + 2 + k * 2;
        if (y > H - 20) break;
        int len = (night ? 8 : 14) - k + int(3 * sinf(t * 1.7f + k));
        int x = p.sunX - len / 2 + int(2 * sinf(t * 1.3f + k * 1.7f));
        canvas.drawFastHLine(x, y, len, c565(lerp(p.waterTop, p.sun, (night ? 0.5f : 0.75f) - k * 0.05f)));
    }
    // Drifting light streaks
    for (int k = 0; k < 12; k++) {
        int len = 4 + (k % 4) * 3;
        int x = int(fmodf(k * 41 + t * (5 + (k % 3) * 4) * (windy ? 3 : 1), W + len)) - len;
        int y = kHorizon + 3 + (k * 7) % (H - kHorizon - 22);  // stay above the footer text
        Rgb c = p.lamps ? (k % 2 ? Rgb{250, 170, 100} : lerp(p.waterTop, {160, 140, 200}, 0.5f))
                        : (k % 2 ? Rgb{220, 240, 250} : Rgb{150, 190, 220});
        canvas.drawFastHLine(x, y, len, c565(c));
    }
    if (windy) {  // whitecaps
        for (int k = 0; k < 16; k++) {
            uint32_t h = hash(k * 131 + nowMs / 600);
            int x = h % W, y = kHorizon + 2 + (h >> 10) % (H - kHorizon - 20);
            canvas.drawFastHLine(x, y, 2, canvas.color565(236, 240, 246));
        }
    }
}

// Blinking warning sign over the middle of the bridge, for an incident on it.
void drawBridgeWarning(uint32_t nowMs) {
    if ((nowMs / 500) % 2) return;
    const int x = W / 2, y = kDeckY - 22;
    canvas.fillTriangle(x - 7, y + 11, x + 7, y + 11, x, y, canvas.color565(255, 170, 0));
    canvas.drawTriangle(x - 7, y + 11, x + 7, y + 11, x, y, TFT_BLACK);
    canvas.fillRect(x, y + 4, 1, 4, TFT_BLACK);
    canvas.drawPixel(x, y + 9, TFT_BLACK);
}

// Today's minutes as a little graph in a dark card, with the usual time as a dotted line.
void drawHistory(const int16_t* v, int n, int usual, uint16_t lineColor) {
    int lo = 9999, hi = -1, have = 0;
    for (int i = 0; i < n; i++)
        if (v[i] >= 0) lo = min(lo, int(v[i])), hi = max(hi, int(v[i])), have++;
    if (have < 2) return;
    if (usual > 0) lo = min(lo, usual), hi = max(hi, usual);
    if (hi - lo < 4) hi = lo + 4;
    // Bottom right corner; the footer is cut short before it reaches the card.
    const int bw = 52, bh = 15, bx = W - bw - 3, by = H - bh - 3, gx = bx + 3, gy = by + 2, gw = bw - 6, gh = bh - 4;
    canvas.fillRoundRect(bx, by, bw, bh, 3, canvas.color565(16, 14, 28));
    auto Y = [&](int m) { return gy + gh - 1 - (m - lo) * (gh - 1) / (hi - lo); };
    if (usual > 0)
        for (int x = gx; x < gx + gw; x += 3) canvas.drawPixel(x, Y(usual), canvas.color565(150, 150, 170));
    int px = -1, py = -1;
    for (int i = 0; i < n; i++) {
        int x = gx + (n > 1 ? i * (gw - 1) / (n - 1) : 0);
        if (v[i] < 0) {
            px = -1;
            continue;
        }
        int y = Y(v[i]);
        if (px >= 0) canvas.drawLine(px, py, x, y, lineColor);
        else canvas.drawPixel(x, y, lineColor);
        px = x, py = y;
    }
    if (px >= 0) canvas.fillRect(px - 1, py - 1, 3, 3, lineColor);  // now
}

// Main cable height at x: hangs between anchors, tower tops and the mid-span low point.
float cableY(float x) {
    const float sag = kDeckY - 5;  // lowest point mid-span
    if (x < kTowerL) {
        float t = x / kTowerL;
        return 64 + (kTowerTop - 64) * t;
    }
    if (x > kTowerR) {
        float t = (x - kTowerR) / (W - kTowerR);
        return kTowerTop + (64 - kTowerTop) * t;
    }
    float u = (x - (kTowerL + kTowerR) / 2.0f) / ((kTowerR - kTowerL) / 2.0f);  // -1..1
    return sag + (kTowerTop - sag) * u * u;
}

void drawBridgeBack(const Palette& p, uint32_t nowMs) {
    const uint16_t steel = c565(p.steel), dark = c565(p.steelDark);
    // Hangers then the main cable
    for (int x = 3; x < W; x += 6) {
        int cy = int(cableY(x));
        if (cy < kDeckY - 1) canvas.drawFastVLine(x, cy, kDeckY - cy, dark);
    }
    for (int x = 0; x < W - 1; x++) {
        canvas.drawLine(x, int(cableY(x)), x + 1, int(cableY(x + 1)), steel);
        canvas.drawPixel(x, int(cableY(x)) + 1, dark);
    }
    // Towers: two legs tied by cross-beams, with X bracing between them
    static const int beams[] = {0, 14, 28, 41};
    for (int tx : {kTowerL, kTowerR}) {
        canvas.fillRect(tx - 5, kTowerTop, 3, kDeckY - kTowerTop, steel);
        canvas.fillRect(tx + 3, kTowerTop, 3, kDeckY - kTowerTop, steel);
        canvas.drawFastVLine(tx - 3, kTowerTop, kDeckY - kTowerTop, dark);
        canvas.drawFastVLine(tx + 5, kTowerTop, kDeckY - kTowerTop, dark);
        for (int b : beams) canvas.fillRect(tx - 5, kTowerTop + b, 11, 2, steel);
        for (int i = 0; i < 3; i++) {
            int y1 = kTowerTop + beams[i] + 2, y2 = kTowerTop + beams[i + 1];
            canvas.drawLine(tx - 2, y1, tx + 2, y2 - 1, dark);
            canvas.drawLine(tx + 2, y1, tx - 2, y2 - 1, dark);
        }
        canvas.fillRect(tx - 6, kTowerTop - 2, 13, 2, steel);
        if (p.lamps && (nowMs / 600) % 2) {  // red aviation lights blink on the tower tops
            canvas.fillRect(tx - 6, kTowerTop - 4, 2, 2, canvas.color565(255, 40, 40));
            canvas.fillRect(tx + 5, kTowerTop - 4, 2, 2, canvas.color565(255, 40, 40));
        }
    }
    if (p.lamps) {  // lamps strung along the main cable
        for (int x = 6; x < W; x += 9) {
            float tw = 0.75f + 0.25f * sinf(nowMs / 400.0f + x);
            canvas.drawPixel(x, int(cableY(x)), canvas.color565(255, uint8_t(220 * tw), uint8_t(150 * tw)));
        }
    }
}

void drawBridgeFront(const Palette& p) {
    const uint16_t steel = c565(p.steel), dark = c565(p.steelDark);
    // Road surface
    canvas.fillRect(0, kDeckY, W, kTrussY - kDeckY, c565(p.road));
    canvas.drawFastHLine(0, kDeckY, W, c565(lerp(p.road, {255, 255, 255}, 0.25f)));
    // Deep lattice girder: top and bottom chords, verticals and a run of Ws
    canvas.fillRect(0, kTrussY, W, 1, steel);
    canvas.fillRect(0, kTrussY + kTrussH - 1, W, 2, steel);
    for (int x = 0; x < W; x += 8) {
        canvas.drawFastVLine(x, kTrussY, kTrussH, dark);
        canvas.drawLine(x, kTrussY + kTrussH - 1, x + 4, kTrussY + 1, steel);
        canvas.drawLine(x + 4, kTrussY + 1, x + 8, kTrussY + kTrussH - 1, steel);
    }
    if (p.lamps)  // lamps inside the girder, where the train runs
        for (int x = 2; x < W; x += 12) canvas.drawPixel(x, kTrussY + 3, canvas.color565(255, 200, 120));
    // Concrete piers into the water
    for (int tx : {kTowerL, kTowerR}) {
        int top = kTrussY + kTrussH + 1;
        canvas.fillRect(tx - 6, top, 13, H - top, c565(p.pier));
        canvas.drawFastVLine(tx + 6, top, H - top, c565(lerp(p.pier, {0, 0, 0}, 0.3f)));
    }
}

void drawCar(int x, int y, Rgb color, bool right, bool brake, float shade, bool lights) {
    Rgb c{uint8_t(color.r * shade), uint8_t(color.g * shade), uint8_t(color.b * shade)};
    uint16_t body = c565(c);
    canvas.fillRoundRect(x, y + 2, 14, 5, 2, body);
    canvas.fillRoundRect(x + 3, y, 8, 4, 1, body);
    canvas.drawFastHLine(x + 4, y + 1, 6, canvas.color565(uint8_t(160 * shade), uint8_t(200 * shade), uint8_t(230 * shade)));
    canvas.fillRect(x + 2, y + 7, 2, 1, TFT_BLACK);
    canvas.fillRect(x + 10, y + 7, 2, 1, TFT_BLACK);
    int front = right ? x + 13 : x, rear = right ? x : x + 13;
    canvas.drawPixel(front, y + 3, canvas.color565(255, 240, 160));
    if (lights) canvas.drawFastHLine(right ? front + 1 : front - 3, y + 3, 3, canvas.color565(255, 236, 170));
    if (brake) {
        canvas.fillRect(right ? rear : rear - 1, y + 2, 2, 2, canvas.color565(255, 30, 30));
    } else {
        canvas.drawPixel(rear, y + 3, canvas.color565(lights ? 220 : 140, 20, 20));
    }
}

// Cars sit on a loop; offset grows with speed so the whole lane flows together.
float laneOffset = 0, backOffset = 0;
uint32_t lastMs = 0;

void drawLane(float offset, float spacing, bool right, bool brake, int y, float shade, int colorShift, bool lights) {
    int n = int(ceilf(kLoop / spacing));
    float gap = float(kLoop) / n;
    for (int i = 0; i < n; i++) {
        float p = fmodf(offset + i * gap, kLoop);
        int x = right ? int(p) - 15 : W - int(p);
        drawCar(x, y, kCarColors[(i + colorShift) % 6], right, brake, shade, lights);
    }
}

// s cut to fit maxW pixels in the current font, ending in "..." when it had to be shortened.
// An incident's delay (" +6 min") is kept and the place before it is shortened instead.
String fit(const String& s, int maxW) {
    if (canvas.textWidth(s) <= maxW) return s;
    int plus = s.lastIndexOf(" +");
    String tail = plus > 0 ? s.substring(plus, s.length()) : String(""), t = plus > 0 ? s.substring(0, plus) : s;
    while (t.length() > 1 && canvas.textWidth(t + "..." + tail) > maxW) t = t.substring(0, t.length() - 1);
    t.trim();
    return t + "..." + tail;
}

void textShadow(const String& s, int x, int y, uint16_t color) {
    canvas.setTextColor(TFT_BLACK);
    canvas.drawString(s, x + 1, y + 1);
    canvas.setTextColor(color);
    canvas.drawString(s, x, y);
}

}  // namespace

namespace scene {

void begin() {
    canvas.setPsram(true);
    canvas.setColorDepth(16);
    canvas.createSprite(W, H);
}

uint16_t delayColor(float ratio) {
    struct Stop {
        float at;
        Rgb c;
    };
    static const Stop stops[] = {
        {1.00f, {0, 200, 83}},   // green: normal
        {1.20f, {255, 214, 0}},  // yellow
        {1.45f, {255, 128, 0}},  // orange
        {1.70f, {229, 57, 53}},  // red
        {2.20f, {150, 20, 20}},  // dark red
    };
    if (ratio <= stops[0].at) return canvas.color565(stops[0].c.r, stops[0].c.g, stops[0].c.b);
    for (size_t i = 1; i < sizeof stops / sizeof stops[0]; i++) {
        if (ratio <= stops[i].at) {
            Rgb c = lerp(stops[i - 1].c, stops[i].c, (ratio - stops[i - 1].at) / (stops[i].at - stops[i - 1].at));
            return canvas.color565(c.r, c.g, c.b);
        }
    }
    const Rgb& c = stops[4].c;
    return canvas.color565(c.r, c.g, c.b);
}

void drawFrame(View view, Light light, Weather weather, bool windy, int level, const SceneText& text, uint32_t nowMs) {
    const Traffic& tr = kTraffic[level < 0 ? 0 : (level > 3 ? 3 : level)];
    float dt = lastMs ? (nowMs - lastMs) / 1000.0f : 0;
    if (dt > 0.2f) dt = 0.2f;  // after a blocking fetch, don't jump
    lastMs = nowMs;

    float speed = tr.speed;
    if (tr.stopGo) {
        float s = sinf(nowMs / 1000.0f * 0.9f);
        speed *= s > 0 ? s * 2.2f : 0;  // crawl, stop, crawl
    }
    laneOffset = fmodf(laneOffset + speed * dt, kLoop);
    backOffset = fmodf(backOffset + 70 * dt, kLoop);
    bool brake = level >= 2 && speed < tr.speed * 1.2f;

    // Lisbon is on the right of the picture and Almada on the left, so the near lane
    // drives towards wherever you're heading.
    const bool toLisbon = view == kToLisbon, night = light == kNight;
    Palette p = kPalettes[light];
    // The Lisbon view faces north (east on the right), the Almada view faces south (east on the left).
    if (!toLisbon && (light == kDawn || light == kDusk)) p.sunX = W - p.sunX;

    // Weather greys the sky and water down; a lightning flash brightens them for a moment.
    const bool wet = weather == kRain || weather == kStorm, overcast = wet || weather == kCloudy;
    const bool flash = weather == kStorm && lightningNow(nowMs);
    if (wet || weather == kFog) {
        const bool storm = weather == kStorm;
        Rgb grey = night ? Rgb{40, 42, 56} : storm ? Rgb{92, 96, 112} : Rgb{146, 150, 162};
        float k = storm ? 0.92f : weather == kRain ? 0.7f : 0.45f;
        p.skyTop = lerp(p.skyTop, grey, k), p.skyMid = lerp(p.skyMid, grey, k), p.skyLow = lerp(p.skyLow, grey, k);
        p.waterTop = lerp(p.waterTop, grey, k * 0.7f), p.waterLow = lerp(p.waterLow, grey, k * 0.5f);
    }
    if (flash) p.skyTop = p.skyMid = p.skyLow = {226, 230, 255};
    const bool sunVisible = !wet && weather != kFog;
    if (!sunVisible) p.sunY = -50;  // behind the clouds
    if (wet) p.stars = false;

    drawSky(p, night);
    if (p.stars) drawStars(nowMs, night ? 40 : (overcast ? 6 : 18));
    const float windFactor = windy ? 4.0f : 1.0f;
    if (overcast) {
        Rgb lit = night ? Rgb{60, 62, 80} : lerp(p.skyLow, {236, 236, 240}, wet ? 0.35f : 0.6f);
        Rgb shade = lerp(lit, {60, 60, 72}, 0.35f);
        drawClouds(lit, shade, true, windFactor, nowMs);
    } else if (light == kDay && weather == kClear) {
        drawClouds({255, 246, 236}, {226, 214, 222}, false, windFactor, nowMs);
    }
    if (toLisbon) drawLisbon(p, nowMs);
    else drawAlmada(p, nowMs);
    drawWater(p, night, sunVisible, windy || weather == kStorm, nowMs);
    if (toLisbon) drawFerry(p, nowMs);
    else drawSailboat(p, nowMs);
    drawBridgeBack(p, nowMs);
    if (weather == kFog) drawFog(night ? Rgb{70, 74, 92} : lerp(p.skyLow, {214, 216, 222}, 0.6f), nowMs);
    drawLane(backOffset, 50, !toLisbon, false, kDeckY - 9, p.carShade * 0.55f, 3, p.lamps || wet || weather == kFog);  // far lane, other way
    drawLane(laneOffset, tr.spacing, toLisbon, brake, kDeckY - 8, p.carShade, 0, p.lamps || wet || weather == kFog);
    drawBridgeFront(p);
    if (text.note.length() && text.noteOnBridge) drawBridgeWarning(nowMs);
    if (wet) drawRain(weather == kStorm, windy, night, nowMs);

    canvas.setTextDatum(top_left);
    canvas.setFont(&fonts::Font2);
    textShadow(text.header, 4, 2, TFT_WHITE);
    if (text.temp > -999) {
        // Temperature under the header, with a hand-drawn degree sign (the fonts are ASCII only)
        canvas.setFont(&fonts::FreeSansBold9pt7b);
        String t = String(text.temp);
        textShadow(t, 4, 18, TFT_WHITE);
        int dx = 4 + canvas.textWidth(t) + 3;
        canvas.drawCircle(dx + 1, 22, 2, TFT_BLACK);
        canvas.drawCircle(dx, 21, 2, TFT_WHITE);
    }
    if (text.historyLen > 1) drawHistory(text.history, text.historyLen, text.usualMin, text.minutesColor);

    if (text.minutes.length()) {
        canvas.setTextDatum(top_right);
        canvas.setFont(&fonts::FreeSansBold18pt7b);
        textShadow(text.minutes, W - 4, 2, text.minutesColor);
    }

    // The footer takes turns with the incident, which is drawn in amber.
    canvas.setTextDatum(bottom_left);
    canvas.setFont(&fonts::Font2);
    const int footerW = (text.historyLen > 1 ? W - 52 - 3 - 4 : W) - 8;  // stop short of the graph card
    if (text.note.length() && (nowMs / 3000) % 2) textShadow(fit("! " + text.note, footerW), 4, H - 2, canvas.color565(255, 180, 40));
    else textShadow(fit(text.footer, footerW), 4, H - 2, TFT_WHITE);

    if (text.overlay.length()) {
        canvas.setTextDatum(middle_center);
        canvas.setFont(&fonts::FreeSansBold9pt7b);
        int bw = canvas.textWidth(text.overlay) + 20;
        canvas.fillRoundRect((W - bw) / 2, 48, bw, 26, 6, canvas.color565(20, 20, 30));
        canvas.drawRoundRect((W - bw) / 2, 48, bw, 26, 6, TFT_WHITE);
        canvas.setTextColor(TFT_WHITE);
        canvas.drawString(text.overlay, W / 2, 61);
    }

    canvas.pushSprite(0, 0);
}

}  // namespace scene
