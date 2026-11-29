cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(desk_hub_settings)
target_sources(app PRIVATE src/main.c ../../../applications/desk-hub/src/apps/settings_state.c)
target_include_directories(app PRIVATE ../../../applications/desk-hub/src/core
  ../../../applications/desk-hub/src/apps)
