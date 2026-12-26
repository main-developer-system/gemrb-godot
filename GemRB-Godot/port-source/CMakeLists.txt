# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.20)
# std::format needs macOS 13.3; without this the engine only runs on the version it was compiled on
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3" CACHE STRING "oldest macOS")
project(gemrb_godot LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
	# optimized, with debug info so crash stacks name their functions and lines (atos)
	set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

find_package(ZLIB REQUIRED)
find_library(ICONV_LIB iconv)

# Engine core: plain C++, no Godot dependency, so it can be unit-tested headless.
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS src/core/*.cpp src/core/script/*.cpp src/core/guiscripts/*.cpp src/core/bik/*.cpp)
add_library(iecore STATIC ${CORE_SOURCES})
target_include_directories(iecore PUBLIC src/core)
target_link_libraries(iecore PUBLIC ZLIB::ZLIB ${ICONV_LIB})
target_compile_options(iecore PRIVATE -Wall -Wextra)

add_executable(resource_tests tests/resource_tests.cpp)
target_link_libraries(resource_tests PRIVATE iecore)

# Godot extension.
option(GEMRB_BUILD_EXTENSION "Build the Godot GDExtension" ON)
if(GEMRB_BUILD_EXTENSION)
	set(GODOTCPP_API_VERSION "4.7" CACHE STRING "" FORCE)
	add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../thirdparty/godot-cpp ${CMAKE_BINARY_DIR}/godot-cpp)
	file(GLOB EXT_SOURCES CONFIGURE_DEPENDS src/godot/*.cpp)
	set(GEMRB_GODOT_BIN ${CMAKE_CURRENT_SOURCE_DIR}/../godot/bin CACHE PATH "where the extension is written (another place keeps the playable copy as it is)")
	add_library(gemrb SHARED ${EXT_SOURCES})
	target_link_libraries(gemrb PRIVATE iecore godot::cpp)
	set_target_properties(gemrb PROPERTIES
		PREFIX "lib"
		OUTPUT_NAME "gemrb"
		LIBRARY_OUTPUT_DIRECTORY ${GEMRB_GODOT_BIN})
endif()

add_executable(image_tests tests/image_tests.cpp)
target_link_libraries(image_tests PRIVATE iecore)

add_executable(wed_tests tests/wed_tests.cpp)
target_link_libraries(wed_tests PRIVATE iecore)

add_executable(anim_tests tests/anim_tests.cpp)
target_link_libraries(anim_tests PRIVATE iecore)

add_executable(cre_tests tests/cre_tests.cpp)
target_link_libraries(cre_tests PRIVATE iecore)

add_executable(path_tests tests/path_tests.cpp)
target_link_libraries(path_tests PRIVATE iecore)
add_executable(are_tests tests/are_tests.cpp)
target_link_libraries(are_tests PRIVATE iecore)
add_executable(script_tests tests/script_tests.cpp)
target_link_libraries(script_tests PRIVATE iecore)
add_executable(sound_tests tests/sound_tests.cpp)
target_link_libraries(sound_tests PRIVATE iecore)
add_executable(matching_tests tests/matching_tests.cpp)
target_link_libraries(matching_tests PRIVATE iecore)
add_executable(movie_tests tests/movie_tests.cpp)
target_link_libraries(movie_tests PRIVATE iecore)
add_executable(bik_tests tests/bik_tests.cpp)
target_link_libraries(bik_tests PRIVATE iecore)
