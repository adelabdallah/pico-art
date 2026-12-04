// Top OLED picture, drawn the same way as the single-pico SSD1306.

#include "face.hpp"

#include "oled_font.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

constexpr int OLED_WIDTH = 128;
constexpr int OLED_HEIGHT = 64;
constexpr int OLED_PAGES = OLED_HEIGHT / 8;

uint8_t *frame = nullptr;

void set_pixel(int x, int y) {
    if (frame == nullptr || x < 0 || x >= OLED_WIDTH || y < 0 || y >= OLED_HEIGHT) {
        return;
    }
    frame[x + (y >> 3) * OLED_WIDTH] |= (uint8_t)(1u << (y & 7));
}

void fill_rect(int x, int y, int width, int height) {
    for (int row = 0; row < height; ++row) {
        for (int col = 0; col < width; ++col) {
            set_pixel(x + col, y + row);
        }
    }
}

void draw_rect(int x, int y, int width, int height) {
    for (int col = 0; col < width; ++col) {
        set_pixel(x + col, y);
        set_pixel(x + col, y + height - 1);
    }
    for (int row = 0; row < height; ++row) {
        set_pixel(x, y + row);
        set_pixel(x + width - 1, y + row);
    }
}

void blit_glyph(int x, int y, char code, int scale_x, int scale_y) {
    const uint8_t *rows = OLED_FONT[oled_glyph(code)];
    for (int row = 0; row < 8; ++row) {
        uint8_t bits = rows[row];
        for (int sy = 0; sy < scale_y; ++sy) {
            int py = y + row * scale_y + sy;
            for (int col = 0; col < 8; ++col) {
                if ((bits & (uint8_t)(0x80 >> col)) == 0) {
                    continue;
                }
                for (int sx = 0; sx < scale_x; ++sx) {
                    set_pixel(x + col * scale_x + sx, py);
                }
            }
        }
    }
}

void blit_text(int x, int y, const char *text, int scale_x, int scale_y, int gap) {
    if (text == nullptr) {
        return;
    }
    int advance = 8 * scale_x + gap;
    for (int i = 0; text[i] != '\0'; ++i) {
        blit_glyph(x, y, text[i], scale_x, scale_y);
        x += advance;
    }
}

void plot_icon(uint16_t *bits, int x, int y) {
    if ((unsigned)x >= 16u || (unsigned)y >= 16u) {
        return;
    }
    bits[y] |= (uint16_t)(0x8000u >> x);
}

