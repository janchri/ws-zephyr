#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Prepare the Desk Hub website for storage by injecting the Lua preview shim."""

import json
import sys
from pathlib import Path

SHIM_MARKER = '""/*__PREVIEW_SHIM__*/'


def build_page(root: Path) -> str:
    html = (root / 'data/index.html').read_text(encoding='utf-8')
    shim = (root / 'data/web/preview_shim.lua').read_text(encoding='utf-8')
    if SHIM_MARKER not in html:
        raise RuntimeError(f'data/index.html is missing {SHIM_MARKER} placeholder')
    encoded = json.dumps(shim).replace('</', '<\\/')
    return html.replace(SHIM_MARKER, encoded, 1)


if __name__ == '__main__':
    Path(sys.argv[2]).write_text(build_page(Path(sys.argv[1])), encoding='utf-8')
