#pragma once

#include <cstdint>

// The same order as the pattern table in main.cpp. The IO pico uses these names for the top OLED.
// Settings is the last name. Intro and reset are list stops after that, not stored patterns.

inline constexpr const char *PATTERN_NAMES[] = {
    "plasma",
    "warp",
    "feedback",
    "metaballs",
    "life",
    "flow field",
    "voronoi cells",
    "loop",
    "ramadan",
    "hearts",
    "autumn",
    "solar",
    "campfire",
    "eq",
    "lighthouse",
    "ferris wheel",
    "aurora",
    "fireworks",
    "galaxy",
    "stars",
    "civ",
    "boids",
    "settings",
};

inline constexpr int PATTERN_NAME_COUNT = (int)(sizeof PATTERN_NAMES / sizeof PATTERN_NAMES[0]);
inline constexpr int PATTERN_SETTINGS = PATTERN_NAME_COUNT - 1;
inline constexpr int NAV_INTRO_SLOT = PATTERN_NAME_COUNT;
inline constexpr int NAV_RESET_SLOT = PATTERN_NAME_COUNT + 1;
inline constexpr int NAV_LIST_COUNT = PATTERN_NAME_COUNT + 2;

constexpr uint8_t NAV_KEEP = 255;
constexpr uint8_t NAV_INTRO = 1;
constexpr uint8_t NAV_RESET = 2;
// The knob left the intro title. The display shows the pattern it is already running.
constexpr uint8_t NAV_SKIP = 3;
constexpr uint8_t NAV_FLAG_INTRO = 1;
// Flow field is showing MIC OFF. The IO pico draws that meter from its own samples.
constexpr uint8_t NAV_FLAG_QUIET = 2;
// The display has read the orange level. The IO pico can drop a tap it was still holding.
constexpr uint8_t NAV_FLAG_ORANGE = 4;
