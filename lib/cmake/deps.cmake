# Exports include directories and source files from third party dependencies
# - BG2E_THIRD_PARTY_INCLUDE_PATH
# - BG2E_THIRD_PARTY_SRC

set(THIRD_PARTY_PATH "${CMAKE_CURRENT_LIST_DIR}/../third_party")

# Manifold 3.5.5 C++ core. There are no optional or downloaded dependencies.
set(BG2E_MANIFOLD_DIR "${THIRD_PARTY_PATH}/manifold")
add_library(bg2e_manifold STATIC
    "${BG2E_MANIFOLD_DIR}/src/boolean3.cpp"
    "${BG2E_MANIFOLD_DIR}/src/boolean_result.cpp"
    "${BG2E_MANIFOLD_DIR}/src/constructors.cpp"
    "${BG2E_MANIFOLD_DIR}/src/csg_tree.cpp"
    "${BG2E_MANIFOLD_DIR}/src/edge_op.cpp"
    "${BG2E_MANIFOLD_DIR}/src/execution_impl.cpp"
    "${BG2E_MANIFOLD_DIR}/src/face_op.cpp"
    "${BG2E_MANIFOLD_DIR}/src/impl.cpp"
    "${BG2E_MANIFOLD_DIR}/src/manifold.cpp"
    "${BG2E_MANIFOLD_DIR}/src/minkowski.cpp"
    "${BG2E_MANIFOLD_DIR}/src/polygon.cpp"
    "${BG2E_MANIFOLD_DIR}/src/properties.cpp"
    "${BG2E_MANIFOLD_DIR}/src/quickhull.cpp"
    "${BG2E_MANIFOLD_DIR}/src/sdf.cpp"
    "${BG2E_MANIFOLD_DIR}/src/smoothing.cpp"
    "${BG2E_MANIFOLD_DIR}/src/sort.cpp"
    "${BG2E_MANIFOLD_DIR}/src/subdivision.cpp"
    "${BG2E_MANIFOLD_DIR}/src/tree2d.cpp"
)
set_target_properties(bg2e_manifold PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)
target_include_directories(bg2e_manifold SYSTEM PUBLIC "${BG2E_MANIFOLD_DIR}/include")
target_compile_definitions(bg2e_manifold PUBLIC MANIFOLD_PAR=-1)
if(MSVC)
    target_compile_definitions(bg2e_manifold PRIVATE NOMINMAX)
    target_compile_options(bg2e_manifold PRIVATE /bigobj /fp:precise)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(bg2e_manifold PRIVATE
        -ffp-contract=off
        "$<$<CXX_COMPILER_ID:AppleClang,Clang>:-Wno-shorten-64-to-32>"
    )
endif()

# bg2io
file(GLOB BG2IO_SRC "${THIRD_PARTY_PATH}/bg2-io/*.c")
set(BG2IO_INCLUDE "${THIRD_PARTY_PATH}/bg2-io")

# bg2-scene
file(GLOB BG2SCENE_SRC "${THIRD_PARTY_PATH}/bg2-scene/*.cpp")
set(BG2SCENE_INCLUDE "${THIRD_PARTY_PATH}/bg2-scene")

# imgui
file(GLOB IMGUI_SRC "${THIRD_PARTY_PATH}/imgui/*.cpp")
set(IMGUI_INCLUDE "${THIRD_PARTY_PATH}/imgui")
if(APPLE)
    # Metal renderer from the same pinned revision as the vendored ImGui core.
    list(APPEND IMGUI_SRC "${THIRD_PARTY_PATH}/imgui/imgui_impl_metal.mm")
    set_source_files_properties(
        "${THIRD_PARTY_PATH}/imgui/imgui_impl_metal.mm"
        PROPERTIES COMPILE_DEFINITIONS "IMGUI_IMPL_METAL_CPP"
                   COMPILE_OPTIONS "-fobjc-arc"
    )
    set_source_files_properties(
        "${CMAKE_CURRENT_LIST_DIR}/../src/bg2e/ui/ImGuiMetalBackend.cpp"
        PROPERTIES COMPILE_DEFINITIONS "IMGUI_IMPL_METAL_CPP"
    )
endif()

# nativefiledialog
if(APPLE)
    set(NFD_SRC "${THIRD_PARTY_PATH}/nativefiledialog/src/nfd_cocoa.m")
    enable_language(OBJC)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 20)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    set_source_files_properties("${NFD_SRC}"
        PROPERTIES LANGUAGE OBJC
    )
elseif(UNIX AND NOT APPLE)
    set(NFD_SRC "${THIRD_PARTY_PATH}/nativefiledialog/src/nfd_gtk.cpp")
