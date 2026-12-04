# SPDX-FileCopyrightText: 2026 Core Devices LLC
# SPDX-License-Identifier: Apache-2.0

idf_component_register(
  SRCS main.c
  REQUIRES pebbleos_host watchy
)

include(ExternalProject)

get_filename_component(pbl_base ${CMAKE_CURRENT_LIST_DIR}/../../../.. ABSOLUTE)

# The application of PebbleOS to build: the watch firmware, or a sample.
set(PBL_APP pebble CACHE STRING "PebbleOS application to build, relative to the PebbleOS tree")
# Its build needs a recent CMake and Python with the PebbleOS requirements.
set(PBL_VENV ${pbl_base}/.venv CACHE PATH "Python environment of the PebbleOS build")
find_program(PBL_CMAKE cmake HINTS ${PBL_VENV}/bin NO_DEFAULT_PATH)
if(NOT PBL_CMAKE)
  set(PBL_CMAKE ${CMAKE_COMMAND})
endif()

string(REGEX REPLACE "gcc$" "" cross_compile ${CMAKE_C_COMPILER})
# A build directory for each application: CMake ties one to its source.
string(MAKE_C_IDENTIFIER ${PBL_APP} pbl_app_id)
set(pbl_bin ${CMAKE_BINARY_DIR}/pebbleos/${pbl_app_id})

ExternalProject_Add(pebbleos_fw
  SOURCE_DIR ${pbl_base}/${PBL_APP}
  BINARY_DIR ${pbl_bin}
  CMAKE_COMMAND ${PBL_CMAKE}
  CMAKE_GENERATOR Ninja
  CMAKE_ARGS
    -DBOARD=watchy
    -DPebbleOS_DIR=${pbl_base}/cmake
    -DCROSS_COMPILE=${cross_compile}
    -DPython3_EXECUTABLE=${PBL_VENV}/bin/python
    -DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
  BUILD_COMMAND ${PBL_CMAKE} --build ${pbl_bin}
  BUILD_ALWAYS ON
  INSTALL_COMMAND ""
  BUILD_BYPRODUCTS ${pbl_bin}/pebbleos.o
  USES_TERMINAL_BUILD ON
)

add_dependencies(${COMPONENT_LIB} pebbleos_fw)
target_link_libraries(${COMPONENT_LIB} INTERFACE ${pbl_bin}/pebbleos.o)
