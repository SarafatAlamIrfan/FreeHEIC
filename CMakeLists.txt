# FreeHEIC - open-source HEIC/HEVC support for Windows
# SPDX-License-Identifier: LGPL-3.0-or-later
#
# Windows build (Visual Studio 2022 + vcpkg):
#   cmake -B build -A x64 -DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%/scripts/buildsystems/vcpkg.cmake ^
#         -DVCPKG_TARGET_TRIPLET=x64-windows-static
#   cmake --build build --config Release
#
# Linux (tests of the platform-neutral core only):
#   cmake -B build -DFREEHEIC_TESTS_ONLY=ON && cmake --build build && ctest --test-dir build

cmake_minimum_required(VERSION 3.21)
project(FreeHEIC VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(FREEHEIC_TESTS_ONLY "Build only the platform-neutral core and its tests" OFF)
option(FREEHEIC_BUILD_TESTS "Build tests" ON)

# ---- Dependencies ----
if(FREEHEIC_TESTS_ONLY)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(HEIF REQUIRED IMPORTED_TARGET libheif)
    pkg_check_modules(DE265 REQUIRED IMPORTED_TARGET libde265)
    set(FREEHEIC_HEIF_TARGET PkgConfig::HEIF)
    set(FREEHEIC_DE265_TARGET PkgConfig::DE265)
else()
    # Some libde265/libheif CMake configs reference Threads::Threads without
    # finding it themselves.
    find_package(Threads REQUIRED)
    find_package(libheif CONFIG REQUIRED)
    find_package(libde265 CONFIG REQUIRED)
    set(FREEHEIC_HEIF_TARGET heif)
    set(FREEHEIC_DE265_TARGET de265)
    if(NOT TARGET de265 AND TARGET libde265)
        set(FREEHEIC_DE265_TARGET libde265)
    endif()
    # Static libraries must not be declared __declspec(dllimport).
    get_target_property(_heif_type ${FREEHEIC_HEIF_TARGET} TYPE)
    if(_heif_type STREQUAL "STATIC_LIBRARY")
        add_compile_definitions(LIBHEIF_STATIC_BUILD)
    endif()
    get_target_property(_de265_type ${FREEHEIC_DE265_TARGET} TYPE)
    if(_de265_type STREQUAL "STATIC_LIBRARY")
        add_compile_definitions(LIBDE265_STATIC_BUILD)
    endif()
endif()

if(MSVC)
    # C++ only: these flags must not reach the resource compiler (rc.exe).
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/W4> $<$<COMPILE_LANGUAGE:CXX>:/permissive-> $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
endif()
if(MINGW)
    # Self-contained binaries: no libstdc++/libgcc/winpthread DLLs needed.
    add_link_options(-static -static-libgcc -static-libstdc++)
endif()
if(WIN32)
    add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00 _CRT_SECURE_NO_WARNINGS)
endif()

# ---- Platform-neutral core ----
add_library(freeheic_image STATIC
    src/common/heic_image.cpp
    src/common/image_scale.cpp
    src/common/jpeg_exif.cpp)
target_include_directories(freeheic_image PUBLIC src/common)
target_link_libraries(freeheic_image PUBLIC ${FREEHEIC_HEIF_TARGET})

add_library(freeheic_video STATIC src/common/hevc_stream.cpp)
target_include_directories(freeheic_video PUBLIC src/common)
target_link_libraries(freeheic_video PUBLIC ${FREEHEIC_DE265_TARGET})
if(NOT WIN32)
    find_package(Threads REQUIRED)
    target_link_libraries(freeheic_video PUBLIC Threads::Threads)
endif()

