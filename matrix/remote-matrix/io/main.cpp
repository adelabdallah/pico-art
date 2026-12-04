// IO pico for the wireless xyloscope console.
//
// GP0 left encoder B, GP1 left encoder A, GP2 left click.
// GP3 right encoder B, GP4 right encoder A, GP5 right click.
// GP6 SDA and GP7 SCL carry the UPS monitor at 0x43, the left OLED at 0x3C, and the MPU-6050 at 0x68.
// GP20 SDA and GP21 SCL carry the right OLED at 0x3C.
// GP8 red, GP9 orange, GP10 yellow, GP11 green, GP12 blue. Each switch closes to ground.
// GP16 MISO, GP17 CSN, GP18 SCK, GP19 MOSI, GP22 CE for the nRF24L01+. IRQ stays open.
// GP28 is the microphone, ADC2.
// The UPS pads stay on GP6 and GP7. The 3V3 pin feeds the radio, the panels, the sensor, and the microphone.
// Clockwise on a dial is A changing before B. Swap those two wires if a dial runs the other way.

#include "link.hpp"
#include "nav.hpp"
#include "pattern_names.hpp"
#include "nrf24.hpp"
#include "screen.hpp"

#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

constexpr int PIN_LEFT_A = 1;
constexpr int PIN_LEFT_B = 0;
constexpr int PIN_LEFT_C = 2;
constexpr int PIN_RIGHT_A = 4;
constexpr int PIN_RIGHT_B = 3;
constexpr int PIN_RIGHT_C = 5;
constexpr int PIN_RED = 8;
constexpr int PIN_ORANGE = 9;
constexpr int PIN_YELLOW = 10;
constexpr int PIN_GREEN = 11;
constexpr int PIN_BLUE = 12;
constexpr int PIN_MIC = 28;
constexpr int BUTTONS = 5;
constexpr int ENC_DETENT = 4;
constexpr int MIC_SAMPLES = 128;
constexpr int BANDS = 8;
constexpr float METER_RMS = 220.0f;
constexpr float ONSET_RMS = 80.0f;
constexpr int ONSET_GAP_MS = 200;
constexpr uint8_t MPU_ADDR = 0x68;
constexpr uint8_t INA_ADDR = 0x43;
constexpr float ACCEL_LSB = 16384.0f;

constexpr int8_t ENC_TABLE[16] = {
    0, -1, 1, 0,
    1, 0, 0, -1,
    -1, 0, 0, 1,
    0, 1, -1, 0,
};

struct Dial {
    int pin_a;
    int pin_b;
    int state;
    volatile int counts;
};

Dial dials[2] = {
    {PIN_LEFT_A, PIN_LEFT_B, 0, 0},
    {PIN_RIGHT_A, PIN_RIGHT_B, 0, 0},
};
int dial_rest[2] = {};

constexpr int BUTTON_PINS[BUTTONS] = {PIN_RED, PIN_ORANGE, PIN_YELLOW, PIN_GREEN, PIN_BLUE};

uint8_t held = 0;
uint8_t edge_press = 0;
uint8_t edge_release = 0;
uint8_t right_clicks = 0;
uint8_t left_clicks = 0;
uint8_t seen_right_clicks = 0;
uint8_t seen_left_clicks = 0;
bool blue_was = false;
bool green_was = false;
bool flow_was = false;
bool mic_off = false;
// Solar and galaxy draw slower than a tap. The press bit rides along until the display sees it.
bool orange_hold = false;
uint32_t orange_until = 0;
constexpr uint32_t ORANGE_HOLD_MS = 2000;
uint32_t green_at = 0;
uint32_t bit_press_ms[8] = {};
int pending_right = 0;
bool beat_pending = false;
uint8_t mic_level = 0;
uint8_t mic_bands[BANDS] = {};
int mic_sens = 50;
uint32_t last_sample_ms = 0;
uint32_t last_onset_ms = 0;
float noise_rms = 40.0f;
bool mpu_ready = false;
bool radio_up = false;
uint8_t seq = 0;
LinkLeft left_view = {};
LinkRight right_view = {};
LinkFace face_view = {};
bool awake = true;
uint32_t sleep_at = 0;
int oled_min = 2;
uint32_t last_ups_ms = 0;

int clamp_i8(int value) {
    if (value > 127) {
        return 127;
    }
    if (value < -127) {
        return -127;
    }
    return value;
}

