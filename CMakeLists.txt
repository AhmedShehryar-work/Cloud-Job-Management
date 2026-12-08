cmake_minimum_required(VERSION 3.16)
project(CloudFlow VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(CLOUDFLOW_BUILD_TESTS "Build the core unit test suite" ON)
option(CLOUDFLOW_FETCH_DEPENDENCIES
       "Download cpp-httplib and nlohmann/json with FetchContent instead of using third_party/" OFF)

set(CLOUDFLOW_FRONTEND_DIR "${CMAKE_CURRENT_SOURCE_DIR}/frontend"
    CACHE PATH "Directory served as the web GUI (must contain index.html)")

find_package(Threads REQUIRED)

# ---------------------------------------------------------------------------
# Dependencies: header-only cpp-httplib + nlohmann/json.
# The headers are vendored in third_party/ so the build works fully offline.
# ---------------------------------------------------------------------------
set(CLOUDFLOW_HEADER_ONLY_DEPS OFF)
set(CLOUDFLOW_DEPS_INCLUDE_DIRS "")

if(NOT CLOUDFLOW_FETCH_DEPENDENCIES
   AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/httplib.h"
   AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/json.hpp")
    message(STATUS "CloudFlow: using vendored headers from third_party/")
    set(CLOUDFLOW_HEADER_ONLY_DEPS ON)
    list(APPEND CLOUDFLOW_DEPS_INCLUDE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
else()
    message(STATUS "CloudFlow: fetching cpp-httplib and nlohmann/json (needs network access)")
    include(FetchContent)

    set(HTTPLIB_COMPILE OFF CACHE BOOL "" FORCE)
    set(HTTPLIB_USE_OPENSSL_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
    set(HTTPLIB_USE_ZLIB_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
    set(HTTPLIB_USE_BROTLI_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(httplib
        GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
        GIT_TAG v0.18.7
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(httplib)

    FetchContent_Declare(json
        URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz)
    FetchContent_MakeAvailable(json)
endif()

# ---------------------------------------------------------------------------
# Core library: the four hand written data structures + the domain manager.
# No HTTP, no JSON - this is what the unit tests exercise directly.
# ---------------------------------------------------------------------------
add_library(cloudflow_core STATIC
    src/structures/JobQueue.cpp
    src/structures/MaxHeap.cpp
    src/structures/HashTable.cpp
    src/structures/JobHistory.cpp
    src/core/Worker.cpp
    src/core/CloudFlowManager.cpp)

target_include_directories(cloudflow_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")

if(MSVC)
    target_compile_options(cloudflow_core PRIVATE /W3 /permissive-)
    target_compile_definitions(cloudflow_core PUBLIC _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(cloudflow_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# cloudflow: REST API + static frontend server
# ---------------------------------------------------------------------------
add_executable(cloudflow src/main.cpp src/server/ApiServer.cpp)

target_link_libraries(cloudflow PRIVATE cloudflow_core Threads::Threads)

if(CLOUDFLOW_HEADER_ONLY_DEPS)
    # SYSTEM keeps compiler warnings from the vendored headers out of the build log.
    target_include_directories(cloudflow SYSTEM PRIVATE ${CLOUDFLOW_DEPS_INCLUDE_DIRS})
else()
    target_link_libraries(cloudflow PRIVATE httplib::httplib nlohmann_json::nlohmann_json)
endif()

if(WIN32)
    target_link_libraries(cloudflow PRIVATE ws2_32)
    target_compile_definitions(cloudflow PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

target_compile_definitions(cloudflow PRIVATE
    CLOUDFLOW_FRONTEND_DIR="${CLOUDFLOW_FRONTEND_DIR}")

# ---------------------------------------------------------------------------
# Tests: plain C++ assertions, no HTTP, no frontend.
# ---------------------------------------------------------------------------
if(CLOUDFLOW_BUILD_TESTS)
    enable_testing()

    add_executable(cloudflow_tests src/tests/tests.cpp)
    target_link_libraries(cloudflow_tests PRIVATE cloudflow_core)

    if(MSVC)
        target_compile_options(cloudflow_tests PRIVATE /W3)
    else()
        target_compile_options(cloudflow_tests PRIVATE -Wall -Wextra)
    endif()

    add_test(NAME cloudflow_core_tests COMMAND cloudflow_tests)
endif()

# ---------------------------------------------------------------------------
# Convenience: keep binaries in <build>/bin
# ---------------------------------------------------------------------------
set_target_properties(cloudflow PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
if(CLOUDFLOW_BUILD_TESTS)
    set_target_properties(cloudflow_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

# multi-config generators (Visual Studio, Xcode) append the config name by
# default - pin every configuration to the same folder for a predictable path.
foreach(target_name cloudflow cloudflow_tests)
    if(TARGET ${target_name})
        foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
            set_target_properties(${target_name} PROPERTIES
                RUNTIME_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/bin")
        endforeach()
    endif()
endforeach()

message(STATUS "CloudFlow: frontend directory = ${CLOUDFLOW_FRONTEND_DIR}")
