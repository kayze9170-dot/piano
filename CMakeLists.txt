cmake_minimum_required(VERSION 3.21)
project(piano LANGUAGES CXX)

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
file(GLOB piano_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM piano_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(piano_core STATIC ${piano_sources})
target_include_directories(piano_core PUBLIC src)
target_link_libraries(piano_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia Qt6::Concurrent)
if(MSVC)
  target_compile_options(piano_core PUBLIC /W4 /utf-8)
else()
  target_compile_options(piano_core PUBLIC -Wall -Wextra)
endif()

add_library(piano_resources OBJECT src/resources.qrc)
target_link_libraries(piano_resources PRIVATE Qt6::Core)
add_executable(piano src/main.cpp $<TARGET_OBJECTS:piano_resources>)
target_link_libraries(piano PRIVATE piano_core)
if(WIN32)
  set_target_properties(piano PROPERTIES WIN32_EXECUTABLE TRUE OUTPUT_NAME Piano)
  target_sources(piano PRIVATE share/piano.rc)
endif()

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(piano_tests tests/piano_tests.cpp $<TARGET_OBJECTS:piano_resources>)
target_link_libraries(piano_tests PRIVATE piano_core Qt6::Test)
add_test(NAME piano_tests COMMAND piano_tests)
set_tests_properties(piano_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS piano RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/piano.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/piano.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/piano)
