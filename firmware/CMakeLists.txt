# S-Pen Phantom — Zephyr RTOS / nRF Connect SDK v3.3+ CMakeLists
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(spen_phantom VERSION 1.0.0 LANGUAGES C)

target_sources(app PRIVATE
    src/main.c
    src/ble_multi_adv.c
    src/hid_air_actions.c
    src/gatt_vendor.c
    src/imu_lsm6dsv16x.c
    src/gesture_engine.c
    src/buzzer_led.c
    src/power_adc.c
)

target_include_directories(app PRIVATE
    include
)
