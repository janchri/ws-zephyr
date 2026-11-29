#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
# SPDX-License-Identifier: Apache-2.0
"""Embed the buildless website and downloadable Lua examples into firmware."""

import json
import sys
from pathlib import Path

root = Path(sys.argv[1])
examples = {}
for path in sorted((root / "examples").glob("*.lua")):
    source = path.read_text()
    examples[source.splitlines()[0].removeprefix("-- Name: ")] = source
html = (root / "web/index.html").read_text().replace("/* EXAMPLES */", json.dumps(examples))
# Also emit a directly usable local preview with embedded examples.
Path(sys.argv[2]).write_text(
    "/* Generated; do not edit. */\nstatic const char website[] = " + json.dumps(html) + ";\n"
)
if len(sys.argv) > 3:
    Path(sys.argv[3]).write_text(html)
