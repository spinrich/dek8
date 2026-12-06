cmake_minimum_required(VERSION 3.13)
project(dek8 CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(DEK8_DEVICE "Build for the TrimUI Brick Pro (fullscreen, 30 fps UI, larger audio buffer)" OFF)

find_package(SDL2 REQUIRED)

add_executable(dek8
  src/main.cpp
  src/synth.cpp
  src/params.cpp
  src/presets.cpp
  src/midi.cpp
  src/ui/gfx.cpp
  src/ui/ui.cpp
  src/ui/ui_draw.cpp
)

if(TARGET SDL2::SDL2)
  target_link_libraries(dek8 PRIVATE SDL2::SDL2)
else()
  # older sdl2-config.cmake (e.g. Debian bullseye) only sets variables
  string(STRIP "${SDL2_LIBRARIES}" SDL2_LIBRARIES)
  target_include_directories(dek8 PRIVATE ${SDL2_INCLUDE_DIRS})
  target_link_libraries(dek8 PRIVATE ${SDL2_LIBRARIES})
endif()

find_package(Threads REQUIRED)
target_link_libraries(dek8 PRIVATE Threads::Threads)
if(WIN32)
  target_link_libraries(dek8 PRIVATE winmm)   # MIDI input for desktop testing
endif()

if(MSVC)
  target_compile_options(dek8 PRIVATE /O2 /fp:fast)
else()
  target_compile_options(dek8 PRIVATE -O2 -ffast-math -Wall -Wno-unused-parameter)
endif()

if(DEK8_DEVICE)
  target_compile_definitions(dek8 PRIVATE DEKA_DEVICE=1)
  target_compile_options(dek8 PRIVATE -mcpu=cortex-a53)
  # the device's libstdc++ may be older than the toolchain's
  target_link_options(dek8 PRIVATE -static-libstdc++ -static-libgcc)
endif()

# Offline engine test: renders every factory preset to WAV (no audio device needed)
add_executable(render_test tools/render_test.cpp src/synth.cpp src/params.cpp src/presets.cpp)
if(NOT MSVC)
  target_compile_options(render_test PRIVATE -O2 -ffast-math)
endif()
set_target_properties(render_test PROPERTIES EXCLUDE_FROM_ALL ON)

if(MINGW)
  # fully static C++ runtime and pthreads so only SDL2.dll is needed next to the exe
  target_link_options(dek8 PRIVATE -static-libstdc++ -static-libgcc
    -Wl,-Bstatic,--whole-archive -lwinpthread -Wl,--no-whole-archive,-Bdynamic)
  get_filename_component(MINGW_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
  add_custom_command(TARGET dek8 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${MINGW_BIN}/SDL2.dll" "$<TARGET_FILE_DIR:dek8>")
endif()
