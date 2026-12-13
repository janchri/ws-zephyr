#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Incrementally sync changed Desk Hub data/ assets over HTTP without wiping /data."""

import argparse
import contextlib
import http.client
import sys
import time
import urllib.parse
from pathlib import Path

from prepare_web import build_page


class SyncClient:
    def __init__(self, base: str):
        parsed = urllib.parse.urlparse(base)
        self.host = parsed.hostname or '127.0.0.1'
        self.port = parsed.port or 80
        self.conn: http.client.HTTPConnection | None = None

    def _connect(self) -> http.client.HTTPConnection:
        if self.conn is None:
            self.conn = http.client.HTTPConnection(self.host, self.port, timeout=30)
        return self.conn

    def _reset(self) -> None:
        if self.conn is not None:
            with contextlib.suppress(OSError):
                self.conn.close()
            self.conn = None

    def request(
        self, method: str, path: str, body: bytes | None = None, headers: dict | None = None
    ) -> tuple[int, bytes]:
        last_err: Exception | None = None
        for attempt in range(5):
            try:
                conn = self._connect()
                hdrs = {'Connection': 'keep-alive'}
                if headers:
                    hdrs.update(headers)
                conn.request(method, path, body=body, headers=hdrs)
                resp = conn.getresponse()
                data = resp.read()
                if resp.will_close:
                    self._reset()
                return resp.status, data
            except (OSError, http.client.HTTPException) as err:
                last_err = err
                self._reset()
                time.sleep(0.4 * (attempt + 1))
        raise RuntimeError(f'{method} {path} failed after retries: {last_err}')


def http_get(client: SyncClient, path: str) -> bytes | None:
    status, data = client.request('GET', path)
    if status == 404:
        return None
    if status != 200:
        raise RuntimeError(f'GET {path} -> HTTP {status}: {data.decode(errors="replace")}')
    return data


def http_put(client: SyncClient, path: str, payload: bytes) -> str:
    status, data = client.request(
        'PUT',
        path,
        body=payload,
        headers={'X-Desk-Hub': '1', 'Content-Type': 'text/plain; charset=utf-8'},
    )
    text = data.decode(errors='replace')
    if status != 200:
        raise RuntimeError(f'PUT {path} -> HTTP {status}: {text}')
    return text


def sync_item(
    client: SyncClient, get_path: str, put_path: str, payload: bytes, label: str, dry_run: bool
) -> bool:
    remote = http_get(client, get_path)
    if remote == payload:
        print(f'  unchanged  {label}')
        return False
    if dry_run:
        print(f'  would sync {label} ({len(payload)} B)')
        return True
    reply = http_put(client, put_path, payload)
    print(f'  synced     {label} ({len(payload)} B) -> {reply}')
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        'url', help='Device base URL, e.g. http://desk-hub.local or http://127.0.0.1:8080'
    )
    parser.add_argument(
        '--web', action='store_true', help='Sync generated index.html via PUT /api/web'
    )
    parser.add_argument('--apps', action='store_true', help='Sync data/apps/*.lua')
    parser.add_argument('--lib', action='store_true', help='Sync data/lib/*.lua')
    parser.add_argument('--avatars', action='store_true', help='Sync data/avatars/*.lua')
    parser.add_argument(
        '--memories',
        action='store_true',
        help='Sync data/memories/*.md (off by default to protect custom companion notes)',
    )
    parser.add_argument(
        '--dry-run', action='store_true', help='Show changes without writing to the hub'
    )
    args = parser.parse_args()

    any_flag = args.web or args.apps or args.lib or args.avatars or args.memories
    do_web = args.web or not any_flag
    do_apps = args.apps or not any_flag
    do_lib = args.lib or not any_flag
    do_avatars = args.avatars or not any_flag
    do_memories = args.memories

    client = SyncClient(args.url.rstrip('/'))
    app_root = Path(__file__).resolve().parents[1]
    data_root = app_root / 'data'
    updated = 0

    if do_apps:
        for p in sorted((data_root / 'apps').glob('*.lua')):
            if sync_item(
                client,
                f'/api/library/{p.name}',
                f'/api/library/{p.name}',
                p.read_bytes(),
                f'apps/{p.name}',
                args.dry_run,
            ):
                updated += 1
    if do_lib:
        for p in sorted((data_root / 'lib').glob('*.lua')):
            if sync_item(
                client,
                f'/api/lib/{p.name}',
                f'/api/lib/{p.name}',
                p.read_bytes(),
                f'lib/{p.name}',
                args.dry_run,
            ):
                updated += 1
    if do_avatars:
        for p in sorted((data_root / 'avatars').glob('*.lua')):
            if sync_item(
                client,
                f'/api/avatars/{p.name}',
                f'/api/avatars/{p.name}',
                p.read_bytes(),
                f'avatars/{p.name}',
                args.dry_run,
            ):
                updated += 1
    if do_memories:
        for p in sorted((data_root / 'memories').glob('*.md')):
            if sync_item(
                client,
                f'/api/memories/{p.name}',
                f'/api/memories/{p.name}',
                p.read_bytes(),
                f'memories/{p.name}',
                args.dry_run,
            ):
                updated += 1
    if do_web:
        page = build_page(app_root).encode('utf-8')
        if sync_item(client, '/index.html', '/api/web', page, 'index.html', args.dry_run):
            updated += 1

    print(f'Done ({updated} updated).')
    return 0


if __name__ == '__main__':
    sys.exit(main())
