option(BG2E_PHYSICS_DOUBLE_PRECISION "Use double positions in the CPU physics backend" OFF)

# Scope upstream's C++ standard, options and BUILD_SHARED_LIBS to Jolt.
function(bg2e_add_jolt)
    set(PHYSICS_REPO_ROOT "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../third_party/jolt")
    set(BUILD_SHARED_LIBS OFF)
    set(ENABLE_OBJECT_STREAM OFF)
    set(CPP_EXCEPTIONS_ENABLED ON)
    set(DISABLE_CUSTOM_ALLOCATOR OFF)
    set(DOUBLE_PRECISION "${BG2E_PHYSICS_DOUBLE_PRECISION}")
    include("${PHYSICS_REPO_ROOT}/Jolt/Jolt.cmake")
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        # GCC 16 warns about the inlined IsSensor() load in Jolt's vehicle hit collectors.
        set_property(SOURCE "${JOLT_PHYSICS_ROOT}/Physics/Vehicle/VehicleCollisionTester.cpp"
            APPEND PROPERTY COMPILE_OPTIONS -Wno-stringop-overflow)
    endif()
    set_target_properties(Jolt PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
        CXX_STANDARD 20)
    install(FILES "${PHYSICS_REPO_ROOT}/LICENSE" DESTINATION licenses/jolt COMPONENT Distribution)
endfunction()

bg2e_add_jolt()

if(WIN32 AND MSVC)
    # The engine uses /MD in Debug. Match its CRT in Jolt and its consumers.
    foreach(property IN ITEMS COMPILE_DEFINITIONS INTERFACE_COMPILE_DEFINITIONS)
        get_target_property(definitions Jolt ${property})
        list(REMOVE_ITEM definitions "$<$<CONFIG:Debug>:_DEBUG>")
        set_property(TARGET Jolt PROPERTY ${property} "${definitions}")
    endforeach()
endif()

add_library(bg2e_physics OBJECT src/bg2e/physics/World.cpp)
target_include_directories(bg2e_physics PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include" ${VULKAN_INCLUDE_PATH})
target_link_libraries(bg2e_physics PRIVATE Jolt::Jolt)
# Inline data from backend headers is instantiated in the adapter as well as Jolt.
set_target_properties(bg2e_physics PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
if(WIN32)
    # These objects are part of the engine DLL. Match common.hpp's export convention.
    target_compile_definitions(bg2e_physics PRIVATE _WINDLL)
endif()
if(MSVC)
    target_compile_options(Jolt PUBLIC /Zc:__cplusplus /bigobj /fp:precise)
endif()
