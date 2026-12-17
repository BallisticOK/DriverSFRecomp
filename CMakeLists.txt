# DriverSFRecomp - ReXGlue Recompiled Project
#
# The SDK package provides rexglue_project and the rexglue_setup_* functions.

cmake_minimum_required(VERSION 3.25)
project(DriverSFRecomp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (REXSDK_DIR)
  add_subdirectory("${REXSDK_DIR}" rexglue-sdk)
else ()
  find_package(rexglue 0.15.0 REQUIRED CONFIG)
endif ()
rexglue_project(DriverSFRecomp OUTPUT_DIR generated/default)

# Host sources. src/main.cpp stays on the executable.
set(DRIVERSFRECOMP_HOST_SOURCES src/DriverSFRecomp_hooks.cpp src/lan_address.cpp src/lan_config.cpp src/lan_identity.cpp src/lan_multiplayer.cpp src/lan_options.cpp src/lan_protocol.cpp src/lan_service.cpp src/lan_sessions.cpp src/lan_receive.cpp src/server_list.cpp src/server_list_hooks.cpp src/server_directory.cpp
  src/lan_streams.cpp src/lan_stats.cpp src/lan_stats_hooks.cpp src/native_options.cpp src/pc_settings.cpp src/test_control.cpp)

option(DRIVERSF_MENU_TRACE "Trace the title's menu scripting API (development only)" OFF)
if (DRIVERSF_MENU_TRACE)
  list(APPEND DRIVERSFRECOMP_HOST_SOURCES src/native_menu_trace.cpp)
endif ()

# OBJECT and never STATIC, an archive drops the REX_EXPORT symbols.
add_library(DriverSFRecomp_common OBJECT ${DRIVERSFRECOMP_HOST_SOURCES})
rexglue_setup_host_library(DriverSFRecomp_common)
if (DRIVERSF_MENU_TRACE)
  target_compile_definitions(DriverSFRecomp_common PRIVATE DRIVERSF_MENU_TRACE)
endif ()

if (WIN32)
  add_executable(DriverSFRecomp WIN32 src/main.cpp)
else ()
  add_executable(DriverSFRecomp src/main.cpp)
endif ()

rexglue_setup_target(DriverSFRecomp)
target_link_libraries(DriverSFRecomp PRIVATE DriverSFRecomp_common)
if(WIN32)
  target_link_libraries(DriverSFRecomp PRIVATE iphlpapi ws2_32)
endif()
