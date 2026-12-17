cmake_minimum_required(VERSION 3.20)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "Use an out-of-source build, for example cmake -S . -B build/native.")
endif()

project(zero-module-lab VERSION 0.0.1 LANGUAGES CXX)

include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED YES)
set(CMAKE_CXX_EXTENSIONS NO)
add_compile_options("$<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic>")

set(cardputer OFF)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
    set(cardputer ON)
    set(CMAKE_SKIP_RPATH TRUE)
endif()

add_library(zml-app STATIC
    src/app.cpp
    src/bus-diagnostics.cpp
    src/envii.cpp
    src/envii-mock.cpp
    src/icons.cpp
    src/lab-sessions.cpp
    src/session-builder.cpp
    src/session-explorer.cpp
    src/session-runtime.cpp
    src/session-module-plans.cpp
    src/session-store.cpp
    src/session-view.cpp
    src/unit-mock.cpp
    src/unit-i2c-mocks.cpp
    src/unit-signal-mocks.cpp
    src/unit-radio-mock.cpp
    src/preferences.cpp
    src/render.cpp
)
target_include_directories(zml-app PUBLIC src)
target_compile_definitions(zml-app PUBLIC "ZML_VERSION=\"${PROJECT_VERSION}-dev\"")

if(cardputer OR BUILD_TESTING)
    if(CMAKE_CROSSCOMPILING)
        set(ZML_ARM64_XKB_ROOT "" CACHE PATH "ARM64 libxkbcommon package prefix")
        find_path(XKB_INCLUDE_DIR xkbcommon/xkbcommon.h PATHS "${ZML_ARM64_XKB_ROOT}/include"
            NO_DEFAULT_PATH REQUIRED)
        find_library(XKB_LIBRARY xkbcommon PATHS "${ZML_ARM64_XKB_ROOT}/lib/aarch64-linux-gnu"
            NO_DEFAULT_PATH REQUIRED)
    else()
        find_path(XKB_INCLUDE_DIR xkbcommon/xkbcommon.h REQUIRED)
        find_library(XKB_LIBRARY xkbcommon REQUIRED)
    endif()
    target_sources(zml-app PRIVATE src/evdev-keymap.cpp)
    target_include_directories(zml-app PRIVATE "${XKB_INCLUDE_DIR}")
    target_link_libraries(zml-app PRIVATE "${XKB_LIBRARY}")
endif()

if(cardputer)
    find_package(Threads REQUIRED)
    target_sources(zml-app PRIVATE src/platform-cardputer.cpp src/bus-metadata.cpp)
    target_link_libraries(zml-app PRIVATE Threads::Threads)
else()
    find_package(SDL2 2.0.5 REQUIRED CONFIG)
    target_sources(zml-app PRIVATE src/platform-sdl.cpp)
    target_link_libraries(zml-app PRIVATE SDL2::SDL2)
endif()

add_executable(zero-module-lab src/main.cpp)
if(cardputer)
    target_compile_definitions(zero-module-lab PRIVATE ZML_CARDPUTER_METADATA=1)
endif()
target_link_libraries(zero-module-lab PRIVATE zml-app)
target_link_options(zero-module-lab PRIVATE
    "$<$<AND:$<PLATFORM_ID:Linux>,$<CXX_COMPILER_ID:GNU,Clang>>:LINKER:--as-needed>"
)

