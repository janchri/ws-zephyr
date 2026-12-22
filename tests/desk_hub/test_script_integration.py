# SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
# SPDX-License-Identifier: Apache-2.0
"""Set DESK_HUB_SIM_BINARY to run checks against a temporary simulator instance."""

import json
import os
import re
import socket
import subprocess
import sys
import tempfile
import time
import unittest
import urllib.error
import urllib.request
from concurrent.futures import ThreadPoolExecutor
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
        examples = ROOT / 'applications/desk-hub/data/apps'
        # Calendar exercises persistent labels; Game of Life exercises the native grid/model.
        for name in ['desk', 'calendar', 'game_of_life']:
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
            ('return {render=function() return {{text=string.rep("x",600000)}} end}', 'memory'),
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
        self.launch((examples / 'desk.lua').read_text())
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

    def test_json_decode_can_recover_from_invalid_feed(self):
        self.launch('''return {render=function()
            local data = hub.http.json_decode('{"value":42}', true)
            assert(data.value == 42)
            local bad, message = hub.http.json_decode('{"value":', true)
            assert(bad == nil and message == "invalid or deeply nested JSON")
            local trailing, reason = hub.http.json_decode('{} extra', true)
            assert(trailing == nil and reason == "trailing data after JSON")
            error("recoverable JSON verified")
        end}''')
        self.wait_error('recoverable JSON verified')
        self.launch('''return {render=function()
            return hub.http.json_decode('{"value":')
        end}''')
        self.wait_error('invalid or deeply nested JSON')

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

    def test_game_of_life_seeds_survive(self):
        self.process.terminate()
        self.process.wait(timeout=5)
        self.start(ratio=20)
        try:
            source = (ROOT / 'applications/desk-hub/data/apps/game_of_life.lua').read_text()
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
        large = '-- Name: Large\n' + 'x' * (32768 - len('-- Name: Large\n'))
        self.assertEqual(self.request('/api/apps/7', 'PUT', large)[0], 200)
        self.assertEqual(self.request('/api/apps/7'), (200, large))
        self.process.terminate()
        self.process.wait(timeout=5)
        self.start()
        self.assertEqual(self.request('/api/apps/7'), (200, large))
        self.assertTrue((Path(self.directory.name) / 'flash.bin').is_file())
        self.assertEqual(self.request('/api/apps/7', 'PUT', 'x' * 32769)[0], 413)
        self.assertEqual(self.request('/api/apps/7'), (200, large))
        self.assertEqual(self.request('/api/apps/7', 'PUT', b'a\0b')[0], 400)
        self.assertEqual(self.request('/api/apps/7'), (200, large))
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
        self.assertNotIn('-- Name: Calendar', html)
        library = json.loads(self.request('/api/library')[1])
        self.assertIn({'name': 'Calendar', 'file': 'calendar.lua'}, library)
        status, source = self.request('/api/library/calendar.lua')
        self.assertEqual(status, 200)
        self.assertTrue(source.startswith('-- Name: Calendar'))
        self.assertIn(self.request('/api/library/../WEB/index.html')[0], (400, 404))
        self.assertEqual(self.request('/api/apps/6', 'PUT', 'return {}', trusted=False)[0], 403)
        self.assertEqual(self.request('/api/apps/6', 'DELETE', '', trusted=False)[0], 403)
        self.assertEqual(self.request('/api/run/0', 'POST', '', trusted=False)[0], 403)

    def _edit_storage(self, edit):
        from littlefs import LittleFS, UserContext

        image = Path(self.directory.name) / 'flash.bin'
        data = bytearray(image.read_bytes())
        offset, size = 0x420000, 0xB90000
        context = UserContext(buffer=data[offset : offset + size])
        fs = LittleFS(
            context=context,
            mount=False,
            block_size=4096,
            block_count=size // 4096,
            read_size=16,
            prog_size=16,
            cache_size=64,
            lookahead_size=32,
            block_cycles=512,
        )
        fs.mount()
        edit(fs)
        fs.unmount()
        data[offset : offset + size] = context.buffer
        image.write_bytes(data)

    def test_interrupted_write_recovers_previous_app(self):
        try:
            import littlefs  # noqa: F401
        except ImportError:
            self.skipTest('littlefs-python required')
        old = '-- Name: Recovery\nreturn {render=function() return {} end}'
        self.assertEqual(self.request('/api/apps/6', 'PUT', old)[0], 200)
        self.process.terminate()
        self.process.wait(timeout=5)

        def interrupt(fs):
            fs.rename('/APPS/APP6.LUA', '/APPS/APP6.BAK')
            with fs.open('/APPS/APP6.TMP', 'w') as f:
                f.write('incomplete update')

        self._edit_storage(interrupt)
        self.start()
        self.assertEqual(self.request('/api/apps/6'), (200, old))
        self.assertEqual(self.request('/api/apps/6', 'DELETE', '')[0], 200)

    def test_website_and_template_are_read_from_storage(self):
        try:
            import littlefs  # noqa: F401
        except ImportError:
            self.skipTest('littlefs-python required')
        self.process.terminate()
        self.process.wait(timeout=5)
        source = '-- Name: Flash Template\nreturn {render=function() return {} end}'

        def update(fs):
            with fs.open('/apps/desk.lua', 'w') as f:
                f.write(source)
            with fs.open('/index.html', 'w') as f:
                f.write('<html>Flash website marker</html>')

        self._edit_storage(update)
        self.start()
        self.assertEqual(self.request('/api/library/desk.lua'), (200, source))
        self.assertIn(
            {'name': 'Flash Template', 'file': 'desk.lua'},
            json.loads(self.request('/api/library')[1]),
        )
        self.assertEqual(self.request('/'), (200, '<html>Flash website marker</html>'))
        self.process.terminate()
        self.process.wait(timeout=5)
        app_root = ROOT / 'applications/desk-hub'
        root = app_root / 'data'
        sys.path.insert(0, str(app_root / 'tools'))
        from prepare_web import build_page

        def restore(fs):
            with fs.open('/apps/desk.lua', 'w') as f:
                f.write((root / 'apps/desk.lua').read_text())
            with fs.open('/index.html', 'w') as f:
                f.write(build_page(app_root))

        self._edit_storage(restore)
        self.start()

    def test_esp32_storage_image_mounts_in_simulator(self):
        try:
            from littlefs import LittleFS, UserContext
        except ImportError:
            self.skipTest('littlefs-python required')
        self.process.terminate()
        self.process.wait(timeout=5)
        flash = Path(self.directory.name) / 'flash.bin'
        original = flash.read_bytes()
        image = Path(self.directory.name) / 'esp-storage.img'
        tool = ROOT / 'applications/desk-hub/tools/prepare_storage.py'
        try:
            subprocess.run(
                [os.sys.executable, str(tool), str(image)], check=True, stdout=subprocess.DEVNULL
            )
            context = UserContext(buffer=bytearray(image.read_bytes()))
            fs = LittleFS(
                context=context,
                mount=False,
                block_size=4096,
                block_count=0xB90000 // 4096,
                read_size=16,
                prog_size=16,
                cache_size=64,
                lookahead_size=32,
                block_cycles=512,
            )
            fs.mount()
            with fs.open('/index.html', 'w') as f:
                f.write('<html>ESP storage image</html>')
            with fs.open('/.assets-ready', 'w'):
                pass
            fs.unmount()
            data = bytearray(original)
            data[0x420000:0xFB0000] = context.buffer
            flash.write_bytes(data)
            self.start()
            self.assertEqual(self.request('/'), (200, '<html>ESP storage image</html>'))
            self.assertEqual(self.request('/api/library/desk.lua')[0], 200)
            self.assertEqual(self.request('/api/lib/dashboard.lua')[0], 200)
        finally:
            if self.process.poll() is None:
                self.process.terminate()
                self.process.wait(timeout=5)
            flash.write_bytes(original)
            self.start()

    def test_unknown_filesystem_is_not_formatted(self):
        self.process.terminate()
        self.process.wait(timeout=5)
        image = Path(self.directory.name) / 'flash.bin'
        original = image.read_bytes()
        corrupt = bytearray(original)
        corrupt[0x420000:0xFB0000] = bytes(0xB90000)
        image.write_bytes(corrupt)
        try:
            self.start()
            self.assertEqual(self.request('/api/apps')[0], 503)
            self.process.terminate()
            self.process.wait(timeout=5)
            self.assertEqual(image.read_bytes()[0x420000:0xFB0000], bytes(0xB90000))
        finally:
            if self.process.poll() is None:
                self.process.terminate()
                self.process.wait(timeout=5)
            image.write_bytes(original)
            self.start()

    def test_website_and_app_save_can_share_storage(self):
        source = '-- Name: Concurrent\nreturn {render=function() return {} end}'
        with ThreadPoolExecutor(max_workers=2) as pool:
            for _ in range(10):
                page = pool.submit(self.request, '/')
                save = pool.submit(self.request, '/api/apps/5', 'PUT', source)
                self.assertEqual(page.result()[0], 200)
                self.assertEqual(save.result()[0], 200)
        self.assertEqual(self.request('/api/apps/5'), (200, source))

    def test_avatar_module_api_and_composable_clock(self):
        # Verify hub.avatar.list(), current(), load(), set_mood(), draw(opts) and path rejection.
        self.launch('''return {render=function()
            local list = hub.avatar.list()
            assert(#list >= 8, "expected seeded avatars")
            local active = hub.avatar.current()
            assert(type(active) == "string" and #active > 0)
            local pet = hub.avatar.load("brays")
            assert(pet.name == "Sir Brays-a-Lot")
            pet.set_mood("cheer", "Goal!")
            pet.step("tick")
            local g = pet.draw({x=0, y=44, cols=100, rows=48, scale=4})
            assert(g.type == "grid" and g.y == 44 and g.rows == 48 and #g.cells == 4800)
            error("avatar api ok")
        end}''')
        self.wait_error('avatar api ok')
        # Path traversal must be rejected.
        self.launch('''return {render=function()
            hub.avatar.load("../apps/desk")
            return {}
        end}''')
        self.wait_error('unavailable')
        # Cards run directly in an app slot via runner auto-wrapping with the active companion.
        for card in (
            'desk.lua',
            'pomodoro.lua',
            'bundesliga.lua',
            'transit.lua',
            'hydration.lua',
        ):
            src = (ROOT / 'applications/desk-hub/data/apps' / card).read_text()
            self.launch(src)
            time.sleep(0.15)
            self.assertEqual(self.request('/api/status'), (200, ''), card)
            self.assertIsNone(self.process.poll())
        self.assertEqual(self.request('/api/run/home', 'POST', '')[0], 202)
        time.sleep(0.15)
        self.assertEqual(self.request('/api/status'), (200, ''))

        # Website /api/avatars & /api/run/companions endpoints.
        status, body = self.request('/api/avatars')
        self.assertEqual(status, 200)
        info = json.loads(body)
        self.assertIn('brays', info['avatars'])
        status, src = self.request('/api/avatars/brays.lua')
        self.assertEqual(status, 200)
        self.assertIn('Sir Brays-a-Lot', src)
        status, body = self.request('/api/avatars', 'PUT', 'active=mochi&calm=1')
        self.assertEqual(status, 200)
        updated = json.loads(body)
        self.assertEqual(updated['active'], 'mochi')
        self.assertTrue(updated['calm'])
        self.assertEqual(self.request('/api/run/companions', 'POST', '')[0], 202)
        time.sleep(0.15)
        self.assertEqual(self.request('/api/status'), (200, ''))
        self.assertIsNone(self.process.poll())
        # Create, read back, and delete a custom companion via HTTP.
        custom = '-- Name: Tiny\nreturn {name="Tiny",interval=200,render=function() return {} end}'
        self.assertEqual(self.request('/api/avatars/tiny.lua', 'PUT', custom)[0], 200)
        self.assertEqual(self.request('/api/avatars/tiny.lua'), (200, custom))
        self.assertIn('tiny', json.loads(self.request('/api/avatars')[1])['avatars'])
        self.assertEqual(self.request('/api/avatars/tiny.lua', 'DELETE', '')[0], 200)
        self.assertNotIn('tiny', json.loads(self.request('/api/avatars')[1])['avatars'])

    def test_avatars_size_and_memory_stability(self):
        # Every built-in avatar must fit the 32 KiB storage limit.
        avatar_dir = ROOT / 'applications/desk-hub/data/avatars'
        avatars = sorted(avatar_dir.glob('*.lua'))
        self.assertGreaterEqual(len(avatars), 8)
        for path in avatars:
            self.assertLessEqual(path.stat().st_size, 32768, f'{path.name} exceeds 32768 B')

        # Heavy avatar + large JSON decode + 100 full-grid frames must fit in 256 KiB.
        self.assertEqual(self.request('/api/avatars', 'PUT', 'active=brays&calm=0')[0], 200)
        card = ROOT / 'applications/desk-hub/data/apps/bundesliga.lua'
        self.assertLessEqual(len(card.read_bytes()), 32768)
        # Drive 100 fast 50 ms frames after a ~9 KB JSON decode to catch GC/heap regressions.
        harness = (
            'local pet = hub.avatar.load("brays")\n'
            'local item = \'{"matchID":1,"matchIsFinished":false,'
            '"team1":{"teamId":87,"shortName":"Gladbach"},'
            '"team2":{"teamId":7,"shortName":"BVB"},'
            '"matchResults":[{"resultOrderID":2,"pointsTeam1":2,"pointsTeam2":1}],'
            '"goals":[{"scoreTeam1":2,"scoreTeam2":1,"goalGetterName":"Kleindienst"}]}\'\n'
            'local payload = "[" .. item .. string.rep("," .. item, 35) .. "]"\n'
            'local parsed = hub.http.json_decode(payload, true)\n'
            'assert(type(parsed) == "table" and #parsed == 36)\n'
            'parsed = nil; payload = nil\n'
            'local n = 0\n'
            'return {interval = 50, render = function(e)\n'
            '  n = n + 1\n'
            '  if n > 100 then error("memory stability ok") end\n'
            '  pet.step("tick")\n'
            '  local g = {}\n'
            '  for i = 1, 63 do g[i] = string.rep("0", 100) end\n'
            '  pet.draw_into(g, {cols = 100, ground = 61, no_floor = true, no_sky = true})\n'
            '  return {{type="grid", x=0, y=0, cols=100, rows=63, scale=4,\n'
            '    cells=table.concat(g)}}\n'
            'end}\n'
        )
        self.launch(harness)
        self.wait_error('memory stability ok', timeout=20)

    def test_cards_api_and_size_budgets(self):
        # Every built-in app, lib module, and avatar must stay within the 32 KiB storage limit.
        data_root = ROOT / 'applications/desk-hub/data'
        for sub in ('apps', 'lib', 'avatars'):
            files = sorted((data_root / sub).glob('*.lua'))
            self.assertGreater(len(files), 0, f'no lua files in {sub}')
            for path in files:
                self.assertLessEqual(
                    path.stat().st_size, 32768, f'{sub}/{path.name} exceeds 32768 B'
                )

        # /api/library listing and individual card/app retrieval.
        status, body = self.request('/api/library')
        self.assertEqual(status, 200)
        lib_files = [x['file'] for x in json.loads(body)]
        for name in ('desk', 'transit', 'bundesliga', 'pomodoro', 'hydration'):
            self.assertIn(f'{name}.lua', lib_files)
            c_status, src = self.request(f'/api/library/{name}.lua')
            self.assertEqual(c_status, 200)
            self.assertIn('draw =', src)

        # /api/lib listing and retrieval for shared engine modules.
        status, body = self.request('/api/lib')
        self.assertEqual(status, 200)
        engine = json.loads(body)
        for name in ('ai', 'dashboard', 'rig'):
            self.assertIn(f'{name}.lua', engine)
            self.assertEqual(self.request(f'/api/lib/{name}.lua')[0], 200)

        # Reject path traversal and unauthenticated writes, and test PUT/GET/DELETE round-trips.
        self.assertIn(self.request('/api/library/..%2Findex.html')[0], (400, 404))
        self.assertIn(self.request('/api/lib/..%2Findex.html')[0], (400, 404))
        self.assertEqual(
            self.request('/api/library/custom_card.lua', 'PUT', 'return {}', trusted=False)[0], 403
        )
        self.assertEqual(
            self.request('/api/lib/custom_mod.lua', 'PUT', 'return {}', trusted=False)[0], 403
        )
        card_src = (
            '-- Name: Custom\n'
            'return {id="custom", state=function() return {tag="c", mood="idle"} end,\n'
            '  draw=function(ctx) ctx.add_text("CUSTOM", 10, 10, 2) end}\n'
        )
        self.assertEqual(self.request('/api/library/custom_card.lua', 'PUT', card_src)[0], 200)
        self.assertEqual(self.request('/api/library/custom_card.lua'), (200, card_src))
        # Any app or newly created card in /data/apps can be enabled in Living Home via config.
        orig_cfg = json.loads(self.request('/api/config')[1])
        self.assertEqual(
            self.request('/api/config', 'PUT', 'cards=desk,custom_card,game_of_life,missing_one')[
                0
            ],
            200,
        )
        # Non-zero auto_rotate is clamped to >= 30s; 0 stays manual.
        self.assertEqual(
            json.loads(self.request('/api/config', 'PUT', 'auto_rotate=15')[1])['auto_rotate'], 30
        )
        self.assertEqual(
            json.loads(self.request('/api/config', 'PUT', 'auto_rotate=0')[1])['auto_rotate'], 0
        )
        self.assertEqual(self.request('/api/run/home', 'POST', '')[0], 202)
        time.sleep(0.18)
        self.assertEqual(self.request('/api/status'), (200, ''))
        self.assertEqual(
            self.request(
                '/api/config',
                'PUT',
                f"cards={orig_cfg['cards']}&auto_rotate={orig_cfg['auto_rotate']}",
            )[0],
            200,
        )
        self.assertEqual(self.request('/api/library/custom_card.lua', 'DELETE', '')[0], 200)
        self.assertEqual(self.request('/api/library/custom_card.lua')[0], 404)
        mod_src = '-- Custom lib\nreturn {ok=true}\n'
        self.assertEqual(self.request('/api/lib/custom_mod.lua', 'PUT', mod_src)[0], 200)
        self.assertEqual(self.request('/api/lib/custom_mod.lua'), (200, mod_src))
        self.assertEqual(self.request('/api/lib/custom_mod.lua', 'DELETE', '')[0], 200)
        self.assertEqual(self.request('/api/lib/custom_mod.lua')[0], 404)

        # Built website must have __PREVIEW_SHIM__ injected.
        status, html = self.request('/')
        self.assertEqual(status, 200)
        self.assertNotIn('__PREVIEW_SHIM__', html)
        self.assertIn('REG_CARD', html)

    def test_preview_shim_rig_pose_parity(self):
        # Firmware and browser preview share the single data/lib/rig.lua module.
        rig_src = (ROOT / 'applications/desk-hub/data/lib/rig.lua').read_text()
        js_src = (ROOT / 'applications/desk-hub/data/web/app.js').read_text()
        self.assertIn('/api/lib/rig.lua', js_src)
        self.assertIn('SET_RIG', js_src)
        for field in (
            'x',
            'vx',
            'lift',
            'vy',
            'squash',
            'lean',
            'head',
            'arm_l',
            'arm_r',
            'extra',
            'stride',
            'facing',
            'flap',
            'bank',
            'twirl',
            'face',
            'frame',
            'age',
            'dur',
            'ai',
            'mood',
            'choreo',
        ):
            self.assertRegex(
                rig_src,
                rf'\bP\.{re.escape(field)}\b',
                f'rig.lua is missing pose field P.{field}',
            )

    def test_living_home_card_sweep(self):
        # Run Living Home with every built-in avatar and sweep all cards via the PTY shell.
        status, body = self.request('/api/avatars')
        self.assertEqual(status, 200)
        avatars = json.loads(body)['avatars']
        self.assertGreaterEqual(len(avatars), 8)

        self.log.seek(0)
        log_text = self.log.read().decode(errors='replace')
        pty_matches = re.findall(r'uart connected to pseudotty:\s*(\S+)', log_text)
        self.assertTrue(pty_matches, 'native_sim pseudotty not found in simulator log')
        pty_path = pty_matches[-1]

        fd = os.open(pty_path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        try:
            for av in avatars:
                with self.subTest(avatar=av):
                    self.assertEqual(
                        self.request('/api/avatars', 'PUT', f'active={av}&calm=0')[0], 200
                    )
                    self.assertEqual(self.request('/api/run/home', 'POST', '')[0], 202)
                    time.sleep(0.18)
                    self.assertEqual(self.request('/api/status'), (200, ''))
                    for cmd in (
                        'hub nav right',
                        'hub nav right',
                        'hub nav right',
                        'hub nav select',
                        'hub nav right',
                        'hub nav right',
                        'hub nav left',
                    ):
                        os.write(fd, (cmd + '\n').encode())
                        time.sleep(0.12)
                        self.assertEqual(
                            self.request('/api/status'), (200, ''), f'{av} failed after {cmd}'
                        )
        finally:
            os.close(fd)
        self.assertIsNone(self.process.poll())

    def test_system_clock_sync_timezones_json_and_web_ota(self):
        # 1. System diagnostics & manual clock sync endpoints
        status, body = self.request('/api/system')
        self.assertEqual(status, 200, body)
        sys_info = json.loads(body)
        for key in (
            'version',
            'uptime_sec',
            'wifi_enabled',
            'connected',
            'ip',
            'clock_synced',
            'clock_age_sec',
            'utc',
            'fs_total_kb',
            'fs_free_kb',
            'battery_available',
            'battery_mv',
            'battery_pct',
        ):
            self.assertIn(key, sys_info)
        self.assertFalse(sys_info['battery_available'])
        self.assertEqual(sys_info['battery_pct'], -1)
        self.assertTrue(sys_info['clock_synced'])
        self.assertGreater(sys_info['fs_total_kb'], 0)

        self.assertEqual(self.request('/api/clock/sync', 'POST', '', trusted=False)[0], 403)
        status, body = self.request('/api/clock/sync', 'POST', '')
        self.assertEqual(status, 200, body)
        self.assertTrue(json.loads(body)['ok'])

        # 2. Custom NTP server & battery_mode config round-trip + unchanged config write
        orig_cfg = json.loads(self.request('/api/config')[1])
        status, body = self.request('/api/config', 'PUT', 'ntp_server=fritz.box&battery_mode=1')
        self.assertEqual(status, 200, body)
        updated_cfg = json.loads(body)
        self.assertEqual(updated_cfg['ntp_server'], 'fritz.box')
        self.assertTrue(updated_cfg['battery_mode'])
        self.assertEqual(self.request('/api/config', 'PUT', 'ntp_server=fritz.box')[0], 200)
        restore_form = (
            f"ntp_server={orig_cfg.get('ntp_server', '')}"
            f"&battery_mode={1 if orig_cfg.get('battery_mode') else 0}"
        )
        self.assertEqual(self.request('/api/config', 'PUT', restore_form)[0], 200)

        # 3. Lua clock.synced, DST rules (EU & US), JSON parser edge cases
        self.launch(
            r'''return {render=function()
            local c = hub.clock()
            assert(c.synced == true, "expected synced=true")
            local dev = hub.device()
            assert(dev.battery_available == false, "expected simulator battery_available=false")
            local cet_w = hub.time.local_time("CET", "2026-03-29T00:59:00Z")
            local cet_s = hub.time.local_time("CET", "2026-03-29T01:00:00Z")
            assert(cet_w.label == "CET" and cet_w.hour == 1, cet_w.date)
            assert(cet_s.label == "CEST" and cet_s.hour == 3, cet_s.date)
            local uk_w = hub.time.local_time("GMT", "2026-10-25T01:00:00Z")
            local uk_s = hub.time.local_time("GMT", "2026-07-01T12:00:00Z")
            assert(uk_w.label == "GMT" and uk_w.hour == 1, uk_w.date)
            assert(uk_s.label == "BST" and uk_s.hour == 13, uk_s.date)
            local est_w = hub.time.local_time("EST", "2026-03-08T06:59:00Z")
            local est_s = hub.time.local_time("EST", "2026-03-08T07:00:00Z")
            local est_e = hub.time.local_time("EST", "2026-11-01T06:00:00Z")
            assert(est_w.label == "EST" and est_w.hour == 1, est_w.date)
            assert(est_s.label == "EDT" and est_s.hour == 3, est_s.date)
            assert(est_e.label == "EST" and est_e.hour == 1, est_e.date)
            local pst_s = hub.time.local_time("PST", "2026-07-04T19:00:00Z")
            assert(pst_s.label == "PDT" and pst_s.hour == 12, pst_s.date)
            local d, err = hub.http.json_decode('{"a":1,"s":"\\u0041\\ud83d","n":-42.5}', true)
            assert(d and d.a == 1 and d.s == "A?" and d.n == -42.5, tostring(err))
            local bad, berr = hub.http.json_decode('{"a":1} trailing', true)
            assert(bad == nil and berr, "expected trailing error")
            local nested = string.rep("[", 20) .. string.rep("]", 20)
            local deep, derr = hub.http.json_decode(nested, true)
            assert(deep == nil and derr, "expected depth error")
            error("ALL_CHECKS_PASSED")
        end}'''
        )
        self.wait_error('ALL_CHECKS_PASSED')

        # 4. Streaming web UI OTA update (/api/web) + sync_data.py dry-run
        status, orig_html = self.request('/index.html')
        self.assertEqual(status, 200)
        self.assertEqual(
            self.request('/api/web', 'PUT', '<!doctype html><html>ok</html>', trusted=False)[0],
            403,
        )
        self.assertEqual(self.request('/api/web', 'PUT', 'not html at all')[0], 400)
        test_html = '<!doctype html><html><title>OTA-TEST</title></html>'
        self.assertEqual(self.request('/api/web', 'PUT', test_html)[0], 200)
        self.assertEqual(self.request('/index.html'), (200, test_html))
        self.assertEqual(self.request('/api/web', 'PUT', orig_html)[0], 200)
        self.assertEqual(self.request('/index.html'), (200, orig_html))

        sync_script = ROOT / 'applications/desk-hub/tools/sync_data.py'
        res = subprocess.run(
            [os.sys.executable, str(sync_script), BASE, '--dry-run'],
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
        self.assertIn('Done (', res.stdout)

    def test_standby_config_lua_api_and_resume(self):
        # 1. standby.lua is shipped in /data/apps/ and readable via /api/library
        status, src = self.request('/api/library/standby.lua')
        self.assertEqual(status, 200)
        self.assertIn('hub.standby', src)

        # 2. Standby config fields round-trip cleanly via /api/config
        orig_cfg = json.loads(self.request('/api/config')[1])
        form = (
            'standby_app=standby&standby_idle_min=15&standby_update_sec=300'
            '&standby_wifi_off=1&standby_avatar=1&standby_clock=1&standby_battery=1'
        )
        status, body = self.request('/api/config', 'PUT', form)
        self.assertEqual(status, 200, body)
        cfg = json.loads(body)
        self.assertEqual(cfg['standby_app'], 'standby')
        self.assertEqual(cfg['standby_idle_min'], 15)
        self.assertEqual(cfg['standby_update_sec'], 300)
        self.assertTrue(cfg['standby_wifi_off'])
        self.assertTrue(cfg['standby_avatar'])
        self.assertTrue(cfg['standby_clock'])
        self.assertTrue(cfg['standby_battery'])

        # 3. POST /api/run/standby requires X-Desk-Hub and runs standby.lua cleanly
        self.assertEqual(self.request('/api/run/standby', 'POST', '', trusted=False)[0], 403)
        self.assertEqual(self.request('/api/run/home', 'POST', '')[0], 202)
        time.sleep(0.18)
        self.assertEqual(self.request('/api/status'), (200, ''))
        self.assertEqual(self.request('/api/run/standby', 'POST', '')[0], 202)
        time.sleep(0.25)
        self.assertEqual(self.request('/api/status'), (200, ''))

        # Wake via button on simulator PTY; should exit standby cleanly and resume HOME
        self.log.seek(0)
        log_text = self.log.read().decode(errors='replace')
        pty_matches = re.findall(r'uart connected to pseudotty:\s*(\S+)', log_text)
        self.assertTrue(pty_matches, 'native_sim pseudotty not found in simulator log')
        fd = os.open(pty_matches[-1], os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        try:
            os.write(fd, b'hub nav right\n')
            time.sleep(0.25)
            self.assertEqual(self.request('/api/status'), (200, ''))
        finally:
            os.close(fd)

        # 4. Custom Lua app using hub.standby({wifi=false, sleep_ms=1000}) ticks and suspends wifi
        self.launch(
            r'''local ticks = 0
return { render = function()
  ticks = ticks + 1
  local dev = hub.device()
  if ticks == 1 then
    assert(dev.wifi_enabled == true, "expected wifi enabled before standby")
    hub.standby({wifi = false, sleep_ms = 1000})
    return {{text = "SLEEP 1", x = 10, y = 10, scale = 2}}
  end
  assert(dev.wifi_enabled == false, "expected wifi suspended during standby")
  error("STANDBY_TICK_OK")
end }'''
        )
        self.wait_error('STANDBY_TICK_OK', timeout=6)

        # After standby app exits (even via error), Wi-Fi must be resumed automatically
        self.launch(
            r'''return { render = function()
  assert(hub.device().wifi_enabled == true, "expected wifi restored after standby exit")
  error("WIFI_RESTORED_OK")
end }'''
        )
        self.wait_error('WIFI_RESTORED_OK', timeout=5)

        # Restore original standby config
        restore = (
            f"standby_app={orig_cfg.get('standby_app', 'standby')}"
            f"&standby_idle_min={orig_cfg.get('standby_idle_min', 0)}"
            f"&standby_update_sec={orig_cfg.get('standby_update_sec', 60)}"
            f"&standby_wifi_off={1 if orig_cfg.get('standby_wifi_off', True) else 0}"
            f"&standby_avatar={1 if orig_cfg.get('standby_avatar', True) else 0}"
            f"&standby_clock={1 if orig_cfg.get('standby_clock', True) else 0}"
            f"&standby_battery={1 if orig_cfg.get('standby_battery', False) else 0}"
        )
        self.assertEqual(self.request('/api/config', 'PUT', restore)[0], 200)


if __name__ == '__main__':
    unittest.main()
