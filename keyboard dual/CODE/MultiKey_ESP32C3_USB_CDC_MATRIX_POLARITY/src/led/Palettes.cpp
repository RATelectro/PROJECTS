#include "Palettes.h"

namespace {

struct BuiltinPalette {
    const char *name;
    uint8_t count;
    uint8_t color[PALETTE_MAX_STOPS][3];
};

#define C(hex) { static_cast<uint8_t>(((hex) >> 16) & 0xFF), \
                 static_cast<uint8_t>(((hex) >> 8) & 0xFF), \
                 static_cast<uint8_t>((hex) & 0xFF) }

constexpr BuiltinPalette BUILTINS[NUM_PALETTES] = {
    { "RAINBOW", 8, { C(0xFF0000), C(0xFF8000), C(0xFFFF00), C(0x00FF00),
                      C(0x00FFFF), C(0x0000FF), C(0x8000FF), C(0xFF0080) } },
    { "HEAT", 6, { C(0x200000), C(0x800000), C(0xE02000), C(0xFF6000),
                   C(0xFFB000), C(0xFFE080) } },
    { "OCEAN", 6, { C(0x000020), C(0x002060), C(0x0040A0), C(0x0080C0),
                    C(0x00C0C0), C(0x80FFE0) } },
    { "FOREST", 6, { C(0x001800), C(0x084808), C(0x108010), C(0x30B030),
                     C(0x70D040), C(0xC0F080) } },
    { "SUNSET", 6, { C(0x301060), C(0x7010A0), C(0xC02080), C(0xF04060),
                     C(0xFF8040), C(0xFFC060) } },
    { "CANDY", 6, { C(0xFF4080), C(0xFF70A0), C(0xFFA0C0), C(0xC080FF),
                    C(0x8060FF), C(0x5090FF) } },
    { "GRAPE", 5, { C(0x300050), C(0x6000A0), C(0x9020D0), C(0xC050E0),
                    C(0xE080FF) } },
    { "MINT", 5, { C(0x003020), C(0x008060), C(0x00B090), C(0x40E0B0),
                   C(0xA0FFD0) } },
    { "GOLD", 5, { C(0x201000), C(0x604010), C(0xA07020), C(0xD0A040),
                   C(0xFFE090) } },
    { "ICE", 6, { C(0x102040), C(0x2050A0), C(0x3080D0), C(0x60B0F0),
                  C(0xA0D8FF), C(0xE0F4FF) } },
    { "CORAL", 5, { C(0x801020), C(0xC03040), C(0xF06060), C(0xFF9070),
                    C(0xFFC0A0) } },
    { "LAGOON", 6, { C(0x003030), C(0x008080), C(0x00B0A0), C(0x40D080),
                     C(0x90E060), C(0xE0F0A0) } },
    { "MAGMA", 6, { C(0x200000), C(0x600000), C(0xA01000), C(0xE04000),
                    C(0xFF9000), C(0xFFE040) } },
    { "VIOLET", 5, { C(0x200040), C(0x500090), C(0x8020C0), C(0xB060E0),
                     C(0xE0A0FF) } },
    { "NEON", 6, { C(0x00FF40), C(0x80FF00), C(0xFFFF00), C(0xFF8000),
                   C(0xFF2080), C(0xB000FF) } },
    { "RUST", 5, { C(0x301000), C(0x702008), C(0xB04018), C(0xD07030),
                   C(0xF0A860) } },
};

#undef C

} /* namespace */

