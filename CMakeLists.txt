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
  src/display/overlay.c
  src/display/face_bitmaps.c

  # Communication
  src/comm/comm_shell.c
)

if(CONFIG_SESAME_HTTP)
  target_sources(app PRIVATE src/comm/comm_http.c src/comm/http_util.c)

  # The controller page of the original, served unchanged.
  # Update it with tools/extract_web_ui.py.
  set(gen_dir ${ZEPHYR_BINARY_DIR}/include/generated)
  generate_inc_file_for_target(app src/comm/web/index.html ${gen_dir}/index.html.inc)

  # Section for the resources of the HTTP service "sesame_http".
  zephyr_linker_sources(SECTIONS src/comm/http_sections.ld)
  zephyr_linker_section(NAME http_resource_desc_sesame_http KVMA RAM_REGION GROUP RODATA_REGION)
endif()

# Battery monitor
target_sources_ifdef(CONFIG_SESAME_BATTERY app PRIVATE
  src/power/battery.c
  src/power/battery_level.c
)

# Network
target_sources_ifdef(CONFIG_SESAME_WIFI app PRIVATE src/net/wifi.c)
target_sources_ifdef(CONFIG_SESAME_WIFI_SIM app PRIVATE src/net/wifi_sim.c)
target_sources_ifdef(CONFIG_SESAME_PERSIST_WIFI app PRIVATE src/net/wifi_store.c)
target_sources_ifdef(CONFIG_SESAME_CAPTIVE_DNS app PRIVATE
  src/net/captive_dns.c
  src/net/dns_reply.c
)
