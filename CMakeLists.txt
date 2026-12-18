cmake_minimum_required(VERSION 3.21)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

project(kestrel_browser VERSION 1.0.0 LANGUAGES C CXX)

if(WIN32)
  set(KESTREL_PLATFORM "windows")
elseif(UNIX AND NOT APPLE)
  set(KESTREL_PLATFORM "linux")
else()
  message(FATAL_ERROR "Kestrel Browser supports Windows and Linux only.")
endif()

# Detect clang-cl and set appropriate flags
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
  message(STATUS "Using clang-cl compiler")
  set(KESTREL_USE_CLANG_CL 1)
endif()

set(CEF_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/cef" CACHE PATH "Path to CEF binary distribution")
if(NOT EXISTS "${CEF_ROOT}/cmake/FindCEF.cmake")
  message(FATAL_ERROR "CEF SDK not found at ${CEF_ROOT}. Run scripts/setup-cef.ps1 (Windows) or scripts/setup-cef.sh (Linux) first.")
endif()

set(KESTREL_ADGUARD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/adguard/chrome-mv3" CACHE PATH "Path to the bundled AdGuard Browser Extension")
if(NOT EXISTS "${KESTREL_ADGUARD_DIR}/manifest.json")
  message(FATAL_ERROR "AdGuard Browser Extension not found at ${KESTREL_ADGUARD_DIR}. Run scripts/setup-adguard.ps1 (Windows) or scripts/setup-adguard.sh (Linux) first.")
endif()
get_filename_component(KESTREL_ADGUARD_NAME "${KESTREL_ADGUARD_DIR}" NAME)

set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CEF_ROOT}/cmake")
find_package(CEF REQUIRED)

# CEF's flags enable warnings-as-errors (-Werror on Linux, /WX on Windows).
# Do not let compiler warnings break the application or wrapper build.
if(WIN32)
  list(REMOVE_ITEM CEF_COMPILER_FLAGS /WX)
elseif(UNIX AND NOT APPLE)
  list(REMOVE_ITEM CEF_COMPILER_FLAGS -Werror)
endif()

# Override CEF compiler flags for clang-cl compatibility (remove /MP and other MSVC-only flags)
if(KESTREL_USE_CLANG_CL)
  set(CEF_COMPILER_FLAGS
    /utf-8
    /W3
    /wd4100
    /wd4127
    /wd4244
    /wd4324
    /wd4481
    /wd4512
    /wd4701
    /wd4702
    /wd4996
    /Zi
    )
  set(CEF_CXX_COMPILER_FLAGS /std:c++20)
  set(CEF_COMPILER_FLAGS_DEBUG
    /MTd
    /Od
    /RTC1
    )
  set(CEF_COMPILER_FLAGS_RELEASE
    /MT
    /O2
    /Ob2
    )
  set(CEF_LINKER_FLAGS
    /MANIFEST:NO
    /LARGEADDRESSAWARE
    /STACK:0x800000
    )
  set(CEF_LINKER_FLAGS_DEBUG /DEBUG)
endif()

# Build libcef_dll_wrapper static library
add_subdirectory(${CEF_LIBCEF_DLL_WRAPPER_PATH} libcef_dll_wrapper)

set(KESTREL_COMMON_SOURCES
  src/main.cpp
  src/adguard_extension.h
  src/adguard_extension.cpp
  src/kestrel_app.h
  src/kestrel_app.cpp
  src/fast_asset_cache.h
  src/fast_asset_cache.cpp
  src/kestrel_request_handler.h
  src/kestrel_request_handler.cpp
  src/kestrel_client.h
  src/kestrel_client.cpp
  src/platform/platform.h
)

if(WIN32)
  list(APPEND KESTREL_COMMON_SOURCES
    resources/kestrel.rc
    src/platform/platform_win32.cpp
  )
  add_executable(kestrel WIN32 ${KESTREL_COMMON_SOURCES})
else()
  list(APPEND KESTREL_COMMON_SOURCES
    src/platform/platform_gtk.cpp
  )
  add_executable(kestrel ${KESTREL_COMMON_SOURCES})
endif()

SET_EXECUTABLE_TARGET_PROPERTIES(kestrel)

target_compile_definitions(kestrel PRIVATE KESTREL_VERSION="${PROJECT_VERSION}")

if(MSVC)
  target_compile_options(kestrel PRIVATE /utf-8)
endif()

target_include_directories(kestrel PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/src"
  "${CEF_ROOT}"
)

if(WIN32)
  target_link_libraries(kestrel PRIVATE
    debug "${CEF_LIB_DEBUG}"
    optimized "${CEF_LIB_RELEASE}"
    libcef_dll_wrapper
    ${CEF_STANDARD_LIBS}
    psapi.lib
    dwmapi.lib
    uxtheme.lib
    comctl32.lib
    propsys.lib
    shell32.lib
    ole32.lib
  )
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(GDKPIXBUF REQUIRED IMPORTED_TARGET gdk-pixbuf-2.0)
  find_package(Threads REQUIRED)

  target_link_libraries(kestrel PRIVATE
    debug "${CEF_LIB_DEBUG}"
    optimized "${CEF_LIB_RELEASE}"
    libcef_dll_wrapper
    ${CEF_STANDARD_LIBS}
    PkgConfig::GDKPIXBUF
    X11
    dl
    Threads::Threads
  )

  # Make libcef.so resolvable from the directory containing the executable.
  set_target_properties(kestrel PROPERTIES
    BUILD_RPATH "$ORIGIN"
    INSTALL_RPATH "$ORIGIN"
  )
endif()

if(USE_SANDBOX)
  target_link_libraries(kestrel PRIVATE cef_sandbox_lib)
endif()

# Copy CEF binaries & resources next to the executable.
COPY_FILES(kestrel "${CEF_BINARY_FILES}" "${CEF_BINARY_DIR}" "$<TARGET_FILE_DIR:kestrel>")
COPY_FILES(kestrel "${CEF_RESOURCE_FILES}" "${CEF_RESOURCE_DIR}" "$<TARGET_FILE_DIR:kestrel>")

# Copy the bundled AdGuard Browser Extension and app icon next to the executable.
COPY_FILES(kestrel "${KESTREL_ADGUARD_NAME}" "${KESTREL_ADGUARD_DIR}/.."
           "$<TARGET_FILE_DIR:kestrel>/resources/adguard")
COPY_FILES(kestrel "kestrel.png" "${CMAKE_CURRENT_SOURCE_DIR}/resources"
           "$<TARGET_FILE_DIR:kestrel>/resources")

# Install rules (used for Linux packaging).
if(UNIX)
  include(GNUInstallDirs)
  install(TARGETS kestrel RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
  install(FILES resources/kestrel.desktop
          DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
  install(FILES resources/kestrel.png
          DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps")
  install(DIRECTORY "${KESTREL_ADGUARD_DIR}/"
          DESTINATION "${CMAKE_INSTALL_DATADIR}/kestrel/resources/adguard/${KESTREL_ADGUARD_NAME}")
endif()

PRINT_CEF_CONFIG()
