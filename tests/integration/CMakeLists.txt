# SPDX-License-Identifier: Apache-2.0
#
# The real system, motion and display modules talking over the real
# channels. Only the servos are replaced by a recorder, and the tests take
# the place of the communication and network modules.

cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(sesame_integration)

set(APP ${CMAKE_CURRENT_SOURCE_DIR}/../..)

target_include_directories(app PRIVATE
  ${APP}/include
  ${APP}/src/motion
  src
)

target_sources(app PRIVATE
  src/fake_servo.c
  src/helpers.c
  src/test_1_info.c
  src/test_2_settings.c
  src/test_3_motion.c
  src/test_4_display.c
  src/test_5_battery.c

  ${APP}/src/channels.c
  ${APP}/src/protocol.c
  ${APP}/src/system/system.c
  ${APP}/src/motion/motion.c
  ${APP}/src/motion/poses.c
  ${APP}/src/display/display.c
  ${APP}/src/display/overlay.c
  ${APP}/src/display/face_bitmaps.c
)
