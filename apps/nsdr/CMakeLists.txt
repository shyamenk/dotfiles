cmake_minimum_required(VERSION 3.21)
project(nsdr LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Multimedia Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB nsdr_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM nsdr_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(nsdr_core STATIC ${nsdr_sources})
target_include_directories(nsdr_core PUBLIC src)
target_link_libraries(nsdr_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus Qt6::Multimedia)
target_compile_options(nsdr_core PUBLIC -Wall -Wextra)

add_executable(nsdr src/main.cpp src/resources.qrc)
target_link_libraries(nsdr PRIVATE nsdr_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(nsdr_tests tests/nsdr_tests.cpp src/resources.qrc)
target_link_libraries(nsdr_tests PRIVATE nsdr_core Qt6::Test)
add_test(NAME nsdr_tests COMMAND nsdr_tests)
set_tests_properties(nsdr_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS nsdr RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/nsdr.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/nsdr.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/nsdr)
