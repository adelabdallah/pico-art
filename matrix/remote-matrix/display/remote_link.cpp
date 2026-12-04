#include "remote_link.hpp"

#include "link.hpp"
#include "nrf24.hpp"
#include "pattern.hpp"
#include "pattern_icons.hpp"
#include "pattern_names.hpp"

#include "pico/stdlib.h"

#include <cstdio>
#include <cstring>

namespace {

LinkLeft left_view = {};
LinkRight right_view = {};
LinkFace face_view = {};
int ack_phase = 0;
bool radio_up = false;

uint8_t held = 0;
int right_steps = 0;
int left_steps = 0;
uint8_t last_seq = 0;
int last_right = 0;
int last_left = 0;
bool have_seq = false;
bool last_beat = false;
uint32_t last_rx_ms = 0;
bool heard_link = false;
bool link_trusted = false;
int keep_run = 0;
uint8_t press_pending = 0;
bool orange_air = false;
bool orange_busy = false;
uint8_t release_pending = 0;
int right_clicks_pending = 0;
int left_clicks_pending = 0;
int nav_want = -1;
uint8_t nav_action_pending = 0;
// -2 means this burst has not said. -1 means keep. Zero and up is a pattern index.
int batch_pattern = -2;
uint8_t batch_action = 0;
bool setting_on = false;
int setting_cursor = 0;
int setting_value = 0;

int clamp_step(int value) {
    if (value > 127) {
        return 127;
    }
    if (value < -127) {
        return -127;
    }
    return value;
}

// A retry that shrinks the count was already used. It is not a turn the other way.
int retry_growth(int previous, int total) {
    if (previous > 0 && total > previous) {
        return total - previous;
    }
    if (previous < 0 && total < previous) {
        return total - previous;
    }
    return 0;
}

int bit_for_gpio(int gpio) {
    if (gpio == 19) {
        return LINK_RED;
    }
    if (gpio == 20) {
        return LINK_ORANGE;
    }
    if (gpio == 21) {
        return LINK_YELLOW;
    }
    if (gpio == 22) {
        return LINK_GREEN;
    }
    if (gpio == 26) {
        return LINK_BLUE;
    }
    return -1;
}

void copy_text(char *dst, int size, const char *src) {
    if (dst == nullptr || size <= 0) {
        return;
    }
    if (src == nullptr) {
        dst[0] = '\0';
        return;
    }
    int i = 0;
    for (; src[i] != '\0' && i + 1 < size; ++i) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

void release_link() {
    // The IO pico is gone. Buttons let go. The pattern, the mirrors, and the last motion stay on the panel.
    link_trusted = false;
    keep_run = 0;
    orange_air = false;
    orange_busy = false;
    held = (uint8_t)(held & (uint8_t)(1u << LINK_MIC_OFF));
    press_pending = 0;
    release_pending = 0;
    right_steps = 0;
    left_steps = 0;
    batch_pattern = -2;
    batch_action = 0;
    nav_action_pending = 0;
    nav_want = -1;
}

void apply_up(const LinkUp &up) {
    last_rx_ms = to_ms_since_boot(get_absolute_time());
    // A radio that is still powering up can look like intro, reset, or a new pattern.
    bool sane = up.action <= NAV_SKIP && (up.pattern == NAV_KEEP || up.pattern < PATTERN_NAME_COUNT);
    if (!sane) {
        keep_run = 0;
        return;
    }
    if (!link_trusted) {
        if (up.action == 0 && up.pattern == NAV_KEEP) {
            keep_run += 1;
        } else {
            keep_run = 0;
        }
        // Three idle packets mean the IO pico is up and the picture can take commands again.
        if (keep_run < 3) {
            return;
        }
        link_trusted = true;
    }
    held = up.held;
    // A retry keeps the same seq. The same count is the turn already used, and a
    // larger count is only the motion added since that try.
    bool fresh = !have_seq || up.seq != last_seq;
    if (fresh) {
        right_steps += up.right_steps;
        left_steps += up.left_steps;
        right_clicks_pending += up.right_clicks;
        left_clicks_pending += up.left_clicks;
        have_seq = true;
        last_seq = up.seq;
    } else {
        right_steps += retry_growth(last_right, up.right_steps);
        left_steps += retry_growth(last_left, up.left_steps);
    }
    // A pattern index in this burst wins, including a retry. Keep clears it only when the burst has no index.
    // Intro and reset own the burst, so a pattern index beside them cannot cancel that action.
    if (up.action != 0) {
        batch_action = up.action;
    }
    if (up.pattern != NAV_KEEP) {
        batch_pattern = up.pattern;
    } else if (fresh && batch_pattern < 0) {
        batch_pattern = -1;
    }
    last_right = up.right_steps;
    last_left = up.left_steps;
    setting_on = up.setting_on != 0;
    setting_cursor = up.setting_cursor;
    setting_value = (int)up.setting_lo | ((int)up.setting_hi << 8);
    bool beat = up.beat != 0 && (fresh || !last_beat);
    last_beat = up.beat != 0;
    // A retry carries the same edges. Counting them again would start the galaxy flight and reverse it.
    // Orange on solar and galaxy is repeated on purpose. remote_take_orange_flight counts that run once.
    orange_air = (up.pressed & (uint8_t)(1u << LINK_ORANGE)) != 0;
    if (fresh) {
        uint8_t edges = (uint8_t)(up.pressed & (uint8_t)~(1u << LINK_ORANGE));
        press_pending = (uint8_t)(press_pending | edges);
        release_pending = (uint8_t)(release_pending | up.released);
    }
    float bands[8];
    for (int i = 0; i < 8; ++i) {
        bands[i] = up.bands[i] / 255.0f;
    }
    environment_apply_remote(
        up.mic / 255.0f,
        bands,
        8,
        beat,
        up.ax_mg / 1000.0f,
        up.ay_mg / 1000.0f,
        up.az_mg / 1000.0f,
        up.imu_ok != 0);
    if (!heard_link) {
        heard_link = true;
        printf("link up\n");
    }
}

void take_pattern_batch() {
    if (batch_action != 0) {
        nav_action_pending = batch_action;
    }
    // Reset and intro clear the picture. A pattern index in the same burst still wins, so reset cannot trap the knob.
    if ((batch_action == NAV_INTRO || batch_action == NAV_RESET) && batch_pattern < 0) {
        nav_want = -1;
    } else if (batch_pattern >= 0) {
        nav_want = batch_pattern;
    } else if (batch_pattern == -1) {
        nav_want = -1;
    }
    batch_pattern = -2;
    batch_action = 0;
}

void quiet_ears() {
    float bands[8] = {};
    environment_apply_remote(0.0f, bands, 8, false, 0.0f, 0.0f, 0.0f, false);
}

}  // namespace

// Filled by remote_oled.cpp as the left screen is drawn.
void remote_take_left_view(LinkLeft *out);
void remote_take_face(LinkFace *out);

void remote_begin() {
    left_view.kind = LINK_LEFT;
    right_view.kind = LINK_RIGHT;
    face_view.kind = LINK_FACE;
    face_view.mode = FACE_PATTERN;
    copy_text(left_view.text, (int)sizeof left_view.text, "XYLOSCOPE");
    copy_text(right_view.action, (int)sizeof right_view.action, "");
    quiet_ears();
    radio_up = nrf_begin(true);
    printf("remote display %s\n", radio_up ? "radio" : "no radio");
}

void remote_poll() {
    if (!radio_up) {
        return;
    }
    uint8_t raw[LINK_BYTES];
    // The RX fifo holds three payloads. A status that stays full used to sit in this loop and the panel never drew.
    int reads = 0;
    while (reads < 3 && nrf_poll(raw)) {
        reads += 1;
        if (raw[0] != LINK_UP) {
            continue;
        }
        LinkUp up;
        std::memcpy(&up, raw, sizeof up);
        apply_up(up);
    }
    if (reads == 3) {
        nrf_flush_rx();
    }
    take_pattern_batch();
    uint32_t now = to_ms_since_boot(get_absolute_time());
    if (last_rx_ms != 0 && (int32_t)(now - last_rx_ms) > 250) {
        release_link();
        last_rx_ms = now;
    }
}

void remote_publish(const char *pattern, int mic, int imu, int contrast, int enc, int dbl_ms, int oled_min, int pattern_index, bool intro_on, int brightness, int led_timer, int panels, int oled_timer, int mirror_lines, int mirror_circles, int slide, int turn_mrad, bool mic_quiet) {
    if (mic < 0) {
        mic = 0;
    } else if (mic > 100) {
        mic = 100;
    }
    if (imu < 0) {
        imu = 0;
    } else if (imu > 100) {
        imu = 100;
    }
    if (contrast < 5) {
        contrast = 5;
    } else if (contrast > 100) {
        contrast = 100;
    }
    if (enc < 1) {
        enc = 1;
    } else if (enc > 8) {
        enc = 8;
    }
    if (dbl_ms < 0) {
        dbl_ms = 0;
    } else if (dbl_ms > 2000) {
        dbl_ms = 2000;
    }
    if (oled_min < 1) {
        oled_min = 1;
    } else if (oled_min > 60) {
        oled_min = 60;
    }
    left_view.mic_sens = (uint8_t)mic;
    left_view.imu_sens = (uint8_t)imu;
    left_view.contrast = (uint8_t)contrast;
    left_view.enc_sens = (uint8_t)enc;
    left_view.oled_min = (uint8_t)oled_min;
    left_view.dbl_lo = (uint8_t)(dbl_ms & 0xFF);
    left_view.dbl_hi = (uint8_t)((dbl_ms >> 8) & 0xFF);
    remote_take_left_view(&left_view);
    if (pattern_index < 0) {
        pattern_index = 0;
    } else if (pattern_index > 255) {
        pattern_index = 255;
    }
    left_view.pad[0] = (uint8_t)pattern_index;
    left_view.pad[1] = (uint8_t)((intro_on ? NAV_FLAG_INTRO : 0) | (mic_quiet ? NAV_FLAG_QUIET : 0));
    if (orange_air) {
        left_view.pad[1] = (uint8_t)(left_view.pad[1] | NAV_FLAG_ORANGE);
    }
    if (slide < 0) {
        slide = 0;
    } else if (slide > 255) {
        slide = 255;
    }
    if (turn_mrad > 32767) {
        turn_mrad = 32767;
    } else if (turn_mrad < -32767) {
        turn_mrad = -32767;
    }
    left_view.slide = (uint8_t)slide;
    left_view.turn_lo = (uint8_t)(turn_mrad & 0xFF);
    left_view.turn_hi = (uint8_t)((turn_mrad >> 8) & 0xFF);
    remote_take_face(&face_view);
    if (mirror_lines < 0) {
        mirror_lines = 0;
    } else if (mirror_lines > 5) {
        mirror_lines = 5;
    }
    if (mirror_circles < 0) {
        mirror_circles = 0;
    } else if (mirror_circles > 7) {
        mirror_circles = 7;
    }
    // The title packet and the picture both carry the counts, so a missed picture still draws the marks.
    left_view.lines = (uint8_t)mirror_lines;
    left_view.circles = (uint8_t)mirror_circles;
    face_view.lines = left_view.lines;
    face_view.circles = left_view.circles;
    face_view.slide = left_view.slide;
    face_view.turn_mrad = (int16_t)turn_mrad;
    // Flow field is the only microphone picture. Any other name keeps the wave picture.
    if (face_view.mode == FACE_LIQUID && (pattern == nullptr || std::strcmp(pattern, "flow field") != 0)) {
        face_view.mode = FACE_PATTERN;
    }
    fill_icons(pattern, right_view.icons);
    right_view.awake = 1;
    if (brightness < 0) {
        brightness = 0;
    } else if (brightness > 100) {
        brightness = 100;
    }
    if (led_timer < 0) {
        led_timer = 0;
    } else if (led_timer > 7) {
        led_timer = 7;
    }
    if (panels != 1 && panels != 2 && panels != 4) {
        panels = 1;
    }
    if (oled_timer < 0) {
        oled_timer = 0;
    } else if (oled_timer > 6) {
        oled_timer = 6;
    }
    right_view.pad[0] = (uint8_t)brightness;
    right_view.pad[1] = (uint8_t)led_timer;
    right_view.pad[2] = (uint8_t)panels;
    face_view.pad[0] = (uint8_t)oled_timer;
    face_view.pad[1] = LINK_EDIT_MARK;
    if (!radio_up) {
        return;
    }
    uint8_t raw[LINK_BYTES];
    // Title, controls, then picture. Each one gets a turn, so a pattern change cannot hold the picture or the action back.
    if (ack_phase == 0) {
        std::memcpy(raw, &left_view, sizeof raw);
        ack_phase = 1;
    } else if (ack_phase == 1) {
        std::memcpy(raw, &right_view, sizeof raw);
        ack_phase = 2;
    } else {
        std::memcpy(raw, &face_view, sizeof raw);
        ack_phase = 0;
    }
    nrf_ack(raw);
}

void remote_action(const char *name) {
    copy_text(right_view.action, (int)sizeof right_view.action, name);
}

bool remote_held(int gpio) {
    int bit = bit_for_gpio(gpio);
    if (bit < 0) {
        return false;
    }
    return (held & (uint8_t)(1u << bit)) != 0;
}

bool remote_right_click() {
    return (held & (uint8_t)(1u << LINK_RIGHT_CLICK)) != 0;
}

bool remote_left_click() {
    return (held & (uint8_t)(1u << LINK_LEFT_CLICK)) != 0;
}

int remote_take_right() {
    int steps = right_steps;
    right_steps = 0;
    return clamp_step(steps);
}

int remote_take_left() {
    int steps = left_steps;
    left_steps = 0;
    return clamp_step(steps);
}

int take_clicks(int &pending) {
    int count = pending;
    pending = 0;
    if (count < 0) {
        return 0;
    }
    if (count > 2) {
        return 2;
    }
    return count;
}

bool take_edge(uint8_t &pending, int bit) {
    if (bit < 0 || bit > 7) {
        return false;
    }
    uint8_t mask = (uint8_t)(1u << bit);
    bool got = (pending & mask) != 0;
    pending = (uint8_t)(pending & ~mask);
    return got;
}

int remote_take_right_clicks() {
    return take_clicks(right_clicks_pending);
}

int remote_take_left_clicks() {
    return take_clicks(left_clicks_pending);
}

bool remote_take_button_press(int gpio) {
    return take_edge(press_pending, bit_for_gpio(gpio));
}

bool remote_take_orange_flight() {
    // The first packet of a held orange press starts the flight. Later packets wait until that press ends.
    if (!orange_air) {
        orange_busy = false;
        return false;
    }
    if (orange_busy) {
        return false;
    }
    orange_busy = true;
    return true;
}

bool remote_take_button_release(int gpio) {
    return take_edge(release_pending, bit_for_gpio(gpio));
}

int remote_nav_pattern() {
    return nav_want;
}

bool remote_mic_off() {
    return (held & (uint8_t)(1u << LINK_MIC_OFF)) != 0;
}

uint8_t remote_take_nav_action() {
    uint8_t got = nav_action_pending;
    nav_action_pending = 0;
    return got;
}

bool remote_setting(int *cursor, int *value) {
    if (!setting_on || cursor == nullptr || value == nullptr) {
        return false;
    }
    *cursor = setting_cursor;
    *value = setting_value;
    return true;
}
