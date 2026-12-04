cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.2.0)
set(toolchainVersion 14_2_Rel1)
set(picotoolVersion 2.2.0)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if(EXISTS ${picoVscode})
    include(${picoVscode})
endif()

set(PICO_BOARD pico2_w CACHE STRING "Board type")

include(${CMAKE_CURRENT_LIST_DIR}/../../pico_sdk_import.cmake)

project(remote-display C CXX ASM)

pico_sdk_init()

target_compile_definitions(bs2_default PRIVATE PICO_FLASH_SPI_CLKDIV=4)

set(MATRIX_DIR ${CMAKE_CURRENT_LIST_DIR}/../..)
set(HUB75_DIR ${MATRIX_DIR}/third_party/waveshare/src)
set(LINK_DIR ${CMAKE_CURRENT_LIST_DIR}/..)

add_executable(remote-display
    ${MATRIX_DIR}/main.cpp
    ${MATRIX_DIR}/panels.cpp
    remote_oled.cpp
    remote_link.cpp
    ${LINK_DIR}/nrf24.cpp
    ${MATRIX_DIR}/intro/intro.cpp
    ${MATRIX_DIR}/plasma/plasma.cpp
    ${MATRIX_DIR}/warp/warp.cpp
    ${MATRIX_DIR}/feedback/feedback.cpp
    ${MATRIX_DIR}/metaballs/metaballs.cpp
    ${MATRIX_DIR}/life/life.cpp
    ${MATRIX_DIR}/flow/flow.cpp
    ${MATRIX_DIR}/voronoi/voronoi.cpp
    ${MATRIX_DIR}/loop/loop.cpp
    ${MATRIX_DIR}/environment/environment.cpp
    ${MATRIX_DIR}/ramadan/ramadan.cpp
    ${MATRIX_DIR}/hearts/hearts.cpp
    ${MATRIX_DIR}/autumn/autumn.cpp
    ${MATRIX_DIR}/solar/solar.cpp
    ${MATRIX_DIR}/campfire/campfire.cpp
    ${MATRIX_DIR}/eq/eq.cpp
    ${MATRIX_DIR}/lighthouse/lighthouse.cpp
    ${MATRIX_DIR}/ferris/ferris.cpp
    ${MATRIX_DIR}/aurora/aurora.cpp
    ${MATRIX_DIR}/fireworks/fireworks.cpp
    ${MATRIX_DIR}/galaxy/galaxy.cpp
    ${MATRIX_DIR}/stars/stars.cpp
    ${MATRIX_DIR}/civ/civ.cpp
    ${MATRIX_DIR}/boids/boids.cpp
    ${MATRIX_DIR}/settings/settings.cpp
    ${HUB75_DIR}/hub75.cpp
    ${HUB75_DIR}/fm6126a.cpp
    ${HUB75_DIR}/rul6024.cpp
)

pico_set_program_name(remote-display "remote-display")
pico_set_program_version(remote-display "1.0")
set(PICO_PIO_VERSION 1)
pico_set_float_implementation(remote-display pico)

target_compile_definitions(remote-display PRIVATE
    REMOTE_MATRIX
    PICO_EMBED_XIP_SETUP=1
    USE_PICO_GRAPHICS=false
    MATRIX_PANEL_WIDTH=64
    MATRIX_PANEL_HEIGHT=64
    CHAIN_MODE=CHAIN_MODE_SERPENTINE
    CHAIN_COLS=1
    CHAIN_ROWS=1
    DATA_BASE_PIN=0
    DATA_N_PINS=6
    SWAP_RB_PINS=false
    ROWSEL_BASE_PIN=6
    ROWSEL_N_PINS=5
    PANEL_SCAN_DEPTH=32
    CLK_PIN=11
    STROBE_PIN=12
    OEN_PIN=13
    PANEL_TYPE=PANEL_GENERIC
    INVERTED_STB=false
    SM_CLOCKDIV_FACTOR=2.0f
    BITPLANES=8
    BALANCED_LIGHT_OUTPUT=true
    SEPARATE_CIE_CHANNELS=true
    CCM_RG_SHIFT=6
    CCM_GB_SHIFT=7
    BASE_LATCH_NS=120
    BASE_ADDR_NS=200
    BASE_OE_NS=60
    HUB75_MULTICORE=true
    FRAME_RATE=false
    HUB75
)

set_source_files_properties(${HUB75_DIR}/hub75.cpp PROPERTIES
    COMPILE_OPTIONS "-include${MATRIX_DIR}/hub75_compat.hpp"
)

pico_generate_pio_header(remote-display ${HUB75_DIR}/hub75.pio)

pico_enable_stdio_uart(remote-display 0)
pico_enable_stdio_usb(remote-display 1)

target_include_directories(remote-display PRIVATE
    ${MATRIX_DIR}
    ${HUB75_DIR}
    ${CMAKE_CURRENT_LIST_DIR}
    ${LINK_DIR}
)

target_link_libraries(remote-display
    pico_stdlib
    pico_multicore
    pico_flash
    hardware_pio
    hardware_dma
    hardware_clocks
    hardware_i2c
    hardware_adc
    hardware_spi
)

pico_add_extra_outputs(remote-display)
