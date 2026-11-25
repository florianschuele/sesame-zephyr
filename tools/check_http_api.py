#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""
Checks the HTTP interface against the behaviour of the Arduino original:
paths, parameters, status codes and response texts that its web page, the
companion app and scripts rely on.

Usage:
    python3 tools/check_http_api.py [--no-motion] [--wifi-sim] [URL]

URL defaults to http://localhost:8080 (native_sim). Against a real robot
(e.g. http://192.168.4.1) the checks move the servos: the robot waves and
walks a few steps. --no-motion skips those checks.

--wifi-sim also scans and joins networks. It expects the simulated
surroundings of native_sim (src/net/wifi_sim.c) and takes about 10 s.
"""

import json
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

failures = 0


def request(base, path, data=None, content_type=None, method=None):
    """Returns (status, content type, body text)."""
    headers = {"Content-Type": content_type} if content_type else {}
    req = urllib.request.Request(base + path, data=data, headers=headers, method=method)
    try:
        with urllib.request.urlopen(req, timeout=5) as rsp:
            return rsp.status, rsp.headers.get("Content-Type", ""), rsp.read().decode()
    except urllib.error.HTTPError as err:
        return err.code, err.headers.get("Content-Type", ""), err.read().decode()


def check(name, ok, detail=""):
    global failures
    if not ok:
        failures += 1
    print(f"{'ok  ' if ok else 'FAIL'} {name}{'' if ok else '  -> ' + str(detail)}")


def expect(base, name, path, status, ctype, body, **kwargs):
    """body: exact text, or a function that returns True for a good body."""
    got = request(base, path, **kwargs)
    good = got[0] == status and got[1].startswith(ctype)
    good = good and (body(got[2]) if callable(body) else got[2] == body)
    check(name, good, got if len(got[2]) < 200 else (got[0], got[1], got[2][:80] + "..."))
    return got[2]


def post_json(base, name, payload, status, body):
    data = payload if isinstance(payload, bytes) else json.dumps(payload).encode()
    return expect(base, name, "/api/command", status, "application/json", body,
                  data=data, content_type="application/json")


def status_of(base):
    return json.loads(request(base, "/api/status")[2])


def wait_command(base, wanted, timeout):
    """Waits until /api/status reports the command, returns the last one seen."""
    end = time.monotonic() + timeout
    seen = None
    while time.monotonic() < end:
        seen = status_of(base)["currentCommand"]
        if seen == wanted:
            break
        time.sleep(0.05)
    return seen


def wifi_status(base):
    return json.loads(request(base, "/api/wifi/status")[2])


def join(base, ssid, password):
    """Asks to join a network, returns the /api/wifi/status once the attempt is over."""
    form = urllib.parse.urlencode({"ssid": ssid, "password": password}).encode()
    expect(base, f"join {ssid!r}", "/api/wifi/connect", 200, "application/json",
           '{"success":true,"pending":true}', data=form,
           content_type="application/x-www-form-urlencoded")
    state = wifi_status(base)
    check(f"{ssid!r}: attempt is running", state["connecting"] and not state["connected"]
          and "lastError" not in state, state)
    end = time.monotonic() + 20
    while state["connecting"] and time.monotonic() < end:
        time.sleep(0.2)
        state = wifi_status(base)
    return state


def check_wifi_sim(base):
    """The Wi-Fi panel of the web page, against the simulated networks."""
    # --- Scan: {"scanning":true} until the list is there, then a new scan ---
    scan = json.loads(request(base, "/api/wifi/scan")[2])
    check("first request starts a scan", scan == {"scanning": True}, scan)
    end = time.monotonic() + 5
    while scan == {"scanning": True} and time.monotonic() < end:
        time.sleep(0.2)
        scan = json.loads(request(base, "/api/wifi/scan")[2])
    check("scan result", scan == [
        {"ssid": "HomeNet", "rssi": -48, "secure": True},
        {"ssid": "Cafe Open", "rssi": -67, "secure": False},
        {"ssid": 'Far "Away"', "rssi": -85, "secure": True},
        {"ssid": "SlowNet", "rssi": -70, "secure": True},
    ], scan)
    expect(base, "list is delivered once", "/api/wifi/scan", 200, "application/json",
           '{"scanning":true}')
    time.sleep(1.5)
    scan = json.loads(request(base, "/api/wifi/scan")[2])
    check("second scan has its own result", isinstance(scan, list) and len(scan) == 4, scan)

    # --- Joining ---
    state = join(base, "NoSuchNet", "whatever")
    check("unknown network", state == {"connected": False, "connecting": False,
                                       "lastError": "Network not found"}, state)

    state = join(base, "HomeNet", "wrong")
    check("wrong password", state == {
        "connected": False, "connecting": False,
        "lastError": "Wrong password or connection rejected"}, state)
    check("/api/status: not connected",
          status_of(base)["networkConnected"] is False and "networkIP" not in status_of(base),
          status_of(base))

    # A second request while one is running is refused
    form = b"ssid=HomeNet&password=homepass123"
    request(base, "/api/wifi/connect", data=form,
            content_type="application/x-www-form-urlencoded")
    expect(base, "second request -> 409", "/api/wifi/connect", 409, "application/json",
           '{"success":false,"error":"Connection attempt already in progress"}', data=form,
           content_type="application/x-www-form-urlencoded")
    expect(base, "no scan while joining", "/api/wifi/scan", 200, "application/json",
           '{"scanning":true}')
    end = time.monotonic() + 10
    state = wifi_status(base)
    while state["connecting"] and time.monotonic() < end:
        time.sleep(0.2)
        state = wifi_status(base)
    check("joined", state == {"connected": True, "connecting": False, "ssid": "HomeNet",
                              "ip": "192.168.1.50", "host": "sesame-robot.local",
                              "mdns": True, "rssi": -48}, state)
    robot = status_of(base)
    check("/api/status: connected", robot["networkConnected"] is True
          and robot["networkIP"] == "192.168.1.50" and robot["apIP"] == "192.168.4.1", robot)

    # The name of a network may need escaping, in the form and in JSON
    state = join(base, 'Far "Away"', "faraway123")
    check("name with quotes", state.get("connected") and state.get("ssid") == 'Far "Away"',
          state)

    state = join(base, "Cafe Open", "")
    check("open network", state.get("connected") and state.get("ssid") == "Cafe Open", state)

    # A failed attempt ends the previous connection, as WiFi.begin() does
    state = join(base, "Cafe Open", "but with a password")
    check("failure after success", state == {
        "connected": False, "connecting": False,
        "lastError": "Wrong password or connection rejected"}, state)

    # The request during the attempt did not start a scan; this one does
    expect(base, "scan after joining", "/api/wifi/scan", 200, "application/json",
           '{"scanning":true}')


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    motion = "--no-motion" not in sys.argv
    base = (args[0] if args else "http://localhost:8080").rstrip("/")
    ok_cmd = '{"status":"ok","message":"Command executed"}'

    # --- Controller page and captive portal ---
    is_page = lambda text: "<title>Sesame" in text and text.rstrip().endswith("</html>")
    expect(base, "GET /", "/", 200, "text/html", is_page)
    expect(base, "unknown path -> page", "/generate_204", 200, "text/html", is_page)
    expect(base, "unknown /api path -> 404", "/api/nothing", 404, "application/json",
           '{"error":"Not found"}')

    # --- Settings ---
    before = json.loads(expect(
        base, "GET /getSettings", "/getSettings", 200, "application/json",
        lambda t: list(json.loads(t)) == ["frameDelay", "walkCycles", "motorCurrentDelay",
                                          "faceFps"]))
    expect(base, "GET /setSettings",
           "/setSettings?frameDelay=120&walkCycles=15&motorCurrentDelay=25&faceFps=10"
           "&motorSpeed=medium", 200, "text/plain", "OK")
    time.sleep(0.2)
    expect(base, "settings stored", "/getSettings", 200, "application/json",
           '{"frameDelay":120,"walkCycles":15,"motorCurrentDelay":25,"faceFps":10}')
    expect(base, "single setting", "/setSettings?frameDelay=90", 200, "text/plain", "OK")
    time.sleep(0.2)
    expect(base, "other settings kept", "/getSettings", 200, "application/json",
           '{"frameDelay":90,"walkCycles":15,"motorCurrentDelay":25,"faceFps":10}')
    request(base, "/setSettings?" + "&".join(f"{k}={v}" for k, v in before.items()))
    time.sleep(0.2)
    expect(base, "settings restored", "/getSettings", 200, "application/json",
           lambda t: json.loads(t) == before)

    # --- /cmd ---
    expect(base, "/cmd without parameters", "/cmd", 400, "text/plain", "Bad Args")
    expect(base, "/cmd?stop", "/cmd?stop", 200, "text/plain", "OK")
    expect(base, "/cmd?stop=1", "/cmd?stop=1", 200, "text/plain", "OK")
    expect(base, "motor 0 is invalid", "/cmd?motor=0&value=90", 400, "text/plain",
           "Invalid motor or angle")
    expect(base, "motor 9 is invalid", "/cmd?motor=9&value=90", 400, "text/plain",
           "Invalid motor or angle")
    expect(base, "angle 181 is invalid", "/cmd?motor=1&value=181", 400, "text/plain",
           "Invalid motor or angle")
    expect(base, "motor without value", "/cmd?motor=1", 400, "text/plain", "Bad Args")

    # --- /api/status ---
    state = status_of(base)
    check("/api/status keys",
          list(state)[:4] == ["currentCommand", "currentFace", "networkConnected", "apIP"]
          and isinstance(state["networkConnected"], bool)
          and ("networkIP" in state) == state["networkConnected"], state)

    # --- /api/command ---
    expect(base, "GET /api/command -> 405", "/api/command", 405, "application/json",
           '{"error":"Method not allowed"}')
    post_json(base, "empty object", {}, 400, '{"error":"Missing command field"}')
    expect(base, "body too large -> 413", "/api/command", 413, "text/plain", "Body too large",
           data=b'{"face":"happy","padding":"' + b"x" * 400 + b'"}',
           content_type="application/json")
    post_json(base, "next request after that is fine", {"command": "stop"}, 200,
              '{"status":"ok","message":"Command stopped"}')
    post_json(base, "face only", {"face": "happy"}, 200,
              '{"status":"ok","message":"Face updated"}')
    time.sleep(0.2)
    check("face shown", status_of(base)["currentFace"] == "happy", status_of(base))
    post_json(base, "face without spaces, upper case", b'{"face":"SAD"}', 200,
              '{"status":"ok","message":"Face updated"}')
    time.sleep(0.2)
    check("face name ignores case", status_of(base)["currentFace"] == "sad", status_of(base))
    post_json(base, "unknown face is accepted", {"face": "no_such_face"}, 200,
              '{"status":"ok","message":"Face updated"}')
    time.sleep(0.2)
    check("unknown face -> default", status_of(base)["currentFace"] == "default",
          status_of(base))
    post_json(base, "stop", {"command": "stop"}, 200,
              '{"status":"ok","message":"Command stopped"}')
    post_json(base, "unknown command is accepted", {"command": "idle"}, 200, ok_cmd)

    # --- Wi-Fi setup (nothing is joined) ---
    expect(base, "/api/wifi/status", "/api/wifi/status", 200, "application/json",
           lambda t: isinstance(json.loads(t)["connected"], bool)
           and isinstance(json.loads(t)["connecting"], bool))
    expect(base, "GET /api/wifi/connect -> 405", "/api/wifi/connect", 405, "application/json",
           '{"success":false,"error":"Method not allowed"}')
    expect(base, "connect without ssid", "/api/wifi/connect", 400, "application/json",
           '{"success":false,"error":"SSID required"}', data=b"password=x",
           content_type="application/x-www-form-urlencoded")
    expect(base, "/api/wifi/scan", "/api/wifi/scan", 200, "application/json",
           lambda t: json.loads(t) == {"scanning": True} or isinstance(json.loads(t), list))

    if "--wifi-sim" in sys.argv:
        check_wifi_sim(base)

    if not motion:
        print("motion checks skipped")
        return failures

    # --- Movements ---
    for motor in ("1", "8", "R1", "L4"):
        expect(base, f"motor {motor}", f"/cmd?motor={motor}&value=90", 200, "text/plain", "OK")

    expect(base, "/cmd?pose=wave", "/cmd?pose=wave", 200, "text/plain", "OK")
    check("wave is running", wait_command(base, "wave", 2) == "wave")
    check("wave face", status_of(base)["currentFace"] == "wave", status_of(base))
    check("wave ends by itself", wait_command(base, "", 15) == "")
    check("idle face after wave", status_of(base)["currentFace"] in ("idle", "idle_blink"),
          status_of(base))

    expect(base, "/cmd?go=forward", "/cmd?go=forward", 200, "text/plain", "OK")
    check("walking", wait_command(base, "forward", 2) == "forward")
    expect(base, "motor while walking", "/cmd?motor=1&value=90", 200, "text/plain", "OK")
    time.sleep(0.5)
    check("still walking", status_of(base)["currentCommand"] == "forward", status_of(base))
    expect(base, "stop walking", "/cmd?stop=1", 200, "text/plain", "OK")
    check("stopped", wait_command(base, "", 5) == "")

    post_json(base, "command with face", {"command": "backward", "face": "excited"}, 200, ok_cmd)
    check("walking backward", wait_command(base, "backward", 2) == "backward")
    post_json(base, "unknown command", {"command": "idle"}, 200, ok_cmd)
    check("unknown command ends walking", wait_command(base, "", 5) == "")

    post_json(base, "rest", {"command": "rest"}, 200, ok_cmd)
    check("rest ends by itself", wait_command(base, "", 5) == "")
    return failures


if __name__ == "__main__":
    result = main()
    print("all checks passed" if result == 0 else f"{result} check(s) failed")
    sys.exit(1 if result else 0)
