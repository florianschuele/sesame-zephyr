#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""
Extracts the controller page from captive-portal.h of the Arduino firmware
into src/comm/web/index.html. The page is served unchanged.

Usage:
    python3 tools/extract_web_ui.py path/to/captive-portal.h
"""

import re
import sys
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / "src" / "comm" / "web" / "index.html"


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)

    text = Path(sys.argv[1]).read_text(encoding="utf-8")
    match = re.search(r'index_html\[\]\s*PROGMEM\s*=\s*R"rawliteral\((.*?)\)rawliteral"', text, re.S)
    if not match:
        sys.exit("index_html not found")

    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(match.group(1), encoding="utf-8", newline="\n")
    print(f"{OUT}: {OUT.stat().st_size} bytes")


if __name__ == "__main__":
    main()
