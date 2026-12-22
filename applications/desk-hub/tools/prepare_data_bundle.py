#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Package Desk Hub data/ assets into a gzip-compressed JSON bundle for browser OTA upload."""

import gzip
import json
import sys
from pathlib import Path

from prepare_web import build_page

BUNDLE_FORMAT = 'desk-hub-data-v1'


def build_bundle(app_root: Path) -> bytes:
    data_root = app_root / 'data'
    payload = {
        'format': BUNDLE_FORMAT,
        'web': build_page(app_root),
        'apps': {
            p.name: p.read_text(encoding='utf-8')
            for p in sorted((data_root / 'apps').glob('*.lua'))
        },
        'lib': {
            p.name: p.read_text(encoding='utf-8') for p in sorted((data_root / 'lib').glob('*.lua'))
        },
        'avatars': {
            p.name: p.read_text(encoding='utf-8')
            for p in sorted((data_root / 'avatars').glob('*.lua'))
        },
        'memories': {
            p.name: p.read_text(encoding='utf-8')
            for p in sorted((data_root / 'memories').glob('*.md'))
        },
    }
    raw = json.dumps(payload, separators=(',', ':'), ensure_ascii=False).encode('utf-8')
    return gzip.compress(raw, compresslevel=9, mtime=0)


if __name__ == '__main__':
    out = Path(sys.argv[2])
    out.parent.mkdir(parents=True, exist_ok=True)
    data = build_bundle(Path(sys.argv[1]))
    out.write_bytes(data)
