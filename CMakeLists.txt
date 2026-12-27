cmake_minimum_required(VERSION 3.20)

project(Hellforge VERSION 1.1.0 LANGUAGES C CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Hellforge MUST be configured for Win32 (x86 / 32-bit). Run build.bat or configure from an x86 MSVC Developer Prompt.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Link MSVC runtime statically so the DLL has no extra VCRUNTIME/MSVCP redist dependencies
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(IMGUI_DIR "${CMAKE_SOURCE_DIR}/third_party/imgui")
set(MINHOOK_DIR "${CMAKE_SOURCE_DIR}/third_party/minhook")

add_library(minhook STATIC
    "${MINHOOK_DIR}/src/buffer.c"
    "${MINHOOK_DIR}/src/hook.c"
    "${MINHOOK_DIR}/src/trampoline.c"
    "${MINHOOK_DIR}/src/hde/hde32.c"
)

target_include_directories(minhook PUBLIC
    "${MINHOOK_DIR}/include"
)

if(MSVC)
    target_compile_options(minhook PRIVATE /W0 /utf-8)
endif()

add_library(imgui STATIC
    "${IMGUI_DIR}/imgui.cpp"
    "${IMGUI_DIR}/imgui_draw.cpp"
    "${IMGUI_DIR}/imgui_tables.cpp"
    "${IMGUI_DIR}/imgui_widgets.cpp"
    "${IMGUI_DIR}/backends/imgui_impl_win32.cpp"
    "${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp"
)

target_include_directories(imgui PUBLIC
    "${IMGUI_DIR}"
    "${IMGUI_DIR}/backends"
)

target_compile_definitions(imgui PUBLIC
    IMGUI_DISABLE_OBSOLETE_FUNCTIONS
)

if(MSVC)
    target_compile_options(imgui PRIVATE /W0 /utf-8)
endif()

add_library(Hellforge SHARED
    src/dllmain.cpp
    src/core/Paths.cpp
    src/core/Logger.cpp
    src/config/CorruptionConfig.cpp
    src/config/ItemCreatorConfig.cpp
    src/config/ItemSpawnerConfig.cpp
    src/config/CharacterConfig.cpp
    src/config/AddressConfig.cpp
    src/overlay/Overlay.cpp
    src/overlay/RenderHook.cpp
    src/overlay/SpriteLoader.cpp
    src/overlay/HellforgeTheme.cpp
    src/hooks/CorruptionHook.cpp
    src/hooks/OnlineBlockHook.cpp
)

target_include_directories(Hellforge PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/third_party"
)

target_compile_definitions(Hellforge PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
)

if(MSVC)
    target_compile_options(Hellforge PRIVATE /W4 /utf-8 /permissive-)
endif()

target_link_libraries(Hellforge PRIVATE
    imgui
    minhook
    user32
    gdi32
    opengl32
)

set_target_properties(Hellforge PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib/$<CONFIG>"
)

add_custom_command(TARGET Hellforge POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/config"
        "$<TARGET_FILE_DIR:Hellforge>/config"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:Hellforge>/assets"
    COMMENT "Copying config and assets next to Hellforge.dll"
)
