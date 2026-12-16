cmake_minimum_required(VERSION 3.23)
include("${CMAKE_CURRENT_LIST_DIR}/Project.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/Maintenance.cmake")
get_filename_component(parent "${target}" DIRECTORY)
get_filename_component(scratch_parent "${private}" DIRECTORY)
if(NOT parent STREQUAL scratch_parent OR NOT private MATCHES "/[.]bg2e-maintain-[a-f0-9]+$"
   OR IS_SYMLINK "${private}" OR IS_SYMLINK "${private}/project"
   OR NOT IS_DIRECTORY "${private}/project" OR EXISTS "${private}/backup"
   OR EXISTS "${private}/transaction.txt")
    message(FATAL_ERROR "Invalid maintenance workspace")
endif()
# Detect local edits, redirected destinations and changed project versions
# between initial admission and completion of the native builds.
preflight_maintenance()
install_maintenance("${private}/project")
