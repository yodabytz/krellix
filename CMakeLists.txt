cmake_minimum_required(VERSION 3.21)
project(krellix
    VERSION 0.1.2
    DESCRIPTION "Themeable Qt 6 system monitor in the spirit of GKrellM"
    LANGUAGES CXX)

# SemVer pre-release label. Full string ("0.1.2") is what the binary
# reports via --version, the About dialog, and packaging artifacts. Bump
# this (and PROJECT_VERSION) when cutting a new release.
set(KRELLIX_PRERELEASE "" CACHE STRING "Optional build pre-release label")
if(KRELLIX_PRERELEASE STREQUAL "")
    set(KRELLIX_VERSION_FULL "${PROJECT_VERSION}")
else()
    set(KRELLIX_VERSION_FULL "${PROJECT_VERSION}-${KRELLIX_PRERELEASE}")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "RelWithDebInfo" CACHE STRING "" FORCE)
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(
        -Wall -Wextra -Wpedantic
        -Wshadow -Wnon-virtual-dtor -Wold-style-cast
        -Woverloaded-virtual -Wcast-align -Wunused
        -Wmisleading-indentation -Wnull-dereference
        -Wdouble-promotion -Wformat=2
    )
endif()

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets Network)
if(NOT WIN32)
    find_package(Qt6 REQUIRED COMPONENTS DBus)
endif()

qt_standard_project_setup()

set(KRELLIX_SOURCES
    src/krellix/main.cpp
    src/krellix/KrellmailOAuthBroker.cpp
    src/krellix/KrellmailOAuthBroker.h
    src/krellix/MainWindow.cpp
    src/krellix/MainWindow.h
    src/krellix/PluginLoader.cpp
    src/krellix/PluginLoader.h
    src/krellix/SettingsDialog.cpp
    src/krellix/SettingsDialog.h
    src/remote/RemoteSource.cpp
    src/remote/RemoteSource.h
    src/sdk/KrellixPlugin.h
    src/theme/Theme.cpp
    src/theme/Theme.h
    src/widgets/Panel.cpp
    src/widgets/Panel.h
    src/widgets/Decal.cpp
    src/widgets/Decal.h
    src/widgets/Krell.cpp
    src/widgets/Krell.h
    src/widgets/Meter.cpp
    src/widgets/Meter.h
    src/widgets/Chart.cpp
    src/widgets/Chart.h
    src/widgets/AlertBanner.cpp
    src/widgets/AlertBanner.h
    src/sysdep/CpuStat.cpp
    src/sysdep/CpuStat.h
    src/sysdep/MemStat.cpp
    src/sysdep/MemStat.h
    src/sysdep/ProcStat.cpp
    src/sysdep/ProcStat.h
    src/sysdep/UptimeStat.cpp
    src/sysdep/UptimeStat.h
    src/sysdep/NetStat.cpp
    src/sysdep/NetStat.h
    src/sysdep/NetPortStat.cpp
    src/sysdep/NetPortStat.h
    src/sysdep/DockerNet.cpp
    src/sysdep/DockerNet.h
    src/sysdep/DiskStat.cpp
    src/sysdep/DiskStat.h
    src/sysdep/SensorStat.cpp
    src/sysdep/SensorStat.h
    src/sysdep/BatteryStat.cpp
    src/sysdep/BatteryStat.h
    src/monitors/MonitorBase.cpp
    src/monitors/MonitorBase.h
    src/monitors/HostMonitor.cpp
    src/monitors/HostMonitor.h
    src/monitors/ClockMonitor.cpp
    src/monitors/ClockMonitor.h
    src/monitors/CpuMonitor.cpp
    src/monitors/CpuMonitor.h
    src/monitors/MemMonitor.cpp
    src/monitors/MemMonitor.h
    src/monitors/ProcMonitor.cpp
    src/monitors/ProcMonitor.h
    src/monitors/UptimeMonitor.cpp
    src/monitors/UptimeMonitor.h
    src/monitors/NetMonitor.cpp
    src/monitors/NetMonitor.h
    src/monitors/NetPortMonitor.cpp
    src/monitors/NetPortMonitor.h
    src/monitors/DiskMonitor.cpp
    src/monitors/DiskMonitor.h
    src/monitors/SensorsMonitor.cpp
    src/monitors/SensorsMonitor.h
    src/monitors/BatteryMonitor.cpp
    src/monitors/BatteryMonitor.h
)

