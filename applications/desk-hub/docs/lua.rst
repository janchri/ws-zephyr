Writing an app
--------------

.. code-block:: lua

   -- Name: My Clock
   return {
     interval = 1000,
     render = function(event)
       local now = hub.clock()
       return {
         {text = now.time, x = 20, y = 80, scale = 3},
         {text = now.date .. " UTC", x = 20, y = 130}
       }
     end
   }

The first line supplies the menu name. The website manages it through its name
field. Each source returns a table with ``render(event)`` and optional
``interval`` in milliseconds (clamped to 50–60000, default 1000).
The callback receives ``tick``, ``left``, ``right``, or ``select`` and returns
an ordered array of widgets. Its first invocation can be ``tick`` or input.
Lua locals retain state until the app exits. Every launch starts a fresh VM
from a source snapshot; saving an active app does not mutate that VM.
**Save & run** restarts it with the new source.

Widgets:

* Label: ``{text="Hello", x=20, y=20, scale=2, width=360}``.
  Scale 1/2/3/4 selects 14/18/24/40 px fonts. Maximum 256 bytes of text; set
  ``align="center"`` or ``align="right"`` to position text within its width.
* Rectangle: ``{type="rect", x=10, y=60, width=100, height=2}``. Set
  ``inverse=1`` to make it white.
* Circle outline: ``{type="circle", x=100, y=60, radius=20, border_width=2,
  border_color="white"}``. Position is the top-left of the circle bounds.
  Set ``bg_color`` to ``"black"`` or ``"white"`` to fill its interior.
* Grid: ``{type="grid", x=0, y=32, cols=100, rows=60, scale=4, cells=bytes}``.
  A row-major string uses ``1`` for black and other bytes for white.
  At most one grid is supported. Its pixel dimensions must fit 400 × 312.

Coordinates are relative to the app area. ``inverse=1`` selects white label
text or a white rectangle. Widgets retain LVGL objects by their array position
and type; keep ordering stable to avoid unnecessary recreation. Grid updates
currently redraw the grid; labels update only when text changes.

Available generic Lua services:

* ``hub.width``, ``hub.height``: app-area dimensions.
* ``hub.buttons()``: a table with boolean ``left`` and ``right`` fields for
  the buttons currently held. Poll on ticks for continuous movement; ordinary
  ``left`` and ``right`` events still arrive on release.
* ``hub.clock()``: ``time``, ``date``, ``hour``, ``minute``, ``second``,
  ``year``, ``month``, ``day``, and ``synced`` in UTC.
  The simulator starts from its host clock. On the ESP32-S3, boot reads the
  onboard ``PCF85063A`` hardware RTC (kept updated by SNTP after Wi-Fi
  connects) and falls back to firmware build time only if the RTC is unset.
* ``hub.config()``: shared desk profile from ``/data/hub.cfg`` (``city``,
  ``lat``, ``lon``, ``stop_id``, ``stop_name``, ``team_id``, ``tz``, ``cards``,
  ``focus_min``, ``break_min``, ``hydrate_min``, ``auto_rotate``, ``auto_home``,
  ``battery_mode``, ``ai_*``, and ``standby_*``).
* ``hub.device()``: runtime device status (``wifi_enabled``, ``ap_mode``,
  ``setup_hint``, ``battery_available``, ``battery_mv``, and ``battery_pct``).
* ``hub.time``, ``hub.text``, ``hub.draw``, ``hub.module.load(name)``,
  ``hub.memory``, and ``hub.log(msg)``: native helpers for timezone/DST
  conversion, ASCII normalization, 1-bit pixel drawing, loading shared modules
  from ``/data/lib/`` (such as ``rig``, ``dashboard``, and ``ai``), reading
  companion memories, and logging to the serial console.
