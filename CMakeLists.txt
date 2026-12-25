cmake_minimum_required(VERSION 3.21)
project(smownload LANGUAGES CXX VERSION 0.1.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# DBus is how the folder picker reaches the XDG portal; Windows uses its own
# IFileOpenDialog instead, so neither Qt6::DBus nor the portal picker exists there.
if(WIN32)
  find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 Test)
else()
  find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test)
endif()

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB smownload_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM smownload_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(smownload_core STATIC ${smownload_sources})
target_include_directories(smownload_core PUBLIC src)
target_compile_definitions(smownload_core PUBLIC SMOWNLOAD_VERSION="${PROJECT_VERSION}")
target_link_libraries(smownload_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2)
if(NOT WIN32)
  target_link_libraries(smownload_core PUBLIC Qt6::DBus)
else()
  # The native folder picker needs COM and the shell.
  target_link_libraries(smownload_core PUBLIC ole32 shell32 uuid)
endif()
if(MSVC)
  target_compile_options(smownload_core PUBLIC /W4 /utf-8)
else()
  target_compile_options(smownload_core PUBLIC -Wall -Wextra)
endif()

add_executable(smownload src/main.cpp src/resources.qrc)
target_link_libraries(smownload PRIVATE smownload_core)
# A GUI subsystem binary: no console window flashes when it opens on Windows.
set_target_properties(smownload PROPERTIES WIN32_EXECUTABLE TRUE)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(smownload_tests tests/smownload_tests.cpp src/resources.qrc)
target_link_libraries(smownload_tests PRIVATE smownload_core Qt6::Test)
if(WIN32)
  # The GUI subsystem can hide QTest's standard output on Windows runners.
  add_test(NAME smownload_tests COMMAND smownload_tests -o smownload-tests.txt,txt -o -,txt -v1)
else()
  add_test(NAME smownload_tests COMMAND smownload_tests)
endif()
set_tests_properties(smownload_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS smownload RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/smownload.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/smownload.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/smownload)
