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
# More arguments to its configuration, such as -DCONFIG_RELEASE=y.
set(PBL_CMAKE_ARGS "" CACHE STRING "Arguments to the PebbleOS application's configuration")
# Its build needs a recent CMake and Python with the PebbleOS requirements.
set(PBL_VENV ${pbl_base}/.venv CACHE PATH "Python environment of the PebbleOS build")
find_program(PBL_CMAKE cmake HINTS ${PBL_VENV}/bin NO_DEFAULT_PATH)
if(NOT PBL_CMAKE)
  set(PBL_CMAKE ${CMAKE_COMMAND})
endif()

set(pbl_args ${PBL_CMAKE_ARGS})
# Without ESP-IDF's controller, as on QEMU, the firmware's host takes a fake one.
if(NOT CONFIG_BT_CONTROLLER_ENABLED)
  list(APPEND pbl_args -DCONFIG_NIMBLE_HCI_FAKE=y)
endif()

string(REGEX REPLACE "gcc$" "" cross_compile ${CMAKE_C_COMPILER})
# A build directory for each application: CMake ties one to its source.
string(MAKE_C_IDENTIFIER ${PBL_APP} pbl_app_id)
set(pbl_bin ${CMAKE_BINARY_DIR}/pebbleos/${pbl_app_id})

# The build runs the environment's tools, such as nanopb_generator.
set(pbl_env ${CMAKE_COMMAND} -E env "PATH=${PBL_VENV}/bin:$ENV{PATH}")

ExternalProject_Add(pebbleos_fw
  SOURCE_DIR ${pbl_base}/${PBL_APP}
  BINARY_DIR ${pbl_bin}
  CMAKE_COMMAND ${pbl_env} ${PBL_CMAKE}
  CMAKE_GENERATOR Ninja
  CMAKE_ARGS
    -DBOARD=watchy
    -DPebbleOS_DIR=${pbl_base}/cmake
    -DCROSS_COMPILE=${cross_compile}
    -DPython3_EXECUTABLE=${PBL_VENV}/bin/python
    -DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
    ${pbl_args}
  BUILD_COMMAND ${pbl_env} ${PBL_CMAKE} --build ${pbl_bin}
  BUILD_ALWAYS ON
  INSTALL_COMMAND ""
  BUILD_BYPRODUCTS ${pbl_bin}/pebbleos.o ${pbl_bin}/system_resources.pbpack
  USES_TERMINAL_BUILD ON
)

add_dependencies(${COMPONENT_LIB} pebbleos_fw)
target_link_libraries(${COMPONENT_LIB} INTERFACE ${pbl_bin}/pebbleos.o)

# The watch firmware's resources, in their first bank: the start of the
# partition its flash is (see boards/watchy/partitions.h).
if(PBL_APP STREQUAL "pebble")
  partition_table_get_partition_info(pebble_offset "--partition-name pebble" "offset")
  esptool_py_flash_target_image(flash pebble_resources ${pebble_offset}
                                ${pbl_bin}/system_resources.pbpack)
endif()
