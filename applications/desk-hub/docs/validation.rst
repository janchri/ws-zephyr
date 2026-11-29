Validation
----------

Check a connected board's HTTP connection handling (read-only). Close other
browser tabs first; these checks occupy all four client slots:

.. code-block:: console

   DESK_HUB_DEVICE_URL=http://192.168.10.212 python -m unittest discover -s tests/desk_hub -p test_http_device.py -v

.. code-block:: console

   python -m unittest discover -s tests/desk_hub -v
   west twister -T ws-zephyr/tests/desk_hub/buttons -T ws-zephyr/tests/desk_hub/settings -p native_sim/native/64 --inline-logs

Both ``native_sim/native/64`` and the board target should build before flashing.
Run the integration checks with a freshly built simulator binary. They start
their own simulator with temporary storage and require port 8080 to be free:

.. code-block:: console

   DESK_HUB_SIM_BINARY=/absolute/path/to/zephyr.exe python -m unittest discover -s tests/desk_hub -v
