#pragma once

#include "link.hpp"

#include <cstdint>

void paint_face(uint8_t *frame, const LinkLeft &left, const LinkFace &face, uint32_t now_ms);
