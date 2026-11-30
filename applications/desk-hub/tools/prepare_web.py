#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Prepare the Desk Hub website for storage."""

import sys
from pathlib import Path


def build_page(root: Path) -> str:
    return (root / 'data/index.html').read_text(encoding='utf-8')


if __name__ == '__main__':
    Path(sys.argv[2]).write_text(build_page(Path(sys.argv[1])), encoding='utf-8')