void paint_icon(uint16_t *bits, uint8_t icon) {
    for (int i = 0; i < 16; ++i) {
        bits[i] = 0;
    }
    if (icon == FACE_ICON_SUN) {
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                int dx = x - 7;
                int dy = y - 7;
                int d2 = dx * dx + dy * dy;
                if (d2 >= 8 && d2 <= 18) {
                    plot_icon(bits, x, y);
                }
            }
        }
        const int rays[][2] = {
            {7, 0}, {7, 1}, {7, 14}, {7, 15}, {0, 7}, {1, 7}, {14, 7}, {15, 7},
            {2, 2}, {3, 3}, {11, 2}, {12, 3}, {2, 12}, {3, 11}, {11, 12}, {12, 11},
        };
        for (int i = 0; i < 16; ++i) {
            plot_icon(bits, rays[i][0], rays[i][1]);
        }
        return;
    }
    if (icon == FACE_ICON_HOURGLASS) {
        for (int x = 2; x <= 13; ++x) {
            plot_icon(bits, x, 1);
            plot_icon(bits, x, 14);
        }
        for (int y = 2; y <= 13; ++y) {
            int span = y < 8 ? 8 - y : y - 7;
            for (int x = 8 - span; x <= 7 + span; ++x) {
                plot_icon(bits, x, y);
            }
        }
        return;
    }
    if (icon == FACE_ICON_AXES) {
        for (int x = 2; x <= 14; ++x) {
            plot_icon(bits, x, 11);
        }
        for (int y = 1; y <= 12; ++y) {
            plot_icon(bits, 3, y);
        }
        plot_icon(bits, 13, 10);
        plot_icon(bits, 14, 11);
        plot_icon(bits, 13, 12);
        plot_icon(bits, 2, 2);
        plot_icon(bits, 3, 1);
        plot_icon(bits, 4, 2);
        return;
    }
    if (icon == FACE_ICON_MIC) {
        for (int y = 2; y <= 8; ++y) {
            for (int x = 5; x <= 10; ++x) {
                int dx = x < 7 ? 7 - x : x - 8;
                if (y == 2 && dx > 1) {
                    continue;
                }
                if (y == 8 && dx > 1) {
                    continue;
                }
                plot_icon(bits, x, y);
            }
        }
        plot_icon(bits, 4, 9);
        plot_icon(bits, 3, 10);
        plot_icon(bits, 3, 11);
        plot_icon(bits, 11, 9);
        plot_icon(bits, 12, 10);
        plot_icon(bits, 12, 11);
        plot_icon(bits, 7, 9);
        plot_icon(bits, 8, 9);
        plot_icon(bits, 7, 10);
        plot_icon(bits, 8, 10);
        plot_icon(bits, 7, 11);
        plot_icon(bits, 8, 11);
        plot_icon(bits, 7, 12);
        plot_icon(bits, 8, 12);
        for (int x = 4; x <= 11; ++x) {
            plot_icon(bits, x, 13);
        }
        return;
    }
    if (icon == FACE_ICON_KNOB) {
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                int dx = x - 8;
                int dy = y - 9;
                int dist = dx * dx + dy * dy;
                if (dist >= 18 && dist <= 34) {
                    plot_icon(bits, x, y);
                }
            }
        }
        plot_icon(bits, 8, 1);
        plot_icon(bits, 8, 2);
        plot_icon(bits, 8, 3);
        plot_icon(bits, 7, 4);
        plot_icon(bits, 9, 4);
    }
}

void blit_icon(int x, int y, const uint16_t *bits, int turns) {
    for (int iy = 0; iy < 16; ++iy) {
        for (int ix = 0; ix < 16; ++ix) {
            int sx = ix;
            int sy = iy;
            if (turns == 1) {
                sx = iy;
                sy = 15 - ix;
            } else if (turns == 2) {
                sx = 15 - ix;
                sy = 15 - iy;
            } else if (turns == 3) {
                sx = 15 - iy;
                sy = ix;
            }
            if ((bits[sy] & (uint16_t)(0x8000u >> sx)) == 0) {
                continue;
            }
            set_pixel(x + ix, y + iy);
        }
    }
}

int icon_bob(uint32_t now_ms) {
    static const int bob[] = {0, 1, 0, -1};
    return bob[(now_ms / 180) & 3];
}

void draw_title(const char *text, uint8_t icon, uint32_t now_ms, int number) {
    int x = 0;
    int right = OLED_WIDTH;
    if (number > 0) {
        char digits[4];
        snprintf(digits, sizeof digits, "%d", number);
        int count = (int)std::strlen(digits);
        int num_x = OLED_WIDTH - 8 * count;
        blit_text(num_x, 0, digits, 1, 2, 0);
        right = num_x - 4;
    }
    if (icon != FACE_ICON_NONE) {
        uint16_t bits[16];
        paint_icon(bits, icon);
        blit_icon(0, icon_bob(now_ms), bits, (int)((now_ms / 700) & 3));
        x = 18;
    }
    if (text == nullptr || text[0] == '\0' || right <= x) {
        return;
    }
    int glyphs = (int)std::strlen(text);
    int room = right - x;
    int scale_x = 1;
    int gap = 0;
    if (icon == FACE_ICON_NONE && glyphs > 0 && glyphs * 16 <= room) {
        scale_x = 2;
    } else if (icon == FACE_ICON_NONE && glyphs > 0) {
        int leftover = room - 8 * glyphs;
        if (leftover > 0) {
            gap = leftover / glyphs;
        }
    }
    int advance = 8 * scale_x + gap;
    int width = glyphs * advance - gap;
    int start = icon == FACE_ICON_NONE ? x + (room - width) / 2 : x;
    if (start < x) {
        start = x;
    }
    blit_text(start, 0, text, scale_x, 2, gap);
}