int take_counts(Dial &dial, int &rest) {
    uint32_t irq = save_and_disable_interrupts();
    int counts = dial.counts;
    dial.counts = 0;
    restore_interrupts(irq);
    rest += counts;
    int detents;
    if (rest >= 0) {
        detents = rest / ENC_DETENT;
    } else {
        detents = -((-rest) / ENC_DETENT);
    }
    rest -= detents * ENC_DETENT;
    // The table's positive direction is opposite a clockwise turn.
    return -detents;
}

void enc_isr(uint gpio, uint32_t events) {
    (void)gpio;
    (void)events;
    for (int i = 0; i < 2; ++i) {
        Dial &dial = dials[i];
        int state = (gpio_get(dial.pin_a) << 1) | gpio_get(dial.pin_b);
        int previous = dial.state;
        dial.counts += ENC_TABLE[(previous << 2) | state];
        dial.state = state;
    }
}

void setup_dial(Dial &dial, int click) {
    gpio_init(dial.pin_a);
    gpio_init(dial.pin_b);
    gpio_init(click);
    gpio_set_dir(dial.pin_a, GPIO_IN);
    gpio_set_dir(dial.pin_b, GPIO_IN);
    gpio_set_dir(click, GPIO_IN);
    gpio_pull_up(dial.pin_a);
    gpio_pull_up(dial.pin_b);
    gpio_pull_up(click);
    dial.state = (gpio_get(dial.pin_a) << 1) | gpio_get(dial.pin_b);
}

bool read_level(int pin) {
    return gpio_get(pin) == 0;
}

constexpr int CLICK_GAP_MS = 40;
constexpr uint8_t CLICK_BITS = (uint8_t)((1u << LINK_RIGHT_CLICK) | (1u << LINK_LEFT_CLICK));

uint8_t sample_held() {
    uint8_t next = 0;
    for (int i = 0; i < BUTTONS; ++i) {
        if (read_level(BUTTON_PINS[i])) {
            next |= (uint8_t)(1u << i);
        }
    }
    if (read_level(PIN_RIGHT_C)) {
        next |= (uint8_t)(1u << LINK_RIGHT_CLICK);
    }
    if (read_level(PIN_LEFT_C)) {
        next |= (uint8_t)(1u << LINK_LEFT_CLICK);
    }
    return next;
}

// A second edge inside the gap is contact bounce, not another press.
void note_held(uint8_t next, uint32_t now) {
    uint8_t rose = (uint8_t)(next & ~held);
    uint8_t fell = (uint8_t)(held & ~next);
    for (int bit = 0; bit < 8; ++bit) {
        uint8_t mask = (uint8_t)(1u << bit);
        if ((rose & mask) == 0) {
            continue;
        }
        if ((int32_t)(now - bit_press_ms[bit]) < CLICK_GAP_MS) {
            rose = (uint8_t)(rose & ~mask);
        } else {
            bit_press_ms[bit] = now;
        }
    }
    edge_press = (uint8_t)(edge_press | (rose & ~CLICK_BITS));
    edge_release = (uint8_t)(edge_release | (fell & ~CLICK_BITS));
    if ((rose & (uint8_t)(1u << LINK_RIGHT_CLICK)) != 0) {
        right_clicks = (uint8_t)(right_clicks + 1);
    }
    if ((rose & (uint8_t)(1u << LINK_LEFT_CLICK)) != 0) {
        left_clicks = (uint8_t)(left_clicks + 1);
    }
    held = next;
}

float mic_gain() {
    return exp2f((mic_sens - 50) / 25.0f);
}

