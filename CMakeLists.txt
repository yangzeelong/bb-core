cmake_minimum_required(VERSION 3.16 FATAL_ERROR)

project(bb-core VERSION 0.1.0 LANGUAGES CXX)

# C++14 deliberately: every public header, test and benchmark targets the same
# C++14 baseline, so downstream projects on C++14 can adopt the library as-is.
set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

set(PROJECT_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
set(INSTALL_ROOT ${PROJECT_ROOT}/install)

### Options
option(WITH_TESTING "Enable testing (googletest)" ON)
option(WITH_BENCHMARK "Enable benchmark (google benchmark)" ON)
option(WITH_CONFIG "Enable the config component (jsoncpp / yaml-cpp implementations)" OFF)
option(WITH_CONFIG_JSONCPP "Enable the jsoncpp implementation for config" OFF)
option(WITH_CONFIG_YAMLCPP "Enable the yaml-cpp implementation for config" OFF)

if(NOT DEFINED CMAKE_BUILD_TYPE)
    message(STATUS "No build type specified, defaulting to Release")
    set(CMAKE_BUILD_TYPE "Release")
endif()

if(CMAKE_INSTALL_PREFIX STREQUAL "" OR CMAKE_INSTALL_PREFIX STREQUAL "/usr/local"
   OR CMAKE_INSTALL_PREFIX MATCHES "^[A-Za-z]:/Program Files")
    set(CMAKE_INSTALL_PREFIX ${INSTALL_ROOT})
endif()

# The Clang GNU-style driver on Windows defaults to the static CRT while
# googletest is forced to the shared CRT, which makes lld-link reject the link
# with /failifmismatch. Pin every target (ours and FetchContent's) to the DLL
# runtime so the ABI matches across the whole build.
if(WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND NOT MSVC)
    add_compile_options(-fms-runtime-lib=dll)
    add_link_options(-fms-runtime-lib=dll)
endif()

### Custom cmake (pulls in googletest and google benchmark via FetchContent)
include("cmake/include.cmake")
include("cmake/Utils.cmake")

# The library is header-only. Each functional group gets its own INTERFACE
# target so downstream projects can depend on just the headers they use; the
# `bb-core` target stays as the umbrella that links all of them.
include(GNUInstallDirs)

function(bb_core_add_component name)
    add_library(bb-core-${name} INTERFACE)
    add_library(BB::Core::${name} ALIAS bb-core-${name})
    # EXPORT_NAME makes the installed target BB::Core::<name> instead of
    # BB::Core::bb-core-<name>.
    set_target_properties(bb-core-${name} PROPERTIES EXPORT_NAME Core::${name})
    target_include_directories(bb-core-${name} INTERFACE
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )
endfunction()

# CompilerFeatures.hpp is the shared feature shim, so it travels with stdx.
bb_core_add_component(stdx)
bb_core_add_component(common)
bb_core_add_component(collections)
bb_core_add_component(concurrency)
bb_core_add_component(cli)
bb_core_add_component(encoding)
bb_core_add_component(fs)
bb_core_add_component(config)

# Actual header dependencies: common is the dependency-free utility layer,
# SlotMap uses Optional, the queues use Optional, the CLI parser uses
# Any/Result/Config, encoding uses Result/StringView/Bytes, and the config
# parser uses Result + common.
target_link_libraries(bb-core-collections INTERFACE bb-core-stdx)
target_link_libraries(bb-core-concurrency INTERFACE bb-core-stdx)
target_link_libraries(bb-core-cli INTERFACE bb-core-stdx)
target_link_libraries(bb-core-encoding INTERFACE bb-core-stdx bb-core-collections)
target_link_libraries(bb-core-fs INTERFACE bb-core-stdx bb-core-collections)
target_link_libraries(bb-core-config INTERFACE bb-core-stdx bb-core-common bb-core-cli)

# Umbrella target: keeps BB::Core working for existing consumers.
add_library(bb-core INTERFACE)
add_library(BB::Core ALIAS bb-core)
set_target_properties(bb-core PROPERTIES EXPORT_NAME Core)
target_link_libraries(bb-core INTERFACE
    bb-core-stdx
    bb-core-common
    bb-core-collections
    bb-core-concurrency
    bb-core-cli
    bb-core-encoding
    bb-core-fs
)

if(WITH_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()

if(WITH_BENCHMARK)
    add_subdirectory(benchmarks)
endif()

### Install / package config
#
# Downstream projects find this package with find_package(bb-core CONFIG) and
# link BB::Core. The headers are header-only with no third-party runtime
# dependency.
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(BB_CORE_CMAKE_INSTALL_DIR ${CMAKE_INSTALL_LIBDIR}/cmake/bb-core)

install(TARGETS
    bb-core
    bb-core-stdx
    bb-core-common
    bb-core-collections
    bb-core-concurrency
    bb-core-cli
    bb-core-encoding
    bb-core-fs
    EXPORT bb-coreTargets)

# The config target is only meaningful when the component is enabled.
if(WITH_CONFIG)
    install(TARGETS bb-core-config EXPORT bb-coreTargets)
endif()

install(DIRECTORY ${PROJECT_SOURCE_DIR}/include/bbcore
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

install(EXPORT bb-coreTargets
    FILE bb-coreTargets.cmake
    NAMESPACE BB::
    DESTINATION ${BB_CORE_CMAKE_INSTALL_DIR})

configure_package_config_file(
    cmake/bb-coreConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/bb-coreConfig.cmake
    INSTALL_DESTINATION ${BB_CORE_CMAKE_INSTALL_DIR})

write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/bb-coreConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)

install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/bb-coreConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/bb-coreConfigVersion.cmake
    DESTINATION ${BB_CORE_CMAKE_INSTALL_DIR})