qt_add_executable(krellix ${KRELLIX_SOURCES})

target_include_directories(krellix PRIVATE src)

target_link_libraries(krellix PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
)

if(APPLE)
    find_library(APPKIT_FRAMEWORK AppKit REQUIRED)
    find_library(COREFOUNDATION_FRAMEWORK CoreFoundation REQUIRED)
    target_sources(krellix PRIVATE src/krellix/MacApplication.mm)
    find_library(IOKIT_FRAMEWORK IOKit REQUIRED)
    target_link_libraries(krellix PRIVATE ${APPKIT_FRAMEWORK} ${COREFOUNDATION_FRAMEWORK} ${IOKIT_FRAMEWORK})
endif()

target_compile_definitions(krellix PRIVATE
    QT_NO_CAST_FROM_ASCII
    QT_NO_CAST_TO_ASCII
    QT_NO_NARROWING_CONVERSIONS_IN_CONNECT
    QT_DEPRECATED_WARNINGS
    KRELLIX_VERSION="${KRELLIX_VERSION_FULL}"
    KRELLIX_THEMES_SYSTEM_DIR="${CMAKE_INSTALL_PREFIX}/share/krellix/themes"
    KRELLIX_PLUGIN_SYSTEM_DIR="${CMAKE_INSTALL_PREFIX}/lib/krellix/plugins"
)

set_target_properties(krellix PROPERTIES
    WIN32_EXECUTABLE OFF
    MACOSX_BUNDLE OFF
    ENABLE_EXPORTS ON
)

install(TARGETS krellix RUNTIME DESTINATION bin)
install(DIRECTORY themes/ DESTINATION share/krellix/themes)

