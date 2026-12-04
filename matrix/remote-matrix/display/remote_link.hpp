#pragma once

#include <cstdint>

// Display side of the radio. main.cpp calls these when REMOTE_MATRIX is set.
// Button gpio numbers are the single-pico ids. The air packet carries them by role.

void remote_begin();
void remote_poll();
void remote_publish(const char *pattern, int mic, int imu, int contrast, int enc, int dbl_ms, int oled_min, int pattern_index, bool intro_on, int brightness, int led_timer, int panels, int oled_timer, int mirror_lines, int mirror_circles, int slide, int turn_mrad, bool mic_quiet);
void remote_action(const char *name);
bool remote_held(int gpio);
bool remote_right_click();
bool remote_left_click();
int remote_take_right();
int remote_take_left();
int remote_take_right_clicks();
int remote_take_left_clicks();
bool remote_take_button_press(int gpio);
bool remote_take_orange_flight();
bool remote_take_button_release(int gpio);
int remote_nav_pattern();
uint8_t remote_take_nav_action();
bool remote_setting(int *cursor, int *value);
bool remote_mic_off();
