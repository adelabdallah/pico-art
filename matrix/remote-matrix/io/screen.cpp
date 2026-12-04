#include "screen.hpp"

#include "face.hpp"
#include "oled_font.hpp"

#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "pico/stdlib.h"

#include <cstdio>
#include <cstring>

namespace {

constexpr int PIN_LEFT_SDA = 6;
constexpr int PIN_LEFT_SCL = 7;
constexpr int PIN_RIGHT_SDA = 20;
constexpr int PIN_RIGHT_SCL = 21;
constexpr int OLED_WIDTH = 128;
constexpr int OLED_PAGES = 8;
constexpr uint8_t OLED_ADDR = 0x3C;

constexpr uint8_t INIT[] = {
    0xAE,
    0xD5, 0x80,
    0xA8, 0x3F,
    0xD3, 0x00,
    0x40,
    0x8D, 0x14,
    0x20, 0x00,
    0xA1,
    0xC8,
    0xDA, 0x12,
    0x81, 0xCF,
    0xD9, 0xF1,
    0xDB, 0x40,
    0xA4,
    0xA6,
    0xAF,
};

uint8_t left_frame[OLED_WIDTH * OLED_PAGES];
uint8_t right_frame[OLED_WIDTH * OLED_PAGES];
uint8_t *pen = left_frame;
bool left_ready = false;
bool right_ready = false;
bool bus_ready = false;
int contrast_percent = 100;
bool drawn_awake = false;
LinkLeft drawn_left = {};
LinkRight drawn_right = {};
LinkFace drawn_face = {};
uint32_t drawn_blink = 0;
uint32_t left_paint_ms = 0;
uint32_t right_attempt_ms = 0;
bool left_retry = false;
bool right_retry = false;

bool write_cmd(i2c_inst_t *bus, uint8_t command) {
    uint8_t buf[2] = {0x00, command};
    return i2c_write_timeout_us(bus, OLED_ADDR, buf, 2, false, 2000) == 2;
}

bool write_contrast(i2c_inst_t *bus) {
    int percent = contrast_percent;
    if (percent < 5) {
        percent = 5;
    } else if (percent > 100) {
        percent = 100;
    }
    int contrast = 16 + (percent - 5) * (0xCF - 16) / 95;
    uint8_t buf[3] = {0x00, 0x81, (uint8_t)contrast};
    return i2c_write_timeout_us(bus, OLED_ADDR, buf, 3, false, 2000) == 3;
}

bool bring_up(i2c_inst_t *bus) {
    for (uint8_t command : INIT) {
        if (!write_cmd(bus, command)) {
            return false;
        }
    }
    return write_contrast(bus);
}

void set_pixel(int x, int y) {
    if (x < 0 || y < 0 || x >= OLED_WIDTH || y >= 64) {
        return;
    }
    pen[(y / 8) * OLED_WIDTH + x] |= (uint8_t)(1u << (y & 7));
}

void fill_box(int x, int y, int w, int h) {
    for (int row = 0; row < h; ++row) {
        for (int col = 0; col < w; ++col) {
            set_pixel(x + col, y + row);
        }
    }
}

void stroke_box(int x, int y, int w, int h) {
    for (int col = 0; col < w; ++col) {
        set_pixel(x + col, y);
        set_pixel(x + col, y + h - 1);
    }
    for (int row = 0; row < h; ++row) {
        set_pixel(x, y + row);
        set_pixel(x + w - 1, y + row);
    }
}

void blit(int x, int y, const char *text) {
    if (text == nullptr) {
        return;
    }
    for (int i = 0; text[i] != '\0'; ++i) {
        const uint8_t *rows = OLED_FONT[oled_glyph(text[i])];
        for (int row = 0; row < 8; ++row) {
            uint8_t bits = rows[row];
            for (int col = 0; col < 8; ++col) {
                if ((bits & (uint8_t)(0x80 >> col)) != 0) {
                    set_pixel(x + i * 8 + col, y + row);
                }
            }
        }
    }
}

const char *mark(uint8_t icon) {
    switch (icon) {
    case ICON_PAUSE:
        return "II";
    case ICON_MIRROR:
        return "MIR";
    case ICON_CIRCLE:
        return "O";
    case ICON_TURN:
        return "TRN";
    case ICON_HUE:
        return "HUE";
    case ICON_FLING:
        return "FLN";
    case ICON_NAV:
        return "NAV";
    case ICON_DENSITY:
        return "DEN";
    case ICON_LISTEN:
        return "MIC";
    case ICON_SPEED:
        return "SPD";
    case ICON_SWAP:
        return "SWP";
    case ICON_PHASE:
        return "MOON";
    case ICON_LIGHTS:
        return "LMP";
    case ICON_SHELL:
        return "SHL";
    case ICON_LEAVES:
        return "LEAF";
    case ICON_RIVER:
        return "RIV";
    case ICON_TREE:
        return "TREE";
    case ICON_WORLDS:
        return "ORB";
    case ICON_FLIGHT:
        return "FLY";
    case ICON_TOUR:
        return "TOUR";
    case ICON_SPIN:
        return "SPN";
    case ICON_SPARK:
        return "SPK";
    case ICON_FLARE:
        return "FLR";
    case ICON_METEOR:
        return "MET";
    case ICON_RAIN:
        return "RAIN";
    case ICON_BOLT:
        return "ZAP";
    case ICON_SMALL:
        return "SML";
    case ICON_LARGE:
        return "LRG";
    case ICON_STAR:
        return "STAR";
    case ICON_CURTAIN:
        return "AUR";
    case ICON_NIGHT:
        return "NITE";
    case ICON_MAP:
        return "MAP";
    case ICON_VALUE:
        return "VAL";
    case ICON_NEXT:
        return "NXT";
    case ICON_WAKE:
        return "WAKE";
    default:
        return "";
    }
}

void paint_mark(int x, int y, int w, int h, uint8_t icon) {
    stroke_box(x, y, w, h);
    const char *label = mark(icon);
    int chars = 0;
    while (label[chars] != '\0' && chars < 4) {
        chars += 1;
    }
    int tx = x + (w - chars * 8) / 2;
    int ty = y + (h - 8) / 2;
    if (tx < x + 1) {
        tx = x + 1;
    }
    blit(tx, ty, label);
}

bool flush(i2c_inst_t *bus, uint8_t *frame) {
    if (!write_cmd(bus, 0x21) || !write_cmd(bus, 0) || !write_cmd(bus, OLED_WIDTH - 1)) {
        return false;
    }
    if (!write_cmd(bus, 0x22) || !write_cmd(bus, 0) || !write_cmd(bus, OLED_PAGES - 1)) {
        return false;
    }
    for (int page = 0; page < OLED_PAGES; ++page) {
        uint8_t buf[OLED_WIDTH + 1];
        buf[0] = 0x40;
        std::memcpy(buf + 1, frame + page * OLED_WIDTH, OLED_WIDTH);
        int wrote = i2c_write_timeout_us(bus, OLED_ADDR, buf, OLED_WIDTH + 1, false, 20000);
        if (wrote != OLED_WIDTH + 1) {
            return false;
        }
    }
    return true;
}

void paint_right(const LinkRight &right) {
    pen = right_frame;
    std::memset(right_frame, 0, sizeof right_frame);
    blit(0, 0, right.action);
    paint_mark(8, 16, 48, 20, right.icons[0]);
    paint_mark(72, 16, 48, 20, right.icons[1]);
    for (int i = 0; i < 5; ++i) {
        paint_mark(2 + i * 25, 42, 24, 20, right.icons[i + 2]);
    }
}

}  // namespace

