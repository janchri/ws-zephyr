cmake_minimum_required(VERSION 3.20.0)

# Optional local Wi-Fi defaults; keep credentials out of version control.
if(BOARD MATCHES "^esp32s3_rlcd_4_2" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/wifi.conf")
  list(APPEND EXTRA_CONF_FILE "${CMAKE_CURRENT_SOURCE_DIR}/wifi.conf")
endif()

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(desk_hub)

zephyr_linker_sources(DATA_SECTIONS src/sections-ram.ld)
zephyr_linker_sources(SECTIONS src/sections-http.ld)
zephyr_iterable_section(NAME desk_hub_app GROUP DATA_REGION ${XIP_ALIGN_WITH_INPUT})

target_include_directories(app PRIVATE src/core src/script src/web src/platform src/apps
  ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_sources(app PRIVATE
  src/main.c
  src/core/app_runtime.c
  src/core/app_ui.c
  src/core/event.c
  src/platform/battery.c
  src/platform/clock.c
  src/platform/display_backend.c
  src/apps/home.c
  src/apps/selector.c
  src/script/avatar_store.c
  src/script/draw_buf.c
  src/script/hub_config.c
  src/script/lua_bindings.c
  src/script/runner.c
  src/script/scene.c
  src/script/script_util.c
  src/script/store.c
  src/web/web.c
)

file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/generated)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/index.html
  COMMAND ${PYTHON_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/prepare_web.py
    ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}/generated/index.html
  DEPENDS data/index.html data/web/app.css data/web/app.js data/web/preview_shim.lua
    tools/prepare_web.py)
add_custom_target(desk_hub_website DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/generated/index.html)
add_dependencies(app desk_hub_website)

file(GLOB DESK_HUB_DATA_BUNDLE_DEPS CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/data/apps/*.lua"
  "${CMAKE_CURRENT_SOURCE_DIR}/data/lib/*.lua"
  "${CMAKE_CURRENT_SOURCE_DIR}/data/avatars/*.lua"
  "${CMAKE_CURRENT_SOURCE_DIR}/data/memories/*.md")
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/zephyr/desk-hub-data.json.gz
  COMMAND ${PYTHON_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/prepare_data_bundle.py
    ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}/zephyr/desk-hub-data.json.gz
  DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/generated/index.html ${DESK_HUB_DATA_BUNDLE_DEPS}
    tools/prepare_data_bundle.py tools/prepare_web.py)
add_custom_target(desk_hub_data_bundle ALL
  DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/zephyr/desk-hub-data.json.gz)
if(CONFIG_BOARD_NATIVE_SIM)
  target_link_options(native_simulator INTERFACE -pthread)
  target_sources(app PRIVATE src/platform/native_network.c src/platform/native_platform.c
    src/platform/native_disk.c)
  target_sources(native_simulator INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/native_disk_host.c)
  target_compile_definitions(app PRIVATE
    DESK_HUB_WEBSITE_PATH="${CMAKE_CURRENT_BINARY_DIR}/generated/index.html"
    DESK_HUB_APPS_PATH="${CMAKE_CURRENT_SOURCE_DIR}/data/apps"
    DESK_HUB_LIB_PATH="${CMAKE_CURRENT_SOURCE_DIR}/data/lib"
    DESK_HUB_AVATARS_PATH="${CMAKE_CURRENT_SOURCE_DIR}/data/avatars"
    DESK_HUB_MEMORIES_PATH="${CMAKE_CURRENT_SOURCE_DIR}/data/memories")
  target_compile_definitions(app PRIVATE DESK_HUB_WEB_PORT=8080 DESK_HUB_WEB_HOST=\"127.0.0.1\")
endif()
target_sources_ifdef(CONFIG_DESK_HUB_EMULATOR app PRIVATE src/platform/emulator.c)

target_sources_ifdef(CONFIG_DESK_HUB_SETTINGS app PRIVATE
  src/apps/settings.c src/apps/settings_state.c src/apps/settings_view.c)

target_sources_ifdef(CONFIG_DESK_HUB_FIRMWARE_UPDATE app PRIVATE src/web/firmware.c)
target_sources_ifdef(CONFIG_INPUT_SHELL app PRIVATE src/core/shell.c)

target_sources_ifdef(CONFIG_HTTP_CLIENT app PRIVATE src/core/http_client.c src/script/http_service.c)
target_sources_ifdef(CONFIG_HTTP_SERVER app PRIVATE src/web/http_server.c)

if(CONFIG_SOC_ESP32S3)
  target_sources(app PRIVATE src/core/network.c src/platform/esp32_platform.c)
  target_compile_definitions(app PRIVATE DESK_HUB_WEB_PORT=80 DESK_HUB_WEB_HOST=NULL)
endif()

if(CONFIG_DESK_HUB_EMULATOR)
  target_sources(native_simulator INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/emulator_window.c)
endif()