if(BUILD_TESTING AND (NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR))
    function(add_cli_test name status stdout_pattern stderr_pattern)
        add_test(NAME "cli.${name}" COMMAND "${CMAKE_COMMAND}"
            "-Dprogram=$<TARGET_FILE:zero-module-lab>"
            "-Demulator=${CMAKE_CROSSCOMPILING_EMULATOR}"
            "-Dargument=${ARGN}"
            "-Dexpected_status=${status}"
            "-Dstdout_pattern=${stdout_pattern}"
            "-Dstderr_pattern=${stderr_pattern}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-cli.cmake")
    endfunction()

    string(REPLACE "." "[.]" version_pattern "${PROJECT_VERSION}")
    add_cli_test(help 0 "^Usage: zero-module-lab .*--help.*--version" "^$" --help)
    add_cli_test(version 0 "^zero-module-lab ${version_pattern}-dev\n$" "^$" --version)
    add_cli_test(invalid_option 2 "^$" "^Invalid arguments[.].*--help" --unknown)
    add_cli_test(envii_live_denied 2 "^$" "^Invalid arguments[.].*--help" --envii-live)

    add_cli_test(pahub_live_denied 2 "^$" "^Invalid arguments[.].*--help" --pahub-live)
    add_cli_test(preflight_extra 2 "^$" "^Invalid arguments[.].*--help" --pahub-preflight 0x70)
    if(NOT cardputer)
        add_cli_test(pahub_fixture 0 "^PaHub v2[.]1.*MOCK.*BLOCKED.*0x70.*0x77" "^$" --pahub-preflight)
    endif()

    add_executable(zml-envii-tests tests/envii.cpp)
    target_link_libraries(zml-envii-tests PRIVATE zml-app)
    add_test(NAME envii.protocol_and_lifecycle COMMAND zml-envii-tests)
    set_tests_properties(envii.protocol_and_lifecycle PROPERTIES TIMEOUT 10)

    add_executable(zml-bus-tests tests/bus-diagnostics.cpp)
    if(NOT cardputer)
        target_sources(zml-bus-tests PRIVATE src/bus-metadata.cpp)
    endif()
    target_link_libraries(zml-bus-tests PRIVATE zml-app)
    add_test(NAME bus.metadata COMMAND zml-bus-tests)
    set_tests_properties(bus.metadata PROPERTIES TIMEOUT 15)

    add_executable(zml-session-tests tests/lab-sessions.cpp)
    target_link_libraries(zml-session-tests PRIVATE zml-app)
    target_link_options(zml-session-tests PRIVATE "LINKER:--wrap=fchmod,--wrap=fsync")
    add_test(NAME sessions.persistence COMMAND zml-session-tests)
    set_tests_properties(sessions.persistence PROPERTIES TIMEOUT 15)

    add_executable(zml-explorer-tests tests/session-explorer.cpp)
    target_link_libraries(zml-explorer-tests PRIVATE zml-app)
    add_test(NAME sessions.explorer COMMAND zml-explorer-tests)
    set_tests_properties(sessions.explorer PROPERTIES TIMEOUT 15)

    add_executable(zml-runtime-tests tests/session-runtime.cpp)
    target_link_libraries(zml-runtime-tests PRIVATE zml-app)
    add_test(NAME sessions.runtime COMMAND zml-runtime-tests)
    set_tests_properties(sessions.runtime PROPERTIES TIMEOUT 15)

    add_executable(zml-unit-mock-tests tests/unit-mocks.cpp)
    target_link_libraries(zml-unit-mock-tests PRIVATE zml-app)
    add_test(NAME unit_mocks.behavior COMMAND zml-unit-mock-tests)
    set_tests_properties(unit_mocks.behavior PROPERTIES TIMEOUT 15)

    add_executable(zml-unit-expansion-tests tests/unit-expansion.cpp)
    target_link_libraries(zml-unit-expansion-tests PRIVATE zml-app)
    add_test(NAME unit_expansion.behavior COMMAND zml-unit-expansion-tests)
    set_tests_properties(unit_expansion.behavior PROPERTIES TIMEOUT 15)

    add_executable(zml-ui-tests tests/ui.cpp)
    target_link_libraries(zml-ui-tests PRIVATE zml-app)
    add_test(NAME ui.behavior COMMAND zml-ui-tests)
    set_tests_properties(ui.behavior PROPERTIES TIMEOUT 15)

    if(NOT cardputer)
        add_executable(zml-startup-test tests/sdl-startup.cpp)
        target_link_libraries(zml-startup-test PRIVATE zml-app SDL2::SDL2)
        add_test(NAME cli.startup COMMAND zml-startup-test)
        set_tests_properties(cli.startup PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy" TIMEOUT 10)
    endif()
endif()
