Desk Hub
========

Create an app in the device website, choose **Save & run on device**, and hold
Left+Right to return to the menu. Apps are editable Lua; firmware provides
hardware, storage, networking and rendering services.

Run the simulator
-----------------

From the west workspace root with its Python environment activated:

.. code-block:: console

   west build -b native_sim/native/64 ws-zephyr/applications/desk-hub -d build/desk-hub-lua-native
   mkdir -p desk-hub-sim
   cd desk-hub-sim
   ../build/desk-hub-lua-native/zephyr/zephyr.exe

Open http://127.0.0.1:8080, select an empty slot and save an example.
SDL2 development packages are required. Left/Right browses; a short combined
press selects; holding both for 600 ms goes back.

The simulator stores settings and apps in ``flash.bin`` in its working directory.
Use a dedicated directory to avoid sharing a flash image with another simulator.
Existing ``desk-hub-apps/*.lua`` files are not imported automatically; copy their
contents into the website to migrate them. The simulator never changes host Wi-Fi settings.

Build the board
---------------

.. code-block:: console

   west build -b esp32s3_rlcd_4_2/esp32s3/procpu ws-zephyr/applications/desk-hub -d build/desk-hub-lua-esp32
   west flash -d build/desk-hub-lua-esp32

Target: Waveshare ESP32-S3 4.2-inch RLCD, 400 × 312 monochrome.
With USB on the right, KEY is Left and BOOT is Right.
Select AP in device Settings for ``Desk-Hub-Setup`` at http://192.168.0.1.
Select STA to connect to a saved network. The website has no login; use a
trusted network. App sources and Wi-Fi settings persist across restarts.

Architecture
------------

Keep state, event handling and presentation separate. For example:

.. code-block:: lua

   local state = {count = 0}
   local function update(event)
     if event == "right" then state.count = state.count + 1 end
   end
   local function view()
     return {{text = tostring(state.count), x = 20, y = 80}}
   end
   return {
     render = function(event)
       update(event)
       return view()
     end
   }

* Services own networking, clock, storage and firmware operations, without widgets.
* Apps own state and handle events. Views read state and produce widgets.
* The runtime owns lifecycle, event delivery and the UI thread.
* Platform adapters hide board versus simulator differences.

Settings demonstrates this in C: ``settings_state.c`` handles navigation and
returns commands; ``settings.c`` executes them and synchronizes service state;
``settings_view.c`` updates LVGL without calling network services. Service
changes are polled in the runtime loop and refresh the view without user input.
Lua examples use ``update`` and ``view`` functions behind the existing
``render(event)`` callback. Small read-only apps can use only a view.

Reference
---------

* `Lua API and limits <docs/lua.rst>`_
* `Wi-Fi and board controls <docs/network.rst>`_
* `Firmware updates and rollback <docs/firmware.rst>`_
* `Runtime, registration and HTTP API <docs/runtime.rst>`_
* `Validation commands <docs/validation.rst>`_
