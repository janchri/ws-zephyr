# SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
# SPDX-License-Identifier: Apache-2.0
"""Set DESK_HUB_SIM_BINARY to run checks against a temporary simulator instance."""

import json
import os
import re
import socket
import subprocess
import tempfile
import time
import unittest
import urllib.error
import urllib.request
from datetime import UTC, datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BINARY = os.environ.get('DESK_HUB_SIM_BINARY')
PORT = 8080
BASE = f'http://127.0.0.1:{PORT}'


@unittest.skipUnless(BINARY, 'Set DESK_HUB_SIM_BINARY for simulator integration checks')
class ScriptIntegrationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.directory = tempfile.TemporaryDirectory(prefix='desk-hub-lua-test-')
        cls.log = tempfile.TemporaryFile()  # noqa: SIM115 - class-scoped fixture
        cls.start()

    @classmethod
    def start(cls, ratio=None):
        # Do not accidentally test an already running simulator.
        with socket.socket() as probe:
            if probe.connect_ex(('127.0.0.1', PORT)) == 0:
                raise RuntimeError(f'Simulator test port {PORT} is already in use')
        cls.process = subprocess.Popen(
            [BINARY, '-rt'] + ([f'-rt-ratio={ratio}'] if ratio else []),
            cwd=cls.directory.name,
            env={
                **os.environ,
                'SDL_VIDEODRIVER': 'dummy',
            },
            stdout=cls.log,
            stderr=cls.log,
        )
        deadline = time.monotonic() + 20
        while time.monotonic() < deadline:
            if cls.process.poll() is not None:
                cls.log.seek(0)
                raise RuntimeError(cls.log.read().decode(errors='replace'))
            try:
                cls.request('/api/apps')
                return
            except (OSError, urllib.error.URLError):
                time.sleep(0.05)
        cls.process.terminate()
        cls.process.wait(timeout=5)
        raise RuntimeError('Simulator website did not start')

    @classmethod
    def tearDownClass(cls):
        cls.process.terminate()
        cls.process.wait(timeout=5)
        cls.log.close()
        cls.directory.cleanup()

    @classmethod
    def request(cls, path, method='GET', body=None, trusted=True):
        request = urllib.request.Request(
            BASE + path,
            data=body.encode() if isinstance(body, str) else body,
            method=method,
            headers={'X-Desk-Hub': '1'} if trusted else {},
        )
        try:
            with urllib.request.urlopen(request, timeout=5) as response:
                return response.status, response.read().decode()
        except urllib.error.HTTPError as error:
            with error:
                return error.code, error.read().decode()

    def launch(self, source):
        self.assertEqual(self.request('/api/apps/0', 'PUT', source)[0], 200)
        self.assertEqual(self.request('/api/run/0', 'POST', '')[0], 202)
        time.sleep(0.1)

    def wait_error(self, fragment, timeout=5):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            status, error = self.request('/api/status')
            self.assertEqual(status, 200)
            if fragment in error:
                return
            time.sleep(0.05)
        self.fail(f'Expected {fragment!r}, received {error!r}')

    def test_examples_run_and_faults_recover(self):
        examples = ROOT / 'applications/desk-hub/examples'
        # Calendar exercises persistent labels; Conway exercises the native grid/model.
        for name in ['clock', 'calendar', 'conway']:
            with self.subTest(example=name):
                self.launch((examples / f'{name}.lua').read_text())
                time.sleep(0.15)
                self.assertEqual(self.request('/api/status'), (200, ''))
                self.assertIsNone(self.process.poll())
        for source, message in [
            ('not valid lua!', 'unexpected'),
            ('return ' + '{' * 100 + '1' + '}' * 100, 'C stack overflow'),
            ('while true do end', 'instruction budget'),
            ('return {render=function() while true do end end}', 'instruction budget'),
            ('return {render=function() return {{text=string.rep("x",300000)}} end}', 'memory'),
            ('return {render=function() return {{text=string.rep("x",257)}} end}', 'label text'),
            ('return {render=function() return {{type="unknown"}} end}', 'unknown widget'),
            (
                'return {render=function() local v={} for i=1,81 do v[i]={text="x"} end '
                'return v end}',
                'too many widgets',
            ),
            (
                'return {render=function() return {{type="grid",cells=""}} end}',
                'grid data size mismatch',
            ),
            ('return {render=function() return load("return 1") end}', 'nil value'),
        ]:
            with self.subTest(fault=message):
                self.launch(source)
                self.wait_error(message)
                self.assertIsNone(self.process.poll())
        self.launch((examples / 'clock.lua').read_text())
        self.assertEqual(self.request('/api/status'), (200, ''))

    def test_clock_uses_host_time(self):
        before = datetime.now(UTC).timestamp()
        self.launch('''return {render=function()
            local t = hub.clock()
            error(string.format("clock=%04d-%02d-%02dT%02d:%02d:%02d",
                t.year, t.month, t.day, t.hour, t.minute, t.second))
        end}''')
        self.wait_error('clock=')
        after = datetime.now(UTC).timestamp()
        status = self.request('/api/status')[1]
        match = re.search(r'clock=(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d)', status)
        self.assertIsNotNone(match, status)
        clock = (
            datetime.strptime(match.group(1), '%Y-%m-%dT%H:%M:%S').replace(tzinfo=UTC).timestamp()
        )
        self.assertGreaterEqual(clock, before - 2)
        self.assertLessEqual(clock, after + 2)

    def test_retained_widgets_change_type_and_shrink(self):
        # The final marker proves all preceding widget lists rendered successfully.
        self.launch("""
local frame = 0
return { interval = 50, render = function()
    frame = frame + 1
    if frame == 1 then
        local t = hub.clock()
        assert(t.time == string.format("%02d:%02d:%02d", t.hour, t.minute, t.second))
        assert(t.date == string.format("%04d-%02d-%02d", t.year, t.month, t.day))
        return {{text="first"}, {type="rect"}}
    elseif frame == 2 then
        return {{type="grid", cols=2, rows=1, cells="10"}}
    elseif frame == 3 then
        return {{type="grid", cols=3, rows=1, cells="010"}, {text="second"}}
    elseif frame == 4 then
        return {}
    end
    error("render sequence complete")
end }
""")
        self.wait_error('render sequence complete')

    def test_conway_seeds_survive(self):
        self.process.terminate()
        self.process.wait(timeout=5)
        self.start(ratio=20)
        try:
            source = (ROOT / 'applications/desk-hub/examples/conway.lua').read_text()
            original = (
                'return {interval=100,render=function(event) update(event); return view() end}'
            )
            self.assertIn(original, source)
            source = source.replace(
                original,
                'local count=0; return {interval=50,render=function(event) '
                'count=count+1; if count==2000 then error("completed 2000 frames") end; '
                'update(event); return view() end}',
            )
            self.launch(source)
            self.wait_error('completed 2000 frames', timeout=60)
            seed_two = source.replace(
                'local choice, grid = 1, seed(1)', 'local choice, grid = 3, seed(3)'
            )
            seed_two = seed_two.replace('count==2000', 'count==300').replace(
                'completed 2000 frames', 'seed 2 completed 300 frames'
            )
            self.assertNotEqual(source, seed_two)
            self.launch(seed_two)
            self.wait_error('seed 2 completed 300 frames', timeout=30)
            seed_three = source.replace(
                'local choice, grid = 1, seed(1)',
                'math.randomseed(22)\nlocal choice, grid = 4, seed(4)',
            )
            seed_three = seed_three.replace('count==2000', 'count==600').replace(
                'completed 2000 frames', 'seed 3 completed 600 frames'
            )
            self.assertNotEqual(source, seed_three)
            self.launch(seed_three)
            self.wait_error('seed 3 completed 600 frames', timeout=40)
        finally:
            self.process.terminate()
            self.process.wait(timeout=5)
            self.start()

    def test_store_bounds_deletion_and_persistence(self):
        source = '-- Name: Persistent\nreturn {render=function() return {{text="hello"}} end}'
        self.assertEqual(self.request('/api/apps/7', 'PUT', source)[0], 200)
        self.assertEqual(self.request('/api/apps/7'), (200, source))
        apps = json.loads(self.request('/api/apps')[1])
        self.assertEqual(apps[7]['name'], 'Persistent')
        self.assertTrue(apps[7]['used'])
        self.process.terminate()
        self.process.wait(timeout=5)
        self.start()
        self.assertEqual(self.request('/api/apps/7'), (200, source))
        self.assertEqual(self.request('/api/apps/7', 'PUT', 'x' * 4097)[0], 413)
        self.assertEqual(self.request('/api/apps/7'), (200, source))
        self.assertEqual(self.request('/api/apps/7', 'PUT', b'a\0b')[0], 400)
        self.assertEqual(self.request('/api/apps/7'), (200, source))
        self.assertEqual(self.request('/api/apps/7', 'DELETE', '')[0], 200)
        self.assertEqual(self.request('/api/apps/7')[0], 404)
        self.assertEqual(self.request('/api/run/7', 'POST', '')[0], 404)
        self.assertEqual(self.request('/api/apps/8')[0], 404)

    def test_website_and_write_header(self):
        status, html = self.request('/')
        self.assertEqual(status, 200)
        self.assertIn('Make it yours.', html)
        self.assertIn('id="wifi-form"', html)
        self.assertIn('id="wifi-networks"', html)
        self.assertNotIn('href="/wifi"', html)
        self.assertNotIn('action="/wifi"', html)
        self.assertFalse(json.loads(self.request('/api/device')[1])['wifi'])
        self.assertEqual(self.request('/api/wifi')[0], 501)
        self.assertEqual(self.request('/api/wifi/scan', 'POST', '', trusted=False)[0], 403)
        self.assertEqual(self.request('/api/wifi/scan', 'POST', '')[0], 501)
        self.assertEqual(self.request('/api/wifi/connect', 'POST', 'ssid=Guest')[0], 501)
        self.assertIn('-- Name: My Calendar', html)
        self.assertNotIn('/* EXAMPLES */', html)
        self.assertEqual(self.request('/api/apps/6', 'PUT', 'return {}', trusted=False)[0], 403)
        self.assertEqual(self.request('/api/apps/6', 'DELETE', '', trusted=False)[0], 403)
        self.assertEqual(self.request('/api/run/0', 'POST', '', trusted=False)[0], 403)


if __name__ == '__main__':
    unittest.main()
