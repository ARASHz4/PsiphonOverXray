cmake_minimum_required(VERSION 3.16)
project(PsiphonOverXray VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)

add_executable(PsiphonOverXray MACOSX_BUNDLE
    src/main.cpp
    src/mainwindow.cpp
    src/mainwindow.h
)

target_link_libraries(PsiphonOverXray PRIVATE Qt6::Widgets Qt6::Network)

set_target_properties(PsiphonOverXray PROPERTIES
    MACOSX_BUNDLE_GUI_IDENTIFIER "local.psiphonoverxray"
    MACOSX_BUNDLE_BUNDLE_NAME "PsiphonOverXray"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "0.1.0"
)

# Copy helper binaries (xray / psiphon-tunnel-core) into the app bundle if present
foreach(bin xray psiphon-tunnel-core)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/resources/${bin})
        add_custom_command(TARGET PsiphonOverXray POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    ${CMAKE_CURRENT_SOURCE_DIR}/resources/${bin}
                    $<TARGET_BUNDLE_DIR:PsiphonOverXray>/Contents/Resources/${bin}
            COMMAND chmod +x $<TARGET_BUNDLE_DIR:PsiphonOverXray>/Contents/Resources/${bin}
            COMMENT "Copying helper binary ${bin} into bundle")
    endif()
endforeach()
