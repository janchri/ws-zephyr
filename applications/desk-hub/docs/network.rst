Board and Wi-Fi
---------------

.. code-block:: console

   west build -b esp32s3_rlcd_4_2/esp32s3/procpu ws-zephyr/applications/desk-hub -d build/desk-hub-lua-esp32
   west flash -d build/desk-hub-lua-esp32

In landscape with USB on the right, KEY is Left and BOOT is Right.

The ESP32 build enables Zephyr's input shell on USB serial/JTAG. Use
``input report 1 2 1`` / ``input report 1 2 0`` for a left press/release and
``input report 1 11 1`` / ``input report 1 11 0`` for right. Press both before
releasing either to select; hold both for 600 ms to return to the app menu.
These reports use the normal input subsystem and follow the physical buttons'
navigation path. The ``hub`` shell command also provides ``hub nav left|right|select|back``,
``hub status``, ``hub clock [sync]``, ``hub power [normal|saver]``, and
``hub sleep [deep]``.

The simulator also enables the shell on its native UART. It prints the
pseudo-terminal path at startup; connect to that path to enter the same
commands. Simulator settings use emulated flash in its working directory.

The serial shell also receives app lifecycle logs. Run ``log status`` to see
module levels, then use ``log enable inf desk_hub_runtime desk_hub_lua`` to
show detailed lifecycle messages. Compiled apps log ``on_entry``, ``on_run``
and ``on_exit`` start/end, return codes and durations. Lua apps log slot
launch/return and runtime errors without logging each render frame.

Settings controls **Wi-Fi**, its indented **Wi-Fi mode** option, **Standby**
(launches the configured Lua standby app), and **Auto Standby** (cycles the
inactivity timeout between Off, 5, 15, 30, and 60 minutes). Pressing any button
wakes Desk Hub from Standby and resumes the previous screen (or the App Menu
when entered from Settings). STA is the
default mode: at boot Desk Hub tries a saved profile, then the credentials in
``wifi.conf``. STA mode does not start the setup access point, including when a
connection fails. Select **AP** in device Settings to start the
``Desk-Hub-Setup`` access point at ``http://192.168.0.1``. Select **STA** to
stop the setup access point and connect to the saved or firmware-configured
network. In AP mode, the website can scan for nearby networks and save their
credentials; select STA on the device to start connecting. Use the station
address printed in the serial log to open the website in STA mode. Wi-Fi
controls are unavailable in the simulator and never access the host's Wi-Fi.
Old ``/wifi`` bookmarks redirect to the integrated Settings tab.

Credentials persist through Zephyr Settings/NVS in the storage
partition. A website-selected network is tried before optional firmware defaults
and other saved profiles. ``wifi.conf`` remains ignored by Git:

.. code-block:: kconfig

   CONFIG_WIFI_CREDENTIALS_STATIC=y
   CONFIG_WIFI_CREDENTIALS_STATIC_SSID="your-network"
   CONFIG_WIFI_CREDENTIALS_STATIC_PASSWORD="your-password"
   CONFIG_WIFI_CREDENTIALS_STATIC_TYPE_PSK=y

This local file is loaded automatically for board builds. Credentials are
embedded in firmware; rebuilding is required to change firmware defaults.
The website uses local HTTP and has no login: use a trusted network. Mutating
app API requests require ``X-Desk-Hub: 1`` and cross-origin access is not enabled.
The simulator never changes host Wi-Fi settings.
