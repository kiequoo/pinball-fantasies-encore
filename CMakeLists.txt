cmake_minimum_required(VERSION 3.24)
project(PinballMirageAnthology VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

# Windows: Microsoft's C++ runtime is built into each program, so that nothing has to be
# installed beside it (a fresh Windows has no Visual C++ redistributable).
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Only what checks recorded games, with no window, sound or graphics, so nothing but a C++
# compiler and CMake is needed: the server's verifier builds this way.
option(ENCORE_TOOLS_ONLY "Build only the core, the command-line tools and the tests" OFF)

if(NOT ENCORE_TOOLS_ONLY)
# SDL comes from the system (Homebrew, a distribution's package, the Windows development
# files). On macOS it can instead be the official universal framework, which is what a build
# for both Apple Silicon and Intel needs: -DENCORE_SDL3_FRAMEWORK=<path to SDL3.framework>.
set(ENCORE_SDL3_FRAMEWORK "" CACHE PATH "SDL3.framework to build against instead of the system's SDL3")
if(ENCORE_SDL3_FRAMEWORK)
  get_filename_component(_sdl3_dir "${ENCORE_SDL3_FRAMEWORK}" DIRECTORY)
  add_library(encore_sdl3 INTERFACE)
  target_include_directories(encore_sdl3 INTERFACE "${ENCORE_SDL3_FRAMEWORK}/Headers")
  target_compile_options(encore_sdl3 INTERFACE "-F${_sdl3_dir}")
  target_link_options(encore_sdl3 INTERFACE "-F${_sdl3_dir}" "-framework" "SDL3"
                      "-Wl,-rpath,@executable_path/../Frameworks")
  add_library(SDL3::SDL3 ALIAS encore_sdl3)
else()
  find_package(SDL3 REQUIRED CONFIG)
endif()
# libGL.so.1 rather than libOpenGL.so.0: every Linux with working graphics has the first,
# while the second comes with libglvnd, which older systems do not have at all.
set(OpenGL_GL_PREFERENCE LEGACY)
find_package(OpenGL REQUIRED)
endif()

# ---------------------------------------------------------------------------
# encore_core: everything that does not touch SDL or OpenGL. Unit-testable.
# ---------------------------------------------------------------------------
add_library(encore_core STATIC
  src/core/Log.cpp
  src/core/File.cpp
  src/core/DataMove.cpp
  src/core/Png.cpp
  src/core/Inflate.cpp
  src/core/Zip.cpp
  src/core/CdImage.cpp
  src/data/IffImage.cpp
  src/data/GameFiles.cpp
  src/data/Library.cpp
  src/data/PmaxLibrary.cpp
  src/core/Sha256.cpp
  src/core/PadMap.cpp
  src/game/PauseMenu.cpp
  src/core/Rumble.cpp
  src/data/GameVersion.cpp
  src/data/Releases.cpp
  src/data/Scanner.cpp
  src/game/Import.cpp
  src/game/FileBrowser.cpp
  src/game/Config.cpp
  src/game/ScoreList.cpp
  src/gfx/Framebuffer.cpp
  src/gfx/Letters.cpp
  src/game/Menu.cpp
  src/game/DisplaySetting.cpp
  src/gfx/Palette.cpp
)
target_include_directories(encore_core PUBLIC src)
if(MSVC)
  target_compile_options(encore_core PUBLIC /W4 /permissive- /utf-8 /EHsc)
  target_compile_definitions(encore_core PUBLIC _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
  target_compile_options(encore_core PUBLIC -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)
endif()

if(NOT ENCORE_TOOLS_ONLY)
# ---------------------------------------------------------------------------
# Executable: SDL3 window, OpenGL renderer, audio device, game loop.
# ---------------------------------------------------------------------------
add_executable(pinball-mirage-anthology WIN32 MACOSX_BUNDLE
  src/main.cpp
  src/game/IllusionsPlayer.cpp
  src/game/IllusionsStart.cpp
  src/game/IllusionsGame.cpp
  tools/oracle/Cpu32.cpp
  tools/oracle/Cpu.cpp
  tools/oracle/Vga.cpp
  src/platform/Window.cpp
  src/platform/DataLocator.cpp
  src/platform/AudioDevice.cpp
  src/platform/ImageFile.cpp
  src/platform/Http.cpp
  src/platform/SystemKeys.cpp
  src/platform/Gamepad.cpp
  src/game/Art.cpp
  src/game/Release.cpp
  src/game/Online.cpp
  src/gfx/Gl.cpp
  src/gfx/Renderer.cpp
  src/gfx/ShaderProgram.cpp
  src/game/App.cpp
)
# Pictures are decoded by this project's own PNG reader, and every OpenGL function past 1.1
# is fetched from the driver, so nothing here is platform-specific but the library names.
# Windows carries its icon as a compiled-in resource, not a file beside the program. The .ico
# is made once by tools/mkico.py and committed, so no image tooling has to be on the runner.
# On macOS, a few lines that have to speak to AppKit itself, in Objective-C++.
if(APPLE)
  enable_language(OBJCXX)
  target_sources(pinball-mirage-anthology PRIVATE src/platform/MacMenu.mm src/platform/MacPointer.mm)
  set_source_files_properties(src/platform/MacMenu.mm src/platform/MacPointer.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
  target_link_libraries(pinball-mirage-anthology PRIVATE "-framework AppKit")
endif()
if(WIN32)
  enable_language(RC)
  target_sources(pinball-mirage-anthology PRIVATE packaging/windows/pinball.rc packaging/windows/utf8.manifest)
  # the resource compiler does not say what the .rc pulls in
  set_source_files_properties(packaging/windows/pinball.rc PROPERTIES OBJECT_DEPENDS
    "${CMAKE_SOURCE_DIR}/packaging/windows/pinball.ico")
endif()
target_include_directories(pinball-mirage-anthology PRIVATE tools/oracle)
target_link_libraries(pinball-mirage-anthology PRIVATE encore_engine encore_core SDL3::SDL3 OpenGL::GL)
# Fetching a set of pictures uses what the platform already has, so there is nothing to
# install: libcurl ships with macOS and every Linux, WinHTTP is part of Windows.
if(WIN32)
  target_link_libraries(pinball-mirage-anthology PRIVATE winhttp)
else()
  target_link_libraries(pinball-mirage-anthology PRIVATE ${CMAKE_DL_LIBS})
endif()
# The release this build is, as 1.2.3: the release builds give it from the release's tag. Any
# other build is of no release, and never asks whether there is a newer one.
set(ENCORE_VERSION "" CACHE STRING "the release this build is, as 1.2.3 (given by the release builds)")
if(ENCORE_VERSION)
  set(ENCORE_BUNDLE_VERSION "${ENCORE_VERSION}")
else()
  set(ENCORE_BUNDLE_VERSION "${PROJECT_VERSION}")
endif()
target_compile_definitions(pinball-mirage-anthology PRIVATE GL_SILENCE_DEPRECATION=1 ENCORE_VERSION="${ENCORE_VERSION}")
set_target_properties(pinball-mirage-anthology PROPERTIES OUTPUT_NAME "Pinball Mirage Anthology")

if(APPLE)
  set_target_properties(pinball-mirage-anthology PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "Pinball Mirage Anthology"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.encore.pinball-mirage-anthology"
    MACOSX_BUNDLE_BUNDLE_VERSION "${ENCORE_BUNDLE_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${ENCORE_BUNDLE_VERSION}"
    MACOSX_BUNDLE_ICON_FILE "icon"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in")

  # The application's icon, built from the one picture into the sizes the Finder asks for.
  set(ICON_SET "${CMAKE_BINARY_DIR}/icon.iconset")
  set(ICON_FILE "${CMAKE_BINARY_DIR}/icon.icns")
  add_custom_command(OUTPUT "${ICON_FILE}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${ICON_SET}"
    COMMAND sips -z 16 16     "${CMAKE_SOURCE_DIR}/assets/app/icon.png" --out "${ICON_SET}/icon_16x16.png" > /dev/null
    COMMAND sips -z 32 32     "${CMAKE_SOURCE_DIR}/assets/app/icon.png" --out "${ICON_SET}/icon_16x16@2x.png" > /dev/null
    COMMAND sips -z 32 32     "${CMAKE_SOURCE_DIR}/assets/app/icon.png" --out "${ICON_SET}/icon_32x32.png" > /dev/null
    COMMAND sips -z 64 64     "${CMAKE_SOURCE_DIR}/assets/app/icon.png" --out "${ICON_SET}/icon_32x32@2x.png" > /dev/null
    COMMAND sips -z 128 128   "${CMAKE_SOURCE_DIR}/assets/app/icon.png" --out "${ICON_SET}/icon_128x128.png" > /dev/null
    COMMAND sips -z 256 256   "${CMAKE_SOURCE_DIR}/assets/app/icon.png" --out "${ICON_SET}/icon_128x128@2x.png" > /dev/null
    COMMAND sips -z 256 256   "${CMAKE_SOURCE_DIR}/assets/app/icon.png" --out "${ICON_SET}/icon_256x256.png" > /dev/null
    COMMAND sips -z 512 512   "${CMAKE_SOURCE_DIR}/assets/app/icon.png" --out "${ICON_SET}/icon_256x256@2x.png" > /dev/null
    COMMAND sips -z 512 512   "${CMAKE_SOURCE_DIR}/assets/app/icon.png" --out "${ICON_SET}/icon_512x512.png" > /dev/null
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/assets/app/icon.png" "${ICON_SET}/icon_512x512@2x.png"
    COMMAND iconutil -c icns "${ICON_SET}" -o "${ICON_FILE}"
    DEPENDS "${CMAKE_SOURCE_DIR}/assets/app/icon.png"
    COMMENT "Building the application icon")
  add_custom_target(encore_icon DEPENDS "${ICON_FILE}")
  add_dependencies(pinball-mirage-anthology encore_icon)
endif()

# Shaders and the letters of the screens before the game (font.png) travel with the
# application: inside the bundle on macOS, beside the executable elsewhere. The HD pictures do
# not: the game fetches them from the server (src/game/Art.h), or reads them with --hd-dir.
# This runs on every build, not only when the executable is relinked, so editing a shader
# alone still reaches the application.
if(APPLE)
  set(ENCORE_RESOURCE_DIR "$<TARGET_BUNDLE_CONTENT_DIR:pinball-mirage-anthology>/Resources")
else()
  set(ENCORE_RESOURCE_DIR "$<TARGET_FILE_DIR:pinball-mirage-anthology>")
endif()

add_custom_target(encore_shaders ALL
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          "${CMAKE_SOURCE_DIR}/shaders" "${ENCORE_RESOURCE_DIR}/shaders"
  COMMAND ${CMAKE_COMMAND} -E copy
          "${CMAKE_SOURCE_DIR}/assets/hd/font.png" "${ENCORE_RESOURCE_DIR}/font.png"
  DEPENDS pinball-mirage-anthology
  COMMENT "Copying shaders and letters next to the application")

if(APPLE)
  add_custom_command(TARGET encore_shaders POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy "${ICON_FILE}" "${ENCORE_RESOURCE_DIR}/icon.icns")
endif()

endif()  # NOT ENCORE_TOOLS_ONLY

# ---------------------------------------------------------------------------
# Command-line tools (asset inspection, no SDL).
# ---------------------------------------------------------------------------


# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
enable_testing()
add_executable(encore-tests
  tests/main.cpp
  tests/test_core.cpp
  tests/test_import.cpp
  tests/test_browser.cpp
  tests/test_pad.cpp
  tests/test_pause_menu.cpp
  tests/test_menu.cpp
  tests/test_display.cpp
  tests/test_scorelist.cpp
  tests/test_cpu32.cpp
  tests/test_illusions_machine.cpp
  tests/test_illusions_game.cpp
  src/game/IllusionsGame.cpp
  src/game/IllusionsStart.cpp
  tools/oracle/IllusionsMachineStart.cpp
  tools/oracle/Cpu32.cpp
  tools/oracle/Cpu.cpp
  tools/oracle/Vga.cpp
)
target_include_directories(encore-tests PRIVATE tools/oracle)
target_compile_definitions(encore-tests PRIVATE ENCORE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(encore-tests PRIVATE encore_engine)
add_test(NAME unit COMMAND encore-tests)
# (as the game, so that its test of names in UTF-8 tests what the game does)
if(WIN32)
  target_sources(encore-tests PRIVATE packaging/windows/utf8.manifest)
endif()

add_executable(encore-play tools/play.cpp)
target_link_libraries(encore-play PRIVATE encore_engine)

# The engine (docs/own-engine.md).
file(GLOB ENCORE_ENGINE_SOURCES CONFIGURE_DEPENDS src/engine/audio/*.cpp src/engine/data/*.cpp src/engine/dreams/*.cpp src/engine/sim/*.cpp src/engine/game/*.cpp src/engine/illusions/*.cpp src/engine/table/*.cpp src/engine/view/*.cpp)
add_library(encore_engine STATIC ${ENCORE_ENGINE_SOURCES})
target_link_libraries(encore_engine PUBLIC encore_core)
file(GLOB ENCORE_ENGINE_TESTS CONFIGURE_DEPENDS tests/engine/*.cpp)
add_executable(encore-engine-tests tests/main.cpp ${ENCORE_ENGINE_TESTS})
target_include_directories(encore-engine-tests PRIVATE tests)
target_compile_definitions(encore-engine-tests PRIVATE ENCORE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(encore-engine-tests PRIVATE encore_engine)
add_test(NAME engine COMMAND encore-engine-tests)

# The referee: the game's own table programs, run in a small machine of ours (docs/own-engine.md).
add_executable(encore-oracle tools/oracle/main.cpp tools/oracle/Cpu.cpp tools/oracle/Vga.cpp tools/oracle/Machine.cpp)
target_link_libraries(encore-oracle PRIVATE encore_core)

add_executable(encore-oracle-dreams tools/oracle/dreams.cpp tools/oracle/Cpu.cpp)
target_include_directories(encore-oracle-dreams PRIVATE tools/oracle)
target_link_libraries(encore-oracle-dreams PRIVATE encore_engine)

add_executable(encore-extract tools/engine/extract.cpp)
target_link_libraries(encore-extract PRIVATE encore_engine)

add_executable(encore-music tools/music.cpp)
target_link_libraries(encore-music PRIVATE encore_engine)


add_executable(encore-oracle-illusions tools/oracle/illusions.cpp tools/oracle/Cpu32.cpp tools/oracle/Cpu.cpp tools/oracle/Vga.cpp)
target_include_directories(encore-oracle-illusions PRIVATE tools/oracle src)
target_link_libraries(encore-oracle-illusions PRIVATE encore_engine)

# Pinball Illusions run by the engine alone, from a snapshot of the machine (docs/illusions.md).
add_executable(encore-illusions-native tools/oracle/illusions-native.cpp tools/oracle/Cpu.cpp tools/oracle/Vga.cpp)
target_include_directories(encore-illusions-native PRIVATE tools/oracle src)
target_link_libraries(encore-illusions-native PRIVATE encore_engine)

add_executable(encore-illusions-start tools/oracle/illusions-start.cpp tools/oracle/Vga.cpp)
target_include_directories(encore-illusions-start PRIVATE tools/oracle src)
target_link_libraries(encore-illusions-start PRIVATE encore_engine)

# Pinball Illusions played in a window: the original's program run by the same machine (docs/illusions.md).
add_executable(encore-illusions-play tools/oracle/illusions-play.cpp src/game/IllusionsPlayer.cpp src/game/IllusionsStart.cpp tools/oracle/Cpu32.cpp tools/oracle/Cpu.cpp tools/oracle/Vga.cpp)
target_include_directories(encore-illusions-play PRIVATE tools/oracle src)
target_link_libraries(encore-illusions-play PRIVATE encore_engine SDL3::SDL3)

add_executable(encore-oracle-table tools/oracle/table.cpp tools/oracle/Cpu.cpp tools/oracle/Vga.cpp tools/oracle/Machine.cpp)
target_include_directories(encore-oracle-table PRIVATE tools/oracle)
target_link_libraries(encore-oracle-table PRIVATE encore_engine)
