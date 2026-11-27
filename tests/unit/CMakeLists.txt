# SPDX-License-Identifier: Apache-2.0
#
# Tests of the pure functions: no threads, no channels, no hardware.

cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(sesame_unit)

set(APP ${CMAKE_CURRENT_SOURCE_DIR}/../..)

target_include_directories(app PRIVATE
  ${APP}/include
  ${APP}/src/comm
  ${APP}/src/net
  ${APP}/src/display
  ${APP}/src/power
)

target_sources(app PRIVATE
  src/test_http_util.c
  src/test_dns_reply.c
  src/test_overlay.c
  src/test_protocol.c
  src/test_battery_level.c

  ${APP}/src/comm/http_util.c
  ${APP}/src/net/dns_reply.c
  ${APP}/src/display/overlay.c
  ${APP}/src/protocol.c
  ${APP}/src/power/battery_level.c
)
