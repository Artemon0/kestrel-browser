cmake_minimum_required(VERSION 3.21)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

project(kestrel_browser LANGUAGES CXX)

set(CEF_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/cef" CACHE PATH "Path to CEF binary distribution")
if(NOT EXISTS "${CEF_ROOT}/cmake/FindCEF.cmake")
  message(FATAL_ERROR "CEF SDK not found at ${CEF_ROOT}. Run scripts/setup-cef.ps1 first.")
endif()

set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CEF_ROOT}/cmake")
find_package(CEF REQUIRED)

# Build libcef_dll_wrapper static library
add_subdirectory(${CEF_LIBCEF_DLL_WRAPPER_PATH} libcef_dll_wrapper)

set(KESTREL_SOURCES
  src/main.cpp
  src/kestrel_app.h
  src/kestrel_app.cpp
  src/fast_asset_cache.h
  src/fast_asset_cache.cpp
  src/html_sanitizer_filter.h
  src/html_sanitizer_filter.cpp
  src/kestrel_request_handler.h
  src/kestrel_request_handler.cpp
  src/kestrel_client.h
  src/kestrel_client.cpp
  src/ublock/uri_utils.h
  src/ublock/uri_utils.cpp
  src/ublock/static_ext_filtering_db.h
  src/ublock/static_ext_filtering_db.cpp
  src/ublock/filter_parser.h
  src/ublock/filter_parser.cpp
  src/ublock/dynamic_net_filtering.h
  src/ublock/dynamic_net_filtering.cpp
  src/ublock/cosmetic_filtering.h
  src/ublock/cosmetic_filtering.cpp
  src/ublock/html_filtering.h
  src/ublock/html_filtering.cpp
  src/ublock/ublock_engine.h
  src/ublock/ublock_engine.cpp
)

add_executable(kestrel WIN32 ${KESTREL_SOURCES})
SET_EXECUTABLE_TARGET_PROPERTIES(kestrel)

target_include_directories(kestrel PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/src"
  "${CEF_ROOT}"
)

target_link_libraries(kestrel PRIVATE
  debug "${CEF_LIB_DEBUG}"
  optimized "${CEF_LIB_RELEASE}"
  libcef_dll_wrapper
  ${CEF_STANDARD_LIBS}
  psapi.lib
  dwmapi.lib
  uxtheme.lib
  comctl32.lib
)

if(USE_SANDBOX)
  target_link_libraries(kestrel PRIVATE cef_sandbox_lib)
endif()

# Copy CEF binaries & resources next to kestrel.exe
COPY_FILES(kestrel "${CEF_BINARY_FILES}" "${CEF_BINARY_DIR}" "$<TARGET_FILE_DIR:kestrel>")
COPY_FILES(kestrel "${CEF_RESOURCE_FILES}" "${CEF_RESOURCE_DIR}" "$<TARGET_FILE_DIR:kestrel>")

PRINT_CEF_CONFIG()
