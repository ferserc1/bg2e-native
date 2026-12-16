# Only the private SDK build consumes these paths. Never ship this file.
include("${CMAKE_CURRENT_LIST_DIR}/Toolchain.cmake")

get_filename_component(tool_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/native-$<CONFIG>.cmake" CONTENT
"set(ENGINE_FILE [==[$<TARGET_FILE:bg2e>]==])
set(LINK_FILE [==[$<TARGET_LINKER_FILE:bg2e>]==])
set(SDL_LIBRARY [==[${SDL2_LIBRARY}]==])
set(TOOL_DIR [==[${tool_dir}]==])
set(ARCH ${cpu})
set(COMPILER_ID ${CMAKE_CXX_COMPILER_ID})
set(COMPILER_VERSION ${CMAKE_CXX_COMPILER_VERSION})
set(RUNTIME ${runtime})
set(DEPLOYMENT [==[${deployment}]==])
")
