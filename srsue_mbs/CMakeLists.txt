#
# Copyright 2013-2023 Software Radio Systems Limited
#
# This file is part of srsRAN
#
# srsRAN is free software: you can redistribute it and/or modify
# it under the terms of the GNU Affero General Public License as
# published by the Free Software Foundation, either version 3 of
# the License, or (at your option) any later version.
#
# srsRAN is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU Affero General Public License for more details.
#
# A copy of the GNU Affero General Public License can be found in
# the LICENSE file in the top-level directory of this distribution
# and at http://www.gnu.org/licenses/.
#

cmake_minimum_required(VERSION 3.5)

project(srsue_mbs)

# 5G MBS UE Implementation for 3GPP Release 17
# Basic UE reception and decoding functionality

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Include directories
include_directories(hdr)
include_directories(../lib/include)
include_directories(../srsue/hdr)

# Add subdirectories
add_subdirectory(src/phy)
add_subdirectory(src/stack/mac_mbs)
add_subdirectory(src/stack/rrc_mbs)

# Main executable
set(SOURCES
    src/main_mbs.cc
    src/ue_mbs.cc
    src/mbs_recorder.cc
)

add_executable(srsue_mbs ${SOURCES})

# MBS Recorder executable
add_executable(mbs_recorder
    src/mbs_recorder_main.cc
    src/mbs_recorder.cc
)

# Link libraries
# Link libraries
target_link_libraries(srsue_mbs
    srsran_common
    srsran_phy
    srsran_radio
    srsran_ue
    srsran_asn1
    srslog
    jsoncpp
    ${CMAKE_THREAD_LIBS_INIT}
)

# Link libraries for recorder
target_link_libraries(mbs_recorder
    srsran_common
    srsran_phy
    srsran_radio
    srslog
    jsoncpp
    ${CMAKE_THREAD_LIBS_INIT}
)

# Install targets
install(TARGETS srsue_mbs mbs_recorder DESTINATION bin)

# Configuration files
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/ue_mbs.conf.example
    ${CMAKE_BINARY_DIR}/ue_mbs.conf.example
    COPYONLY
)
