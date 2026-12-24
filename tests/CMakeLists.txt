file(GLOB_RECURSE CUR_TEST_SOURCES CONFIGURE_DEPENDS "**Test.cpp")
# Config tests have dedicated targets below because they need optional implementations.
list(FILTER CUR_TEST_SOURCES EXCLUDE REGEX "/config/")

if(NOT CUR_TEST_SOURCES)
    message(WARNING "No test sources found - will not build unit tests")
    return()
endif()

add_executable(bb-core-tests gtest_main.cpp ${CUR_TEST_SOURCES})
bb_core_enable_warnings(bb-core-tests)
target_link_libraries(bb-core-tests PRIVATE
    bb-core-stdx
    bb-core-common
    bb-core-collections
    bb-core-concurrency
    bb-core-cli
    bb-core-encoding
    bb-core-fs
    GTest::gtest)

add_test(NAME bb-core-tests COMMAND bb-core-tests)

if(WITH_CONFIG)
    # No built-in macro: proves a downstream IConfig works on its own.
    add_executable(bb-core-config-tests-custom config/ConfigParserTest.cpp gtest_main.cpp)
    bb_core_enable_warnings(bb-core-config-tests-custom)
    target_link_libraries(bb-core-config-tests-custom PRIVATE
        bb-core-config GTest::gtest)
    add_test(NAME bb-core-config-tests-custom COMMAND bb-core-config-tests-custom)

    # INI is built in and has no third-party dependency, so it gets its own
    # target that runs even when no json/yaml backend is enabled.
    add_executable(bb-core-config-tests-ini config/IniConfigTest.cpp gtest_main.cpp)
    bb_core_enable_warnings(bb-core-config-tests-ini)
    if(MSVC)
        # BB_CONFIG_SERDE relies on the conforming preprocessor.
        target_compile_options(bb-core-config-tests-ini PRIVATE /Zc:preprocessor)
    endif()
    target_link_libraries(bb-core-config-tests-ini PRIVATE
        bb-core-config bb-core-fs GTest::gtest)
    add_test(NAME bb-core-config-tests-ini COMMAND bb-core-config-tests-ini)

    # TOML is built in as well and has no third-party dependency.
    add_executable(bb-core-config-tests-toml
        config/TomlConfigTest.cpp config/ConfigExtrasTest.cpp gtest_main.cpp)
    bb_core_enable_warnings(bb-core-config-tests-toml)
    if(MSVC)
        # BB_CONFIG_SERDE relies on the conforming preprocessor.
        target_compile_options(bb-core-config-tests-toml PRIVATE /Zc:preprocessor)
    endif()
    target_link_libraries(bb-core-config-tests-toml PRIVATE
        bb-core-config bb-core-fs GTest::gtest)
    add_test(NAME bb-core-config-tests-toml COMMAND bb-core-config-tests-toml)
endif()

set(CONFIG_TEST_SOURCES
    config/ConfigParserTest.cpp
    config/ConfigValueTest.cpp
    config/ConfigSerdeTest.cpp)

if(WITH_CONFIG_JSONCPP)
    add_executable(bb-core-config-tests-json ${CONFIG_TEST_SOURCES} gtest_main.cpp)
    bb_core_enable_warnings(bb-core-config-tests-json)
    target_compile_definitions(bb-core-config-tests-json PRIVATE BB_CONFIG_JSONCPP)
    target_link_libraries(bb-core-config-tests-json PRIVATE
        bb-core-config jsoncpp_static GTest::gtest)
    add_test(NAME bb-core-config-tests-json COMMAND bb-core-config-tests-json)
endif()

if(WITH_CONFIG_YAMLCPP)
    add_executable(bb-core-config-tests-yaml ${CONFIG_TEST_SOURCES} gtest_main.cpp)
    bb_core_enable_warnings(bb-core-config-tests-yaml)
    target_compile_definitions(bb-core-config-tests-yaml PRIVATE BB_CONFIG_YAMLCPP)
    target_link_libraries(bb-core-config-tests-yaml PRIVATE
        bb-core-config yaml-cpp::yaml-cpp GTest::gtest)
    add_test(NAME bb-core-config-tests-yaml COMMAND bb-core-config-tests-yaml)
endif()

if(WITH_CONFIG_JSONCPP AND WITH_CONFIG_YAMLCPP)
    # Both implementations in one binary: proves one application can use both.
    add_executable(bb-core-config-tests-both ${CONFIG_TEST_SOURCES} gtest_main.cpp)
    bb_core_enable_warnings(bb-core-config-tests-both)
    target_compile_definitions(bb-core-config-tests-both PRIVATE
        BB_CONFIG_JSONCPP BB_CONFIG_YAMLCPP)
    target_link_libraries(bb-core-config-tests-both PRIVATE
        bb-core-config jsoncpp_static yaml-cpp::yaml-cpp GTest::gtest)
    add_test(NAME bb-core-config-tests-both COMMAND bb-core-config-tests-both)
endif()
