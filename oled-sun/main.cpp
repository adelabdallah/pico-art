// One 128 by 64 SSD1306 on I2C1, GP14 SDA and GP15 SCL, address 0x3C.
// The top 16 rows are the yellow band. A sun scrolls along that band, leaves
// one side, and comes back in from the other.
// The blue rows are the pool caustic web, drawn one bit deep.

#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "pico/stdlib.h"

#include <cmath>
#include <cstdint>
#include <cstdio>

constexpr int SDA = 14;
constexpr int SCL = 15;
constexpr uint8_t OLED = 0x3C;

constexpr int WIDTH = 128;
constexpr int HEIGHT = 64;
constexpr int YELLOW = 16;
constexpr int PAGES = HEIGHT / 8;
constexpr int SKY_Y = 7;
constexpr int SUN_R = 5;
constexpr int SUN_MARGIN = 12;
constexpr float SUN_SPEED = 22.f;

constexpr uint8_t INIT[] = {
    0x00,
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
constexpr uint8_t COL_WIN[] = {0x00, 0x21, 0x00, 0x7F};
constexpr uint8_t PAGE_WIN[] = {0x00, 0x22, 0x00, 0x07};

static uint8_t frame[WIDTH * PAGES];
static uint8_t pagebuf[WIDTH + 1];

static void set_px(int x, int y) {
    if ((unsigned)x >= WIDTH || (unsigned)y >= HEIGHT) {
        return;
    }
    frame[(y >> 3) * WIDTH + x] |= (uint8_t)(1u << (y & 7));
}

static void sky(int x, int y) {
    if ((unsigned)x < WIDTH && (unsigned)y < YELLOW - 1) {
        set_px(x, y);
    }
}

static float hash2(int x, int y, int seed) {
    uint32_t n = (uint32_t)x * 374761393u ^ (uint32_t)y * 668265263u ^ (uint32_t)seed * 1442695041u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return (float)(n & 1023) * (1.f / 1023.f);
}

static float fade(float t) {
    return t * t * (3.f - 2.f * t);
}

static float noise2(float x, float y, int seed) {
    int x0 = (int)floorf(x);
    int y0 = (int)floorf(y);
    float fx = x - (float)x0;
    float fy = y - (float)y0;
    float ux = fade(fx);
    float uy = fade(fy);
    float a = hash2(x0, y0, seed);
    float b = hash2(x0 + 1, y0, seed);
    float c = hash2(x0, y0 + 1, seed);
    float d = hash2(x0 + 1, y0 + 1, seed);
    return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy;
}

static float ridge(float x, float y, int seed) {
    float n = noise2(x, y, seed) * 0.65f + noise2(x * 2.1f, y * 2.1f, seed + 5) * 0.35f;
    float r = 1.f - fabsf(n - 0.5f) * 2.f;
    if (r < 0.f) {
        r = 0.f;
    }
    float r2 = r * r;
    float r4 = r2 * r2;
    return r4 * r4;
}

static void draw_pool(float seconds) {
    float drift = seconds * 0.15f;
    for (int y = YELLOW; y < HEIGHT; ++y) {
        int page = y >> 3;
        uint8_t bit = (uint8_t)(1u << (y & 7));
        uint8_t *row = frame + page * WIDTH;
        float wy = (float)(y - YELLOW) * 0.11f + drift * 0.4f;
        float w1 = sinf(wy * 1.3f + seconds * 0.9f) * 0.35f;
        for (int x = 0; x < WIDTH; ++x) {
            float wx = (float)x * 0.11f + drift;
            float w2 = cosf(wx * 1.1f - seconds * 0.7f) * 0.35f;
            float a = ridge(wx + w1 + seconds * 0.12f, wy + w2 - seconds * 0.05f, 3);
            float b = ridge(wx * 1.3f - w2 - seconds * 0.09f, wy * 1.3f + w1 + seconds * 0.1f, 11);
            if (a > 0.22f || b > 0.28f) {
                row[x] |= bit;
            }
        }
    }
}

static void draw_disc(int cx, int cy, int radius) {
    int limit = radius * radius;
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            if (dx * dx + dy * dy <= limit) {
                sky(cx + dx, cy + dy);
            }
        }
    }
}

static int iround(float value) {
    return (int)(value >= 0.f ? value + 0.5f : value - 0.5f);
}

static void draw_sun(int sun_x, float seconds) {
    draw_disc(sun_x, SKY_Y, SUN_R);
    float spin = seconds * 0.6f;
    for (int i = 0; i < 8; ++i) {
        float angle = spin + (float)i * 0.785398f;
        float length = 2.2f + sinf(seconds * 3.f + (float)i) * 1.4f;
        int steps = (int)(length + 0.5f);
        float cs = cosf(angle);
        float sn = sinf(angle);
        for (int step = 1; step <= steps; ++step) {
            sky(sun_x + iround(cs * (float)(SUN_R + step)), SKY_Y + iround(sn * (float)(SUN_R + step)));
        }
    }
}

static int sun_column(float seconds) {
    float span = (float)(WIDTH + SUN_MARGIN * 2);
    float along = fmodf(seconds * SUN_SPEED, span);
    return (int)floorf(along - (float)SUN_MARGIN);
}

static bool write_all(const uint8_t *bytes, size_t len) {
    return i2c_write_timeout_us(i2c1, OLED, bytes, len, false, 20000) == (int)len;
}

static bool init_oled() {
    return write_all(INIT, sizeof INIT);
}

static void flush() {
    if (!write_all(COL_WIN, sizeof COL_WIN) || !write_all(PAGE_WIN, sizeof PAGE_WIN)) {
        return;
    }
    for (int page = 0; page < PAGES; ++page) {
        pagebuf[0] = 0x40;
        const uint8_t *row = frame + page * WIDTH;
        for (int i = 0; i < WIDTH; ++i) {
            pagebuf[1 + i] = row[i];
        }
        write_all(pagebuf, sizeof pagebuf);
    }
}

int main() {
    stdio_init_all();
    i2c_init(i2c1, 400000);
    gpio_set_function(SDA, GPIO_FUNC_I2C);
    gpio_set_function(SCL, GPIO_FUNC_I2C);
    gpio_pull_up(SDA);
    gpio_pull_up(SCL);

    bool oled_ok = init_oled();
    printf("oled %s\n", oled_ok ? "0x3c" : "missing");

    while (true) {
        float seconds = (float)to_ms_since_boot(get_absolute_time()) / 1000.f;
        for (int i = 0; i < WIDTH * PAGES; ++i) {
            frame[i] = 0;
        }
        draw_pool(seconds);
        draw_sun(sun_column(seconds), seconds);
        if (oled_ok) {
            flush();
        }
    }
}
