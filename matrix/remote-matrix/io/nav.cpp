#include "nav.hpp"

#include "pattern_icons.hpp"
#include "pattern_names.hpp"

#include <cstdio>
#include <cstring>

namespace {

constexpr int ENC_DEFAULT = 1;
constexpr int DBL_DEFAULT = 400;
constexpr int HOLD_MS = 280;
// A left packet refreshes the intro. After this quiet gap the title and the knob leave it.
constexpr int INTRO_LINK_MS = 1000;

struct Click {
    bool wait;
    uint32_t at;
};

bool learned = false;
bool intro = false;
uint32_t intro_ms = 0;
int committed = 0;
int preview = 0;
int command = -1;
int return_pattern = -1;
int enc_sens = ENC_DEFAULT;
int dbl_ms = DBL_DEFAULT;
int left_rest = 0;
int right_rest = 0;
bool browsing = false;
bool reset_confirm = false;
bool intro_hold = false;
bool select_moved = false;
uint32_t hold_until = 0;
uint8_t action = 0;
Click left_click = {};
int parked_right = 0;
int armed_command = -2;
uint32_t command_at = 0;

int wrap_slot(int stop) {
    stop %= NAV_LIST_COUNT;
    if (stop < 0) {
        stop += NAV_LIST_COUNT;
    }
    return stop;
}

int scale(int &rest, int detents) {
    rest += detents;
    int sens = enc_sens;
    if (sens < 1) {
        sens = 1;
    }
    int steps;
    if (rest >= 0) {
        steps = rest / sens;
    } else {
        steps = -((-rest) / sens);
    }
    rest -= steps * sens;
    return steps;
}

void choose(int index, bool keep_return) {
    if (index < 0 || index >= PATTERN_NAME_COUNT) {
        return;
    }
    committed = index;
    command = index;
    if (!keep_return) {
        return_pattern = -1;
    }
}

void toggle_settings() {
    intro_hold = false;
    browsing = false;
    reset_confirm = false;
    if (committed == PATTERN_SETTINGS) {
        int back = return_pattern;
        return_pattern = -1;
        if (back >= 0 && back < PATTERN_SETTINGS) {
            choose(back, true);
        }
        return;
    }
    int from = committed;
    choose(PATTERN_SETTINGS, true);
    return_pattern = from;
}

void open_list() {
    browsing = true;
    reset_confirm = false;
    preview = committed;
    select_moved = false;
}

bool scroll(int detents, int &rest, uint32_t now) {
    int steps = scale(rest, detents);
    if (steps == 0) {
        return false;
    }
    intro_hold = false;
    if (!browsing) {
        open_list();
    }
    reset_confirm = false;
    preview = wrap_slot(preview + steps);
    select_moved = true;
    hold_until = now + HOLD_MS;
    return true;
}

enum class ClickResult {
    None,
    Settings,
    OpenList,
    Confirm,
};

// One click arms the list. A click on that list commits the name. A second click in the arming window opens settings.
ClickResult service_left(int taps, uint32_t now) {
    bool in_window = left_click.wait && (int32_t)(now - left_click.at) <= dbl_ms;
    if (taps >= 1 && !browsing && (in_window || taps >= 2)) {
        left_click.wait = false;
        return ClickResult::Settings;
    }
    bool opened = false;
    if (left_click.wait && !in_window && !browsing) {
        left_click.wait = false;
        opened = true;
    }
    if (opened) {
        return ClickResult::OpenList;
    }
    if (taps >= 1 && browsing) {
        left_click.wait = false;
        return ClickResult::Confirm;
    }
    if (taps >= 1) {
        left_click.wait = true;
        left_click.at = now;
    }
    return ClickResult::None;
}

void confirm_choice() {
    if (reset_confirm) {
        intro_hold = false;
        reset_confirm = false;
        browsing = false;
        select_moved = false;
        preview = committed;
        command = -1;
        action = NAV_RESET;
        return;
    }
    if (preview == NAV_INTRO_SLOT) {
        browsing = false;
        command = -1;
        action = NAV_INTRO;
        intro_hold = true;
        return;
    }
    intro_hold = false;
    if (preview == NAV_RESET_SLOT) {
        reset_confirm = true;
        return;
    }
    browsing = false;
    if (preview >= 0 && preview < PATTERN_NAME_COUNT && preview != committed) {
        choose(preview, false);
    }
}

void copy_title(LinkLeft &left, const char *name, bool flash_on, int number) {
    int i = 0;
    if (name != nullptr) {
        for (; name[i] != '\0' && i + 1 < (int)sizeof left.text; ++i) {
            char letter = name[i];
            if (letter >= 'a' && letter <= 'z') {
                letter = (char)(letter - 'a' + 'A');
            }
            left.text[i] = letter;
        }
    }
    left.text[i] = '\0';
    left.flash = flash_on ? 1 : 0;
    if (number < 1 || number > 99) {
        left.number = 0;
    } else {
        left.number = (uint8_t)number;
    }
}

constexpr int SETTING_ROWS = 9;
constexpr int BRIGHT_STEP = 5;
constexpr int LED_CHOICES[] = {1, 2, 5, 10, 15, 30, 60, 0};
constexpr int OLED_CHOICES[] = {1, 2, 5, 10, 15, 30, 60};
constexpr int ENC_CHOICES[] = {1, 2, 4, 8};
constexpr int PANEL_CHOICES[] = {1, 2, 4};

struct EditRow {
    const char *label;
    uint8_t icon;
};

constexpr EditRow EDIT_ROWS[SETTING_ROWS] = {
    {"BRIGHT:", FACE_ICON_SUN},
    {"OLED:", FACE_ICON_SUN},
    {"MIC SENS:", FACE_ICON_MIC},
    {"IMU SENS:", FACE_ICON_AXES},
    {"ENC SENS:", FACE_ICON_KNOB},
    {"DBL CLICK:", FACE_ICON_KNOB},
    {"LED TIMER:", FACE_ICON_HOURGLASS},
    {"OLED TIMER:", FACE_ICON_HOURGLASS},
    {"PANELS:", FACE_ICON_AXES},
};

int edit_cursor = 0;
int edit_bright = 55;
int edit_oled = 100;
int edit_mic = 50;
int edit_imu = 50;
int edit_enc = 1;
int edit_dbl = 400;
int edit_led = 7;
int edit_oled_timer = 1;
int edit_panels = 4;
int echo_bright = -1;
int echo_oled = -1;
int echo_mic = -1;
int echo_imu = -1;
int echo_enc = -1;
int echo_dbl = -1;
int echo_led = -1;
int echo_oled_timer = -1;
int echo_panels = -1;
bool got_left = false;
bool got_right = false;
bool got_timer = false;
bool edit_dirty = false;
bool edit_touched = false;
int pending_cursor = 0;
int pending_steps = 0;
int mark_lines = 0;
int mark_circles = 0;
int motion_slide = 0;
int motion_turn = 0;
bool mic_quiet = false;
uint8_t heard_bands[8] = {};
char band_seen[20] = "";
char band_hold[20] = "";
int band_pattern = -1;

bool percent_ok(int value, int lo) {
    return value >= lo && value <= 100 && value % BRIGHT_STEP == 0;
}

bool list_visible() {
    return browsing && (select_moved || committed != PATTERN_SETTINGS);
}

bool editor_visible() {
    return !reset_confirm && committed == PATTERN_SETTINGS && !list_visible();
}

void release_stale_intro(uint32_t now) {
    if (!intro || intro_ms == 0) {
        return;
    }
    if ((int32_t)(now - intro_ms) >= INTRO_LINK_MS) {
        intro = false;
    }
}

// The boot title stays up until a pattern arrives, and while the display intro is still live.
// A list, a setting, or a confirmed name takes the screen at once.
bool splash() {
    if (browsing || reset_confirm || command >= 0) {
        return false;
    }
    return intro_hold || intro || !learned;
}

bool edit_trusted() {
    return got_left && got_right && got_timer;
}

int choice_index(const int *choices, int count, int value) {
    for (int i = 0; i < count; ++i) {
        if (choices[i] == value) {
            return i;
        }
    }
    return 0;
}

void try_clean() {
    if (!edit_dirty || !edit_trusted()) {
        return;
    }
    if (echo_bright == edit_bright && echo_oled == edit_oled && echo_mic == edit_mic && echo_imu == edit_imu && echo_enc == edit_enc && echo_dbl == edit_dbl && echo_led == edit_led && echo_oled_timer == edit_oled_timer && echo_panels == edit_panels) {
        edit_dirty = false;
    }
}

int edit_value(int row) {
    if (row == 0) {
        return edit_bright;
    }
    if (row == 1) {
        return edit_oled;
    }
    if (row == 2) {
        return edit_mic;
    }
    if (row == 3) {
        return edit_imu;
    }
    if (row == 4) {
        return edit_enc;
    }
    if (row == 5) {
        return edit_dbl;
    }
    if (row == 6) {
        return edit_led;
    }
    if (row == 7) {
        return edit_oled_timer;
    }
    return edit_panels;
}

void move_cursor(int steps) {
    if (steps == 0) {
        return;
    }
    int next = edit_cursor + steps;
    next %= SETTING_ROWS;
    if (next < 0) {
        next += SETTING_ROWS;
    }
    if (next != edit_cursor) {
        edit_cursor = next;
        edit_touched = true;
    }
}

void nudge_row(int direction) {
    if (direction == 0) {
        return;
    }
    int way = direction > 0 ? 1 : -1;
    int count = direction > 0 ? direction : -direction;
    for (int n = 0; n < count; ++n) {
        if (edit_cursor == 0) {
            int next = edit_bright + way * BRIGHT_STEP;
            if (next < 0 || next > 100) {
                break;
            }
            edit_bright = next;
        } else if (edit_cursor == 1) {
            int next = edit_oled + way * BRIGHT_STEP;
            if (next < 5 || next > 100) {
                break;
            }
            edit_oled = next;
        } else if (edit_cursor == 2) {
            int next = edit_mic + way * BRIGHT_STEP;
            if (next < 0 || next > 100) {
                break;
            }
            edit_mic = next;
        } else if (edit_cursor == 3) {
            int next = edit_imu + way * BRIGHT_STEP;
            if (next < 0 || next > 100) {
                break;
            }
            edit_imu = next;
        } else if (edit_cursor == 4) {
            int index = choice_index(ENC_CHOICES, 4, edit_enc);
            int next = index + way;
            if (next < 0 || next >= 4) {
                break;
            }
            edit_enc = ENC_CHOICES[next];
            enc_sens = edit_enc;
        } else if (edit_cursor == 5) {
            int next = edit_dbl + way * 50;
            if (next < 200 || next > 800) {
                break;
            }
            edit_dbl = next;
            dbl_ms = edit_dbl;
        } else if (edit_cursor == 6) {
            int next = edit_led + way;
            if (next < 0 || next >= 8) {
                break;
            }
            edit_led = next;
        } else if (edit_cursor == 7) {
            int next = edit_oled_timer + way;
            if (next < 0 || next >= 7) {
                break;
            }
            edit_oled_timer = next;
        } else {
            int index = choice_index(PANEL_CHOICES, 3, edit_panels);
            int next = index + way;
            if (next < 0 || next >= 3) {
                break;
            }
            edit_panels = PANEL_CHOICES[next];
        }
        edit_touched = true;
        edit_dirty = true;
    }
}

void flush_pending() {
    if (!edit_trusted()) {
        return;
    }
    if (pending_cursor != 0) {
        move_cursor(pending_cursor);
        pending_cursor = 0;
    }
    if (pending_steps != 0) {
        nudge_row(pending_steps);
        pending_steps = 0;
    }
}

void remember_levels(int mic, int imu, int contrast, int enc, int dbl) {
    bool enc_ok = enc == 1 || enc == 2 || enc == 4 || enc == 8;
    bool dbl_ok = dbl >= 200 && dbl <= 800 && (dbl - 200) % 50 == 0;
    bool mic_ok = percent_ok(mic, 0);
    bool imu_ok = percent_ok(imu, 0);
    bool oled_ok = percent_ok(contrast, 5);
    if (!edit_dirty) {
        if (enc_ok) {
            edit_enc = enc;
            enc_sens = enc;
            echo_enc = enc;
        }
        if (dbl_ok) {
            edit_dbl = dbl;
            dbl_ms = dbl;
            echo_dbl = dbl;
        }
        if (mic_ok) {
            edit_mic = mic;
            echo_mic = mic;
        }
        if (imu_ok) {
            edit_imu = imu;
            echo_imu = imu;
        }
        if (oled_ok) {
            edit_oled = contrast;
            echo_oled = contrast;
        }
    } else {
        if (enc_ok) {
            echo_enc = enc;
        }
        if (dbl_ok) {
            echo_dbl = dbl;
        }
        if (mic_ok) {
            echo_mic = mic;
        }
        if (imu_ok) {
            echo_imu = imu;
        }
        if (oled_ok) {
            echo_oled = contrast;
        }
    }
    if (enc_ok && dbl_ok && mic_ok && imu_ok && oled_ok) {
        got_left = true;
    }
    try_clean();
    flush_pending();
}

void remember_panel(int bright, int led, int panels) {
    bool ok = percent_ok(bright, 0) && led >= 0 && led < 8 && (panels == 1 || panels == 2 || panels == 4);
    if (!ok) {
        return;
    }
    echo_bright = bright;
    echo_led = led;
    echo_panels = panels;
    got_right = true;
    if (!edit_dirty) {
        edit_bright = bright;
        edit_led = led;
        edit_panels = panels;
    }
    try_clean();
    flush_pending();
}

void remember_timer(int timer, int mark) {
    if (mark != LINK_EDIT_MARK || timer < 0 || timer >= 7) {
        return;
    }
    echo_oled_timer = timer;
    got_timer = true;
    if (!edit_dirty) {
        edit_oled_timer = timer;
    }
    try_clean();
    flush_pending();
}

void copy_extra(char *dst, int size, const char *src) {
    int i = 0;
    if (src != nullptr) {
        for (; src[i] != '\0' && i + 1 < size; ++i) {
            dst[i] = src[i];
        }
    }
    dst[i] = '\0';
}

void paint_editor(LinkLeft &left, LinkFace &face) {
    int row = edit_cursor;
    if (row < 0 || row >= SETTING_ROWS) {
        row = 0;
    }
    copy_title(left, EDIT_ROWS[row].label, false, 0);
    char value[12];
    float bar = 0.0f;
    int shown = edit_value(row);
    if (row <= 3) {
        std::snprintf(value, sizeof value, "%d%%", shown);
        bar = shown / 100.0f;
    } else if (row == 4) {
        std::snprintf(value, sizeof value, "%d", shown);
        bar = (choice_index(ENC_CHOICES, 4, shown) + 1) / 4.0f;
    } else if (row == 5) {
        std::snprintf(value, sizeof value, "%dms", shown);
        int choice = (shown - 200) / 50;
        bar = (choice + 1) / 13.0f;
    } else if (row == 6) {
        int minutes = LED_CHOICES[shown];
        if (minutes <= 0) {
            std::snprintf(value, sizeof value, "~");
        } else {
            std::snprintf(value, sizeof value, "%dm", minutes);
        }
        bar = (shown + 1) / 8.0f;
    } else if (row == 7) {
        std::snprintf(value, sizeof value, "%dm", OLED_CHOICES[shown]);
        bar = (shown + 1) / 7.0f;
    } else {
        std::snprintf(value, sizeof value, "%d", shown);
        bar = (choice_index(PANEL_CHOICES, 3, shown) + 1) / 3.0f;
    }
    if (bar < 0.0f) {
        bar = 0.0f;
    } else if (bar > 1.0f) {
        bar = 1.0f;
    }
    face.kind = LINK_FACE;
    face.mode = FACE_SETTING;
    face.icon = EDIT_ROWS[row].icon;
    face.bar = (uint8_t)(bar * 255.0f + 0.5f);
    copy_extra(face.extra, (int)sizeof face.extra, value);
    if (!edit_trusted()) {
        return;
    }
    left.contrast = (uint8_t)edit_oled;
    int minutes = OLED_CHOICES[edit_oled_timer];
    if (minutes >= 1 && minutes <= 60) {
        left.oled_min = (uint8_t)minutes;
    }
}

}  // namespace

