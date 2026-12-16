cmake_minimum_required(VERSION 3.23)
include("${CMAKE_CURRENT_LIST_DIR}/Project.cmake")
get_filename_component(parent "${target}" DIRECTORY)
get_filename_component(scratch_parent "${private}" DIRECTORY)
if(NOT parent STREQUAL scratch_parent OR NOT private MATCHES "/[.]bg2e-create-[a-zA-Z0-9]+$"
   OR IS_SYMLINK "${private}" OR IS_SYMLINK "${private}/project"
   OR NOT IS_DIRECTORY "${private}/project" OR EXISTS "${private}/original")
    message(FATAL_ERROR "Invalid private project directory")
endif()
publish_project("${private}" "${target}")