float wave_squeeze(float slide) {
    if (slide < 0.0f) {
        return 0.0f;
    }
    if (slide > 1.0f) {
        return 1.0f;
    }
    return slide;
}

float wave_y(float x, uint32_t now_ms, float squeeze, int band) {
    float freq = 0.09f * (1.0f + squeeze * 2.2f);
    float phase = now_ms * 0.004f * (1.0f + squeeze * 1.5f);
    float along = x * freq + phase;
    float amp = (3.5f + (float)band) * (1.0f + squeeze * 1.6f);
    return 40.0f + band * 7.0f + sinf(along + band * 1.4f) * amp;
}

void draw_waves(uint32_t now_ms, float squeeze) {
    for (int x = 0; x < OLED_WIDTH; ++x) {
        for (int band = 0; band < 3; ++band) {
            int y = (int)wave_y((float)x, now_ms, squeeze, band);
            set_pixel(x, y);
            set_pixel(x, y + 1);
        }
    }
}

int scene_span(int index, int salt, int span) {
    uint32_t value = (uint32_t)(index + 1) * 1664525u + (uint32_t)salt * 1013904223u;
    value = value * 1664525u + 1013904223u;
    if (span < 1) {
        span = 1;
    }
    return (int)(value % (uint32_t)span);
}

void draw_ring(int cx, int cy, int radius) {
    int outer = radius * radius;
    int inner = (radius - 1) * (radius - 1);
    for (int y = -radius; y <= radius; ++y) {
        for (int x = -radius; x <= radius; ++x) {
            int dist = x * x + y * y;
            if (dist <= outer && dist >= inner) {
                set_pixel(cx + x, cy + y);
            }
        }
    }
}

void draw_mirror_marks(uint32_t now_ms, float squeeze, int lines, int circles) {
    if (lines > 5) {
        lines = 5;
    }
    float drift = now_ms * 0.012f;
    drift = drift - OLED_WIDTH * floorf(drift / OLED_WIDTH);
    for (int i = 0; i < lines; ++i) {
        float station = (i + 0.5f) * OLED_WIDTH / (float)lines;
        float x = station + drift;
        if (x >= OLED_WIDTH) {
            x -= OLED_WIDTH;
        }
        int y = (int)wave_y(x, now_ms, squeeze, 1);
        for (int step = -6; step <= 6; ++step) {
            int px = (int)x + step;
            if (px < 0) {
                px += OLED_WIDTH;
            } else if (px >= OLED_WIDTH) {
                px -= OLED_WIDTH;
            }
            set_pixel(px, y + step);
        }
    }
    if (circles > 7) {
        circles = 7;
    }
    for (int i = 0; i < circles; ++i) {
        int cx = 10 + scene_span(i, 3, OLED_WIDTH - 20);
        int cy = 26 + scene_span(i, 9, 28);
        float bob = sinf(now_ms * 0.0025f + i * 1.3f) * 3.0f;
        draw_ring(cx, cy + (int)bob, 4);
    }
}

bool pixel_on(const uint8_t *buf, int x, int y) {
    if (x < 0 || x >= OLED_WIDTH || y < 0 || y >= OLED_HEIGHT) {
        return false;
    }
    uint8_t bit = buf[x + (y >> 3) * OLED_WIDTH];
    return (bit & (uint8_t)(1u << (y & 7))) != 0;
}

