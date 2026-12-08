#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Create a fresh ESP32 LittleFS image from data/ (does not flash the device)."""

import argparse
from pathlib import Path

from littlefs import LittleFS, UserContext
from prepare_web import build_page

BLOCK_SIZE = 4096
STORAGE_SIZE = 0xB90000


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', type=Path, help='output image; must not exist')
    args = parser.parse_args()
    app_root = Path(__file__).resolve().parents[1]
    root = app_root / 'data'
    context = UserContext(buffsize=STORAGE_SIZE)
    fs = LittleFS(
        context=context,
        block_size=BLOCK_SIZE,
        block_count=STORAGE_SIZE // BLOCK_SIZE,
        read_size=16,
        prog_size=16,
        cache_size=64,
        lookahead_size=32,
        block_cycles=512,
    )
    fs.mkdir('/templates')
    fs.mkdir('/cards')
    fs.mkdir('/avatars')
    fs.mkdir('/memories')
    cards_dir = root / 'cards'
    files = [
        *((p, '/templates/' + p.name) for p in sorted((root / 'templates').glob('*.lua'))),
        *(
            ((p, '/cards/' + p.name) for p in sorted(cards_dir.glob('*.lua')))
            if cards_dir.is_dir()
            else ()
        ),
        *((p, '/avatars/' + p.name) for p in sorted((root / 'avatars').glob('*.lua'))),
        *((p, '/memories/' + p.name) for p in sorted((root / 'memories').glob('*.md'))),
    ]
    with fs.open('/index.html', 'wb') as output:
        output.write(build_page(app_root).encode('utf-8'))
    for source, destination in files:
        with fs.open(destination, 'wb') as output:
            output.write(source.read_bytes())
    fs.unmount()
    with args.image.open('xb') as output:
        output.write(context.buffer)
    print(f'Created {args.image}; ESP32 storage offset is 0x420000')


if __name__ == '__main__':
    main()