add_library(krelltheme MODULE plugins/krelltheme/KrellthemePlugin.cpp plugins/krelltheme/KrellthemePlugin.h)
target_include_directories(krelltheme PRIVATE src)
target_link_libraries(krelltheme PRIVATE Qt6::Widgets)
set_target_properties(krelltheme PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins")
if(WIN32)
    set_target_properties(krelltheme PROPERTIES PREFIX "")
endif()
install(TARGETS krelltheme LIBRARY DESTINATION lib/krellix/plugins RUNTIME DESTINATION lib/krellix/plugins)

option(KRELLIX_BUILD_EXAMPLES "Build plugin SDK examples" OFF)
if(KRELLIX_BUILD_EXAMPLES)
    add_subdirectory(examples/krellhello)
endif()

include(CTest)
if(BUILD_TESTING)
    qt_add_executable(krelltheme-test tests/krelltheme.cpp src/theme/Theme.cpp)
    target_include_directories(krelltheme-test PRIVATE src)
    target_link_libraries(krelltheme-test PRIVATE Qt6::Widgets)
    add_dependencies(krelltheme-test krelltheme)
    add_test(NAME krelltheme COMMAND krelltheme-test "$<TARGET_FILE:krelltheme>")
    set_tests_properties(krelltheme PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 15)
endif()
if(BUILD_TESTING)
    qt_add_executable(theme-animation tests/theme-animation.cpp src/theme/Theme.cpp src/widgets/Krell.cpp)
    target_include_directories(theme-animation PRIVATE src)
    target_link_libraries(theme-animation PRIVATE Qt6::Widgets)
    add_test(NAME theme-animation COMMAND theme-animation)
    set_tests_properties(theme-animation PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 10)
endif()
if(BUILD_TESTING)
    qt_add_executable(chart-panel-layout tests/chart-panel-layout.cpp
        src/monitors/MonitorBase.cpp src/monitors/CpuMonitor.cpp
        src/monitors/NetMonitor.cpp src/monitors/DiskMonitor.cpp src/monitors/MemMonitor.cpp
        src/sysdep/CpuStat.cpp src/sysdep/NetStat.cpp src/sysdep/DiskStat.cpp
        src/sysdep/DockerNet.cpp src/sysdep/MemStat.cpp src/theme/Theme.cpp
        src/widgets/Chart.cpp src/widgets/Panel.cpp src/widgets/Decal.cpp
        src/widgets/Krell.cpp src/widgets/Meter.cpp)
    target_include_directories(chart-panel-layout PRIVATE src)
    target_link_libraries(chart-panel-layout PRIVATE Qt6::Widgets Qt6::Network)
    if(WIN32)
        target_sources(chart-panel-layout PRIVATE src/sysdep/WindowsStats.cpp)
        target_link_libraries(chart-panel-layout PRIVATE iphlpapi ws2_32 wtsapi32 psapi)
        target_compile_definitions(chart-panel-layout PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    elseif(APPLE)
        target_link_libraries(chart-panel-layout PRIVATE ${COREFOUNDATION_FRAMEWORK} ${IOKIT_FRAMEWORK})
    endif()
    foreach(scale IN ITEMS 1 1.5 2)
        add_test(NAME chart-panel-layout-${scale} COMMAND chart-panel-layout)
        set_tests_properties(chart-panel-layout-${scale} PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=${scale}" TIMEOUT 20)
    endforeach()
endif()

if(WIN32)
    include(packaging/windows/core.cmake)
    return()
endif()

# ---- krellixd: remote monitoring daemon ---------------------------------
# QtCore + QtNetwork only (no Widgets, no display). Designed to run as a
# headless systemd service that exposes /proc readings over TCP. Reuses
# the same sysdep readers as the GUI client.
qt_add_executable(krellixd
    src/krellixd/main.cpp
    src/krellixd/KrellixdServer.cpp
    src/krellixd/KrellixdServer.h
    src/krellixd/ClientSession.cpp
    src/krellixd/ClientSession.h
    src/sysdep/CpuStat.cpp
    src/sysdep/CpuStat.h
    src/sysdep/MemStat.cpp
    src/sysdep/MemStat.h
    src/sysdep/ProcStat.cpp
    src/sysdep/ProcStat.h
    src/sysdep/NetStat.cpp
    src/sysdep/NetStat.h
    src/sysdep/NetPortStat.cpp
    src/sysdep/NetPortStat.h
    src/sysdep/DockerNet.cpp
    src/sysdep/DockerNet.h
    src/sysdep/DiskStat.cpp
    src/sysdep/DiskStat.h
    src/sysdep/UptimeStat.cpp
    src/sysdep/UptimeStat.h
    src/sysdep/SensorStat.cpp
    src/sysdep/SensorStat.h
    src/sysdep/BatteryStat.cpp
    src/sysdep/BatteryStat.h
)
target_include_directories(krellixd PRIVATE src)
target_link_libraries(krellixd PRIVATE Qt6::Core Qt6::Network)
if(APPLE)
    target_link_libraries(krellixd PRIVATE ${COREFOUNDATION_FRAMEWORK} ${IOKIT_FRAMEWORK})
endif()
target_compile_definitions(krellixd PRIVATE
    QT_NO_CAST_FROM_ASCII
    QT_NO_CAST_TO_ASCII
    QT_NO_NARROWING_CONVERSIONS_IN_CONNECT
    KRELLIX_VERSION="${KRELLIX_VERSION_FULL}"
)
set_target_properties(krellixd PROPERTIES
    WIN32_EXECUTABLE OFF
    MACOSX_BUNDLE OFF
)
# Install the daemon under bin/, not sbin/. On modern Arch (and most
# usrmerged distros) /usr/sbin is a symlink to /usr/bin owned by the
# `filesystem` package — installing into sbin/ created a directory
# inside the package that conflicted with that symlink, so `pacman -S
# krellix` aborted with "/usr/sbin exists in filesystem". Living in
# /usr/bin avoids the conflict and is consistent with current FHS.
install(TARGETS krellixd RUNTIME DESTINATION bin)
include(packaging/daemon-security.cmake)

# ---- Optional installable plugins ---------------------------------------
add_library(krellkam MODULE
    plugins/krellkam/KrellkamPlugin.cpp
    plugins/krellkam/KrellkamPlugin.h
)
target_include_directories(krellkam PRIVATE src)
target_link_libraries(krellkam PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
)
target_compile_definitions(krellkam PRIVATE
    QT_NO_CAST_FROM_ASCII
    QT_NO_CAST_TO_ASCII
    QT_NO_NARROWING_CONVERSIONS_IN_CONNECT
)
set_target_properties(krellkam PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
)
install(TARGETS krellkam LIBRARY DESTINATION lib/krellix/plugins)

if(APPLE)
    add_library(krelldacious MODULE
        plugins/krelldacious/KrelldaciousPlugin.mm
        plugins/krelldacious/KrelldaciousPlugin.h
    )
else()
    add_library(krelldacious MODULE
        plugins/krelldacious/KrelldaciousPlugin.cpp
        plugins/krelldacious/KrelldaciousPlugin.h
    )
endif()
target_include_directories(krelldacious PRIVATE src)
target_link_libraries(krelldacious PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::DBus
)
if(APPLE)
    target_link_options(krelldacious PRIVATE -Wl,-undefined,dynamic_lookup)
    find_library(APPSERVICES_FRAMEWORK ApplicationServices REQUIRED)
    find_library(APPKIT_FRAMEWORK AppKit REQUIRED)
    target_link_libraries(krelldacious PRIVATE ${APPSERVICES_FRAMEWORK} ${APPKIT_FRAMEWORK})
endif()
target_compile_definitions(krelldacious PRIVATE
    QT_NO_CAST_FROM_ASCII
    QT_NO_CAST_TO_ASCII
    QT_NO_NARROWING_CONVERSIONS_IN_CONNECT
)
set_target_properties(krelldacious PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
)
install(TARGETS krelldacious LIBRARY DESTINATION lib/krellix/plugins)

add_library(krellweather MODULE
    plugins/krellweather/KrellweatherPlugin.cpp
    plugins/krellweather/KrellweatherPlugin.h
    plugins/krellweather/WeatherIcons.cpp
    plugins/krellweather/WeatherConditions.cpp
)
target_include_directories(krellweather PRIVATE src)
target_link_libraries(krellweather PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
)
target_compile_definitions(krellweather PRIVATE
    QT_NO_CAST_FROM_ASCII
    QT_NO_CAST_TO_ASCII
    QT_NO_NARROWING_CONVERSIONS_IN_CONNECT
)
set_target_properties(krellweather PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
)
install(TARGETS krellweather LIBRARY DESTINATION lib/krellix/plugins)
if(BUILD_TESTING)
    include(plugins/krellweather/tests.cmake)
endif()

add_library(krellmoon MODULE
    plugins/krellmoon/KrellmoonPlugin.cpp
    plugins/krellmoon/KrellmoonPlugin.h
)
target_include_directories(krellmoon PRIVATE src)
target_link_libraries(krellmoon PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
)
target_compile_definitions(krellmoon PRIVATE
    QT_NO_CAST_FROM_ASCII
    QT_NO_CAST_TO_ASCII
    QT_NO_NARROWING_CONVERSIONS_IN_CONNECT
)
set_target_properties(krellmoon PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
)
install(TARGETS krellmoon LIBRARY DESTINATION lib/krellix/plugins)
install(DIRECTORY plugins/krellmoon/assets/
        DESTINATION share/krellix/plugins/krellmoon
        FILES_MATCHING PATTERN "*.png")

add_library(krellwire MODULE
    plugins/krellwire/KrellwirePlugin.cpp
    plugins/krellwire/KrellwirePlugin.h
)
target_include_directories(krellwire PRIVATE src)
target_link_libraries(krellwire PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
)
target_compile_definitions(krellwire PRIVATE
    QT_NO_CAST_FROM_ASCII
    QT_NO_CAST_TO_ASCII
    QT_NO_NARROWING_CONVERSIONS_IN_CONNECT
)
set_target_properties(krellwire PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
)
install(TARGETS krellwire LIBRARY DESTINATION lib/krellix/plugins)

add_library(krellspectrum MODULE
    plugins/krellspectrum/KrellSpectrumPlugin.cpp
    plugins/krellspectrum/KrellSpectrumPlugin.h
)
target_include_directories(krellspectrum PRIVATE src)
target_link_libraries(krellspectrum PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
)
target_compile_definitions(krellspectrum PRIVATE
    QT_NO_CAST_FROM_ASCII
    QT_NO_CAST_TO_ASCII
    QT_NO_NARROWING_CONVERSIONS_IN_CONNECT
)
set_target_properties(krellspectrum PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
)
install(TARGETS krellspectrum LIBRARY DESTINATION lib/krellix/plugins)
if(APPLE)
    enable_language(OBJCXX)
    add_subdirectory(plugins/krellspectrum/macos)
    target_sources(krellspectrum PRIVATE plugins/krellspectrum/macos/PlaybackPermission.mm)
    find_library(SPECTRUM_AV_FOUNDATION AVFoundation REQUIRED)
    target_link_libraries(krellspectrum PRIVATE Qt6::Network "${SPECTRUM_AV_FOUNDATION}")
    add_dependencies(krellspectrum krellspectrum-coreaudio)
endif()

add_library(krellmail MODULE
    plugins/krellmail/KrellmailPlugin.cpp
    plugins/krellmail/KrellmailPlugin.h
    plugins/krellmail/assets/krellmail.qrc
)
target_include_directories(krellmail PRIVATE src)
target_link_libraries(krellmail PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
)
target_compile_definitions(krellmail PRIVATE
    QT_NO_CAST_FROM_ASCII
    QT_NO_CAST_TO_ASCII
    QT_NO_NARROWING_CONVERSIONS_IN_CONNECT
)
set_target_properties(krellmail PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
)
install(TARGETS krellmail LIBRARY DESTINATION lib/krellix/plugins)
if(APPLE)
    target_sources(krellmail PRIVATE plugins/krellmail/MacMailLauncher.mm)
    target_link_libraries(krellmail PRIVATE ${APPKIT_FRAMEWORK})
endif()

if(BUILD_TESTING)
    qt_add_executable(krellmail-icon tests/krellmail-icon.cpp
        src/monitors/MonitorBase.cpp src/theme/Theme.cpp src/widgets/Panel.cpp
        src/widgets/Decal.cpp src/widgets/Krell.cpp src/widgets/Chart.cpp src/widgets/Meter.cpp)
    target_include_directories(krellmail-icon PRIVATE src)
    target_link_libraries(krellmail-icon PRIVATE Qt6::Widgets Qt6::Network)
    set_target_properties(krellmail-icon PROPERTIES ENABLE_EXPORTS ON)
    add_dependencies(krellmail-icon krellmail)
    add_test(NAME krellmail-icon COMMAND krellmail-icon "$<TARGET_FILE:krellmail>")
    set_tests_properties(krellmail-icon PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 15)
endif()

add_library(krellstock MODULE
    plugins/krellstock/KrellstockPlugin.cpp
    plugins/krellstock/KrellstockPlugin.h
)
target_include_directories(krellstock PRIVATE src)
target_link_libraries(krellstock PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
)
target_compile_definitions(krellstock PRIVATE
    QT_NO_CAST_FROM_ASCII
    QT_NO_CAST_TO_ASCII
    QT_NO_NARROWING_CONVERSIONS_IN_CONNECT
)
set_target_properties(krellstock PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
)
install(TARGETS krellstock LIBRARY DESTINATION lib/krellix/plugins)

if(BUILD_TESTING)
    set(LIFECYCLE_SOURCES ${KRELLIX_SOURCES})
    list(REMOVE_ITEM LIFECYCLE_SOURCES src/krellix/main.cpp)
    qt_add_executable(settings-lifecycle tests/settings-lifecycle.cpp ${LIFECYCLE_SOURCES})
    target_include_directories(settings-lifecycle PRIVATE src)
    target_link_libraries(settings-lifecycle PRIVATE Qt6::Widgets Qt6::Network)
    if(APPLE)
        target_sources(settings-lifecycle PRIVATE src/krellix/MacApplication.mm)
        target_link_libraries(settings-lifecycle PRIVATE ${APPKIT_FRAMEWORK} ${COREFOUNDATION_FRAMEWORK} ${IOKIT_FRAMEWORK})
    endif()
    add_test(NAME settings-lifecycle COMMAND settings-lifecycle --monitors clock)
    set_tests_properties(settings-lifecycle PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 15)
endif()

if(APPLE)
    add_executable(krellbt-battery plugins/krellbluetooth/MacBleBattery.mm)
    target_compile_options(krellbt-battery PRIVATE -fobjc-arc)
    target_link_libraries(krellbt-battery PRIVATE "-framework Foundation" "-framework CoreBluetooth")
    target_link_options(krellbt-battery PRIVATE "-Wl,-sectcreate,__TEXT,__info_plist,${CMAKE_CURRENT_SOURCE_DIR}/plugins/krellbluetooth/BatteryHelper.plist")
endif()
foreach(extra_plugin krellhealth krellstack krellbluetooth krellpkg)
    if(extra_plugin STREQUAL "krellhealth")
        set(extra_class KrellhealthPlugin)
    elseif(extra_plugin STREQUAL "krellpkg")
        set(extra_class KrellpkgPlugin)
    elseif(extra_plugin STREQUAL "krellbluetooth")
        set(extra_class KrellbluetoothPlugin)
    else()
        set(extra_class KrellstackPlugin)
    endif()
    add_library(${extra_plugin} MODULE plugins/${extra_plugin}/${extra_class}.cpp plugins/${extra_plugin}/${extra_class}.h)
    target_include_directories(${extra_plugin} PRIVATE src)
    if(extra_plugin STREQUAL "krellbluetooth")
        target_sources(${extra_plugin} PRIVATE plugins/krellbluetooth/BluetoothData.cpp)
        if(APPLE)
            target_sources(${extra_plugin} PRIVATE plugins/krellbluetooth/MacBattery.cpp)
            target_link_libraries(${extra_plugin} PRIVATE ${IOKIT_FRAMEWORK} "-framework CoreFoundation")
        endif()
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            target_link_libraries(${extra_plugin} PRIVATE Qt6::DBus)
        endif()
    endif()
    target_link_libraries(${extra_plugin} PRIVATE Qt6::Widgets Qt6::Network)
    if(APPLE)
        target_link_options(${extra_plugin} PRIVATE -Wl,-undefined,dynamic_lookup)
    endif()
    set_target_properties(${extra_plugin} PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins")
    install(TARGETS ${extra_plugin} LIBRARY DESTINATION lib/krellix/plugins)
endforeach()

if(APPLE)
    add_subdirectory(plugins/krelltop/macos)
endif()

if(BUILD_TESTING)
    qt_add_executable(krellhealth-artwork tests/krellhealth-artwork.cpp
        src/monitors/MonitorBase.cpp src/theme/Theme.cpp src/widgets/Panel.cpp
        src/widgets/Decal.cpp src/widgets/Krell.cpp src/widgets/Chart.cpp src/widgets/Meter.cpp
        src/widgets/AlertBanner.cpp src/remote/RemoteSource.cpp)
    target_include_directories(krellhealth-artwork PRIVATE src)
    target_link_libraries(krellhealth-artwork PRIVATE Qt6::Widgets Qt6::Network)
    set_target_properties(krellhealth-artwork PROPERTIES ENABLE_EXPORTS ON)
    add_dependencies(krellhealth-artwork krellhealth)
    add_test(NAME krellhealth-artwork COMMAND krellhealth-artwork "$<TARGET_FILE:krellhealth>")
    set_tests_properties(krellhealth-artwork PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 15)

    qt_add_executable(remote-telemetry tests/remote-telemetry.cpp src/remote/RemoteSource.cpp src/remote/RemoteSource.h)
    qt_add_executable(remote-reconnect tests/remote-reconnect.cpp src/remote/RemoteSource.cpp src/remote/RemoteSource.h src/widgets/AlertBanner.cpp src/widgets/AlertBanner.h)
    target_include_directories(remote-reconnect PRIVATE src)
    target_link_libraries(remote-reconnect PRIVATE Qt6::Widgets Qt6::Network)
    add_test(NAME remote-reconnect COMMAND remote-reconnect)
    set_tests_properties(remote-reconnect PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
    qt_add_executable(bluetooth-data tests/bluetooth-data.cpp plugins/krellbluetooth/BluetoothData.cpp)
    target_include_directories(bluetooth-data PRIVATE plugins/krellbluetooth)
    target_link_libraries(bluetooth-data PRIVATE Qt6::Core)
    if(APPLE)
        target_sources(bluetooth-data PRIVATE plugins/krellbluetooth/MacBattery.cpp)
        target_link_libraries(bluetooth-data PRIVATE ${IOKIT_FRAMEWORK} "-framework CoreFoundation")
    endif()
    add_test(NAME bluetooth-data COMMAND bluetooth-data)
    qt_add_executable(bluetooth-monitor tests/bluetooth-monitor.cpp
        plugins/krellbluetooth/KrellbluetoothPlugin.cpp plugins/krellbluetooth/KrellbluetoothPlugin.h
        plugins/krellbluetooth/BluetoothData.cpp src/monitors/MonitorBase.cpp
        src/theme/Theme.cpp src/widgets/Panel.cpp src/widgets/Decal.cpp
        src/widgets/Krell.cpp src/widgets/Chart.cpp src/widgets/Meter.cpp src/remote/RemoteSource.cpp)
    target_include_directories(bluetooth-monitor PRIVATE src plugins/krellbluetooth)
    target_link_libraries(bluetooth-monitor PRIVATE Qt6::Widgets Qt6::Network)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_link_libraries(bluetooth-monitor PRIVATE Qt6::DBus)
    endif()
    if(APPLE)
        target_sources(bluetooth-monitor PRIVATE plugins/krellbluetooth/MacBattery.cpp)
        target_link_libraries(bluetooth-monitor PRIVATE ${IOKIT_FRAMEWORK} "-framework CoreFoundation")
    endif()
    add_test(NAME bluetooth-monitor COMMAND bluetooth-monitor)
    set_tests_properties(bluetooth-monitor PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)
    target_include_directories(remote-telemetry PRIVATE src)
    target_link_libraries(remote-telemetry PRIVATE Qt6::Core Qt6::Network)
    add_test(NAME remote-telemetry COMMAND remote-telemetry)
    set_tests_properties(remote-telemetry PROPERTIES TIMEOUT 10)
endif()

if(APPLE)
    foreach(plugin krellkam krellweather krellmoon krellwire krellspectrum krellmail krellstock)
        target_link_options(${plugin} PRIVATE -Wl,-undefined,dynamic_lookup)
    endforeach()
endif()

if(BUILD_TESTING)
    qt_add_executable(package-monitor tests/package-monitor.cpp
        plugins/krellpkg/KrellpkgPlugin.cpp plugins/krellpkg/KrellpkgPlugin.h
        src/monitors/MonitorBase.cpp src/theme/Theme.cpp src/widgets/Panel.cpp
        src/widgets/Decal.cpp src/widgets/Krell.cpp src/widgets/Chart.cpp
        src/widgets/Meter.cpp src/remote/RemoteSource.cpp)
    target_include_directories(package-monitor PRIVATE src plugins/krellpkg)
    target_link_libraries(package-monitor PRIVATE Qt6::Widgets Qt6::Network)
    add_test(NAME package-monitor COMMAND package-monitor)
    set_tests_properties(package-monitor PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)
endif()

if(BUILD_TESTING)
    qt_add_executable(package-probe tests/package-probe.cpp)
    target_include_directories(package-probe PRIVATE src)
    target_link_libraries(package-probe PRIVATE Qt6::Core)
    add_test(NAME package-probe COMMAND package-probe)
    set_tests_properties(package-probe PROPERTIES TIMEOUT 15)
endif()

if(BUILD_TESTING)
    qt_add_executable(netport-count tests/netport-count.cpp
        src/monitors/NetPortMonitor.cpp src/monitors/NetPortMonitor.h src/sysdep/NetPortStat.cpp
        src/monitors/MonitorBase.cpp src/theme/Theme.cpp src/widgets/Panel.cpp
        src/widgets/Decal.cpp src/widgets/Krell.cpp src/widgets/Chart.cpp src/widgets/Meter.cpp)
    target_include_directories(netport-count PRIVATE src)
    target_link_libraries(netport-count PRIVATE Qt6::Widgets Qt6::Network)
    add_test(NAME netport-count COMMAND netport-count)
    set_tests_properties(netport-count PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)
    qt_add_executable(netport-layout tests/netport-layout.cpp
        src/monitors/NetPortMonitor.cpp src/monitors/NetPortMonitor.h src/sysdep/NetPortStat.cpp
        src/monitors/MonitorBase.cpp src/theme/Theme.cpp src/widgets/Panel.cpp
        src/widgets/Decal.cpp src/widgets/Krell.cpp src/widgets/Chart.cpp src/widgets/Meter.cpp)
    target_include_directories(netport-layout PRIVATE src)
    target_link_libraries(netport-layout PRIVATE Qt6::Widgets Qt6::Network)
    foreach(scale IN ITEMS 1 1.5 2)
        add_test(NAME netport-layout-${scale} COMMAND netport-layout)
        set_tests_properties(netport-layout-${scale} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=${scale}" TIMEOUT 20)
    endforeach()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
    foreach(target krellix krellixd chart-panel-layout settings-lifecycle)
        if(TARGET ${target})
            target_link_libraries(${target} PRIVATE devstat kvm)
        endif()
    endforeach()
    if(BUILD_TESTING)
        qt_add_executable(freebsd-telemetry tests/freebsd-telemetry.cpp
            src/sysdep/CpuStat.cpp src/sysdep/MemStat.cpp src/sysdep/ProcStat.cpp
            src/sysdep/NetStat.cpp src/sysdep/NetPortStat.cpp src/sysdep/DiskStat.cpp
            src/sysdep/UptimeStat.cpp src/sysdep/SensorStat.cpp src/sysdep/BatteryStat.cpp)
        target_include_directories(freebsd-telemetry PRIVATE src)
        target_link_libraries(freebsd-telemetry PRIVATE Qt6::Core Qt6::Network devstat kvm)
        add_test(NAME freebsd-telemetry COMMAND freebsd-telemetry)
        set_tests_properties(freebsd-telemetry PROPERTIES TIMEOUT 15)
    endif()
endif()
