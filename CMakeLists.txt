cmake_minimum_required(VERSION 3.16)
project(PsiphonOverXray VERSION 0.3.137 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network LinguistTools Quick QuickControls2 Test)

set(SOURCES
    src/AppController.cpp
    src/AppController.h
    src/LogBuffer.h
    src/TrayManager.cpp
    src/TrayManager.h
    src/WindowStateManager.cpp
    src/WindowStateManager.h
    src/DockReopen.cpp
    src/DockReopen.h
    src/EngineConfigService.cpp
    src/EngineConfigService.h
    src/PsiphonManager.cpp
    src/PsiphonManager.h
    src/main.cpp
    resources.qrc
    src/RegionCatalog.cpp
    src/RegionCatalog.h
    src/Language.h
    src/LibraryManager.cpp
    src/LibraryManager.h
    src/AppSettings.cpp
    src/AppSettings.h
    src/LinkConverter.cpp
    src/LinkConverter.h
    src/XrayConfigBuilder.cpp
    src/XrayConfigBuilder.h
    src/SingBoxConfigBuilder.cpp
    src/SingBoxConfigBuilder.h
    src/PsiphonConfigBuilder.cpp
    src/PsiphonConfigBuilder.h
    src/SubscriptionManager.cpp
    src/SubscriptionManager.h
    src/PingManager.cpp
    src/PingManager.h
    src/ProcessManager.cpp
    src/ProcessManager.h
    src/SystemProxy.cpp
    src/SystemProxy.h
    src/TunManager.cpp
    src/TunManager.h
    src/tun/TunBackend.cpp
    src/tun/TunBackend.h
    src/tun/TunnelEngine.cpp
    src/tun/TunnelEngine.h
    src/tun/SingBoxTunnel.cpp
    src/tun/SingBoxTunnel.h
    src/tun/Tun2ProxyTunnel.cpp
    src/tun/Tun2ProxyTunnel.h
    src/tun/XrayTunnel.cpp
    src/tun/XrayTunnel.h
    src/tun/MacTunBackend.cpp
    src/tun/MacTunBackend.h
    src/tun/LinuxTunBackend.cpp
    src/tun/LinuxTunBackend.h
    src/tun/WindowsTunBackend.cpp
    src/tun/WindowsTunBackend.h
    src/TrafficMonitor.cpp
    src/TrafficMonitor.h
)

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/PsiphonOverXray.icns)
    list(APPEND SOURCES PsiphonOverXray.icns)
    set_source_files_properties(PsiphonOverXray.icns PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources")
endif()

configure_file(src/Version.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/Version.h @ONLY)

add_executable(PsiphonOverXray WIN32 MACOSX_BUNDLE ${SOURCES})

target_include_directories(PsiphonOverXray PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(PsiphonOverXray PRIVATE Qt6::Widgets Qt6::Network Qt6::Quick Qt6::QuickControls2)

if(WIN32)
    target_sources(PsiphonOverXray PRIVATE PsiphonOverXray.rc)
endif()

qt_add_translations(PsiphonOverXray TS_FILES translations/psiphonoverxray_fa.ts)

set_target_properties(PsiphonOverXray PROPERTIES
    MACOSX_BUNDLE_GUI_IDENTIFIER "local.psiphonoverxray"
    MACOSX_BUNDLE_BUNDLE_NAME "PsiphonOverXray"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_ICON_FILE "PsiphonOverXray.icns"
)

# Unit tests (Qt Test): pure parsing/conversion logic, no network/processes.
include(CTest)
if(BUILD_TESTING)
    add_executable(PsiphonOverXrayTests
        tests/test_core.cpp
        src/RegionCatalog.cpp
        src/LinkConverter.cpp
        src/AppSettings.cpp
        src/TrafficMonitor.cpp
        src/XrayConfigBuilder.cpp
        src/LibraryManager.cpp
        src/ProcessManager.cpp
        src/tun/TunBackend.cpp
        src/tun/MacTunBackend.cpp
        src/tun/LinuxTunBackend.cpp
        src/tun/WindowsTunBackend.cpp
    )
    target_include_directories(PsiphonOverXrayTests PRIVATE src)
    target_link_libraries(PsiphonOverXrayTests PRIVATE Qt6::Test Qt6::Network Qt6::Widgets)
    add_test(NAME core COMMAND PsiphonOverXrayTests)
endif()

# Copy helper binaries (xray / sing-box / psiphon-tunnel-core / tun2proxy)
# from resources/ when present: into the .app bundle on macOS, next to the
# executable elsewhere (ProcessManager::findBinary looks there). Windows
# helpers carry the .exe suffix and need no chmod; the Windows-only runtime
# DLLs (wintun for sing-box TUN, libcronet for psiphon-tunnel-core) go
# along so a plain `windeployqt` build runs without manual copying.
if(APPLE)
    set(HELPER_DEST_DIR "$<TARGET_BUNDLE_DIR:PsiphonOverXray>/Contents/Resources")
else()
    set(HELPER_DEST_DIR "$<TARGET_FILE_DIR:PsiphonOverXray>")
endif()

set(HELPER_BINS xray sing-box psiphon-tunnel-core tun2proxy)
if(WIN32)
    list(TRANSFORM HELPER_BINS APPEND ".exe")
endif()
foreach(bin IN LISTS HELPER_BINS)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/resources/${bin})
        if(WIN32)
            add_custom_command(TARGET PsiphonOverXray POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        ${CMAKE_CURRENT_SOURCE_DIR}/resources/${bin}
                        ${HELPER_DEST_DIR}/${bin}
                COMMENT "Copying helper binary ${bin} next to the executable")
        else()
            add_custom_command(TARGET PsiphonOverXray POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        ${CMAKE_CURRENT_SOURCE_DIR}/resources/${bin}
                        ${HELPER_DEST_DIR}/${bin}
                COMMAND chmod +x ${HELPER_DEST_DIR}/${bin}
                COMMENT "Copying helper binary ${bin} next to the executable")
        endif()
    endif()
endforeach()

if(WIN32)
    foreach(dll wintun.dll libcronet.dll)
        if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/resources/${dll})
            add_custom_command(TARGET PsiphonOverXray POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        ${CMAKE_CURRENT_SOURCE_DIR}/resources/${dll}
                        ${HELPER_DEST_DIR}/${dll}
                COMMENT "Copying helper DLL ${dll} next to the executable")
        endif()
    endforeach()
endif()