void sample_mic(uint32_t now) {
    if ((int32_t)(now - last_sample_ms) < 40) {
        return;
    }
    last_sample_ms = now;
    adc_select_input(PIN_MIC - 26);
    (void)adc_read();
    uint16_t samples[MIC_SAMPLES];
    uint32_t sum = 0;
    for (int i = 0; i < MIC_SAMPLES; ++i) {
        samples[i] = adc_read();
        sum += samples[i];
        if ((i & 15) == 0) {
            note_held(sample_held(), to_ms_since_boot(get_absolute_time()));
        }
    }
    float mean = sum / (float)MIC_SAMPLES;
    float energy = 0.0f;
    float centered[MIC_SAMPLES];
    for (int i = 0; i < MIC_SAMPLES; ++i) {
        centered[i] = samples[i] - mean;
        energy += centered[i] * centered[i];
    }
    float rms = sqrtf(energy / MIC_SAMPLES);
    float bands[BANDS] = {};
    for (int band = 0; band < BANDS; ++band) {
        float step = 2.0f * 3.14159265f * (band + 1) / MIC_SAMPLES;
        float real = 0.0f;
        float imag = 0.0f;
        for (int i = 0; i < MIC_SAMPLES; ++i) {
            float angle = step * i;
            real += centered[i] * cosf(angle);
            imag -= centered[i] * sinf(angle);
        }
        bands[band] = sqrtf(real * real + imag * imag);
    }
    float peak_band = 0.0f;
    for (int band = 0; band < BANDS; ++band) {
        if (bands[band] > peak_band) {
            peak_band = bands[band];
        }
    }
    float gain = mic_gain();
    float meter = rms * gain / METER_RMS;
    if (meter < 0.0f) {
        meter = 0.0f;
    } else if (meter > 1.0f) {
        meter = 1.0f;
    }
    mic_level = (uint8_t)(meter * 255.0f + 0.5f);
    for (int band = 0; band < BANDS; ++band) {
        float shaped = peak_band > 0.0f ? bands[band] / peak_band : 0.0f;
        float level = shaped * meter;
        if (level < 0.0f) {
            level = 0.0f;
        } else if (level > 1.0f) {
            level = 1.0f;
        }
        mic_bands[band] = (uint8_t)(level * 255.0f + 0.5f);
    }
    float above = rms - noise_rms;
    if (above < 0.0f) {
        above = 0.0f;
    }
    bool onset = above * gain > ONSET_RMS && rms * gain > noise_rms * 1.9f && (int32_t)(now - last_onset_ms) >= ONSET_GAP_MS;
    if (onset) {
        last_onset_ms = now;
        beat_pending = true;
    }
    if (rms > noise_rms) {
        noise_rms += (rms - noise_rms) * 0.02f;
    } else {
        noise_rms += (rms - noise_rms) * 0.15f;
    }
}

bool mpu_write(uint8_t reg, uint8_t value) {
    uint8_t buf[2] = {reg, value};
    return i2c_write_timeout_us(i2c1, MPU_ADDR, buf, 2, false, 5000) == 2;
}

bool mpu_read(uint8_t reg, uint8_t *dst, int len) {
    if (i2c_write_timeout_us(i2c1, MPU_ADDR, &reg, 1, true, 5000) != 1) {
        return false;
    }
    return i2c_read_timeout_us(i2c1, MPU_ADDR, dst, len, false, 5000) == len;
}

bool read_gravity(int16_t &x_mg, int16_t &y_mg, int16_t &z_mg) {
    uint8_t raw[6];
    if (!mpu_read(0x3B, raw, 6)) {
        return false;
    }
    int ax = (int16_t)((raw[0] << 8) | raw[1]);
    int ay = (int16_t)((raw[2] << 8) | raw[3]);
    int az = (int16_t)((raw[4] << 8) | raw[5]);
    x_mg = (int16_t)((-(float)ay / ACCEL_LSB) * 1000.0f);
    y_mg = (int16_t)((-(float)ax / ACCEL_LSB) * 1000.0f);
    z_mg = (int16_t)(((float)az / ACCEL_LSB) * 1000.0f);
    return true;
}

void read_ups(uint32_t now) {
    if ((int32_t)(now - last_ups_ms) < 5000) {
        return;
    }
    last_ups_ms = now;
    uint8_t reg = 0x02;
    if (i2c_write_timeout_us(i2c1, INA_ADDR, &reg, 1, true, 5000) != 1) {
        return;
    }
    uint8_t raw[2] = {};
    if (i2c_read_timeout_us(i2c1, INA_ADDR, raw, 2, false, 5000) != 2) {
        return;
    }
    int bus = (raw[0] << 8) | raw[1];
    float volts = ((bus >> 3) * 4) / 1000.0f;
    printf("ups %.2f V\n", volts);
    printf("radio %s\n", radio_up ? "ok" : "missing");
}