NavResult nav_move(int left_detents, int right_detents, int left_taps, int right_taps, int blue_press, uint32_t now) {
    NavResult result = {};
    edit_touched = false;
    release_stale_intro(now);
    bool was_splash = splash();
    bool before_browsing = browsing;
    int before_committed = committed;
    bool before_reset = reset_confirm;
    int before_preview = preview;
    ClickResult left_result = service_left(left_taps, now);
    bool settings = left_result == ClickResult::Settings;
    bool confirm = left_result == ClickResult::Confirm;
    bool open = left_result == ClickResult::OpenList;
    if (settings || confirm) {
        left_detents = 0;
        left_click = {};
        if (settings) {
            toggle_settings();
        } else {
            confirm_choice();
        }
    } else if (open) {
        open_list();
    }

    if (left_detents != 0 && (browsing || left_click.wait) && scroll(left_detents, left_rest, now)) {
        left_click.wait = false;
    }
    bool editor = editor_visible();
    // Blue and the right knob edit the open setting on this screen, before the display's levels arrive.
    if (editor && blue_press != 0) {
        move_cursor(1);
    }
    // The right knob edits the running pattern. The list stays on the left knob.
    if (editor && right_detents != 0) {
        int steps = scale(right_rest, right_detents);
        if (steps != 0) {
            nudge_row(steps);
        }
    } else if (!editor) {
        result.forward_right = right_detents;
    }
    // The right knob waits briefly so a turn during the change reaches the new pattern.
    // After that it runs, so a pattern encoder such as the equalizer swap is not held shut.
    if (command != armed_command) {
        armed_command = command;
        command_at = now;
    }
    bool hold_right = !editor && command >= 0 && (int32_t)(now - command_at) < 400;
    if (editor) {
        parked_right = 0;
    } else if (hold_right) {
        parked_right += result.forward_right;
        if (parked_right > 32) {
            parked_right = 32;
        } else if (parked_right < -32) {
            parked_right = -32;
        }
        result.forward_right = 0;
    } else if (parked_right != 0) {
        result.forward_right += parked_right;
        parked_right = 0;
    }
    bool moved_nav = before_browsing != browsing || before_committed != committed || before_reset != reset_confirm || before_preview != preview;
    if (was_splash && moved_nav && action == 0) {
        action = NAV_SKIP;
    }
    result.acted = moved_nav || left_detents != 0 || right_taps != 0 || left_taps != 0 || blue_press != 0 || edit_touched;
    return result;
}

