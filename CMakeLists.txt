cmake_minimum_required(VERSION 3.21)
project(omarchy-launcher VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test)
find_package(LayerShellQt REQUIRED)
find_package(SQLite3 REQUIRED)

file(GLOB LIB_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
list(REMOVE_ITEM LIB_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp")

add_library(omarchy_launcher_lib STATIC
    ${LIB_SOURCES}
)
target_include_directories(omarchy_launcher_lib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_options(omarchy_launcher_lib PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(omarchy_launcher_lib PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::DBus
    LayerShellQt::Interface
)

add_executable(omarchy-launcher
    src/main.cpp
    src/resources.qrc
)
target_compile_options(omarchy-launcher PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(omarchy-launcher PRIVATE omarchy_launcher_lib)

enable_testing()

add_executable(omarchy_launcher_tests
    tests/launcher_tests.cpp
    src/resources.qrc
)
target_compile_options(omarchy_launcher_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(omarchy_launcher_tests PRIVATE omarchy_launcher_lib Qt6::Test)
add_test(NAME omarchy_launcher_tests COMMAND omarchy_launcher_tests)

add_executable(omarchy_launcher_m1_tests
    tests/m1_tests.cpp
)
target_compile_options(omarchy_launcher_m1_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(omarchy_launcher_m1_tests PRIVATE omarchy_launcher_lib Qt6::Test)
add_test(NAME omarchy_launcher_m1_tests COMMAND omarchy_launcher_m1_tests)

add_executable(omarchy_launcher_bookmarks_settings_tests
    tests/bookmarks_settings_tests.cpp
    src/resources.qrc
)
target_compile_options(omarchy_launcher_bookmarks_settings_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(omarchy_launcher_bookmarks_settings_tests PRIVATE omarchy_launcher_lib Qt6::Test SQLite3::SQLite3)
add_test(NAME omarchy_launcher_bookmarks_settings_tests COMMAND omarchy_launcher_bookmarks_settings_tests)

add_executable(omarchy_launcher_features_tests
    tests/features_tests.cpp
)
target_compile_options(omarchy_launcher_features_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(omarchy_launcher_features_tests PRIVATE omarchy_launcher_lib Qt6::Test)
add_test(NAME omarchy_launcher_features_tests COMMAND omarchy_launcher_features_tests)

add_executable(omarchy_launcher_polish_tests
    tests/polish_tests.cpp
    src/resources.qrc
)
target_compile_options(omarchy_launcher_polish_tests PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(omarchy_launcher_polish_tests PRIVATE omarchy_launcher_lib Qt6::Test)
add_test(NAME omarchy_launcher_polish_tests COMMAND omarchy_launcher_polish_tests)

install(TARGETS omarchy-launcher RUNTIME DESTINATION bin)
