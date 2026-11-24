# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(sesame)

target_include_directories(app PRIVATE include)

target_sources(app PRIVATE
  src/main.c
  src/channels.c
  src/protocol.c

  # System control
  src/system/system.c

  # Motion control
  src/motion/motion.c
  src/motion/servo.c
  src/motion/poses.c

  # Display
  src/display/display.c
  src/display/face_bitmaps.c

  # Communication
  src/comm/comm_shell.c
)