void nav_learn(int pattern, bool intro_on, int enc, int dbl, int mic, int imu, int contrast, uint32_t now) {
    remember_levels(mic, imu, contrast, enc, dbl);
    if (intro_on) {
        intro_hold = false;
        intro = true;
        intro_ms = now;
    } else {
        intro = false;
    }
    if (pattern < 0 || pattern >= PATTERN_NAME_COUNT) {
        return;
    }
    if (!learned && command < 0 && !reset_confirm && (!browsing || !select_moved)) {
        committed = pattern;
        preview = pattern;
    }
    learned = true;
    if (command >= 0 && pattern == command) {
        command = -1;
        return;
    }
    // Orange flies between these two. The display lands on the other one, and this knob stops asking for the old name.
    bool from_galaxy = command >= 0 && command < PATTERN_NAME_COUNT && std::strcmp(PATTERN_NAMES[command], "galaxy") == 0;
    bool from_solar = command >= 0 && command < PATTERN_NAME_COUNT && std::strcmp(PATTERN_NAMES[command], "solar") == 0;
    bool to_galaxy = pattern >= 0 && pattern < PATTERN_NAME_COUNT && std::strcmp(PATTERN_NAMES[pattern], "galaxy") == 0;
    bool to_solar = pattern >= 0 && pattern < PATTERN_NAME_COUNT && std::strcmp(PATTERN_NAMES[pattern], "solar") == 0;
    if (command == committed && !browsing && !reset_confirm && ((from_galaxy && to_solar) || (from_solar && to_galaxy))) {
        command = -1;
        committed = pattern;
        return_pattern = -1;
        preview = pattern;
        return;
    }
    if (command < 0 && pattern != committed) {
        committed = pattern;
        return_pattern = -1;
        if (!browsing) {
            preview = pattern;
        }
    }
}

