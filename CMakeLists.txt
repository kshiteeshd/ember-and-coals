cmake_minimum_required(VERSION 3.24)
project(EmberAndCoals VERSION 0.3.2 LANGUAGES C CXX)   # the game: Ember & Coals

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---- raylib (windowing, GL context, input, audio). Pinned release, fetched once into build/_deps.
include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)   # raylib's older CMake files under CMake 4
FetchContent_Declare(raylib
  GIT_REPOSITORY https://github.com/raysan5/raylib.git
  GIT_TAG 5.5
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(raylib)

# ---- Game
file(GLOB_RECURSE EW_SOURCES CONFIGURE_DEPENDS src/*.cpp)
add_executable(emberward ${EW_SOURCES})
target_include_directories(emberward PRIVATE src)
set_target_properties(emberward PROPERTIES OUTPUT_NAME "E&C")   # the built game is E&C.exe
target_link_libraries(emberward PRIVATE raylib)
target_compile_options(emberward PRIVATE -Wall -Wextra -Wno-missing-field-initializers -Wno-unused-parameter)
target_compile_definitions(emberward PRIVATE EW_SOURCE_DIR="${CMAKE_SOURCE_DIR}" EW_VERSION="${PROJECT_VERSION}"
  $<$<CONFIG:Debug>:EW_DEBUG=1>)

if (WIN32)
  # Version info in the .exe (Properties > Details): the name and the version from project()
  enable_language(RC)
  configure_file(src/res/version.rc.in ${CMAKE_BINARY_DIR}/version.rc @ONLY)
  target_sources(emberward PRIVATE ${CMAKE_BINARY_DIR}/version.rc)
  # Single self-contained .exe: no MinGW runtime DLLs next to it; no console window in Release.
  target_link_options(emberward PRIVATE -static -static-libgcc -static-libstdc++)
  set_target_properties(emberward PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>)
endif()
