cmake_minimum_required(VERSION 3.20)
project(RemasteredLaraInClassic LANGUAGES CXX ASM_MASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "RemasteredLaraInClassic targets 64-bit Windows (x64) only.")
endif()

add_library(hid SHARED
    src/dllmain.cpp
    src/proxy/hid.def
    src/proxy/hid_proxy.asm
    src/proxy/hid_proxy.cpp
    src/core/log.cpp
    src/core/config.cpp
    src/core/version.cpp
    src/hooks/iat_hook.cpp
    src/hooks/dll_hooks.cpp
    src/runtime/hybrid_trm.cpp
)

target_include_directories(hid PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(hid PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
)

if(MSVC)
    target_compile_options(hid PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive- /EHsc>
    )
    # Static CRT (/MT) so the mod has zero external MSVC runtime DLL dependencies
    set_property(TARGET hid PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

target_link_libraries(hid PRIVATE
    bcrypt
)

# Output directly as hid.dll
set_target_properties(hid PROPERTIES
    OUTPUT_NAME "hid"
    PREFIX ""
)
