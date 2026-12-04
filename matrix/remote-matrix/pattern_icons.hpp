#pragma once

#include "link.hpp"

#include <cstring>

// Control marks for the bottom OLED. The same set the single Pico shows for each pattern.

inline void fill_icons(const char *pattern, uint8_t icons[7]) {
    icons[0] = ICON_NAV;
    icons[1] = ICON_FLING;
    icons[2] = ICON_PAUSE;
    icons[3] = ICON_MIRROR;
    icons[4] = ICON_CIRCLE;
    icons[5] = ICON_TURN;
    icons[6] = ICON_HUE;
    if (pattern == nullptr) {
        return;
    }
    if (std::strcmp(pattern, "flow field") == 0) {
        icons[1] = ICON_DENSITY;
        icons[5] = ICON_LISTEN;
    } else if (std::strcmp(pattern, "loop") == 0) {
        icons[5] = ICON_SPEED;
    } else if (std::strcmp(pattern, "ramadan") == 0) {
        icons[1] = ICON_SWAP;
        icons[3] = ICON_LIGHTS;
        icons[4] = ICON_PHASE;
        icons[5] = ICON_SHELL;
    } else if (std::strcmp(pattern, "autumn") == 0) {
        icons[3] = ICON_LEAVES;
        icons[4] = ICON_RIVER;
        icons[5] = ICON_TREE;
    } else if (std::strcmp(pattern, "solar") == 0) {
        icons[1] = ICON_WORLDS;
        icons[3] = ICON_FLIGHT;
        icons[4] = ICON_TOUR;
        icons[5] = ICON_SPIN;
    } else if (std::strcmp(pattern, "campfire") == 0) {
        icons[3] = ICON_SPARK;
        icons[4] = ICON_FLARE;
        icons[5] = ICON_METEOR;
    } else if (std::strcmp(pattern, "eq") == 0) {
        icons[1] = ICON_SWAP;
    } else if (std::strcmp(pattern, "lighthouse") == 0) {
        icons[1] = ICON_SPEED;
        icons[3] = ICON_RAIN;
        icons[4] = ICON_BOLT;
    } else if (std::strcmp(pattern, "ferris wheel") == 0) {
        icons[1] = ICON_SPEED;
    } else if (std::strcmp(pattern, "galaxy") == 0) {
        icons[1] = ICON_SPEED;
        icons[3] = ICON_FLIGHT;
    } else if (std::strcmp(pattern, "aurora") == 0) {
        icons[5] = ICON_CURTAIN;
    } else if (std::strcmp(pattern, "fireworks") == 0) {
        icons[3] = ICON_SMALL;
        icons[4] = ICON_LARGE;
        icons[5] = ICON_STAR;
    } else if (std::strcmp(pattern, "civ") == 0) {
        icons[4] = ICON_NIGHT;
        icons[5] = ICON_MAP;
    } else if (std::strcmp(pattern, "settings") == 0) {
        icons[1] = ICON_VALUE;
        icons[3] = ICON_NONE;
        icons[4] = ICON_NONE;
        icons[6] = ICON_NEXT;
    }
}
