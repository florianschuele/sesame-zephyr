# Sesame on Zephyr

Port of the [Sesame robot firmware](https://github.com/dorianborian/sesame-robot) from Arduino
to Zephyr, split into independent modules that talk to each other only via zbus.

## Architecture

```
Communication ──input_chan──▶ System ──motion_cmd_chan──▶ Motion control
 (shell, later HTTP)            │                             │
                                ├──face_chan──▶ Display ◀─────┘ face_chan
                                └──settings_chan  (everyone reads)
Motion control ──motion_state_chan──▶ everyone
```

| Module | Folder | Thread | Purpose |
|---|---|---|---|
| System control | `src/system` | Prio 6 | Accepts all input, dispatches it, manages settings |
| Motion control | `src/motion` | Prio 5 | Servos and movement sequences |
| Display | `src/display` | Prio 7 | Faces, animations, blinking when idle |
| Communication | `src/comm` | – | Shell commands (later Wi-Fi/HTTP) |

Rules that keep the modules separate:

- Modules do not include each other. Only `include/sesame/protocol.h` (message types) and
  `include/sesame/channels.h` (channels) are shared.
- Each module registers itself as an observer with `ZBUS_CHAN_ADD_OBS`. `src/channels.c`
  does not know any module.
- Communication modules only write to `input_chan`. A web server is therefore just another
  input source.
- Only the system writes `motion_cmd_chan` and `settings_chan`.
- Validators on `input_chan` and `settings_chan` reject invalid values (`-ENOMSG`) before
  they reach an observer.
- All threads use message subscribers, so no command gets lost.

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

### Display

The bitmaps from `face-bitmaps.h` are converted to the native format of the SSD1306/SSD1315
with `tools/convert_faces.py` (`src/display/face_bitmaps.c`, 35 faces, 45 frames). For new
faces: add an entry to `include/sesame/faces.h` and run the script again.

`default` and `stand` have no bitmap even in the original. In that case the last frame
stays on screen, just like there.

## Building

Tested with Zephyr `main` (4.5.99) and Zephyr SDK 1.0.1. Both targets build without warnings.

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
adapter (115200 baud).

On older Zephyr versions, use `solomon,ssd1306fb` instead of `solomon,ssd1315` in the overlay.

## Shell commands

```
sesame do <action>          forward backward left right rest stand wave dance swim point
                            pushup bow cute freaky worm shake shrug dead crab
sesame stop                 stop the running movement
sesame face <face>          e.g. happy, sad, love (Tab completes)
sesame servo <0-7|all> <degrees>
sesame set frame_delay <ms>         20..2000
sesame set motor_delay <ms>         0..200
sesame set subtrim <0-7> <degrees>  -45..45
sesame status
```

Servo numbers: 0=R1 1=R2 2=L1 3=L2 4=R4 5=R3 6=L3 7=L4

## Pins (S2 Mini, as in the original)

| Function | GPIO |
|---|---|
| Servos R1 R2 L1 L2 R4 R3 L3 L4 | 1 2 4 6 8 10 13 14 |
| OLED SDA / SCL | 33 / 35 |
| Shell TX / RX | 16 / 17 |

## Next steps

- Wi-Fi (station + AP fallback) and HTTP server as a second communication module
- Wi-Fi info as scrolling text on the display
- Persist settings (Zephyr Settings)

## License

Apache-2.0 like the original. Movement sequences and faces come from
[dorianborian/sesame-robot](https://github.com/dorianborian/sesame-robot).
