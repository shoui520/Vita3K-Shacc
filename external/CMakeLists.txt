function(require_populated_submodule path)
	file(GLOB entries "${CMAKE_CURRENT_SOURCE_DIR}/${path}/*")
	if(NOT entries)
		message(FATAL_ERROR
			"Required submodule external/${path} is empty. "
			"Run: git submodule update --init --recursive")
	endif()
endfunction()

foreach(submodule
		boost capstone dirent dlmalloc dynarmic fmt libfat16 printf sdl
		spdlog substitute vita-toolchain)
	require_populated_submodule("${submodule}")
endforeach()

set(CMAKE_FOLDER externals)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build static appliance dependencies" FORCE)

set(CAPSTONE_ARCHITECTURE_DEFAULT OFF CACHE BOOL "" FORCE)
set(CAPSTONE_ARM_SUPPORT ON CACHE BOOL "" FORCE)
add_subdirectory(capstone EXCLUDE_FROM_ALL)

add_library(dirent INTERFACE)
if(MSVC)
	target_include_directories(dirent INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/dirent/include")
endif()

add_library(printf INTERFACE)
target_include_directories(printf INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/printf")

set(FMT_INSTALL ON CACHE BOOL "" FORCE)
add_subdirectory(fmt)

set(SPDLOG_WCHAR_FILENAMES ON CACHE BOOL "" FORCE)
set(SPDLOG_NO_THREAD_ID ON CACHE BOOL "" FORCE)
set(SPDLOG_FMT_EXTERNAL ON CACHE BOOL "" FORCE)
add_subdirectory(spdlog EXCLUDE_FROM_ALL)
add_subdirectory(substitute EXCLUDE_FROM_ALL)

add_subdirectory(libfat16)

add_library(miniz STATIC miniz/miniz.c miniz/miniz.h)
target_include_directories(miniz PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/miniz")

add_subdirectory(sdl)
if(APPLE)
	# SDL excludes its dummy tray on macOS even with video disabled.
	target_sources(SDL3-static PRIVATE sdl/src/tray/cocoa/SDL_tray.m)
endif()

set(DYNARMIC_TESTS OFF CACHE BOOL "" FORCE)
set(DYNARMIC_NO_BUNDLED_FMT ON CACHE BOOL "" FORCE)
set(DYNARMIC_FRONTENDS "A32" CACHE STRING "" FORCE)
add_subdirectory(dynarmic)

add_library(vita-toolchain INTERFACE)
target_include_directories(vita-toolchain INTERFACE
	"${CMAKE_CURRENT_SOURCE_DIR}/vita-toolchain/src")

add_library(dlmalloc STATIC "${CMAKE_CURRENT_SOURCE_DIR}/dlmalloc/dlmalloc.cc")
target_include_directories(dlmalloc PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/dlmalloc")
target_compile_definitions(dlmalloc PUBLIC ONLY_MSPACES=1 USE_LOCK=0)

find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
add_library(crypto INTERFACE)
target_link_libraries(crypto INTERFACE OpenSSL::Crypto)