namespace {

struct SwatchRecipe {
    const char *name;
    uint8_t hueStart;   // first column hue
    uint8_t hueSpan;    // hue range across the 7 columns (0 = single hue)
    uint8_t sat[5];     // per row (picture rows top to bottom)
    uint8_t val[5];
};

constexpr SwatchRecipe SWATCH_RECIPES[] = {
    /* name      hue  span  saturation per row          value per row */
    { "BASIC",     0, 219, {255, 255, 170,  90,   0}, {255, 140, 255, 255, 255} },
    { "VIVID",     0, 219, {255, 255, 255, 255, 255}, {255, 210, 160, 110,  60} },
    { "PASTEL",    0, 219, {150, 110,  80,  55,  35}, {255, 255, 255, 255, 255} },
    { "WARM",    248,  64, {255, 220, 170, 120,  70}, {255, 255, 255, 255, 255} },
    { "COOL",     96, 104, {255, 220, 170, 120,  70}, {255, 255, 255, 255, 255} },
    { "DEEP",      0, 219, {255, 255, 255, 230, 200}, {120,  90,  64,  44,  28} },
    { "NEON",      8, 219, {255, 255, 255, 255, 255}, {255, 255, 255, 255, 255} },
};

void fillWhites(SwatchPalette &p) {
    /* Colour temperatures (warm to cool) at five brightness levels. */
    static const uint8_t TEMPS[7][3] = {
        {255, 120,  30}, {255, 160,  70}, {255, 197, 143}, {255, 228, 206},
        {255, 255, 255}, {201, 226, 255}, {160, 190, 255},
    };
    static const uint8_t LEVELS[5] = {255, 180, 120, 70, 35};
    for (uint8_t row = 0; row < 5; ++row) {
        for (uint8_t col = 0; col < 7; ++col) {
            const uint8_t i = row * 7 + col;
            for (uint8_t c = 0; c < 3; ++c) {
                p.color[i][c] = static_cast<uint8_t>((static_cast<uint16_t>(TEMPS[col][c]) * LEVELS[row]) / 255);
            }
        }
    }
}

} /* namespace */

void initDefaultSwatches(SwatchSet &set) {
    memset(&set, 0, sizeof(set));
    constexpr uint8_t RECIPES = sizeof(SWATCH_RECIPES) / sizeof(SWATCH_RECIPES[0]);
    for (uint8_t p = 0; p < SWATCH_PALETTES; ++p) {
        SwatchPalette &pal = set.palette[p];
        pal.count = SWATCH_COLORS;
        if (p >= RECIPES) {
            strncpy(pal.name, "WHITES", SWATCH_NAME_LENGTH - 1);
            fillWhites(pal);
            continue;
        }
        const SwatchRecipe &r = SWATCH_RECIPES[p];
        strncpy(pal.name, r.name, SWATCH_NAME_LENGTH - 1);
        for (uint8_t row = 0; row < 5; ++row) {
            for (uint8_t col = 0; col < 7; ++col) {
                const uint8_t hue = static_cast<uint8_t>(r.hueStart + (static_cast<uint16_t>(r.hueSpan) * col) / 6);
                CRGB c = CHSV(hue, r.sat[row], r.val[row]);
                if (p == 0 && row == 4) {
                    /* BASIC: bottom row is white to black greys. */
                    const uint8_t g = static_cast<uint8_t>(255 - col * 40);
                    c = CRGB(g, g, g);
                }
                const uint8_t i = row * 7 + col;
                pal.color[i][0] = c.r;
                pal.color[i][1] = c.g;
                pal.color[i][2] = c.b;
            }
        }
    }
}

void initDefaultPalettes(Palette *palettes) {
    for (uint8_t i = 0; i < NUM_PALETTES; ++i) {
        palettes[i].count = BUILTINS[i].count;
        memcpy(palettes[i].color, BUILTINS[i].color, sizeof(palettes[i].color));
    }
}

const char *paletteName(uint8_t index) {
    if (index >= NUM_PALETTES) return "?";
    return BUILTINS[index].name;
}

CRGB paletteColor(const Palette &palette, uint8_t position) {
    if (palette.count == 0) return CHSV(position, 255, 255);
    if (palette.count == 1) {
        return CRGB(palette.color[0][0], palette.color[0][1], palette.color[0][2]);
    }
    /* Crossfade between adjacent stops across the 0..255 range. */
    const uint16_t span = static_cast<uint16_t>(palette.count - 1) * 255UL;
    const uint32_t scaled = static_cast<uint32_t>(position) * span / 255;
    const uint8_t stop = scaled / 255;
    const uint8_t frac = scaled % 255;
    const uint8_t i = min(static_cast<uint8_t>(stop), static_cast<uint8_t>(palette.count - 2));
    const CRGB a(palette.color[i][0], palette.color[i][1], palette.color[i][2]);
    const CRGB b(palette.color[i + 1][0], palette.color[i + 1][1], palette.color[i + 1][2]);
    return CRGB( a.r + (static_cast<int16_t>(b.r) - a.r) * frac / 255,
                 a.g + (static_cast<int16_t>(b.g) - a.g) * frac / 255,
                 a.b + (static_cast<int16_t>(b.b) - a.b) * frac / 255 );
}
