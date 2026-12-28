cmake_minimum_required(VERSION 3.21)
project(tinyspot VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test)
find_package(LayerShellQt REQUIRED)
find_package(SQLite3 REQUIRED)

file(GLOB LIB_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
list(REMOVE_ITEM LIB_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/hyprland_drag.cpp")

# Link the QML type registration into each executable that loads Main.qml.
list(REMOVE_ITEM LIB_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/edge_mask.cpp")
add_library(tinyspot_mask OBJECT src/edge_mask.cpp)
target_compile_options(tinyspot_mask PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(tinyspot_mask PRIVATE Qt6::Quick)
set(UI_SOURCES src/resources.qrc $<TARGET_OBJECTS:tinyspot_mask>)

add_library(tinyspot_lib STATIC
    ${LIB_SOURCES}
)
target_include_directories(tinyspot_lib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_options(tinyspot_lib PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(tinyspot_lib PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::DBus
    LayerShellQt::Interface
)

add_executable(tinyspot
    src/main.cpp
    src/hyprland_drag.cpp
    ${UI_SOURCES}
)
target_compile_options(tinyspot PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(tinyspot PRIVATE tinyspot_lib)

# This adapter is specific to Qt 6.12. It also checks the patch version at
# runtime before using the private ABI. Other builds use public QDrag.
if(Qt6_VERSION VERSION_GREATER_EQUAL 6.12 AND Qt6_VERSION VERSION_LESS 6.13)
    set(QT_NO_PRIVATE_MODULE_WARNING ON)
    find_package(Qt6WaylandClientPrivate QUIET)
    unset(QT_NO_PRIVATE_MODULE_WARNING)
    if(TARGET Qt6::WaylandClientPrivate AND TARGET Wayland::Client)
        get_target_property(wayland_includes Qt6::WaylandClient INTERFACE_INCLUDE_DIRECTORIES)
        foreach(path IN LISTS wayland_includes)
            set(headers "${path}/${Qt6_VERSION}/QtWaylandClient/private")
            if(EXISTS "${headers}/qtwaylandclientglobal_p.h")
                message(STATUS "Enabling Hyprland drag completion for Qt ${Qt6_VERSION}")
                target_include_directories(tinyspot SYSTEM PRIVATE "${headers}")
                target_compile_definitions(tinyspot PRIVATE TINYSPOT_WAYLAND_DRAG)
                target_link_libraries(tinyspot PRIVATE Qt6::WaylandClientPrivate Wayland::Client)
                break()
            endif()
        endforeach()
    endif()
endif()

enable_testing()

add_executable(tinyspot_tests
    tests/launcher_tests.cpp
    ${UI_SOURCES}
)
target_compile_options(tinyspot_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(tinyspot_tests PRIVATE tinyspot_lib Qt6::Test)
add_test(NAME tinyspot_tests COMMAND tinyspot_tests)

add_executable(tinyspot_m1_tests
    tests/m1_tests.cpp
)
target_compile_options(tinyspot_m1_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(tinyspot_m1_tests PRIVATE tinyspot_lib Qt6::Test)
add_test(NAME tinyspot_m1_tests COMMAND tinyspot_m1_tests)

add_executable(tinyspot_bookmarks_settings_tests
    tests/bookmarks_settings_tests.cpp
    ${UI_SOURCES}
)
target_compile_options(tinyspot_bookmarks_settings_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(tinyspot_bookmarks_settings_tests PRIVATE tinyspot_lib Qt6::Test SQLite3::SQLite3)
add_test(NAME tinyspot_bookmarks_settings_tests COMMAND tinyspot_bookmarks_settings_tests)

add_executable(tinyspot_features_tests
    tests/features_tests.cpp
)
target_compile_options(tinyspot_features_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(tinyspot_features_tests PRIVATE tinyspot_lib Qt6::Test)
add_test(NAME tinyspot_features_tests COMMAND tinyspot_features_tests)

add_executable(tinyspot_polish_tests
    tests/polish_tests.cpp
    ${UI_SOURCES}
)
target_compile_options(tinyspot_polish_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(tinyspot_polish_tests PRIVATE tinyspot_lib Qt6::Test)
add_test(NAME tinyspot_polish_tests COMMAND tinyspot_polish_tests)

add_executable(tinyspot_preview_tests
    tests/preview_tests.cpp
    ${UI_SOURCES}
)
target_compile_options(tinyspot_preview_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(tinyspot_preview_tests PRIVATE tinyspot_lib Qt6::Test)
add_test(NAME tinyspot_preview_tests COMMAND tinyspot_preview_tests)

add_executable(tinyspot_interaction_tests
    tests/interaction_design_tests.cpp
    ${UI_SOURCES}
)
target_compile_options(tinyspot_interaction_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(tinyspot_interaction_tests PRIVATE tinyspot_lib Qt6::Test)
add_test(NAME tinyspot_interaction_tests COMMAND tinyspot_interaction_tests)

add_executable(tinyspot_onboarding_tests
    tests/onboarding_tests.cpp
    ${UI_SOURCES}
)
target_compile_options(tinyspot_onboarding_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(tinyspot_onboarding_tests PRIVATE tinyspot_lib Qt6::Test)
add_test(NAME tinyspot_onboarding_tests COMMAND tinyspot_onboarding_tests)

install(TARGETS tinyspot RUNTIME DESTINATION bin)
