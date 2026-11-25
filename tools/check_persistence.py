#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""
Checks what the robot has to remember across restarts: the settings and the
network joined through the web page. Runs the application on native_sim
several times with the same storage file.

Usage:
    python3 tools/check_persistence.py build-sim/zephyr/zephyr.exe [STORAGE_FILE]

Takes about half a minute. Expects the simulated Wi-Fi (src/net/wifi_sim.c)
and the HTTP port of native_sim (8080).
"""

import json
import os
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

BASE = "http://localhost:8080"
failures = 0


def check(name, ok, detail=""):
    global failures
    if not ok:
        failures += 1
    print(f"{'ok  ' if ok else 'FAIL'} {name}{'' if ok else '  -> ' + str(detail)}")


def get(path):
    with urllib.request.urlopen(BASE + path, timeout=5) as rsp:
        return json.loads(rsp.read().decode()) if path != "/setSettings" else None


def call(path, data=None):
    req = urllib.request.Request(BASE + path, data=data)
    with urllib.request.urlopen(req, timeout=5) as rsp:
        return rsp.read().decode()


class Robot:
    """One run of the simulator. The shell is on stdin/stdout."""

    def __init__(self, exe, storage, erase=False):
        self.log = tempfile.NamedTemporaryFile(mode="w+", suffix=".log", delete=False)
        args = [exe, "-uart_stdinout", f"--flash={storage}"]
        if erase:
            args.append("--flash_erase")
        self.proc = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=self.log,
                                     stderr=subprocess.STDOUT)
        end = time.monotonic() + 10
        while True:
            try:
                call("/api/status")
                break
            except (urllib.error.URLError, ConnectionError):
                if time.monotonic() > end:
                    raise RuntimeError("the simulator does not answer")
                time.sleep(0.1)

    def shell(self, command):
        """Runs a shell command and returns everything printed so far."""
        self.proc.stdin.write((command + "\n").encode())
        self.proc.stdin.flush()
        time.sleep(0.5)
        self.log.flush()
        with open(self.log.name, errors="replace") as f:
            return f.read()

    def stop(self):
        self.proc.kill()
        self.proc.wait()
        self.log.close()
        os.unlink(self.log.name)


def wait_wifi(connected, timeout):
    """Waits for the link state, returns the last /api/wifi/status seen."""
    end = time.monotonic() + timeout
    state = get("/api/wifi/status")
    while state["connected"] != connected and time.monotonic() < end:
        time.sleep(0.2)
        state = get("/api/wifi/status")
    return state


def join(ssid, password):
    call("/api/wifi/connect", data=f"ssid={ssid}&password={password}".encode())
    end = time.monotonic() + 10
    state = get("/api/wifi/status")
    while state["connecting"] and time.monotonic() < end:
        time.sleep(0.2)
        state = get("/api/wifi/status")
    return state


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    exe = sys.argv[1]
    storage = sys.argv[2] if len(sys.argv) > 2 else os.path.join(tempfile.gettempdir(),
                                                                 "sesame-flash.bin")
    defaults = {"frameDelay": 100, "walkCycles": 10, "motorCurrentDelay": 20, "faceFps": 8}
    changed = {"frameDelay": 123, "walkCycles": 7, "motorCurrentDelay": 33, "faceFps": 5}

    # --- First start with empty storage ---
    robot = Robot(exe, storage, erase=True)
    try:
        check("empty storage: default settings", get("/getSettings") == defaults,
              get("/getSettings"))
        check("empty storage: no network", wait_wifi(True, 3)["connected"] is False)

        call("/setSettings?" + "&".join(f"{k}={v}" for k, v in changed.items()))
        robot.shell("sesame set subtrim 2 -5")
        robot.shell("sesame set subtrim 7 12")
        state = join("HomeNet", "homepass123")
        check("joined HomeNet", state.get("ssid") == "HomeNet", state)
        time.sleep(2.5)  # settings are stored two seconds after the last change
    finally:
        robot.stop()

    # --- Restart: everything is back ---
    robot = Robot(exe, storage)
    try:
        check("settings kept", get("/getSettings") == changed, get("/getSettings"))
        out = robot.shell("sesame status")
        check("subtrim kept", "subtrim:     0 0 -5 0 0 0 0 12" in out, out[-300:])

        state = get("/api/wifi/status")
        check("joining at startup is not an attempt of the web page",
              state["connecting"] is False and "lastError" not in state, state)
        state = wait_wifi(True, 5)
        check("HomeNet joined again", state.get("ssid") == "HomeNet"
              and state.get("ip") == "192.168.1.50", state)

        # A failed attempt does not replace the stored network
        state = join("Cafe+Open", "wrong")
        check("failed attempt", state.get("lastError") is not None
              and state["connected"] is False, state)

        # A change right before the restart is lost: stored after two seconds
        call("/setSettings?frameDelay=999")
    finally:
        robot.stop()

    robot = Robot(exe, storage)
    try:
        check("still HomeNet after a failed attempt elsewhere",
              wait_wifi(True, 5).get("ssid") == "HomeNet")
        check("change within the last two seconds was not stored",
              get("/getSettings") == changed, get("/getSettings"))

        # Another network replaces the stored one
        state = join("Cafe+Open", "")
        check("joined Cafe Open", state.get("ssid") == "Cafe Open", state)
    finally:
        robot.stop()

    robot = Robot(exe, storage)
    try:
        check("Cafe Open joined again", wait_wifi(True, 5).get("ssid") == "Cafe Open")
        out = robot.shell("sesame wifi forget")
        check("network forgotten", "Stored network forgotten" in out, out[-300:])
        check("forgetting does not end the link", get("/api/wifi/status")["connected"] is True)
    finally:
        robot.stop()

    robot = Robot(exe, storage)
    try:
        check("no network after forgetting", wait_wifi(True, 4)["connected"] is False)
        check("settings are still there", get("/getSettings") == changed, get("/getSettings"))
    finally:
        robot.stop()
        if os.path.exists(storage):
            os.unlink(storage)

    print("all checks passed" if failures == 0 else f"{failures} check(s) failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
