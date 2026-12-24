# Host build without PlatformIO: unit tests + simulator.
#   cmake -B build && cmake --build build -j && ctest --test-dir build
#   build/sim --shots ../docs/screenshots
# Add -DSS_SDL=ON for the interactive window (needs libsdl2-dev).
cmake_minimum_required(VERSION 3.16)
project(signalscout_host C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_C_STANDARD 99)
option(SS_SDL "Interactive SDL window" OFF)
include(FetchContent)
if(NOT UNITY_DIR)
  FetchContent_Declare(unity_src GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git GIT_TAG v2.6.0 GIT_SHALLOW ON)
  FetchContent_Populate(unity_src)
  set(UNITY_DIR ${unity_src_SOURCE_DIR})
endif()

file(GLOB CORE CONFIGURE_DEPENDS lib/ss_core/*.cpp lib/ss_services/*.cpp lib/ss_gfx/*.cpp lib/ss_os/*.cpp)
add_library(ss STATIC ${CORE})
target_include_directories(ss PUBLIC lib/ss_core lib/ss_services lib/ss_gfx lib/ss_os lib/ss_mock include)
target_compile_options(ss PRIVATE -Wall -Wextra -Wno-format-truncation)

add_executable(test_core test/test_core/test_main.cpp ${UNITY_DIR}/src/unity.c)
target_include_directories(test_core PRIVATE ${UNITY_DIR}/src)
target_compile_definitions(test_core PRIVATE UNITY_INCLUDE_DOUBLE)
target_link_libraries(test_core ss)
enable_testing()
add_test(NAME core COMMAND test_core WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(sim src/sim/main.cpp)
target_compile_options(sim PRIVATE -Wall -Wextra -Wno-format-truncation)
target_link_libraries(sim ss m)
if(SS_SDL)
  find_package(SDL2 REQUIRED)
  target_compile_definitions(sim PRIVATE SS_SDL)
  target_link_libraries(sim SDL2::SDL2)
endif()
