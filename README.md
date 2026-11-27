# Sesame on Zephyr

[![CI](https://github.com/schuele-embedded/sesame-zephyr/actions/workflows/ci.yml/badge.svg)](https://github.com/schuele-embedded/sesame-zephyr/actions/workflows/ci.yml)

Port of the [Sesame robot firmware](https://github.com/dorianborian/sesame-robot) from Arduino
to Zephyr, split into independent modules that talk to each other only via zbus.

To the outside the robot behaves like the original: same Wi-Fi network, same web page, same
HTTP interface, same serial commands. The web page, the
[companion app](https://github.com/dorianborian/sesame-companion-app) and scripts written for
the original work unchanged. See [Compatibility](#compatibility-with-the-original).

## Architecture

```
Communication ──input_chan──▶ System ──motion_cmd_chan──▶ Motion control
 (shell, HTTP)  │               │                             │
                │               ├──face_chan──▶ Display ◀─────┘ face_chan
                │               ├──info_text_chan, overlay_chan──▶ Display
                │               └──settings_chan  (everyone reads)
                └─wifi_cmd_chan──▶ Network ──net_state_chan, wifi_scan_chan──▶ everyone
Motion control ──motion_state_chan──▶ everyone
Display ──face_state_chan──▶ everyone
Battery monitor ──battery_chan──▶ everyone
```

| Module | Folder | Thread | Purpose |
|---|---|---|---|
| System control | `src/system` | Prio 6 | Accepts all input, dispatches it, manages settings, decides when the network info is shown |
| Motion control | `src/motion` | Prio 5 | Servos and movement sequences |
| Display | `src/display` | Prio 7 | Faces, animations, blinking when idle, scrolling text |
| Communication | `src/comm` | – | Shell commands and HTTP server |
| Network | `src/net` | Prio 8 | Wi-Fi access point and station (simulated on the PC), scans, captive portal DNS |
| Battery monitor | `src/power` | Prio 9 | Battery voltage and level, on boards with a voltage divider |

Rules that keep the modules separate:

- Modules do not include each other. Only `include/sesame/protocol.h` (message types) and
  `include/sesame/channels.h` (channels) are shared.
- Each module registers itself as an observer with `ZBUS_CHAN_ADD_OBS`. `src/channels.c`
  does not know any module.
- Communication modules write robot commands only to `input_chan` and network requests only
  to `wifi_cmd_chan`. Everything they report is read from the state channels.
- Only the system writes `motion_cmd_chan`, `settings_chan`, `info_text_chan` and
  `overlay_chan`. Only the network module writes `net_state_chan` and `wifi_scan_chan`,
  only the battery monitor writes `battery_chan`.
- Validators on `input_chan`, `settings_chan` and `wifi_cmd_chan` reject invalid messages
  (`-ENOMSG`) before they reach an observer.
- All threads use message subscribers, so no command gets lost.
- zbus copies every published message into a buffer of fixed size. `src/channels.c` checks
  at build time that every message type fits (`CONFIG_ZBUS_MSG_SUBSCRIBER_NET_BUF_STATIC_DATA_SIZE`).

### Motion control

`src/motion/poses.c` contains all 19 movements from `movement-sequences.h` with unchanged
angles. Only the helper functions are replaced (`src/motion/pose_api.h`):

| Arduino | Zephyr |
|---|---|
| `setServoAngle()` | `pose_servo()` |
| `delayWithFace()` | `pose_sleep()` |
| `pressingCheck(cmd, frameDelay)` | `pose_step()` |
| `while (currentCommand == cmd)` | `while (pose_active())` |
| `setFaceWithMode()` | `pose_face()` |
| `enterIdle()` | `pose_idle()` |

Instead of servicing the web server and animation in the middle of `delay()`, the motion
thread waits on its zbus mailbox with a timeout. `pose_step()` returns early as soon as a
different command arrives. The robot then takes the stand pose and the new command starts.

Commands for single servos are applied at once, also in the middle of a movement, and do not
interrupt it.

### Display

The bitmaps from `face-bitmaps.h` are converted to the native format of the SSD1306/SSD1315
with `tools/convert_faces.py` (`src/display/face_bitmaps.c`, 35 faces, 45 frames). For new
faces: add an entry to `include/sesame/faces.h` and run the script again.

`default` and `stand` have no bitmap even in the original. In that case the last frame
stays on screen, just like there.

The network information scrolls over the top of the face as in the original: 30 seconds
after startup if nothing was sent to the robot, until the first command arrives, and again
right after a network was joined through the web page.

### Battery

On a board with a voltage divider in the devicetree (compatible `voltage-divider`, so far
the [Quadruped Power v1.0 board](#other-boards)) the battery voltage is measured every
200 ms and smoothed over about two seconds, because it drops with every step.

| Battery voltage (2S) | Level | What the robot does |
|---|---|---|
| 7.0 V and above | `ok` | – |
| below 7.0 V | `low` | "Battery low" scrolls over the face until the voltage is back above 7.2 V |
| below 6.6 V for 3 seconds | `empty` | sits down (rest pose), switches the servo pulses off and does not carry out movements any more; faces and settings still work |
| below 3.0 V | `-` | no battery: powered over USB with the battery switched off, nothing happens |

`empty` stays until the restart: without load the voltage of an empty battery recovers, and
the robot would stand up only to drop again. The limits are `CONFIG_SESAME_BATTERY_LOW_MV`,
`CONFIG_SESAME_BATTERY_CRITICAL_MV` and `CONFIG_SESAME_BATTERY_ABSENT_MV`.

`sesame status` shows the voltage. Compare it once with a multimeter at the battery and
correct the difference with `CONFIG_SESAME_BATTERY_CAL_PERMILLE` (1000 × multimeter / status).

The system decides what a level means, not the battery monitor; the integration tests
report the levels themselves, so this part runs on the PC as well. The HTTP interface is
that of the original and does not report the battery.

### Network

The robot opens its own network and can join an existing one at the same time:

| | |
|---|---|
| Access point | `Sesame-Controller`, password `12345678`, robot at `192.168.4.1` |
| Captive portal | every name resolves to the robot, every unknown URL returns the controller page |
| Name in a joined network | `sesame-robot.local` (mDNS, service `_http._tcp`) |

Change the names with `CONFIG_SESAME_AP_SSID`, `CONFIG_SESAME_AP_PSK` and
`CONFIG_NET_HOSTNAME`. To join a network at startup (`ENABLE_NETWORK_MODE` in the original):

```sh
west build -b esp32s2_lolin_mini -d build-esp -- \
    -DCONFIG_SESAME_WIFI_SSID=\"MyNetwork\" -DCONFIG_SESAME_WIFI_PSK=\"MyPassword\"
```

A network chosen on the web page (Settings → WiFi) is stored and joined again after a
restart; it then takes precedence over `CONFIG_SESAME_WIFI_SSID`. `sesame wifi forget` in
the shell removes it. The password is stored in the flash memory as it is, not encrypted.
The original forgets such a network with the next restart; `CONFIG_SESAME_PERSIST_WIFI=n`
gives that behaviour.

If the network cannot be joined at startup, the robot stays with its own network until the
next restart or until a network is chosen on the web page, as in the original. It does not
keep trying, because every attempt briefly disturbs the devices connected to its own network.

Wi-Fi is enabled automatically for every board whose devicetree has an enabled
`espressif,esp32-wifi` node. It needs the binary blobs of Espressif once:

```sh
west blobs fetch hal_espressif
```

## Building

Tested with Zephyr `main` (4.5.99, the exact revision is in `west.yml`) and Zephyr SDK 1.0.1 (toolchains
`xtensa-espressif_esp32s2_zephyr-elf`, and for the distro boards `..._esp32s3_...` /
`..._esp32_...`). All targets build without warnings.

```sh
# Test on the PC (servos are only logged, the display is a dummy)
west build -b native_sim -d build-sim
./build-sim/zephyr/zephyr.exe -uart_stdinout

# For the S2 Mini
west build -b esp32s2_lolin_mini -d build-esp
west flash -d build-esp
```

To flash, put the S2 Mini into download mode: hold button **0**, press **RST**, release
**0**. The shell is on UART0 at **GPIO16 (TX)** and **GPIO17 (RX)**, so connect a USB-UART
adapter (115200 baud). Zephyr has no USB device driver for the ESP32-S2 yet, so the shell
cannot be on the USB port as the serial console of the original is.

On older Zephyr versions, use `solomon,ssd1306fb` instead of `solomon,ssd1315` in the overlay.

### On the PC

On `native_sim` the robot uses the network of the PC directly. The web page and the HTTP
interface are on <http://localhost:8080>, the captive portal DNS on UDP port 8053.

What is simulated:

- **Wi-Fi** (`src/net/wifi_sim.c`): the WiFi panel of the web page finds four made-up
  networks. `HomeNet` (password `homepass123`) and `Cafe Open` (no password) can be joined,
  a wrong password is rejected, `SlowNet` times out, and after joining the robot reports
  the address `192.168.1.50`.
- **Display**: the shell command `screen` prints what is on the display, including the
  scrolling network information (it appears 30 seconds after startup). For a window that
  shows the display live (needs SDL2):

  ```sh
  west build -b native_sim/native/64 -d build-sim-window -- \
      -DEXTRA_DTC_OVERLAY_FILE=boards/native_sim_window.overlay \
      -DEXTRA_CONF_FILE=boards/native_sim_window.conf
  ./build-sim-window/zephyr/zephyr.exe -uart_stdinout
  ```
- **Servos**: logged only (`LOG_DBG` in `src/motion/servo.c`).
- **Flash**: the file `flash.bin` in the current directory holds the stored settings and
  network. `--flash=<file>` uses another file, `--flash_erase` starts empty.

## Tests

```sh
tools/run_tests.sh
```

runs everything that can be checked without a robot:

| What | Where | How |
|---|---|---|
| Pure functions: URL and JSON parsing, DNS responses, text over the face, name tables | `tests/unit` | ztest on `native_sim` |
| System, motion and display working together over the channels, with recorded servos | `tests/integration` | ztest on `native_sim`, in simulated time: minutes of movement take a second |
| HTTP interface against the behaviour of the original, including scanning and joining networks | `tools/check_http_api.py` | the application on `native_sim` |
| Battery levels, and what the robot does when the battery runs low | `tests/unit`, `tests/integration` | ztest on `native_sim`, the test takes the place of the battery monitor |
| What is remembered across restarts: settings, subtrim, the joined network | `tools/check_persistence.py` | the application on `native_sim`, restarted several times with the same storage file |

The same runs on GitHub for every push to `main` and every pull request
(`.github/workflows/ci.yml`), together with a build of the firmware for the S2 Mini, the Quadruped
Power board and the three distro boards with warnings treated as errors. The firmware files are attached to
each run as artifacts. The Zephyr revision used there is pinned in `west.yml`.

Separately:

```sh
west twister -T tests -p native_sim                  # only the ztest suites
python3 tools/check_http_api.py --wifi-sim           # native_sim, with the simulated Wi-Fi
python3 tools/check_http_api.py http://192.168.4.1   # robot: it waves and walks a few steps
python3 tools/check_http_api.py --no-motion http://192.168.4.1
```

### Other boards

| Board of the original | Build for | Overlay |
|---|---|---|
| Lolin S2 Mini | `esp32s2_lolin_mini` | `boards/esp32s2_lolin_mini.overlay` |
| – (S2 Mini on the [Quadruped Power v1.0 board](https://github.com/schuele-embedded/sesame-robot/tree/main/hardware/pcb)) | `esp32s2_lolin_mini` | additionally `-DEXTRA_DTC_OVERLAY_FILE=boards/quadruped_power_v1.overlay` |
| Distro Board V3 (ESP32-S3) | `esp32s3_devkitc/esp32s3/procpu` | `boards/esp32s3_devkitc_procpu.overlay` |
| Distro Board V2 (ESP32-S3) | `esp32s3_devkitc/esp32s3/procpu` | additionally `-DEXTRA_DTC_OVERLAY_FILE=boards/sesame_distro_v2.overlay` |
| Distro Board V1 (ESP32) | `esp32_devkitc/esp32/procpu` | `boards/esp32_devkitc_procpu.overlay` |

Only the S2 Mini has been run on hardware. The distro board overlays carry the pins of the
original and compile, but are untested; the console is on UART0 of the generic board. The
overlay of the Quadruped Power board compiles and is untested as well, including the
measurement of the battery voltage.

```sh
# S2 Mini on the Quadruped Power v1.0 board
west build -b esp32s2_lolin_mini -d build-qp -- \
    -DEXTRA_DTC_OVERLAY_FILE=boards/quadruped_power_v1.overlay
west flash -d build-qp
```

## HTTP interface

Paths, parameters, status codes and response texts are those of the original
(`src/comm/comm_http.c`). The controller page is the original one, unchanged
(`src/comm/web/index.html`, update it with `tools/extract_web_ui.py`).

| Request | Response |
|---|---|
| `GET /` and any unknown path | controller page |
| `GET /cmd?go=forward\|backward\|left\|right` | `OK` |
| `GET /cmd?pose=<name>` | `OK` |
| `GET /cmd?stop` | `OK` |
| `GET /cmd?motor=<1-8 or R1..L4>&value=<0-180>` | `OK`, or 400 `Invalid motor or angle` |
| `GET /getSettings` | `{"frameDelay":100,"walkCycles":10,"motorCurrentDelay":20,"faceFps":8}` |
| `GET /setSettings?frameDelay=&walkCycles=&motorCurrentDelay=&faceFps=` | `OK` |
| `GET /api/status` | `{"currentCommand":"","currentFace":"rest","networkConnected":false,"apIP":"192.168.4.1"}`, plus `networkIP` when connected |
| `POST /api/command` `{"command":"wave","face":"happy"}` | `{"status":"ok","message":"Command executed"}` |
| `POST /api/command` `{"face":"happy"}` | `{"status":"ok","message":"Face updated"}` |
| `GET /api/wifi/scan` | `{"scanning":true}`, then `[{"ssid":"..","rssi":-50,"secure":true}]` |
| `POST /api/wifi/connect` (form: `ssid`, `password`) | `{"success":true,"pending":true}` |
| `GET /api/wifi/status` | `{"connected":..,"connecting":..}`, plus `lastError`, `ssid`, `ip`, `host`, `mdns`, `rssi` |
| unknown path below `/api/` | 404 `{"error":"Not found"}` |

Note that `/cmd?motor=` counts the servos from 1, everything else from 0.

## Shell commands

```
sesame do <action>          forward backward left right rest stand wave dance swim point
                            pushup bow cute freaky worm shake shrug dead crab
sesame stop                 stop the running movement
sesame face <face>          e.g. happy, sad, love (Tab completes)
sesame servo <0-7|all> <degrees>
sesame set frame_delay <ms>         1..2000
sesame set motor_delay <ms>         0..500
sesame set subtrim <0-7> <degrees>  -90..90
sesame set walk_cycles <n>
sesame set face_fps <fps>
sesame wifi forget          do not join the stored network after a restart
sesame status
```

Servo numbers: 0=R1 1=R2 2=L1 3=L2 4=R4 5=R3 6=L3 7=L4

The commands of the Arduino serial monitor work as well (`CONFIG_SESAME_SHELL_LEGACY`):

```
run walk | run rest | run stand
rn wf wb tl tr rs st wv dn sw pt pu bw ct fk wm sk sg dd cb
face <name>                 or: fc <name>
<0-7> <degrees>             e.g. 0 90
all <degrees>
subtrim                     show; or: st
subtrim <0-7> <degrees>
subtrim reset | subtrim save
```

## Compatibility with the original

Compared with `sesame-firmware-main.ino` at commit `449ad1e`. Deliberate differences:

- A face set through `/api/command` or the shell stays until the next command. In the
  original the blinking of the idle mode replaces it after a few seconds if the robot was
  idle.
- An unknown command is answered with `Command executed` as in the original, where it also
  ends a running walk. Here it does exactly that and nothing else; `/api/status` then reports
  an empty `currentCommand` instead of the unknown text.
- Settings are limited to the ranges above; values outside are clamped, not rejected.
  `walkCycles` and `faceFps` are stored and reported but, as in the original, have no effect.
- Settings (including the subtrim of the servos) and the network joined on the web page
  survive a restart. The settings are written two seconds after the last change. Switch
  this off with `CONFIG_SESAME_PERSIST_SETTINGS=n` and `CONFIG_SESAME_PERSIST_WIFI=n`.
- A request body of more than 384 bytes is answered with 413 instead of being processed.
- The serial commands for walking (`rn wf`, ...) return at once and the robot walks until
  `sesame stop`.
- The serial console is on UART pins instead of USB (see [Building](#building)).
- The text "Setting up WiFi..." at startup is not shown; the access point is up before the
  first face.
- At most 16 networks are reported by a scan (the strongest ones).
- With a battery monitor: when the battery is empty, movement commands are still answered
  as usual but not carried out, see [Battery](#battery).

## Pins (S2 Mini, as in the original)

| Function | GPIO |
|---|---|
| Servos R1 R2 L1 L2 R4 R3 L3 L4 | 1 2 4 6 8 10 13 14 |
| OLED SDA / SCL | 33 / 35 |
| Shell TX / RX | 16 / 17 |

On the Quadruped Power v1.0 board:

| Function | GPIO |
|---|---|
| Servo headers S1 … S8 = servos R1 R2 L1 L2 R4 R3 L3 L4 | 4 5 6 7 8 9 10 11 |
| Battery voltage (divider 100 kΩ / 33 kΩ) | 3 |
| OLED SDA / SCL | 33 / 35 |
| Shell TX / RX | 16 / 17 |

## Memory

The ESP32-S2 has about 290 KB of RAM for code that must run from RAM, data and stacks
together. The firmware uses about 89 % of it (90 % with the battery monitor); roughly 55 KB of that is the heap of the
Wi-Fi driver. What is left (about 31 KB) is not used.

The stack sizes are estimates and have not been measured on the robot yet. To do that,
build with `-DCONFIG_THREAD_ANALYZER=y -DCONFIG_THREAD_ANALYZER_AUTO=y` and watch the log.
The S2 Mini also has 2 MB of PSRAM that is not used; moving the Wi-Fi heap there would free
most of the RAM, but needs the devicetree of the board extended and a robot to try it on.

## Next steps

- Try Wi-Fi, captive portal, mDNS and the storage on the robot (so far built and checked
  on the PC only)
- Measure the stacks on the robot
- Try the Quadruped Power board: servo headers, battery voltage against a multimeter, the
  limits under load
- Shell on the USB port once Zephyr supports USB on the ESP32-S2

## License

Apache-2.0 like the original. Movement sequences, faces and the controller page come from
[dorianborian/sesame-robot](https://github.com/dorianborian/sesame-robot).
