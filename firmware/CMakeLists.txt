# Ocellus - firmware of the Pico 2 (RP2350). Pico SDK 2.2.0.
#   export PICO_SDK_PATH=/path/to/pico-sdk
#   cmake -B build && cmake --build build -j4
#   -> build/ocellus_test.uf2 (main board alone) and build/ocellus.uf2 (complete device)
cmake_minimum_required(VERSION 3.13)
set(PICO_BOARD pico2 CACHE STRING "Target board")
include(pico_sdk_import.cmake)
project(ocellus C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

set(COMMON src/power.c src/extport.c src/battery.c src/cm5.c src/regs.c src/i2c_sens.c
    src/expander.c src/bq25798.c src/settings.c src/cli.c src/clock.c src/eventlog.c src/monitor.c src/usb_descriptors.c)
set(LIBS pico_stdlib pico_i2c_slave pico_flash pico_unique_id hardware_i2c hardware_adc hardware_uart
    hardware_flash hardware_watchdog hardware_resets tinyusb_device)

function(ocellus_target name)
    target_include_directories(${name} PRIVATE src)
    target_compile_definitions(${name} PRIVATE PICO_STACK_SIZE=0x1000 PICO_CORE1_STACK_SIZE=0x1000)
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wno-unused-parameter)
    pico_enable_stdio_usb(${name} 0)     # USB is handled directly (2 serial ports)
    pico_enable_stdio_uart(${name} 0)
    pico_add_extra_outputs(${name})
endfunction()

add_executable(ocellus_test src/main_test.c ${COMMON})
target_compile_definitions(ocellus_test PRIVATE OCELLUS_TEST_FW=1)
target_link_libraries(ocellus_test ${LIBS})
ocellus_target(ocellus_test)

add_executable(ocellus src/main.c src/ui.c src/screens.c src/kbd.c src/term.c src/snake.c src/render.c src/gfx.c src/lcd.c src/touch.c
    src/haptic.c src/leds.c src/cpu_link.c ${COMMON})
pico_generate_pio_header(ocellus ${CMAKE_CURRENT_LIST_DIR}/src/ws2812.pio)
target_link_libraries(ocellus ${LIBS} pico_multicore hardware_spi hardware_dma hardware_pwm hardware_pio)
ocellus_target(ocellus)
