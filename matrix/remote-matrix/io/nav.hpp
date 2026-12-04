#pragma once

#include "link.hpp"

#include <cstdint>

struct NavResult {
    int forward_right;
    bool acted;
};

// left and right detents are already whole steps. Taps are new clicks since the previous call.
// Right detents that belong to the running pattern come back in forward_right.
NavResult nav_move(int left_detents, int right_detents, int left_taps, int right_taps, int blue_press, uint32_t now);

// The display's running pattern, intro flag, and the levels the settings screen copies.
// now is this pico's clock, so a quiet link can drop a stale intro.
void nav_learn(int pattern, bool intro, int enc, int dbl_ms, int mic, int imu, int contrast, uint32_t now);
void nav_note_panel(int brightness, int led_timer, int panels);
void nav_note_timer(int oled_timer, int mark);
void nav_note_marks(int lines, int circles, bool force);
void nav_note_motion(int slide, int turn_mrad, bool force);
void nav_note_quiet(bool mic_quiet);
bool nav_on_flow();
bool nav_on_cosmos();
void nav_hear(const uint8_t *bands);

// 255 while this pico is not asking for a different pattern.
uint8_t nav_command();
uint8_t nav_action();
void nav_action_sent();

// on is 1 while this pico is showing a setting. value is the number for that row.
void nav_setting(uint8_t &on, uint8_t &cursor, uint16_t &value);
bool nav_editor_levels(int &mic, int &minutes);

// Writes the title the top OLED should show now. The settings editor is drawn here.
void nav_paint(LinkLeft &left, LinkFace &face, uint32_t now);

// Control marks for the pattern this pico is running.
void nav_mark(LinkRight &right);
