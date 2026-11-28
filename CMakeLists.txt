cmake_minimum_required(VERSION 3.21)
# The one version number: bin/release changes it, along with the plugin's
# manifest and the PKGBUILD, which the check below holds to it.
project(orchard VERSION 0.1.0 LANGUAGES CXX)

file(READ ${CMAKE_SOURCE_DIR}/plugin/john.orchard/manifest.json plugin_manifest)
string(JSON plugin_version GET "${plugin_manifest}" version)
if(NOT plugin_version STREQUAL PROJECT_VERSION)
  message(FATAL_ERROR "plugin/john.orchard/manifest.json says ${plugin_version}, CMakeLists.txt says ${PROJECT_VERSION}")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS plugin/john.orchard/manifest.json)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus WebEngineCore WebEngineQuick Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB orchard_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM orchard_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(orchard_core STATIC ${orchard_sources})
target_include_directories(orchard_core PUBLIC src)
target_link_libraries(orchard_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus
  Qt6::WebEngineCore Qt6::WebEngineQuick)
target_compile_options(orchard_core PUBLIC -Wall -Wextra)
target_compile_definitions(orchard_core PUBLIC ORCHARD_VERSION="${PROJECT_VERSION}")

add_executable(orchard src/main.cpp src/resources.qrc)
target_link_libraries(orchard PRIVATE orchard_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(orchard_tests tests/orchard_tests.cpp src/resources.qrc)
target_link_libraries(orchard_tests PRIVATE orchard_core Qt6::Test)
add_test(NAME orchard_tests COMMAND orchard_tests)
set_tests_properties(orchard_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS orchard RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/orchard.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/orchard.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
# A package can't write to ~/.config, so the bar widget waits here to be
# copied or linked into ~/.config/omarchy/plugins.
install(DIRECTORY plugin/john.orchard DESTINATION ${CMAKE_INSTALL_DATADIR}/orchard/plugin
  PATTERN tests EXCLUDE)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/orchard)