uint8_t nav_command() {
    if (command < 0 || command > 255) {
        return NAV_KEEP;
    }
    return (uint8_t)command;
}

uint8_t nav_action() {
    return action;
}

void nav_action_sent() {
    action = 0;
}

void nav_note_panel(int brightness, int led_timer, int panels) {
    remember_panel(brightness, led_timer, panels);
}

void nav_note_timer(int oled_timer, int mark) {
    remember_timer(oled_timer, mark);
}

int line_wait = 0;
int circle_wait = 0;
int slide_wait = 0;
int turn_wait = 0;

// One empty packet is a missed tail. A real clear arrives again on the next picture.
void keep_or_drop(int &held, int next, int &wait, bool force) {
    if (force || next != 0 || held == next) {
        wait = 0;
        held = next;
        return;
    }
    wait += 1;
    if (wait >= 2) {
        wait = 0;
        held = next;
    }
}

void nav_note_marks(int lines, int circles, bool force) {
    if (lines < 0) {
        lines = 0;
    } else if (lines > 5) {
        lines = 5;
    }
    if (circles < 0) {
        circles = 0;
    } else if (circles > 7) {
        circles = 7;
    }
    keep_or_drop(mark_lines, lines, line_wait, force);
    keep_or_drop(mark_circles, circles, circle_wait, force);
}

