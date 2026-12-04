#pragma once

#include <cmath>
#include <cstdint>

// Every pattern paints the same frame. One pixel is three bytes, blue, then green, then red.
// main.cpp calls start when the pattern is entered from the list or on boot, then draw about every 40 ms.
// The orange flight between solar and galaxy changes the pattern without calling start, so both pictures keep going.
//
// constexpr is a constant fixed when the program is compiled.
// uint8_t is one byte. uint8_t *frame is the address of the first byte of the picture.
// static on a function or variable in a .cpp file keeps that name private to the file.
// float &x lets a function write the caller's own variable.
// An inline function in this header is compiled into each file that calls it.

// Set at boot from the saved panel count. 1 is 64 by 64, 2 is 128 by 64, 4 is 128 by 128.
extern int PANEL_WIDTH;
extern int PANEL_HEIGHT;
extern int PANEL_PIXELS;
extern int PANEL_COUNT;

constexpr int PANEL_WIDTH_MAX = 128;
constexpr int PANEL_HEIGHT_MAX = 128;

// The widest side a scene was drawn for, before the panel count grew.
constexpr int PANEL_DESIGN = 64;

inline float panel_cx() {
    return (PANEL_WIDTH - 1) * 0.5f;
}

inline float panel_cy() {
    return (PANEL_HEIGHT - 1) * 0.5f;
}

inline float panel_sx(float value) {
    return value * (float)PANEL_WIDTH / (float)PANEL_DESIGN;
}

inline float panel_sy(float value) {
    return value * (float)PANEL_HEIGHT / (float)PANEL_DESIGN;
}

// Same scale on both axes, taken from the shorter side, so a circle stays round.
inline float panel_s(float value) {
    float scale = (float)PANEL_WIDTH / (float)PANEL_DESIGN;
    float tall = (float)PANEL_HEIGHT / (float)PANEL_DESIGN;
    if (tall < scale) {
        scale = tall;
    }
    return value * scale;
}

inline int panel_ix(int value) {
    return value * PANEL_WIDTH / PANEL_DESIGN;
}

inline int panel_iy(int value) {
    return value * PANEL_HEIGHT / PANEL_DESIGN;
}

// A scene keeps its 64 by 64 sizes. Extra width is split on both sides. Extra height is sky above the picture.
inline int scene_dx() {
    return (PANEL_WIDTH - PANEL_DESIGN) / 2;
}

inline int scene_dy() {
    return PANEL_HEIGHT - PANEL_DESIGN;
}

inline int scene_x(int value) {
    return value + scene_dx();
}

inline int scene_y(int value) {
    return value + scene_dy();
}

inline float scene_xf(float value) {
    return value + (float)scene_dx();
}

inline float scene_yf(float value) {
    return value + (float)scene_dy();
}

// The busy flow field aims at about 75 percent of the panel, with about 6 lit pixels per particle.
// A beat can add that many particles again, so the cap is twice the busy field.
// panels_apply may leave a smaller arena when the scan buffers need the rest of SRAM, and flow_start stops at that.
constexpr float FLOW_COVER_HIGH = 0.75f;
constexpr float FLOW_BURST_HIGH = 0.75f;
constexpr float FLOW_FOOTPRINT = 6.0f;
constexpr int FLOW_PARTICLE_BYTES = 104;

inline int flow_particle_cap(int pixels) {
    int count = (int)((float)pixels * (FLOW_COVER_HIGH + FLOW_BURST_HIGH) / FLOW_FOOTPRINT + 0.5f);
    if (count < 8) {
        count = 8;
    }
    return count;
}

// Builds the canvas for 1, 2, or 4 panels. Any other count is one panel.
void panels_apply(int count);
uint8_t *panel_frame();
uint8_t *panel_turned();
uint8_t *panel_extra();
// Clears the shared grid so the next pattern can use it.
void pattern_reset();
uint8_t *pattern_alloc(int bytes);
// Bytes still free in the arena.
int pattern_room();

inline int clamp_channel(float value) {
    int rounded = (int)(value + 0.5f);
    if (rounded < 0) {
        return 0;
    }
    if (rounded > 255) {
        return 255;
    }
    return rounded;
}

inline void write_bgr(uint8_t *pixel, int red, int green, int blue) {
    pixel[0] = (uint8_t)blue;
    pixel[1] = (uint8_t)green;
    pixel[2] = (uint8_t)red;
}

// Rotate one pixel around the colour wheel. A grey pixel stays grey.
// turns is a fraction of a full turn.
inline void hue_shift(int &red, int &green, int &blue, float turns) {
    if (red == green && green == blue) {
        return;
    }
    float peak = red;
    if (green > peak) {
        peak = green;
    }
    if (blue > peak) {
        peak = blue;
    }
    float floor = red;
    if (green < floor) {
        floor = green;
    }
    if (blue < floor) {
        floor = blue;
    }
    if (peak == 0.0f) {
        return;
    }
    float span = peak - floor;
    float hue_value;
    if (peak == red) {
        hue_value = fmodf((green - blue) / span, 6.0f);
    } else if (peak == green) {
        hue_value = (blue - red) / span + 2.0f;
    } else {
        hue_value = (red - green) / span + 4.0f;
    }
    if (hue_value < 0.0f) {
        hue_value += 6.0f;
    }
    hue_value = fmodf(hue_value / 6.0f + turns, 1.0f);
    if (hue_value < 0.0f) {
        hue_value += 1.0f;
    }
    float sat = span / peak;
    float sector = hue_value * 6.0f;
    int index = (int)sector % 6;
    float frac = sector - (int)sector;
    float low = peak * (1.0f - sat);
    float mid_down = peak * (1.0f - frac * sat);
    float mid_up = peak * (1.0f - (1.0f - frac) * sat);
    float out_r;
    float out_g;
    float out_b;
    if (index == 0) {
        out_r = peak;
        out_g = mid_up;
        out_b = low;
    } else if (index == 1) {
        out_r = mid_down;
        out_g = peak;
        out_b = low;
    } else if (index == 2) {
        out_r = low;
        out_g = peak;
        out_b = mid_up;
    } else if (index == 3) {
        out_r = low;
        out_g = mid_down;
        out_b = peak;
    } else if (index == 4) {
        out_r = mid_up;
        out_g = low;
        out_b = peak;
    } else {
        out_r = peak;
        out_g = low;
        out_b = mid_down;
    }
    red = clamp_channel(out_r);
    green = clamp_channel(out_g);
    blue = clamp_channel(out_b);
}

