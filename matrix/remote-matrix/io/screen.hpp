#pragma once

#include "link.hpp"

#include <cstdint>

// Left OLED is I2C1 on GP6 and GP7. Right OLED is I2C0 on GP20 and GP21. Both are 0x3C.
// The left one is the top display and draws the single-pico picture. The right one is the bottom display and draws the controls.

void screen_begin();
void screen_show(const LinkLeft *left, const LinkRight *right, const LinkFace *face, bool awake, uint32_t now_ms);