void nav_note_motion(int slide, int turn_mrad, bool force) {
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
    keep_or_drop(motion_slide, slide, slide_wait, force);
    keep_or_drop(motion_turn, turn_mrad, turn_wait, force);
}

void nav_note_quiet(bool quiet) {
    mic_quiet = quiet;
}

bool nav_on_flow() {
    return committed >= 0 && committed < PATTERN_NAME_COUNT && std::strcmp(PATTERN_NAMES[committed], "flow field") == 0;
}

bool nav_on_cosmos() {
    if (committed < 0 || committed >= PATTERN_NAME_COUNT) {
        return false;
    }
    const char *name = PATTERN_NAMES[committed];
    return std::strcmp(name, "solar") == 0 || std::strcmp(name, "galaxy") == 0;
}

void nav_hear(const uint8_t *bands) {
    for (int i = 0; i < 8; ++i) {
        heard_bands[i] = bands != nullptr ? bands[i] : 0;
    }
}

void nav_setting(uint8_t &on, uint8_t &cursor, uint16_t &value) {
    // A turn sends at once. A cursor move waits for the display's levels so it does not replace them with the defaults.
    if (!editor_visible() || (!edit_trusted() && !edit_dirty)) {
        on = 0;
        cursor = 0;
        value = 0;
        return;
    }
    on = 1;
    cursor = (uint8_t)edit_cursor;
    int raw = edit_value(edit_cursor);
    if (raw < 0) {
        raw = 0;
    }
    value = (uint16_t)raw;
}

