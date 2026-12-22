cmake_minimum_required(VERSION 3.23)
set(layout existing)
set(required destination mode)
set(allowed ${required} configuration vulkan-sdk clean-build keep-composer keep-player)
include("${CMAKE_CURRENT_LIST_DIR}/Command.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/Maintenance.cmake")

# Keep the entire transaction on the project volume. Never reuse an interrupted
# workspace. Its journal and backups may be the only copies of the old SDK.
set(private "${parent}/.bg2e-maintain-${project_key}")
if(EXISTS "${private}" OR IS_SYMLINK "${private}")
    file(WRITE "${status_file}" "8")
    message(FATAL_ERROR "Unfinished SDK maintenance. Inspect ${private} and its transaction.txt before retrying.")
endif()
preflight_maintenance()
file(WRITE "${status_file}" "6")
file(MAKE_DIRECTORY "${private}")
execute_process(COMMAND "${CMAKE_COMMAND}" "-Dprivate=${private}" "-Dsdk=${sdk}"
    "-Dclean_build=${arg_clean-build}" "-Dconfiguration=${arg_configuration}" "-Dmode=${arg_mode}"
    "-Dproduct=${product_name}" "-Didentifier=${product_id}"
    "-Dkeep_composer=${arg_keep-composer}" "-Dkeep_player=${arg_keep-player}"
    -P "${CMAKE_CURRENT_LIST_DIR}/Prepare.cmake" RESULT_VARIABLE result)
if(result STREQUAL "0")
    execute_process(COMMAND "${CMAKE_COMMAND}" "-Dprivate=${private}" "-Dtarget=${target}"
        "-Dstatus_file=${status_file}" "-Darg_mode=${arg_mode}" "-Darg_configuration=${arg_configuration}"
        "-Darg_keep-composer=${arg_keep-composer}" "-Darg_keep-player=${arg_keep-player}"
        -P "${CMAKE_CURRENT_LIST_DIR}/InstallUpdate.cmake" RESULT_VARIABLE result)
endif()
if(EXISTS "${private}/transaction.txt")
    file(WRITE "${status_file}" "8")
    message(FATAL_ERROR "Publication interrupted. Preserve ${private}/backup and review ${private}/transaction.txt.")
endif()
file(REMOVE_RECURSE "${private}")
if(NOT result STREQUAL "0")
    message(FATAL_ERROR "SDK maintenance failed. See the diagnostic above.")
endif()