* Lua's standard ``math.random`` for app randomness.
* ``hub.avatar``: composable access to installed companions in ``/data/avatars/``:
  ``hub.avatar.list()`` returns sorted avatar IDs; ``hub.avatar.current()`` returns
  the active companion ID (persisted in ``/data/hub.cfg``);
  ``hub.avatar.set_active(name)`` updates it;
  ``hub.avatar.load([name])`` loads an avatar module in the same restricted Lua
  sandbox (defaulting to the active companion). Each companion exposes
  ``step("tick")``, ``draw(opts)``, ``draw_into(grid, opts)`` (renders directly
  into an app's full-screen pixel grid for seamless scenes), ``anchor()``,
  ``set_mood(mood[, text])`` (``idle``, ``cheer``, ``rain``, ``hurry``,
  ``alert``, ``sleep``, ``calm``, ``lively``), and ``caption()``.
* ``hub.standby([opts])``: enter hardware low-power standby after the frame is
  flushed to the display. ``opts`` accepts ``wifi`` (boolean, default ``false``:
  suspends Wi-Fi without changing saved NVS Wi-Fi settings and restores it on
  wake), ``sleep_ms`` (integer milliseconds; ``1000..3600000`` enters ESP32-S3
  Light Sleep + ST7306 Low Power Mode and wakes on timer or any button; ``0``
  or ``deep = true`` enters Deep Sleep until a button press). On ``native_sim``,
  standby waits for ``sleep_ms`` and wakes immediately on any button event or
  website launch. Calling ``hub.standby(false)`` disables standby mode.
* On ESP32-S3 and native_sim, ``hub.http.get(url)``, ``hub.http.post(url, body, headers)``,
  and ``hub.http.post_ai(body)`` start one asynchronous HTTPS request and
  return a request ID. Poll it with ``hub.http.poll(id)``; this returns
  ``nil`` while pending, then ``{status=..., body=...}`` on completion or
  ``{error=...}`` on transport failure. Only one request can run at a time.
  URLs must use HTTPS and the default port. Responses are limited to 32768
  bytes. ``hub.http.json_decode(body)`` converts JSON objects and arrays to
  Lua tables (JSON ``null`` becomes ``nil``; nesting is limited to 16 levels).
  On ESP32-S3, Wi-Fi must be enabled and connected. DNS, TLS, and HTTP use
  Zephyr's socket and HTTP client APIs. native_sim uses Zephyr's host socket
  offload driver. The simulator's Settings app can enable or disable network
  access for new requests and the web interface; it does not change the host's
  network connection.
  The TLS trust store contains ISRG Root X1 (OpenLigaDB, Open-Meteo) and
  Telekom Security TLS ECC Root 2020 (MVG Munich transit).

Embedding a companion in an app
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

.. code-block:: lua

   -- Name: Standby
   local cfg = hub.config()
   local pet = hub.avatar.load()
   pet.set_mood("sleep")
   for _ = 1, 24 do pet.step("tick", {no_sky = true}) end
   local grid = pet.draw({x = 0, y = 96, cols = 100, rows = 44, scale = 4, no_sky = true})

   return {
     render = function()
       local now = hub.time.local_time(cfg.tz or "CET")
       hub.standby({wifi = false, sleep_ms = (60 - (now.second % 60)) * 1000})
       return {
         grid,
         {text = now.hhmm, x = 12, y = 6, scale = 4},
         {text = now.date, x = 14, y = 54, scale = 2},
       }
     end,
   }

This pattern powers ``/data/apps/standby.lua``: settling the companion once at
startup keeps the pixel grid static so only the clock band redraws once a minute
between Light Sleep cycles.

.. code-block:: lua

   -- Name: Companion Desk
   local pet = hub.avatar.load()
   return {
     interval = pet.interval or 100,
     render = function(event)
       if event == "select" then pet.set_mood("cheer", "Yay!") end
       if event == "tick" then pet.step("tick") end
       local cols, scale = 100, 4
       local rows = math.min(73, (hub.height - 20) // scale)
       local ground = rows - 2
       local g = {}
       for i = 1, rows do g[i] = string.rep("0", cols) end
       g[ground] = string.rep("1", cols)
       pet.draw_into(g, {cols = cols, ground = ground, no_floor = true, no_sky = true})
       return {
         {type = "grid", x = 0, y = 0, cols = cols, rows = rows, scale = scale, cells = table.concat(g)},
         {text = hub.clock().time:sub(1, 5), x = 14, y = 8, scale = 3},
         {text = pet.caption(), x = 8, y = hub.height - 16, width = hub.width - 16, align = "center"},
       }
     end,
   }

Pass ``no_sky = true`` when your app draws header text or sky elements in the top
11 grid rows (``y = 0..44 px``) and right-side landmarks (``x = 88..100``). Companions
in ``/data/avatars/`` keep their props and animations clear of those zones.

The Bundesliga template discovers the current matchday, then refreshes that
specific matchday every 30 seconds. It automatically cycles through estimated
live matches, or the whole matchday if none are live. Left and Right browse the
whole matchday; after 10 seconds without input, automatic rotation resumes. A ``~`` before
the match time indicates an estimate from the UTC kickoff, including an assumed
15-minute half-time; it is not an official match clock. Scores and goals depend
on OpenLigaDB updates, and unknown scores are displayed as ``- : -``.
The built-in fonts lack German umlauts, so the tracker displays names such as
``Köln`` as ``Koeln``.

Calendar calculations, Conway's Life rules, patterns and presentation live in
the editable Lua templates. Firmware C contains no app domain models.

The system clock starts at firmware build time when unset. Lua clock values use UTC.

Limits and recovery
-------------------

Eight slots accept up to 32768 source bytes each in LittleFS. The Lua VM has a dedicated
512 KiB heap, a 100000-instruction budget per callback, and at most 80 widgets.
Lua C-call/parser and string-pattern recursion limits are reduced to 32 for the
embedded thread stack. LVGL has a separate 128 KiB widget heap.
Base, table, string and math libraries are available. Filesystem, raw network,
OS, debug, coroutine, dynamic loading, metatable creation and protected-call
APIs are not exposed. Source-only loading rejects Lua bytecode.
Instruction hooks bound Lua execution; bounded native capability operations
run outside that instruction count. These limits are fault containment, not a
security boundary for hostile code.

Invalid source may be saved for later editing. Launch errors appear on the
device and in the website. Hold L+R to return, or launch a corrected app from
the website. Deleting or editing an active slot takes effect on its next launch.
There is no boot auto-launch of user app slots (0–7); Living Home auto-starts
when ``auto_home`` is enabled in ``/data/hub.cfg``.
