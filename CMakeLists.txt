cmake_minimum_required(VERSION 3.16)

# Read version from the VERSION file (single source of truth)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" ARCHER_VERSION_STRING LIMIT_COUNT 1)

project(archer VERSION ${ARCHER_VERSION_STRING} LANGUAGES CXX)

# Set C++ standard
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Enable Qt MOC, RCC, and UIC
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Export compile commands for IDE support
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Add compiler warnings
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Enable Link Time Optimization (IPO/LTO) when supported (Release builds)
include(CheckIPOSupported)
check_ipo_supported(RESULT ipo_supported OUTPUT ipo_error)
if(ipo_supported)
    message(STATUS "IPO/LTO is supported: enabling for Release builds")
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
else()
    message(STATUS "IPO/LTO not supported: ${ipo_error}")
endif()

# Find Qt6 packages
find_package(Qt6 REQUIRED COMPONENTS Core Widgets Gui Concurrent)

include(GNUInstallDirs)

# The privileged helper. Packagers set CMAKE_INSTALL_LIBEXECDIR (ALG's PKGBUILD, in alg-pkgbuild,
# uses lib/archer, so it lands at /usr/lib/archer/archer-helper). The GUI runs `pkexec <this path>`, and the polkit
# policy's exec.path must name the same file, so both are generated from this one variable.
set(ARCHER_HELPER_PATH "${CMAKE_INSTALL_FULL_LIBEXECDIR}/archer-helper")
add_subdirectory(src/helper)

# Find threads package (for std::thread)
find_package(Threads REQUIRED)

# Find logging packages
find_package(spdlog REQUIRED)
find_package(fmt REQUIRED)

# Create executable (remaining sources added by src/CMakeLists.txt and its subdirectories,
# via target_sources)
add_executable(${PROJECT_NAME} src/main.cpp)

add_subdirectory(src)

# Stylesheet and icons, served from the ":/" resource root (":/styles.qss", ":/assets/github.svg").
qt_add_resources(${PROJECT_NAME} "app_assets"
    PREFIX "/"
    FILES
        styles.qss
        assets/archer.png
        assets/discord.svg
        assets/github.svg
        assets/switch_off.svg
        assets/switch_on.svg
)

# Theme page previews, served as ":/previews/<desktop>-<preset id>.png" (see ThemePreset::preview).
# Every PNG in assets/previews/ is picked up; a preset whose file is missing keeps the drawn card.
file(GLOB ARCHER_PREVIEW_IMAGES CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/previews/*.png")
if(ARCHER_PREVIEW_IMAGES)
    qt_add_resources(${PROJECT_NAME} "theme_previews"
        PREFIX "/previews"
        BASE assets/previews
        FILES ${ARCHER_PREVIEW_IMAGES}
    )
endif()

# Link Qt6 libraries
target_link_libraries(${PROJECT_NAME}
    Qt6::Core
    Qt6::Widgets
    Qt6::Gui
    Qt6::Concurrent
    Threads::Threads
    spdlog::spdlog
    fmt::fmt
    archer_helper_core
)

# Pass version from CMake to C++ as a compile definition
target_compile_definitions(${PROJECT_NAME} PRIVATE
    ARCHER_VERSION="${PROJECT_VERSION}"
    ARCHER_HELPER_PATH="${ARCHER_HELPER_PATH}"
)

# Include directories
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/dialogs
)

# --- Tests ---
option(BUILD_TESTS "Build test utilities" ON)
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# Install target
install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION bin
)

# Install desktop file
install(FILES archer.desktop
    DESTINATION share/applications
)

# Also install it as the system-wide XDG autostart entry, so Archer starts on the live ISO and for
# every new user. Users opt out with a per-user override (see src/utils/Autostart.h). The FULL
# variable matters: GNUInstallDirs maps prefix /usr to /etc, while a relative "etc" would land in
# /usr/etc, which no desktop reads.
install(FILES archer.desktop
    DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/xdg/autostart
)

# Install license
install(FILES LICENSE
    DESTINATION share/licenses/archer
)

# Install the icon the desktop file names (Icon=archer). Everything else the app loads at run time
# (styles.qss, the SVG icons, theme previews) is compiled in as a Qt resource, so it works from the
# build tree and under any install prefix.
install(FILES assets/archer.png
    DESTINATION share/pixmaps
)
