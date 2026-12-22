Architecture
------------

To add a runtime app, save a Lua script through the website. To add a
compiled-in system app, follow ``src/apps/settings.c`` and register its
callbacks with ``DESK_HUB_APP_REGISTER``. The selector lists occupied Lua
slots in slot order, then discovers system apps through Zephyr's iterable
section in registration-symbol order. Include the controller source in
``CMakeLists.txt`` and register it once at file scope, for example:

.. code-block:: c

   DESK_HUB_APP_REGISTER(app_d_settings, "SETTINGS", settings_run,
                         .on_entry = settings_on_entry);

A system app reads events through ``app_runtime_next_event()`` and returns
from its run callback on ``DESK_HUB_EVENT_BACK``. The runtime calls optional
exit hooks even after a failed entry and clears the app container on return.

A website launch follows four steps.

#. ``src/web/http_server.c`` registers the HTTP service and routes.
   ``src/web/web.c`` checks the slot and queues a launch request.
#. ``src/core/app_runtime.c`` services input and the UI. A pending launch
   delivers a Back event so the active app can return to the selector.
#. ``src/apps/selector.c`` consumes the request. For a Lua slot, both menu selection
   and website launch enter ``script_run()`` on the UI thread.
#. ``src/script/runner.c`` reads a source snapshot from ``store.c``, opens
   the restricted Lua environment and calls the app's render function.
   ``scene.c`` applies the returned widget list to the LVGL tree.

The store serializes saves and publishes a revision after each successful
change. Apps, the website and templates live in the LittleFS partition mounted
at ``/data``. Settings remain in a separate NVS partition. The simulator uses
separate partitions of ``flash.bin`` and seeds assets on its first start.
Old NVS app slots are copied once to empty LittleFS slots and left in NVS.
The board accepts up to four HTTP clients and one firmware upload at a time.

``data/index.html``, ``data/apps``, ``data/lib``, ``data/avatars`` and
``data/memories`` are packaged into a separate flash image by
``tools/prepare_storage.py``. Provisioning that image replaces all
files in the storage partition, including saved apps.
Lua 5.5.1 comes from the ``janchri/lua`` fork of the upstream ``lua/lua``
repository, pinned in ``west.yml``. Its ``zephyr/`` directory provides module
metadata and the Zephyr build integration. The application creates a
restricted Lua state and exposes only the generic services and standard
libraries listed above.

Wi-Fi APIs are available on the board only; writes require ``X-Desk-Hub: 1``:

* ``GET /api/wifi``: enabled/connected state, SSID, scan progress/error, and up
  to 12 nearby networks with signal strength, security, and connection support.
* ``POST /api/wifi/scan``: start a scan; poll ``GET /api/wifi`` until finished.
* ``POST /api/wifi/connect``: URL-encoded ``ssid`` and ``password``. Saves the
  preferred network and reconnects after the response has completed. Empty
  passwords select open networks. Enterprise networks are not supported.

The API uses plain Lua source rather than JSON for app bodies:

* ``GET /api/device``: platform capabilities (Wi-Fi configuration availability).
* ``GET /api/library``: list built-in apps and cards in ``/data/apps/`` as JSON.
* ``GET/PUT/DELETE /api/library/<filename>``: read, save, or delete a file in ``/data/apps/``.
* ``GET /api/lib``: list shared engine modules in ``/data/lib/`` as JSON.
* ``GET/PUT/DELETE /api/lib/<filename>``: read, save, or delete a file in ``/data/lib/``.
* ``GET /api/apps``: list all slots as JSON.
* ``GET /api/apps/<0..7>``: get source, or 404 for an empty slot.
* ``PUT /api/apps/<0..7>``: save source. ``DELETE`` removes it.
* ``POST /api/run/<0..7>``: request launch on the UI thread (202).
* ``POST /api/run/standby``: launch the configured Lua standby app (202).
* ``GET /api/status``: last Lua error as text, empty after a successful launch.
