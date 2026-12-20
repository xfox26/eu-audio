cmake_minimum_required(VERSION 3.16)

project(euaudio
    VERSION 0.1.0
    LANGUAGES C
)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

# Pinned upstream dependencies (zero external build/runtime dependencies)
# miniaudio 0.11.26 (2026-10-31, MIT-0 / Public Domain)
set(EUAUDIO_MINIAUDIO_VERSION "0.11.26")
set(EUAUDIO_MINIAUDIO_COMMIT "877ea4a7c2601c7b0f2a44e83dfac42e6470fea6")
set(EUAUDIO_MINIAUDIO_URL "https://raw.githubusercontent.com/mackron/miniaudio/${EUAUDIO_MINIAUDIO_COMMIT}/miniaudio.h")
set(EUAUDIO_MINIAUDIO_SHA256 "6b376c7fbb1352ba1e0e432ab66069b335ea9405e45cb6c30b97ef0f3c9c3e0e")

# stb_vorbis.c v1.25 (nothings/stb, 2026-11-19, MIT / Public Domain)
# Chosen over miniaudio's bundled extras/stb_vorbis.c (v1.22, 2021-07-11)
# because v1.25 includes newer bugfixes and 64-bit seek/offset support.
set(EUAUDIO_STB_VORBIS_VERSION "1.25")
set(EUAUDIO_STB_VORBIS_COMMIT "033efa1bcb750136ac98e997d53833b758e0089b")
set(EUAUDIO_STB_VORBIS_URL "https://raw.githubusercontent.com/nothings/stb/${EUAUDIO_STB_VORBIS_COMMIT}/stb_vorbis.c")
set(EUAUDIO_STB_VORBIS_SHA256 "97a8febc738e6a29fafc8d8bc557c7f17ad3db7ba6544485f59395cc6008b764")

set(EUAUDIO_DEPS_DIR "" CACHE PATH "Optional local directory containing miniaudio.h and stb_vorbis.c for offline builds")

