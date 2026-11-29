# SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
# SPDX-License-Identifier: Apache-2.0
"""Set DESK_HUB_DEVICE_URL to run read-only HTTP checks against a connected board."""

import concurrent.futures
import contextlib
import http.client
import json
import os
import socket
import threading
import time
import unittest
import urllib.parse

DEVICE = os.environ.get('DESK_HUB_DEVICE_URL')


@unittest.skipUnless(DEVICE, 'Set DESK_HUB_DEVICE_URL for on-device HTTP checks')
class HttpDeviceTests(unittest.TestCase):
    def setUp(self):
        url = urllib.parse.urlsplit(DEVICE)
        self.assertEqual(url.scheme, 'http')
        self.address = (url.hostname, url.port or 80)
        # Let closed connections from the previous test leave TCP TIME_WAIT.
        time.sleep(1.6)

    def connect(self):
        return socket.create_connection(self.address, timeout=10)

    def get_device(self, connection, close=True):
        connection_header = 'Connection: close\r\n' if close else ''
        connection.sendall(
            f'GET /api/device HTTP/1.1\r\nHost: {self.address[0]}\r\n'
            f'{connection_header}\r\n'.encode()
        )
        with http.client.HTTPResponse(connection) as response:
            response.begin()
            self.assertEqual(response.status, 200)
            if not close:
                self.assertFalse(response.will_close)
            self.assertTrue(json.loads(response.read())['wifi'])

    def test_request_with_idle_client(self):
        # Browsers can open a speculative connection without sending a request.
        with self.connect():
            time.sleep(0.1)
            with self.connect() as active:
                self.get_device(active)

    def test_four_clients(self):
        with contextlib.ExitStack() as connections:
            for _ in range(3):
                connections.enter_context(self.connect())
                time.sleep(0.05)
            with self.connect() as active:
                self.get_device(active)

    def test_repeated_concurrent_requests(self):
        barrier = threading.Barrier(4)

        def request():
            with self.connect() as connection:
                for _ in range(20):
                    barrier.wait(timeout=10)
                    self.get_device(connection, close=False)

        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as workers:
            futures = [workers.submit(request) for _ in range(4)]
            for future in futures:
                future.result(timeout=30)

    def test_queued_client_after_limit(self):
        with contextlib.ExitStack() as connections:
            idle = [connections.enter_context(self.connect()) for _ in range(4)]
            time.sleep(0.1)
            with self.connect() as queued:
                idle[0].close()
                self.get_device(queued)
