#pragma once

#include <cstddef>
#include <cstdint>

// 32 byte air packets. The IO pico sends LinkUp. The display pico answers
// with LinkLeft, LinkRight, and LinkFace, one kind on each acknowledgement.

constexpr int LINK_BYTES = 32;
constexpr uint8_t LINK_CHANNEL = 76;
constexpr uint8_t LINK_ADDR[5] = {'X', 'Y', 'L', 'O', '1'};

constexpr uint8_t LINK_UP = 1;
constexpr uint8_t LINK_LEFT = 2;
constexpr uint8_t LINK_RIGHT = 3;
constexpr uint8_t LINK_FACE = 4;
constexpr uint8_t LINK_EDIT_MARK = 0xA5;

constexpr uint8_t FACE_PATTERN = 0;
constexpr uint8_t FACE_LIQUID = 1;
constexpr uint8_t FACE_SETTING = 2;

constexpr uint8_t FACE_ICON_NONE = 0;
constexpr uint8_t FACE_ICON_SUN = 1;
constexpr uint8_t FACE_ICON_HOURGLASS = 2;
constexpr uint8_t FACE_ICON_AXES = 3;
constexpr uint8_t FACE_ICON_MIC = 4;
constexpr uint8_t FACE_ICON_KNOB = 5;

constexpr uint8_t LINK_RED = 0;
constexpr uint8_t LINK_ORANGE = 1;
constexpr uint8_t LINK_YELLOW = 2;
constexpr uint8_t LINK_GREEN = 3;
constexpr uint8_t LINK_BLUE = 4;
constexpr uint8_t LINK_RIGHT_CLICK = 5;
constexpr uint8_t LINK_LEFT_CLICK = 6;
// Latched by the IO pico while flow field is running. It stays set until green is pressed again.
constexpr uint8_t LINK_MIC_OFF = 7;

constexpr uint8_t ICON_NONE = 0;
constexpr uint8_t ICON_PAUSE = 1;
constexpr uint8_t ICON_MIRROR = 2;
constexpr uint8_t ICON_CIRCLE = 3;
constexpr uint8_t ICON_TURN = 4;
constexpr uint8_t ICON_HUE = 5;
constexpr uint8_t ICON_FLING = 6;
constexpr uint8_t ICON_NAV = 7;
constexpr uint8_t ICON_DENSITY = 8;
constexpr uint8_t ICON_LISTEN = 9;
constexpr uint8_t ICON_SPEED = 10;
constexpr uint8_t ICON_SWAP = 11;
constexpr uint8_t ICON_PHASE = 12;
constexpr uint8_t ICON_LIGHTS = 13;
constexpr uint8_t ICON_SHELL = 14;
constexpr uint8_t ICON_LEAVES = 15;
constexpr uint8_t ICON_RIVER = 16;
constexpr uint8_t ICON_TREE = 17;
constexpr uint8_t ICON_WORLDS = 18;
constexpr uint8_t ICON_FLIGHT = 19;
constexpr uint8_t ICON_TOUR = 20;
constexpr uint8_t ICON_SPIN = 21;
constexpr uint8_t ICON_SPARK = 22;
constexpr uint8_t ICON_FLARE = 23;
constexpr uint8_t ICON_METEOR = 24;
constexpr uint8_t ICON_RAIN = 25;
constexpr uint8_t ICON_BOLT = 26;
constexpr uint8_t ICON_SMALL = 27;
constexpr uint8_t ICON_LARGE = 28;
constexpr uint8_t ICON_STAR = 29;
constexpr uint8_t ICON_CURTAIN = 30;
constexpr uint8_t ICON_NIGHT = 31;
constexpr uint8_t ICON_MAP = 32;
constexpr uint8_t ICON_VALUE = 33;
constexpr uint8_t ICON_NEXT = 34;
constexpr uint8_t ICON_WAKE = 35;

// Field order keeps the three int16 values on an even offset.
struct LinkUp {
    uint8_t kind;
    uint8_t seq;
    // Buttons that are down in this packet. The display reads this level on every packet.
    uint8_t held;
    // Debounced press and release edges since the packet the IO finished sending.
    uint8_t pressed;
    uint8_t released;
    int8_t right_steps;
    int8_t left_steps;
    uint8_t imu_ok;
    int16_t ax_mg;
    int16_t ay_mg;
    int16_t az_mg;
    uint8_t mic;
    uint8_t beat;
    uint8_t bands[8];
    // Presses since the packet the IO finished sending. The display counts them once per new sequence.
    uint8_t right_clicks;
    uint8_t left_clicks;
    // pattern is NAV_KEEP when the display should keep the pattern it is running.
    // action is NAV_INTRO or NAV_RESET for one packet, otherwise 0.
    uint8_t pattern;
    uint8_t action;
    // setting_on is 1 while the IO pico is showing one setting. The value is little endian.
    uint8_t setting_on;
    uint8_t setting_cursor;
    uint8_t setting_lo;
    uint8_t setting_hi;
};

struct LinkLeft {
    uint8_t kind;
    uint8_t mic_sens;
    uint8_t imu_sens;
    uint8_t contrast;
    uint8_t enc_sens;
    uint8_t oled_min;
    uint8_t dbl_lo;
    uint8_t dbl_hi;
    uint8_t flash;
    uint8_t number;
    // 14 letters plus a terminator. The longest pattern name is "voronoi cells".
    char text[15];
    // The wave picture. slide is 0 at rest and 255 in a full fling. turn is little-endian milliradians.
    uint8_t slide;
    uint8_t turn_lo;
    uint8_t turn_hi;
    uint8_t lines;
    uint8_t circles;
    // pad[0] is the pattern the display is running. pad[1] bit 0 is the intro, bit 1 is the microphone off, and bit 2 is orange seen.
    uint8_t pad[2];
};

struct LinkRight {
    uint8_t kind;
    uint8_t icons[7];
    char action[20];
    uint8_t awake;
    uint8_t pad[3];
};

// Picture for the top OLED. The title, the flash, and the pattern number stay in LinkLeft.
// mode 0 is the wave picture, 1 is the microphone picture, 2 is a setting.
// turn_mrad is wrapped to half a turn either way. slide is 0 at rest and 255 in a full fling.
// extra is "MIC ON", "MIC OFF", or the setting value.
struct LinkFace {
    uint8_t kind;
    uint8_t mode;
    uint8_t lines;
    uint8_t circles;
    int16_t turn_mrad;
    uint8_t slide;
    uint8_t play;
    uint8_t icon;
    uint8_t bar;
    uint8_t bands[8];
    char extra[12];
    uint8_t pad[2];
};

static_assert(sizeof(LinkUp) == LINK_BYTES, "LinkUp is one nRF24 payload");
static_assert(sizeof(LinkLeft) == LINK_BYTES, "LinkLeft is one nRF24 payload");
static_assert(offsetof(LinkLeft, text) == 10, "title stays at 10");
static_assert(offsetof(LinkLeft, slide) == 25, "slide follows the title");
static_assert(offsetof(LinkLeft, lines) == 28, "mirror counts follow the turn");
static_assert(offsetof(LinkLeft, pad) == 30, "pattern index stays at 30");
static_assert(sizeof(LinkRight) == LINK_BYTES, "LinkRight is one nRF24 payload");
static_assert(sizeof(LinkFace) == LINK_BYTES, "LinkFace is one nRF24 payload");
static_assert(offsetof(LinkFace, turn_mrad) == 4, "turn_mrad stays aligned");
