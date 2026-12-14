# CMake
#
# Copyright 2026 MicroEJ Corp. All rights reserved.
# Use of this source code is governed by a BSD-style license that can be found with this software.
# Build: 7E4D1F7C

# Adds the LLFS implementation to the CMake target named by the target variable. The VEE Port
# sets target, then includes this file. The VEE Port adds the sources of its file system helper
# (fs_helper.h) and the include directory of its veeport_configuration.h.

include_guard()

if(NOT DEFINED target)
	message(FATAL_ERROR "Set the target variable to the CMake target of the VEE Port before including this file.")
endif()

target_sources(${target} PRIVATE
	${CMAKE_CURRENT_LIST_DIR}/src/LLFS_File_impl.c
	${CMAKE_CURRENT_LIST_DIR}/src/LLFS_impl.c
	${CMAKE_CURRENT_LIST_DIR}/src/LLFS_resource_jobs.c
)

# The file system helper of the VEE Port includes fs_configuration.h and fs_helper.h.
target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_LIST_DIR}/inc)
