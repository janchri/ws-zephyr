# SPDX-License-Identifier: Apache-2.0

# Sysbuild configures the application in a separate CMake process, where BOARD
# is not yet available when the application's CMakeLists.txt starts.
if(BOARD MATCHES "^esp32s3_rlcd_4_2" AND EXISTS "${APP_DIR}/wifi.conf")
  list(APPEND ${DEFAULT_IMAGE}_EXTRA_CONF_FILE "${APP_DIR}/wifi.conf")
  list(REMOVE_DUPLICATES ${DEFAULT_IMAGE}_EXTRA_CONF_FILE)
  set(${DEFAULT_IMAGE}_EXTRA_CONF_FILE "${${DEFAULT_IMAGE}_EXTRA_CONF_FILE}" CACHE INTERNAL "" FORCE)
endif()
