#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Prepare the Desk Hub website for storage by inlining CSS, JS, and the Lua preview shim."""

import json
import sys
from pathlib import Path

CSS_MARKER = '/*__APP_CSS__*/'
JS_MARKER = '/*__APP_JS__*/'
SHIM_MARKER = '""/*__PREVIEW_SHIM__*/'


def build_page(root: Path) -> str:
    html = (root / 'data/index.html').read_text(encoding='utf-8')
    css = (root / 'data/web/app.css').read_text(encoding='utf-8').rstrip('\n')
    js = (root / 'data/web/app.js').read_text(encoding='utf-8').rstrip('\n')
    shim = (root / 'data/web/preview_shim.lua').read_text(encoding='utf-8')
    if CSS_MARKER not in html:
        raise RuntimeError(f'data/index.html is missing {CSS_MARKER} placeholder')
    if JS_MARKER not in html:
        raise RuntimeError(f'data/index.html is missing {JS_MARKER} placeholder')
    if SHIM_MARKER not in js:
        raise RuntimeError(f'data/web/app.js is missing {SHIM_MARKER} placeholder')
    encoded = json.dumps(shim).replace('</', '<\\/')
    js_built = js.replace(SHIM_MARKER, encoded, 1)
    return html.replace(CSS_MARKER, css, 1).replace(JS_MARKER, js_built, 1)


if __name__ == '__main__':
    Path(sys.argv[2]).write_text(build_page(Path(sys.argv[1])), encoding='utf-8')