void apply_ack(const uint8_t raw[LINK_BYTES], uint32_t now) {
    if (raw[0] == LINK_LEFT) {
        std::memcpy(&left_view, raw, sizeof left_view);
        mic_sens = left_view.mic_sens;
        if (left_view.oled_min >= 1 && left_view.oled_min <= 60) {
            oled_min = left_view.oled_min;
        }
        int dbl = (int)left_view.dbl_lo | ((int)left_view.dbl_hi << 8);
        nav_learn(left_view.pad[0], (left_view.pad[1] & NAV_FLAG_INTRO) != 0, left_view.enc_sens, dbl, left_view.mic_sens, left_view.imu_sens, left_view.contrast, now);
        if ((left_view.pad[1] & NAV_FLAG_ORANGE) != 0) {
            orange_hold = false;
        }
        static int marked_pattern = -1;
        bool fresh_pattern = left_view.pad[0] != (uint8_t)marked_pattern;
        marked_pattern = left_view.pad[0];
        nav_note_marks(left_view.lines, left_view.circles, fresh_pattern);
        int turn = (int)(int16_t)((uint16_t)left_view.turn_lo | ((uint16_t)left_view.turn_hi << 8));
        nav_note_motion(left_view.slide, turn, fresh_pattern);
    } else if (raw[0] == LINK_RIGHT) {
        std::memcpy(&right_view, raw, sizeof right_view);
        nav_note_panel(right_view.pad[0], right_view.pad[1], right_view.pad[2]);
    } else if (raw[0] == LINK_FACE) {
        std::memcpy(&face_view, raw, sizeof face_view);
        nav_note_marks(face_view.lines, face_view.circles, false);
        nav_note_motion(face_view.slide, face_view.turn_mrad, false);
        nav_note_timer(face_view.pad[0], face_view.pad[1]);
    }
}

void poke(uint32_t now) {
    awake = true;
    sleep_at = now + (uint32_t)oled_min * 60000u;
}

}  // namespace