if(MSVC)
    # Static CRT so the DLLs have no runtime dependencies (matches the
    # x64-windows-static vcpkg triplet).
    set_property(TARGET freeheic_image freeheic_video PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# ---- Windows components ----
if(WIN32 AND NOT FREEHEIC_TESTS_ONLY)
    add_library(freeheic_com STATIC src/common/com_util.cpp)
    target_include_directories(freeheic_com PUBLIC src/common)
    target_link_libraries(freeheic_com PUBLIC ole32 shell32 advapi32)

    # Version resources (with the FreeHEIC icon): one for DLLs, one for programs.
    set(FREEHEIC_ICON "${CMAKE_CURRENT_SOURCE_DIR}/resources/freeheic.ico")
    file(TO_NATIVE_PATH "${FREEHEIC_ICON}" FREEHEIC_ICON)
    string(REPLACE "\\" "\\\\" FREEHEIC_ICON "${FREEHEIC_ICON}")
    set(FREEHEIC_FILETYPE VFT_DLL)
    configure_file(src/version.rc.in ${CMAKE_BINARY_DIR}/version.rc @ONLY)
    set(FREEHEIC_FILETYPE VFT_APP)
    configure_file(src/version.rc.in ${CMAKE_BINARY_DIR}/app.rc @ONLY)

    # WIC decoder + Explorer thumbnail provider
    add_library(FreeHeicCodec SHARED
        src/codec/dllmain.cpp
        src/codec/wic_decoder.cpp
        src/codec/thumbnail_provider.cpp
        src/exports.def
        ${CMAKE_BINARY_DIR}/version.rc)
    target_link_libraries(FreeHeicCodec PRIVATE freeheic_image freeheic_com windowscodecs uuid gdi32)

    # Media Foundation HEVC decoder
    add_library(FreeHevcDecoder SHARED
        src/video/dllmain.cpp
        src/video/hevc_mft.cpp
        src/exports.def
        ${CMAKE_BINARY_DIR}/version.rc)
    target_link_libraries(FreeHevcDecoder PRIVATE freeheic_video freeheic_com mfplat mfuuid uuid)

    # Converter used by the "Convert to JPG" menu entry
    add_executable(heic2jpg WIN32 src/tools/heic2jpg.cpp ${CMAKE_BINARY_DIR}/app.rc)
    target_link_libraries(heic2jpg PRIVATE freeheic_image windowscodecs ole32 shell32)
    # Installation checker / end-to-end test
    add_executable(FreeHeicCheck src/tools/freeheic_check.cpp ${CMAKE_BINARY_DIR}/app.rc)
    target_include_directories(FreeHeicCheck PRIVATE src/common)
    target_link_libraries(FreeHeicCheck PRIVATE windowscodecs ole32 shlwapi gdi32 mfplat mfreadwrite mfuuid uuid)
    if(MSVC)
        # Media Foundation is missing on Windows "N" editions; load it lazily.
        target_link_options(FreeHeicCheck PRIVATE /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll)
        target_link_libraries(FreeHeicCheck PRIVATE delayimp)
    endif()

    if(MINGW)
        # Entry points are wWinMain / wmain.
        target_link_options(heic2jpg PRIVATE -municode)
        target_link_options(FreeHeicCheck PRIVATE -municode)
    endif()

    # Same file names with MinGW as with MSVC (no "lib" prefix).
    set_target_properties(FreeHeicCodec FreeHevcDecoder PROPERTIES PREFIX "")

    if(MSVC)
        set_property(TARGET freeheic_com FreeHeicCodec FreeHevcDecoder heic2jpg FreeHeicCheck PROPERTY
            MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()

    install(TARGETS FreeHeicCodec FreeHevcDecoder heic2jpg FreeHeicCheck RUNTIME DESTINATION .)
endif()

# ---- Tests ----
if(FREEHEIC_BUILD_TESTS)
    enable_testing()
    set(DATA ${CMAKE_CURRENT_SOURCE_DIR}/tests/data)

    add_executable(heic_core_test tests/heic_core_test.cpp)
    target_link_libraries(heic_core_test PRIVATE freeheic_image)
    add_test(NAME heic_unit COMMAND heic_core_test)
    add_test(NAME heic_rotated_exif COMMAND heic_core_test ${DATA}/rotated_exif.heic 480 640)
    add_test(NAME heic_alpha COMMAND heic_core_test ${DATA}/alpha.heic 200 150)
    add_test(NAME heic_odd_size COMMAND heic_core_test ${DATA}/odd.heic 321 241)
    add_test(NAME heic_gradient COMMAND heic_core_test ${DATA}/gradient.heic 256 128)

    add_executable(jpeg_exif_test tests/jpeg_exif_test.cpp)
    target_link_libraries(jpeg_exif_test PRIVATE freeheic_image)
    add_test(NAME jpeg_exif COMMAND jpeg_exif_test ${DATA}/rotated_exif.heic ${DATA}/plain.jpg
             ${CMAKE_CURRENT_BINARY_DIR}/with_exif.jpg)

    # Expected hash = FFmpeg's decode of the same stream (bit-exact).
    add_executable(hevc_stream_test tests/hevc_stream_test.cpp)
    target_link_libraries(hevc_stream_test PRIVATE freeheic_video)
    add_test(NAME hevc_mp4_packets COMMAND hevc_stream_test ${DATA}/hevc_322x182_50frames.mp4.packets
             ${CMAKE_CURRENT_BINARY_DIR}/mp4.nv12 --expect-hash c550ceda00020485)
    add_test(NAME hevc_annexb_packets COMMAND hevc_stream_test ${DATA}/hevc_322x182_50frames.annexb.packets
             ${CMAKE_CURRENT_BINARY_DIR}/annexb.nv12 --annexb --expect-hash c550ceda00020485)

    add_executable(fuzz_test tests/fuzz_test.cpp)
    target_link_libraries(fuzz_test PRIVATE freeheic_image freeheic_video)
    add_test(NAME fuzz_heic_smoke COMMAND fuzz_test heic 300 ${DATA}/rotated_exif.heic ${DATA}/alpha.heic ${DATA}/odd.heic)
    add_test(NAME fuzz_hevc_smoke COMMAND fuzz_test hevc 30 ${DATA}/hevc_322x182_50frames.mp4.packets)

    if(MSVC)
        set_property(TARGET heic_core_test jpeg_exif_test hevc_stream_test fuzz_test PROPERTY
            MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
endif()