else()
    set(NFD_SRC "${THIRD_PARTY_PATH}/nativefiledialog/src/nfd_win.cpp")
endif()
set(NFD_INCLUDE "${THIRD_PARTY_PATH}/nativefiledialog/src/include")

# stb_image
set(STBIMAGE_INCLUDE "${THIRD_PARTY_PATH}/stb_image")

# Independently vendored stb_truetype; implementation is private in TextFont.cpp.
set(STBTRUETYPE_INCLUDE "${THIRD_PARTY_PATH}/stb_truetype")

# tinyobj
set(TINYOBJ_INCLUDE "${THIRD_PARTY_PATH}/tinyobj")

# cgltf
set(CGLTF_INCLUDE "${THIRD_PARTY_PATH}/cgltf")

# xatlas
set(XATLAS_INCLUDE "${THIRD_PARTY_PATH}/xatlas/src")
set(XATLAS_SRC "${THIRD_PARTY_PATH}/xatlas/src/xatlas.cpp")

# metal-cpp (header-only, macOS only)
set(METALCPP_INCLUDE "${THIRD_PARTY_PATH}/metal-cpp")

# iryku_smaa (header-only, precomputed SMAA AreaTex/SearchTex data)
set(IRYKU_SMAA_INCLUDE "${THIRD_PARTY_PATH}/iryku_smaa")

# Export final variables
set(BG2E_THIRD_PARTY_INCLUDE_PATH
    "${BG2IO_INCLUDE}"
    "${BG2SCENE_INCLUDE}"
    "${IMGUI_INCLUDE}"
    "${NFD_INCLUDE}"
    "${STBIMAGE_INCLUDE}"
    "${STBTRUETYPE_INCLUDE}"
    "${TINYOBJ_INCLUDE}"
    "${CGLTF_INCLUDE}"
    "${XATLAS_INCLUDE}"
    "${METALCPP_INCLUDE}"
    "${IRYKU_SMAA_INCLUDE}"
    #"${SIMDJSON_INCLUDE}"
    #"${FASTGLTF_INCLUDE}"
    # Other dependency paths
)

set(BG2E_THIRD_PARTY_SRC
    ${BG2IO_SRC}
    ${BG2SCENE_SRC}
    ${IMGUI_SRC}
    ${NFD_SRC}
    ${XATLAS_SRC}
    #${SIMDJSON_SRC}
    #${FASTGLTF_SRC}
    # other dependency paths
)

# FidelityFX SDK (Linux and Windows only, not macOS)
if(NOT APPLE)
    if(UNIX AND NOT APPLE)
        # Build the Linux port of FidelityFX_SC before the SDK, so FFX_SC_EXECUTABLE resolves
        add_subdirectory("${THIRD_PARTY_PATH}/FidelityFX_SC_Linux" ffx_sc_linux_build)
        set(FFX_SC_EXECUTABLE "$<TARGET_FILE:ffx_sc_linux>" CACHE STRING "" FORCE)
    endif()

    set(FFX_API_BACKEND   "VK_X64")
    set(FFX_API_VK        ON)  # Required: not set by the SDK itself, checked on first line of vk/CMakeLists.txt
    set(FFX_FSR3          ON)  # Enables FSR3Upscaler, FrameInterpolation, OpticalFlow automatically
    set(FFX_BUILD_AS_DLL  OFF)
    set(FFX_AUTO_COMPILE_SHADERS ON CACHE BOOL "" FORCE)

    # The FFX static libraries are linked into libbg2e.so (a shared object),
    # so they must be compiled as position-independent code.
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    # Suppress all warnings from the vendored FidelityFX SDK (third-party code).
    set(_saved_cxx_flags "${CMAKE_CXX_FLAGS}")
    if(MSVC)
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /w")
    else()
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -w")
    endif()
    add_subdirectory("${THIRD_PARTY_PATH}/FidelityFX-SDK-1.1.4/sdk" ffx_sdk)
    set(CMAKE_CXX_FLAGS "${_saved_cxx_flags}")

    if(UNIX AND NOT APPLE)
        # Ensure ffx_sc_linux is built before the shader permutation step runs
        add_dependencies(ffx_shader_permutations_vk ffx_sc_linux)
    endif()

    # FFX_PLATFORM_NAME is "x64" when FFX_API_BACKEND=VK_X64 (set by toolchain.cmake inside the SDK)
    set(BG2E_FFX_INCLUDE_PATH "${THIRD_PARTY_PATH}/FidelityFX-SDK-1.1.4/sdk/include")
    set(BG2E_FFX_LINK_LIBRARIES
        ffx_fsr3_x64
        ffx_backend_vk_x64
    )
endif()