option(EUAUDIO_BUILD_TESTS "Build C smoke tests" ON)
option(EUAUDIO_ENABLE_ASAN "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(EUAUDIO_ENABLE_TSAN "Enable ThreadSanitizer" OFF)

if(EUAUDIO_ENABLE_ASAN AND EUAUDIO_ENABLE_TSAN)
    message(FATAL_ERROR "EUAUDIO_ENABLE_ASAN and EUAUDIO_ENABLE_TSAN cannot be enabled simultaneously.")
endif()

if(EUAUDIO_DEPS_DIR)
    if(NOT EXISTS "${EUAUDIO_DEPS_DIR}/miniaudio.h" OR NOT EXISTS "${EUAUDIO_DEPS_DIR}/stb_vorbis.c")
        message(FATAL_ERROR "EUAUDIO_DEPS_DIR must contain miniaudio.h and stb_vorbis.c: ${EUAUDIO_DEPS_DIR}")
    endif()
    set(EUAUDIO_VENDOR_DIR "${EUAUDIO_DEPS_DIR}")
else()
    set(EUAUDIO_VENDOR_DIR "${CMAKE_BINARY_DIR}/deps")
    file(MAKE_DIRECTORY "${EUAUDIO_VENDOR_DIR}")

    set(_miniaudio_path "${EUAUDIO_VENDOR_DIR}/miniaudio.h")
    set(_miniaudio_ok FALSE)
    if(EXISTS "${_miniaudio_path}")
        file(SHA256 "${_miniaudio_path}" _miniaudio_actual)
        if(_miniaudio_actual STREQUAL "${EUAUDIO_MINIAUDIO_SHA256}")
            set(_miniaudio_ok TRUE)
        endif()
    endif()
    if(NOT _miniaudio_ok)
        message(STATUS "Downloading miniaudio ${EUAUDIO_MINIAUDIO_VERSION} (${EUAUDIO_MINIAUDIO_COMMIT})...")
        file(DOWNLOAD
            "${EUAUDIO_MINIAUDIO_URL}"
            "${_miniaudio_path}"
            EXPECTED_HASH "SHA256=${EUAUDIO_MINIAUDIO_SHA256}"
            TLS_VERIFY ON
            STATUS _dl_status
        )
        list(GET _dl_status 0 _dl_code)
        if(NOT _dl_code EQUAL 0)
            file(REMOVE "${_miniaudio_path}")
            message(FATAL_ERROR "Failed to download miniaudio.h: ${_dl_status}")
        endif()
    endif()

    set(_stb_vorbis_path "${EUAUDIO_VENDOR_DIR}/stb_vorbis.c")
    set(_stb_vorbis_ok FALSE)
    if(EXISTS "${_stb_vorbis_path}")
        file(SHA256 "${_stb_vorbis_path}" _stb_vorbis_actual)
        if(_stb_vorbis_actual STREQUAL "${EUAUDIO_STB_VORBIS_SHA256}")
            set(_stb_vorbis_ok TRUE)
        endif()
    endif()
    if(NOT _stb_vorbis_ok)
        message(STATUS "Downloading stb_vorbis v${EUAUDIO_STB_VORBIS_VERSION} (${EUAUDIO_STB_VORBIS_COMMIT})...")
        file(DOWNLOAD
            "${EUAUDIO_STB_VORBIS_URL}"
            "${_stb_vorbis_path}"
            EXPECTED_HASH "SHA256=${EUAUDIO_STB_VORBIS_SHA256}"
            TLS_VERIFY ON
            STATUS _dl_status
        )
        list(GET _dl_status 0 _dl_code)
        if(NOT _dl_code EQUAL 0)
            file(REMOVE "${_stb_vorbis_path}")
            message(FATAL_ERROR "Failed to download stb_vorbis.c: ${_dl_status}")
        endif()
    endif()
endif()

# Shared sanitizer flags
set(EUAUDIO_SAN_FLAGS "")
if(EUAUDIO_ENABLE_ASAN)
    list(APPEND EUAUDIO_SAN_FLAGS -fsanitize=address,undefined -fno-omit-frame-pointer -g -O1)
elseif(EUAUDIO_ENABLE_TSAN)
    list(APPEND EUAUDIO_SAN_FLAGS -fsanitize=thread -fno-omit-frame-pointer -g -O1)
endif()

# Internal static library bundling miniaudio + stb_vorbis (all symbols hidden)
add_library(euaudio_deps STATIC
    euaudio_miniaudio.c
    "${EUAUDIO_VENDOR_DIR}/stb_vorbis.c"
)
target_include_directories(euaudio_deps PUBLIC "${EUAUDIO_VENDOR_DIR}")
set_target_properties(euaudio_deps PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    C_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)
if(NOT WIN32 AND NOT MSVC)
    target_compile_definitions(euaudio_deps PUBLIC
        "MA_API=__attribute__((visibility(\"hidden\")))"
    )
    target_compile_options(euaudio_deps PRIVATE -pthread)
endif()
if(MINGW)
    target_compile_definitions(euaudio_deps PUBLIC _WIN32_WINNT=0x0600)
endif()
if(MSVC)
    target_compile_options(euaudio_deps PRIVATE /w)
else()
    # Third-party single-file libraries: keep build output readable without hiding our own warnings
    target_compile_options(euaudio_deps PRIVATE -w)
endif()
if(EUAUDIO_SAN_FLAGS)
    target_compile_options(euaudio_deps PRIVATE ${EUAUDIO_SAN_FLAGS})
endif()

# Self-contained shared library: libeuaudio.so (Linux) / euaudio.dll (Windows)
add_library(euaudio SHARED
    euaudio.c
)
target_include_directories(euaudio
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    PRIVATE "${EUAUDIO_VENDOR_DIR}"
)
target_compile_definitions(euaudio PRIVATE EUAUDIO_EXPORTS)
target_link_libraries(euaudio PRIVATE euaudio_deps)

set_target_properties(euaudio PROPERTIES
    OUTPUT_NAME "euaudio"
    PREFIX "${CMAKE_SHARED_LIBRARY_PREFIX}"
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    C_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    VERSION "${PROJECT_VERSION}"
    SOVERSION "${PROJECT_VERSION_MAJOR}"
)

if(MSVC)
    target_compile_options(euaudio PRIVATE /W4)
else()
    target_compile_options(euaudio PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
    # Canonical bundle name is euaudio.dll (no lib prefix on MinGW)
    set_target_properties(euaudio PROPERTIES PREFIX "")
    if(MINGW)
        target_compile_definitions(euaudio PRIVATE _WIN32_WINNT=0x0600)
        target_link_options(euaudio PRIVATE -static-libgcc -Wl,--kill-at)
    endif()
else()
    target_compile_options(euaudio PRIVATE -pthread)
    target_link_options(euaudio PRIVATE -pthread)
    target_link_libraries(euaudio PRIVATE m dl)
endif()

if(EUAUDIO_SAN_FLAGS)
    target_compile_options(euaudio PRIVATE ${EUAUDIO_SAN_FLAGS})
    target_link_options(euaudio PRIVATE ${EUAUDIO_SAN_FLAGS})
endif()

if(EUAUDIO_BUILD_TESTS)
    enable_testing()
    add_executable(test_smoke test_smoke.c)
    target_include_directories(test_smoke PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(test_smoke PRIVATE euaudio)
    if(NOT MSVC)
        target_compile_options(test_smoke PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    if(WIN32 AND MINGW)
        target_link_options(test_smoke PRIVATE -static-libgcc)
    elseif(NOT WIN32)
        target_compile_options(test_smoke PRIVATE -pthread)
        target_link_options(test_smoke PRIVATE -pthread)
        target_link_libraries(test_smoke PRIVATE m)
    endif()
    if(EUAUDIO_SAN_FLAGS)
        target_compile_options(test_smoke PRIVATE ${EUAUDIO_SAN_FLAGS})
        target_link_options(test_smoke PRIVATE ${EUAUDIO_SAN_FLAGS})
    endif()
    add_test(NAME test_smoke COMMAND test_smoke)

    add_executable(test_threads test_threads.c)
    target_include_directories(test_threads PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(test_threads PRIVATE euaudio)
    if(NOT MSVC)
        target_compile_options(test_threads PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    if(WIN32 AND MINGW)
        target_link_options(test_threads PRIVATE -static-libgcc)
    elseif(NOT WIN32)
        target_compile_options(test_threads PRIVATE -pthread)
        target_link_options(test_threads PRIVATE -pthread)
        target_link_libraries(test_threads PRIVATE m)
    endif()
    if(EUAUDIO_SAN_FLAGS)
        target_compile_options(test_threads PRIVATE ${EUAUDIO_SAN_FLAGS})
        target_link_options(test_threads PRIVATE ${EUAUDIO_SAN_FLAGS})
    endif()
    add_test(NAME test_threads COMMAND test_threads)
endif()