inline float clampf(float value, float low, float high) {
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

inline float smooth_unit(float edge0, float edge1, float value) {
    float span = edge1 - edge0;
    float t = clampf((value - edge0) / span, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

void plasma_start();
void plasma_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);

void warp_start();
void warp_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);

void feedback_start();
void feedback_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);

void metaballs_start();
void metaballs_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);

void life_start();
void life_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);

void flow_start();
void flow_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);
// One encoder step raises or lowers how much of the panel the streams cover.
void flow_density(int steps);

void voronoi_start();
void voronoi_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);

void loop_start();
void loop_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);
// Green, while held, runs generations from full speed up to double and back.
void loop_speed_held(bool held);

void environment_start();
void environment_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);
bool environment_listening();
void environment_toggle_listen();
// Sets listening to this value. The remote console latches it, and flow field follows the latch.
void environment_set_listen(bool on);
// Turns the microphone on. Flow field, the equalizer, and the stars call this on entry.
void environment_arm_listen();
// Samples the microphone when listening, and moves its clock forward by dt_ms.
void environment_hear(int dt_ms);
// True for the frame environment_hear caught a beat.
bool environment_beat_hit();
float environment_meter();
bool environment_meter_peak();
// Live accelerometer X and Y in g. False when the read fails.
bool environment_axes(float &x_g, float &y_g);
// Panel gravity in g. X and Y match the liquid cup. Z is out of the panel.
// Wakes the accelerometer on the first call. False when the read fails.
bool environment_gravity(float &x_g, float &y_g, float &z_g);
// 50 percent is a gain of one. 0 holds the view still.
float environment_imu_gain();
// percent is 0 to 100. 50 matches the tuned liquid response.
void environment_set_mic_sens(int percent);
void environment_set_imu_sens(int percent);
// Copies the latest listening bands, each 0 to 1. count is capped at 8.
void environment_bands(float *out, int count);
// The wireless display pico feeds the ear and the tilt from the IO pico.
// Later calls of environment_hear and environment_gravity use this sample.
// A beat stays latched until environment_hear consumes it.
void environment_apply_remote(float meter, const float *bands, int count, bool beat, float x_g, float y_g, float z_g, bool imu_ok);

void ramadan_start();
void ramadan_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);
void ramadan_turn(int steps);
void ramadan_yellow(bool held);
void ramadan_orange(bool held);
void ramadan_green();

void hearts_start();
void hearts_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);

void autumn_start();
void autumn_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);
void autumn_leaves(bool held);
void autumn_wheat(bool held);
void autumn_tree(bool held);

void solar_start();
void solar_ensure();
void solar_step(int dt_ms);
void solar_paint_wide(uint8_t *frame, uint32_t anim_ms);
void solar_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);
void solar_turn(int steps);
void solar_show_orrery();
bool solar_orrery_ready();
bool solar_on_orrery();
bool solar_touring();
void solar_tour_toggle();
void solar_tour_stop();
void solar_spin_tap();
void solar_spin_hold();
void solar_spin_release();

void campfire_start();
void campfire_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);
void campfire_spark_burst();
void campfire_shower(bool held);
void campfire_flare_press();
void campfire_flare_held(bool held);
void campfire_meteor();
void campfire_meteor_held(bool held);

void eq_start();
void eq_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);
void eq_turn(int steps);
void eq_zoom();
void eq_home();
bool eq_radial();

void lighthouse_start();
void lighthouse_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);
void lighthouse_spin(int steps);
void lighthouse_strike();
void lighthouse_rain_press();
void lighthouse_rain_held(bool held);

void ferris_start();
void ferris_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);
void ferris_spin(int steps);

void aurora_start();
void aurora_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);
void aurora_hue_tap();
void aurora_hue_spin(bool held);

void stars_start();
void stars_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);

void civ_start();
void civ_resume();
void civ_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);
void civ_green(uint32_t now_ms, int window_ms);
void civ_yellow();

void boids_start();
void boids_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);

void fireworks_start();
void fireworks_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);
void fireworks_launch(bool large);
void fireworks_shoot();
void fireworks_shoot_held(bool held);

void galaxy_start();
void galaxy_ensure();
void galaxy_step(int dt_ms);
void galaxy_arm_tip(float &x, float &y);
void galaxy_paint_at(uint8_t *frame, uint32_t anim_ms, float scale, float tip_x, float tip_y, float aim_x, float aim_y);
void galaxy_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);
void galaxy_spin(int steps);

void settings_start();
void settings_draw(uint8_t *frame, uint32_t anim_ms, int dt_ms);

// Boot intro. Red calls intro_skip. The saved pattern fades in while intro_fading is true.
void intro_start();
void intro_advance(int dt_ms);
void intro_paint(uint8_t *frame);
void intro_skip();
bool intro_active();
bool intro_fading();
float intro_gain();
