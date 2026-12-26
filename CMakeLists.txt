cmake_minimum_required(VERSION 3.21)
project(keyfable LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 Multimedia Concurrent Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB keyfable_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM keyfable_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(keyfable_core STATIC ${keyfable_sources})
target_include_directories(keyfable_core PUBLIC src)
target_link_libraries(keyfable_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia Qt6::Concurrent)
if(MSVC)
  target_compile_options(keyfable_core PUBLIC /W4 /utf-8)
else()
  target_compile_options(keyfable_core PUBLIC -Wall -Wextra)
endif()

add_library(keyfable_resources OBJECT src/resources.qrc)
target_link_libraries(keyfable_resources PRIVATE Qt6::Core)
add_executable(keyfable src/main.cpp $<TARGET_OBJECTS:keyfable_resources>)
target_link_libraries(keyfable PRIVATE keyfable_core)
if(WIN32)
  set_target_properties(keyfable PROPERTIES WIN32_EXECUTABLE TRUE OUTPUT_NAME Keyfable)
  target_sources(keyfable PRIVATE share/keyfable.rc)
endif()

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(keyfable_tests tests/piano_tests.cpp $<TARGET_OBJECTS:keyfable_resources>)
target_link_libraries(keyfable_tests PRIVATE keyfable_core Qt6::Test)
add_test(NAME keyfable_tests COMMAND keyfable_tests)
set_tests_properties(keyfable_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS keyfable RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/keyfable.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/keyfable.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/keyfable)