bool nav_editor_levels(int &mic, int &minutes) {
    if (!editor_visible() || !edit_trusted()) {
        return false;
    }
    mic = edit_mic;
    int index = edit_oled_timer;
    if (index < 0 || index >= 7) {
        index = 1;
    }
    minutes = OLED_CHOICES[index];
    return true;
}

void copy_band(char *dst, int size, const char *src, bool upper) {
    int i = 0;
    if (src != nullptr) {
        for (; src[i] != '\0' && i + 1 < size; ++i) {
            char letter = src[i];
            if (upper && letter >= 'a' && letter <= 'z') {
                letter = (char)(letter - 'a' + 'A');
            }
            dst[i] = letter;
        }
    }
    dst[i] = '\0';
}

void settle_picture(LinkFace &face, int shown) {
    bool flow = shown >= 0 && shown < PATTERN_NAME_COUNT && std::strcmp(PATTERN_NAMES[shown], "flow field") == 0;
    if (face.mode == FACE_SETTING && !editor_visible()) {
        face.mode = FACE_PATTERN;
    }
    if (editor_visible()) {
        return;
    }
    // The microphone picture belongs to flow field. The samples are local, so the bars do not wait for the display.
    if (flow) {
        face.mode = FACE_LIQUID;
        copy_extra(face.extra, (int)sizeof face.extra, mic_quiet ? "MIC OFF" : "MIC ON");
        for (int i = 0; i < 8; ++i) {
            face.bands[i] = mic_quiet ? 0 : heard_bands[i];
        }
        return;
    }
    if (face.mode == FACE_LIQUID) {
        face.mode = FACE_PATTERN;
    }
    face.lines = (uint8_t)mark_lines;
    face.circles = (uint8_t)mark_circles;
    face.slide = (uint8_t)motion_slide;
    face.turn_mrad = (int16_t)motion_turn;
}

