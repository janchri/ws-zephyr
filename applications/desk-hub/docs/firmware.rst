MCUboot build (ESP32-S3)
-----------------------

Build a signed application and MCUboot together from the west workspace root:

.. code-block:: console

   west build --sysbuild -b esp32s3_rlcd_4_2/esp32s3/procpu ws-zephyr/applications/desk-hub -d build/desk-hub-mcuboot
   west flash -d build/desk-hub-mcuboot --esp-device /dev/ttyACM0

This is opt-in: builds without ``--sysbuild`` retain the standalone firmware
layout, and the native simulator uses its usual build command. Flash the entire
sysbuild on the first migration; its bootloader goes at 0 and its signed
application goes at 0x20000. Flashing the standalone image at 0 replaces MCUboot.
No whole-chip erase is needed for the migration.

The 16 MiB flash layout is shared by the application and MCUboot:

=====================  ==========  =========
Partition              Offset      Size
=====================  ==========  =========
MCUboot                0x000000    64 KiB
System reserved        0x010000    64 KiB
Primary firmware       0x020000    2 MiB
Secondary firmware     0x220000    2 MiB
LittleFS storage       0x420000    11.5625 MiB
NVS settings           0xFB0000    192 KiB
Coredump               0xFFF000    4 KiB
=====================  ==========  =========

The settings address is unchanged. The application and bootloader must be
flashed together when migrating from the previous layout. Do not boot old
firmware with the new layout: its update slot overlaps LittleFS storage. The
LittleFS image is provisioned separately as described in the README. Flashing
that image replaces saved apps; firmware updates do not replace it. Swap-using-move
reserves space inside the primary slot for swapping and image trailers, so the
maximum firmware image is smaller than 2 MiB.

Sysbuild signs images with MCUboot's default RSA development key. For a private
signing key, configure it at sysbuild generation time:

.. code-block:: console

   west build --sysbuild -b esp32s3_rlcd_4_2/esp32s3/procpu ws-zephyr/applications/desk-hub -d build/desk-hub-mcuboot-private -- -DSB_CONFIG_BOOT_SIGNATURE_KEY_FILE=\"/absolute/path/to/signing-key.pem\"

The default public development key is suitable for local testing. MCUboot image
signatures do not enable ESP32 hardware Secure Boot, flash encryption or eFuse
changes. Firmware version comes from ``VERSION``; increment it for releases.

Firmware upload and confirmation are in **Settings → Firmware**:

1. If the initial image is unconfirmed, choose **Keep this firmware** first.
2. Select ``build/desk-hub-mcuboot/desk-hub/zephyr/zephyr.signed.bin`` and upload it.
3. Choose **Restart and test**. MCUboot checks the signature before booting it.
4. Test the display, Lua apps and website. Choose **Keep this firmware** to
   confirm it, or **Restart and revert** to return to the previous image.

There is no automatic confirmation. An unconfirmed test image reverts on its
next reset, including a power cycle if its website is unavailable. Confirmation
ends automatic rollback. Uploading another image is blocked until the running
image is confirmed and no upgrade is pending, preserving the rollback image.
A hardware reset is still required if failed firmware cannot serve the website.

Uploads stream directly into the secondary slot with a bounded flash buffer.
The server requires a known content length, bounds the image to the usable slot,
checks MCUboot header/TLV structure, and schedules a **test** upgrade only after
the complete image is written. Cryptographic signature verification happens in
MCUboot at restart; a rejected image leaves the previous firmware bootable.
Upload the application ``zephyr.signed.bin``, not the bootloader, unsigned
binary, padded/confirmed image or a combined flash image. This build uses
RSA-2048 signatures. Use an image built for this exact board and flash layout.

The firmware API (MCUboot board builds only):

* ``GET /api/firmware``: version, confirmation state, next boot action and upload limit.
* ``PUT /api/firmware``: signed image bytes, with ``Content-Length`` and ``X-Desk-Hub: 1``.
* ``POST /api/firmware/confirm``: explicitly keep the running image.
* ``POST /api/firmware/reboot``: restart after sending the HTTP response.

Data & Assets updates (**Settings → Data & Assets**):

Every build also generates a gzip-compressed ``desk-hub-data.json.gz`` bundle
next to ``zephyr.signed.bin`` (via ``tools/prepare_data_bundle.py``). Uploading
it in **Settings → Data & Assets** decompresses it in the browser and
incrementally writes only changed ``apps/``, ``lib/``, ``avatars/`` and
``index.html`` (via ``PUT /api/web``) without erasing saved App Slots (1–8),
``/data/hub.cfg``, Wi-Fi credentials, or (unless checked) ``memories/*.md``.

Firmware routes are unavailable on standalone and simulator builds. The local
website has no login; anyone able to access it can request updates, confirmation
or restart. Use it on a trusted network. Saved Wi-Fi settings and LittleFS apps
survive firmware swaps. Older firmware reads the old NVS app slots, so subsequent
LittleFS edits are not reflected after rollback.
