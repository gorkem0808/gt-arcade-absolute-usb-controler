cmake_minimum_required(VERSION 3.13)

include(pico_sdk_import.cmake)

project(gt_arcade_absolute_usb_controler C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

set(TINYUSB_ROOT "${PICO_SDK_PATH}/lib/tinyusb")

message("PICO_SDK_PATH = ${PICO_SDK_PATH}")
message("TINYUSB_ROOT  = ${TINYUSB_ROOT}")

function(add_gt_arcade_target target player_id)
    add_executable(${target}
        src/main.c
        src/usb_descriptors.c
        src/lcd_i2c.c
    )

    target_compile_definitions(${target} PRIVATE
        PLAYER_ID=${player_id}
    )

    target_include_directories(${target} PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/src
        ${TINYUSB_ROOT}/src
        ${TINYUSB_ROOT}/hw
        ${TINYUSB_ROOT}/hw/bsp
    )

    target_link_libraries(${target}
        pico_stdlib
        hardware_adc
        hardware_i2c
        hardware_flash
        tinyusb_device
        tinyusb_board
    )

    pico_enable_stdio_usb(${target} 0)
    pico_enable_stdio_uart(${target} 0)
    pico_add_extra_outputs(${target})
endfunction()

add_gt_arcade_target(gt_arcade_absolute_usb_controler_p1 1)
add_gt_arcade_target(gt_arcade_absolute_usb_controler_p2 2)
