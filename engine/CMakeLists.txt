# Blobby Volley Enhanced engine.
#
# Upstream: https://github.com/danielknobe/blobbyvolley2 (GPL-2.0), commit in
# UPSTREAM_COMMIT, plus the changes listed in PATCHES.md.
#
# Android (ANDROID set, the Gradle app in android/): libblobby.so, with SDL2
# and PhysFS built from their sources in third_party/ (fetched by
# tools/build/fetch_deps.ps1) for every ABI. Build: tools/build/build_android.ps1
#
# Desktop: blobby and blobby-server against SDL2 and PhysFS from vcpkg
# (Windows, tools/build/build_windows.ps1) or the system (Linux,
# tools/build/build_linux.sh).

cmake_minimum_required(VERSION 3.11)
project(blobby VERSION 1.1.1 LANGUAGES C CXX)

if(POLICY CMP0167)
	cmake_policy(SET CMP0167 OLD)   # FindBoost.cmake
endif()

set(THIRD_PARTY ${CMAKE_CURRENT_SOURCE_DIR}/third_party)

if(ANDROID)
	# --- SDL2 2.28.3: shared, SDLActivity loads libSDL2.so --------------------
	set(SDL_SHARED ON CACHE BOOL "" FORCE)
	set(SDL_STATIC OFF CACHE BOOL "" FORCE)
	set(SDL_TEST OFF CACHE BOOL "" FORCE)
	add_subdirectory(${THIRD_PARTY}/SDL2-src ${CMAKE_BINARY_DIR}/SDL2 EXCLUDE_FROM_ALL)
	if(NOT TARGET SDL2::SDL2main)
		add_library(SDL2::SDL2main INTERFACE IMPORTED)
	endif()

	# --- PhysFS 3.2.0: static, inside libblobby.so ----------------------------
	set(PHYSFS_BUILD_SHARED OFF CACHE BOOL "" FORCE)
	set(PHYSFS_BUILD_STATIC ON CACHE BOOL "" FORCE)
	set(PHYSFS_BUILD_TEST OFF CACHE BOOL "" FORCE)
	set(PHYSFS_BUILD_DOCS OFF CACHE BOOL "" FORCE)
	# SDL has "uninstall" and "dist" targets too
	set(PHYSFS_TARGETNAME_UNINSTALL "physfs-uninstall" CACHE STRING "" FORCE)
	set(PHYSFS_TARGETNAME_DIST "physfs-dist" CACHE STRING "" FORCE)
	add_subdirectory(${THIRD_PARTY}/physfs-src ${CMAKE_BINARY_DIR}/physfs EXCLUDE_FROM_ALL)
	add_library(PhysFS::PhysFS ALIAS physfs-static)
else()
	# --- desktop: the system SDL2 (its CMake package, libsdl2-dev) ----------
	find_package(SDL2 REQUIRED)
	if(NOT TARGET SDL2::SDL2main)
		add_library(SDL2::SDL2main INTERFACE IMPORTED)   # not needed on Linux
	endif()

	# --- desktop: the system PhysFS (libphysfs-dev: header and library) -----
	find_path(PHYSFS_INCLUDE_DIR physfs.h REQUIRED)
	find_library(PHYSFS_LIBRARY NAMES physfs REQUIRED)
	add_library(PhysFS::PhysFS UNKNOWN IMPORTED)
	set_target_properties(PhysFS::PhysFS PROPERTIES
		IMPORTED_LOCATION ${PHYSFS_LIBRARY}
		INTERFACE_INCLUDE_DIRECTORIES ${PHYSFS_INCLUDE_DIR})
endif()

# --- Boost (header only) -----------------------------------------------------
set(Boost_INCLUDE_DIR ${THIRD_PARTY}/boost CACHE PATH "" FORCE)
set(Boost_NO_SYSTEM_PATHS ON)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE BOTH)

add_subdirectory(deps/lua)
add_subdirectory(deps/tinyxml)
add_subdirectory(src)
