# Prefer the system package (Arch: `catch2`); fall back to FetchContent for contributors
# without it installed locally. CI always has the real package, so the fallback only matters
# for local dev convenience, never for CI reproducibility.
find_package(Catch2 3 QUIET)
if(NOT Catch2_FOUND)
    include(FetchContent)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.7.1
    )
    FetchContent_MakeAvailable(Catch2)
endif()

# One test binary for the project, compiling the same non-GUI source files the real
# executable uses (no Qt6::Widgets needed here — nothing under test touches a QWidget).
add_executable(archer_tests
    unit/test_extras.cpp
    unit/test_themes.cpp
    unit/test_resolution.cpp
    unit/test_updates.cpp
    unit/test_mirrorlist_parsing.cpp
    unit/test_autostart.cpp
    unit/test_helper_commands.cpp
    unit/test_install_drivers.cpp
    unit/test_refresh_decision.cpp
    unit/test_hardware.cpp
    unit/test_driver_plan.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/Extras.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/Themes.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/themes/kde.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/themes/gnome.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/themes/xfce.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/Resolution.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/Updates.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/ProcessRunner.cpp
    ${CMAKE_SOURCE_DIR}/src/dialogs/MirrorListParsing.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/Autostart.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/Hardware.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/DriverPlan.cpp
)

target_compile_definitions(archer_tests PRIVATE
    ENABLE_TEST_HOOKS
    ARCHER_HELPER_PATH="${ARCHER_HELPER_PATH}"
    ARCHER_TEST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)

target_include_directories(archer_tests PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(archer_tests PRIVATE
    Qt6::Core
    Threads::Threads
    spdlog::spdlog
    fmt::fmt
    Catch2::Catch2WithMain
    archer_helper_core
)

include(Catch)
catch_discover_tests(archer_tests)

# ProcessRunner / Updates::Runner need an event loop and QSignalSpy, so they get a Qt Test
# binary. Each test writes its own fake pkexec script into a QTemporaryDir and injects its
# path; nothing on the host (no real pkexec, no PATH lookup) is involved.
find_package(Qt6 REQUIRED COMPONENTS Test)
add_executable(archer_runner_tests
    qt/test_process_runner.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/ProcessRunner.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/Updates.cpp
)
target_compile_definitions(archer_runner_tests PRIVATE ARCHER_HELPER_PATH="${ARCHER_HELPER_PATH}")
target_include_directories(archer_runner_tests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(archer_runner_tests PRIVATE
    Qt6::Core
    Qt6::Test
    spdlog::spdlog
    fmt::fmt
    archer_helper_core
)
add_test(NAME archer_runner_tests COMMAND archer_runner_tests)

# HardwarePage with hand-built scans, offscreen: rows, checked items, the confirmation text.
find_package(Qt6 REQUIRED COMPONENTS Widgets Concurrent)
add_executable(archer_page_tests
    qt/test_hardware_page.cpp
    ${CMAKE_SOURCE_DIR}/src/dialogs/HardwarePage.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/Hardware.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/DriverPlan.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/ProcessRunner.cpp
    ${CMAKE_SOURCE_DIR}/src/utils/Updates.cpp
)
target_compile_definitions(archer_page_tests PRIVATE ARCHER_HELPER_PATH="${ARCHER_HELPER_PATH}")
target_include_directories(archer_page_tests PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/src/dialogs)
target_link_libraries(archer_page_tests PRIVATE
    Qt6::Core
    Qt6::Widgets
    Qt6::Concurrent
    Qt6::Test
    spdlog::spdlog
    fmt::fmt
    archer_helper_core
)
add_test(NAME archer_page_tests COMMAND archer_page_tests)
set_tests_properties(archer_page_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