void screen_begin() {
    i2c_init(i2c1, 400000);
    gpio_set_function(PIN_LEFT_SDA, GPIO_FUNC_I2C);
    gpio_set_function(PIN_LEFT_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(PIN_LEFT_SDA);
    gpio_pull_up(PIN_LEFT_SCL);
    i2c_init(i2c0, 400000);
    gpio_set_function(PIN_RIGHT_SDA, GPIO_FUNC_I2C);
    gpio_set_function(PIN_RIGHT_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(PIN_RIGHT_SDA);
    gpio_pull_up(PIN_RIGHT_SCL);
    bus_ready = true;
    left_ready = bring_up(i2c1);
    right_ready = bring_up(i2c0);
    printf("oled left %s\n", left_ready ? "ok" : "missing");
    printf("oled right %s\n", right_ready ? "ok" : "missing");
}

void screen_show(const LinkLeft *left, const LinkRight *right, const LinkFace *face, bool awake, uint32_t now_ms) {
    if (!bus_ready || left == nullptr || right == nullptr || face == nullptr) {
        return;
    }
    if (left->contrast != 0 && left->contrast != contrast_percent) {
        contrast_percent = left->contrast;
        if (left_ready) {
            write_contrast(i2c1);
        }
        if (right_ready) {
            write_contrast(i2c0);
        }
    }
    if (!awake) {
        if (drawn_awake) {
            drawn_awake = false;
            if (left_ready) {
                write_cmd(i2c1, 0xAE);
            }
            if (right_ready) {
                write_cmd(i2c0, 0xAE);
            }
        }
        return;
    }
    bool woke = !drawn_awake;
    drawn_awake = true;
    uint32_t blink = left->flash != 0 ? now_ms / 280 : 0;
    bool left_changed = woke || blink != drawn_blink || std::memcmp(&drawn_left, left, sizeof drawn_left) != 0 || std::memcmp(&drawn_face, face, sizeof drawn_face) != 0;
    // The waves move on this clock. A full frame takes about 25 ms on the bus, so the top OLED refreshes on the same 150 ms cadence as the single Pico.
    // A missed write used to mark the panel missing for the rest of the run. The next frame tries that picture again.
    bool left_cooled = (int32_t)(now_ms - left_paint_ms) >= 150;
    if (left_cooled) {
        left_retry = false;
    }
    bool right_cooled = (int32_t)(now_ms - right_attempt_ms) >= 150;
    if (right_cooled) {
        right_retry = false;
    }
    bool left_due = left_changed || left_cooled;
    bool right_changed = woke || std::memcmp(&drawn_right, right, sizeof drawn_right) != 0;
    if (left_due && left_ready && !left_retry) {
        write_cmd(i2c1, 0xAF);
        paint_face(left_frame, *left, *face, now_ms);
        if (flush(i2c1, left_frame)) {
            drawn_left = *left;
            drawn_face = *face;
            drawn_blink = blink;
        } else {
            left_retry = true;
        }
        left_paint_ms = now_ms;
    }
    if (right_changed && right_ready && !right_retry) {
        write_cmd(i2c0, 0xAF);
        paint_right(*right);
        if (flush(i2c0, right_frame)) {
            drawn_right = *right;
        } else {
            right_retry = true;
        }
        right_attempt_ms = now_ms;
    }
}