// Positive turn is clockwise, matching the matrix. The yellow band stays upright.
void rotate_blue(float angle) {
    if (frame == nullptr || (angle < 0.02f && angle > -0.02f)) {
        return;
    }
    static uint8_t turned[OLED_WIDTH * OLED_PAGES];
    std::memset(turned, 0, sizeof turned);
    float cx = (OLED_WIDTH - 1) * 0.5f;
    float cy = (16 + OLED_HEIGHT - 1) * 0.5f;
    float cosine = cosf(angle);
    float sine = sinf(angle);
    for (int y = 16; y < OLED_HEIGHT; ++y) {
        for (int x = 0; x < OLED_WIDTH; ++x) {
            float dx = x - cx;
            float dy = y - cy;
            int sx = (int)(cx + dx * cosine + dy * sine + 0.5f);
            int sy = (int)(cy - dx * sine + dy * cosine + 0.5f);
            if (!pixel_on(frame, sx, sy) || sy < 16) {
                continue;
            }
            turned[x + (y >> 3) * OLED_WIDTH] |= (uint8_t)(1u << (y & 7));
        }
    }
    for (int page = 2; page < OLED_PAGES; ++page) {
        std::memcpy(frame + page * OLED_WIDTH, turned + page * OLED_WIDTH, OLED_WIDTH);
    }
}

void draw_equalizer(const float *bands, int count, int max_height) {
    if (bands == nullptr || count <= 0) {
        return;
    }
    if (count > 8) {
        count = 8;
    }
    int gap = 4;
    int bar_w = (OLED_WIDTH - gap * (count + 1)) / count;
    if (bar_w < 2) {
        bar_w = 2;
    }
    for (int i = 0; i < count; ++i) {
        float level = bands[i];
        if (level < 0.0f) {
            level = 0.0f;
        } else if (level > 1.0f) {
            level = 1.0f;
        }
        int height = (int)(level * max_height + 0.5f);
        if (height < 2) {
            height = 2;
        }
        int x = gap + i * (bar_w + gap);
        fill_rect(x, 62 - height, bar_w, height);
    }
}

void draw_value_bar(float bar) {
    if (bar < 0.0f) {
        bar = 0.0f;
    } else if (bar > 1.0f) {
        bar = 1.0f;
    }
    int x = 2;
    int y = 26;
    int width = 76;
    int height = 26;
    draw_rect(x, y, width, height);
    int filled = (int)((width - 6) * bar + 0.5f);
    if (filled > 0) {
        fill_rect(x + 3, y + 3, filled, height - 6);
    }
}

void draw_play(uint32_t now_ms) {
    float bob = sinf(now_ms * 0.004f) * 2.0f;
    int top = 52 + (int)bob;
    int left = 118;
    for (int row = 0; row < 7; ++row) {
        int span = row < 4 ? row + 1 : 7 - row;
        for (int col = 0; col < span; ++col) {
            set_pixel(left + col, top + row);
        }
    }
}

bool title_off(uint32_t now_ms, bool flash) {
    if (!flash) {
        return false;
    }
    return ((now_ms / 280) & 1u) == 1u;
}

}  // namespace

void paint_face(uint8_t *dest, const LinkLeft &left, const LinkFace &picture, uint32_t now_ms) {
    frame = dest;
    if (frame == nullptr) {
        return;
    }
    std::memset(frame, 0, OLED_WIDTH * OLED_PAGES);
    bool hide = title_off(now_ms, left.flash != 0);
    int number = left.number;
    if (picture.mode == FACE_LIQUID) {
        if (!hide) {
            draw_title(left.text, FACE_ICON_NONE, now_ms, number);
        }
        blit_text(4, 20, picture.extra, 2, 2, 0);
        float bands[8];
        for (int i = 0; i < 8; ++i) {
            bands[i] = picture.bands[i] / 255.0f;
        }
        draw_equalizer(bands, 8, 20);
        return;
    }
    if (picture.mode == FACE_SETTING) {
        if (!hide) {
            draw_title(left.text, picture.icon, now_ms, -1);
        }
        draw_value_bar(picture.bar / 255.0f);
        blit_text(82, 24, picture.extra, 1, 3, 0);
        return;
    }
    if (!hide) {
        draw_title(left.text, FACE_ICON_NONE, now_ms, number);
    }
    float squeeze = wave_squeeze(picture.slide / 255.0f);
    draw_waves(now_ms, squeeze);
    draw_mirror_marks(now_ms, squeeze, picture.lines, picture.circles);
    rotate_blue(picture.turn_mrad / 1000.0f);
    if (picture.play != 0) {
        draw_play(now_ms);
    }
}
