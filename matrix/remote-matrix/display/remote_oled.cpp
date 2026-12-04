#include "oled.hpp"

#include "link.hpp"

#include "pico/stdlib.h"

#include <cmath>
#include <cstdio>
#include <cstring>

static_assert(static_cast<uint8_t>(OledIcon::None) == FACE_ICON_NONE, "None");
static_assert(static_cast<uint8_t>(OledIcon::Sun) == FACE_ICON_SUN, "Sun");
static_assert(static_cast<uint8_t>(OledIcon::Hourglass) == FACE_ICON_HOURGLASS, "Hourglass");
static_assert(static_cast<uint8_t>(OledIcon::Axes) == FACE_ICON_AXES, "Axes");
static_assert(static_cast<uint8_t>(OledIcon::Mic) == FACE_ICON_MIC, "Mic");
static_assert(static_cast<uint8_t>(OledIcon::Knob) == FACE_ICON_KNOB, "Knob");

namespace {

LinkLeft shown = {};
LinkFace face = {LINK_FACE, FACE_PATTERN};
uint32_t hold_until = 0;
bool have_view = false;

void copy_text(char *dst, int size, const char *src) {
    if (dst == nullptr || size <= 0) {
        return;
    }
    int i = 0;
    if (src != nullptr) {
        for (; src[i] != '\0' && i + 1 < size; ++i) {
            dst[i] = src[i];
        }
    }
    dst[i] = '\0';
}

void remember(const char *text, uint32_t now_ms, bool flash, int number) {
    copy_text(shown.text, (int)sizeof shown.text, text);
    bool blinking = flash && (int32_t)(now_ms - hold_until) >= 0;
    shown.flash = blinking ? 1 : 0;
    if (number < 1) {
        shown.number = 0;
    } else if (number > 99) {
        shown.number = 99;
    } else {
        shown.number = (uint8_t)number;
    }
    shown.kind = LINK_LEFT;
    have_view = true;
}

void begin_face(uint8_t mode) {
    face = {};
    face.kind = LINK_FACE;
    face.mode = mode;
}

int clamp_count(int value) {
    if (value < 0) {
        return 0;
    }
    if (value > 255) {
        return 255;
    }
    return value;
}

void store_turn(float radians) {
    constexpr float turn = 6.2831853f;
    float wrapped = radians - turn * std::floor(radians / turn);
    if (wrapped > 3.14159265f) {
        wrapped -= turn;
    }
    int mrad = (int)(wrapped * 1000.0f);
    if (mrad > 32767) {
        mrad = 32767;
    }
    if (mrad < -32767) {
        mrad = -32767;
    }
    face.turn_mrad = (int16_t)mrad;
}

void store_unit(float unit, uint8_t &out) {
    if (unit < 0.0f) {
        unit = 0.0f;
    } else if (unit > 1.0f) {
        unit = 1.0f;
    }
    out = (uint8_t)(unit * 255.0f + 0.5f);
}

void store_bands(const float *bands, int count) {
    for (int i = 0; i < 8; ++i) {
        float level = 0.0f;
        if (bands != nullptr && i < count) {
            level = bands[i];
        }
        store_unit(level, face.bands[i]);
    }
}

}  // namespace

void remote_take_left_view(LinkLeft *out) {
    if (out == nullptr || !have_view) {
        return;
    }
    copy_text(out->text, (int)sizeof out->text, shown.text);
    out->flash = shown.flash;
    out->number = shown.number;
    out->kind = LINK_LEFT;
}

void remote_take_face(LinkFace *out) {
    if (out == nullptr) {
        return;
    }
    *out = face;
}

bool oled_init() {
    shown.kind = LINK_LEFT;
    copy_text(shown.text, (int)sizeof shown.text, "XYLOSCOPE");
    begin_face(FACE_PATTERN);
    have_view = true;
    return true;
}

void oled_set_idle_ms(uint32_t idle_ms) {
    (void)idle_ms;
}

void oled_set_contrast(int percent) {
    (void)percent;
}

void oled_poke(uint32_t now_ms) {
    (void)now_ms;
}

void oled_idle(uint32_t now_ms) {
    (void)now_ms;
}

void oled_show_pattern(const char *title, uint32_t now_ms, const float *bands, int band_count, bool flash, const OledScene &scene, int number, bool play) {
    (void)bands;
    (void)band_count;
    remember(title, now_ms, flash, number);
    begin_face(FACE_PATTERN);
    face.lines = (uint8_t)clamp_count(scene.lines);
    face.circles = (uint8_t)clamp_count(scene.circles);
    store_turn(scene.turn);
    store_unit(scene.slide, face.slide);
    face.play = play ? 1 : 0;
}

void oled_show_liquid(const char *title, const char *listen, const float *bands, int band_count, uint32_t now_ms, bool flash, int number) {
    remember(title, now_ms, flash, number);
    begin_face(FACE_LIQUID);
    copy_text(face.extra, (int)sizeof face.extra, listen);
    store_bands(bands, band_count);
}

void oled_show_setting(const char *label, OledIcon icon, const char *value, float bar, uint32_t now_ms, bool flash) {
    remember(label, now_ms, flash, 0);
    begin_face(FACE_SETTING);
    face.icon = static_cast<uint8_t>(icon);
    store_unit(bar, face.bar);
    copy_text(face.extra, (int)sizeof face.extra, value);
}

void oled_hold_title(uint32_t now_ms) {
    hold_until = now_ms + 400;
    shown.flash = 0;
}