void nav_paint(LinkLeft &left, LinkFace &face, uint32_t now) {
    release_stale_intro(now);
    int pictured = committed;
    if (list_visible()) {
        pictured = preview >= 0 && preview < PATTERN_NAME_COUNT ? preview : -1;
    }
    settle_picture(face, pictured);
    if (splash()) {
        if (face.mode == FACE_SETTING) {
            face.mode = FACE_PATTERN;
        }
        copy_title(left, "xyloscope", false, 0);
        return;
    }
    if (editor_visible()) {
        paint_editor(left, face);
        return;
    }
    bool showing_list = list_visible();
    const char *name = "plasma";
    int number = 0;
    int shown = committed;
    if (reset_confirm) {
        name = "ARE YOU SURE?";
    } else if (showing_list && preview == NAV_INTRO_SLOT) {
        name = "intro";
    } else if (showing_list && preview == NAV_RESET_SLOT) {
        name = "RESET?";
    } else {
        if (showing_list) {
            shown = preview;
        }
        if (shown >= 0 && shown < PATTERN_NAME_COUNT) {
            name = PATTERN_NAMES[shown];
            if (shown != PATTERN_SETTINGS) {
                number = shown + 1;
            }
        }
    }
    bool flash_on = showing_list || reset_confirm;
    if (flash_on && (int32_t)(now - hold_until) < 0) {
        flash_on = false;
    }
    copy_title(left, name, flash_on, number);
}

void nav_mark(LinkRight &right) {
    if (!learned && command < 0) {
        return;
    }
    int shown = committed;
    if (shown < 0 || shown >= PATTERN_NAME_COUNT) {
        shown = 0;
    }
    fill_icons(PATTERN_NAMES[shown], right.icons);
    // The yellow band follows the pattern. A new control name replaces it until the pattern changes.
    // The name already on the radio is the previous pattern's action, so it is not a new one.
    if (shown != band_pattern) {
        band_pattern = shown;
        band_hold[0] = '\0';
        copy_band(band_seen, (int)sizeof band_seen, right.action, false);
    } else if (right.action[0] != '\0' && std::strcmp(right.action, band_seen) != 0) {
        copy_band(band_hold, (int)sizeof band_hold, right.action, false);
        copy_band(band_seen, (int)sizeof band_seen, right.action, false);
    }
    if (band_hold[0] != '\0') {
        copy_band(right.action, (int)sizeof right.action, band_hold, false);
    } else if (shown >= 0 && shown < PATTERN_NAME_COUNT) {
        copy_band(right.action, (int)sizeof right.action, PATTERN_NAMES[shown], true);
    }
}
