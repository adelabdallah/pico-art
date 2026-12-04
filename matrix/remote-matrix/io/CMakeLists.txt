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

project(remote-io C CXX ASM)

pico_sdk_init()

set(LINK_DIR ${CMAKE_CURRENT_LIST_DIR}/..)

add_executable(remote-io
    main.cpp
    nav.cpp
    screen.cpp
    face.cpp
    ${LINK_DIR}/nrf24.cpp
)

pico_set_program_name(remote-io "remote-io")
pico_set_program_version(remote-io "1.0")

pico_enable_stdio_uart(remote-io 0)
pico_enable_stdio_usb(remote-io 1)

target_include_directories(remote-io PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
    ${LINK_DIR}
)

target_link_libraries(remote-io
    pico_stdlib
    hardware_spi
    hardware_i2c
    hardware_adc
)

pico_add_extra_outputs(remote-io)