int main() {
    stdio_init_all();
    sleep_ms(300);
    printf("remote io\n");

    for (int i = 0; i < BUTTONS; ++i) {
        gpio_init(BUTTON_PINS[i]);
        gpio_set_dir(BUTTON_PINS[i], GPIO_IN);
        gpio_pull_up(BUTTON_PINS[i]);
    }
    setup_dial(dials[0], PIN_LEFT_C);
    setup_dial(dials[1], PIN_RIGHT_C);
    gpio_set_irq_enabled_with_callback(PIN_LEFT_A, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true, enc_isr);
    gpio_set_irq_enabled(PIN_LEFT_B, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true);
    gpio_set_irq_enabled(PIN_RIGHT_A, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true);
    gpio_set_irq_enabled(PIN_RIGHT_B, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true);

    screen_begin();
    mpu_ready = mpu_write(0x6B, 0);
    if (mpu_ready) {
        mpu_write(0x1C, 0);
        printf("imu ok\n");
    } else {
        printf("imu missing\n");
    }
    adc_init();
    adc_gpio_init(PIN_MIC);
    // The default rate finishes 128 reads in a fraction of a millisecond, and a voice barely leaves that window.
    // Divider 62 holds the window near 16 ms so the level follows the sound.
    adc_set_clkdiv(62.0f);
    radio_up = nrf_begin(false);
    printf("radio %s\n", radio_up ? "ok" : "missing");

    left_view.kind = LINK_LEFT;
    right_view.kind = LINK_RIGHT;
    face_view.kind = LINK_FACE;
    face_view.mode = FACE_PATTERN;
    std::snprintf(left_view.text, sizeof left_view.text, "XYLOSCOPE");
    uint32_t now = to_ms_since_boot(get_absolute_time());
    poke(now);

    while (true) {
        now = to_ms_since_boot(get_absolute_time());
        uint8_t next = sample_held();
        bool moved = false;
        int fresh_left = take_counts(dials[0], dial_rest[0]);
        int fresh_right = take_counts(dials[1], dial_rest[1]);
        if (fresh_left != 0 || fresh_right != 0 || next != held) {
            moved = true;
        }
        note_held(next, now);
        if (moved) {
            poke(now);
        }
        if (awake && (int32_t)(now - sleep_at) >= 0) {
            awake = false;
        }

        sample_mic(now);
        int left_taps = (int)left_clicks - (int)seen_left_clicks;
        int right_taps = (int)right_clicks - (int)seen_right_clicks;
        if (left_taps < 0) {
            left_taps = 0;
        }
        if (right_taps < 0) {
            right_taps = 0;
        }
        seen_left_clicks = left_clicks;
        seen_right_clicks = right_clicks;
        bool blue_down = (held & (uint8_t)(1u << LINK_BLUE)) != 0;
        int blue_press = blue_down && !blue_was ? 1 : 0;
        blue_was = blue_down;
        bool flow = nav_on_flow();
        if (flow && !flow_was) {
            mic_off = false;
            nav_note_quiet(false);
        } else if (!flow && flow_was) {
            mic_off = false;
            nav_note_quiet(false);
        }
        flow_was = flow;
        bool green_down = (held & (uint8_t)(1u << LINK_GREEN)) != 0;
        if (flow && green_down && !green_was && (int32_t)(now - green_at) >= 120) {
            mic_off = !mic_off;
            nav_note_quiet(mic_off);
            green_at = now;
            poke(now);
        }
        green_was = green_down;
        if ((edge_press & (uint8_t)(1u << LINK_ORANGE)) != 0 && nav_on_cosmos() && !orange_hold) {
            orange_hold = true;
            orange_until = now + ORANGE_HOLD_MS;
        }
        if (orange_hold && (int32_t)(now - orange_until) >= 0) {
            orange_hold = false;
        }
        NavResult nav = nav_move(fresh_left, fresh_right, left_taps, right_taps, blue_press, now);
        pending_right += nav.forward_right;
        if (nav.acted) {
            poke(now);
        }
        int16_t ax = 0;
        int16_t ay = 0;
        int16_t az = 0;
        bool imu_ok = mpu_ready && read_gravity(ax, ay, az);
        read_ups(now);

        LinkUp up = {};
        up.kind = LINK_UP;
        up.seq = seq;
        up.held = held;
        if (mic_off) {
            up.held = (uint8_t)(up.held | (uint8_t)(1u << LINK_MIC_OFF));
        }
        up.pressed = edge_press;
        if (orange_hold) {
            up.pressed = (uint8_t)(up.pressed | (uint8_t)(1u << LINK_ORANGE));
        }
        up.released = edge_release;
        up.right_clicks = 0;
        up.left_clicks = 0;
        up.right_steps = (int8_t)clamp_i8(pending_right);
        up.left_steps = 0;
        up.pattern = nav_command();
        up.action = nav_action();
        uint8_t setting_on = 0;
        uint8_t setting_cursor = 0;
        uint16_t setting_value = 0;
        nav_setting(setting_on, setting_cursor, setting_value);
        up.setting_on = setting_on;
        up.setting_cursor = setting_cursor;
        up.setting_lo = (uint8_t)(setting_value & 0xFF);
        up.setting_hi = (uint8_t)((setting_value >> 8) & 0xFF);
        up.imu_ok = imu_ok ? 1 : 0;
        up.ax_mg = ax;
        up.ay_mg = ay;
        up.az_mg = az;
        up.mic = mic_level;
        up.beat = beat_pending ? 1 : 0;
        for (int i = 0; i < BANDS; ++i) {
            up.bands[i] = mic_bands[i];
        }
        uint8_t raw[LINK_BYTES];
        std::memcpy(raw, &up, sizeof raw);
        uint8_t ack[LINK_BYTES];
        bool got_ack = false;
        if (radio_up && nrf_send(raw, ack, &got_ack)) {
            seq = (uint8_t)(seq + 1);
            pending_right -= up.right_steps;
            edge_press = 0;
            edge_release = 0;
            right_clicks = 0;
            left_clicks = 0;
            seen_right_clicks = 0;
            seen_left_clicks = 0;
            nav_action_sent();
            beat_pending = false;
            if (got_ack) {
                apply_ack(ack, now);
            }
        }
        nav_hear(mic_bands);
        nav_paint(left_view, face_view, now);
        nav_mark(right_view);
        int editor_mic = 0;
        int editor_minutes = 0;
        if (nav_editor_levels(editor_mic, editor_minutes)) {
            mic_sens = editor_mic;
            if (editor_minutes >= 1 && editor_minutes <= 60) {
                oled_min = editor_minutes;
            }
        }
        screen_show(&left_view, &right_view, &face_view, awake, now);
        sleep_ms(20);
    }
}
