cmake_minimum_required(VERSION 3.22)

if(POLICY CMP0144)
	cmake_policy(SET CMP0144 NEW)
endif()

project(Vita3KShacc LANGUAGES C CXX)

if(NOT (WIN32 OR APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux"))
	message(FATAL_ERROR "Vita3K-Shacc supports Linux, Windows, and macOS hosts only")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_OSX_DEPLOYMENT_TARGET 13.3)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(APPLE)
	# SDL uses Objective-C sources on macOS even in a headless build.
	enable_language(OBJC)
endif()

include(ProcessorCount)
ProcessorCount(CPU_COUNT)
include("external/dynarmic/CMakeModules/DetectArchitecture.cmake")

set(SDL_UNIX_CONSOLE_BUILD ON CACHE BOOL "Build SDL without a GUI entry point" FORCE)
foreach(subsystem AUDIO VIDEO GPU RENDER CAMERA JOYSTICK HAPTIC HIDAPI POWER SENSOR DIALOG)
	set(SDL_${subsystem} OFF CACHE BOOL "Unused by the Shacc appliance" FORCE)
endforeach()

if(MSVC)
	add_compile_definitions(
		_SILENCE_ALL_CXX17_DEPRECATION_WARNINGS
		_CRT_SECURE_NO_WARNINGS
		NOMINMAX)
	add_link_options(/OPT:REF /OPT:ICF)
	string(REPLACE "/Zi" "/Z7" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
	string(REPLACE "/Zi" "/Z7" CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")
	string(REPLACE "/Zi" "/Z7" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
	string(REPLACE "/Zi" "/Z7" CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE}")
elseif(APPLE)
	add_compile_options(-ffunction-sections -fdata-sections)
	add_link_options(-Wl,-dead_strip)
else()
	add_compile_options(-ffunction-sections -fdata-sections)
	add_link_options(-Wl,--gc-sections -Wl,--as-needed)
endif()

if(CMAKE_HOST_WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
	string(APPEND CMAKE_C_FLAGS " -Xclang -fno-pch-timestamp")
	string(APPEND CMAKE_CXX_FLAGS " -Xclang -fno-pch-timestamp")
endif()

if(CMAKE_GENERATOR MATCHES "Visual Studio")
	string(APPEND CMAKE_C_FLAGS " /MP")
	string(APPEND CMAKE_CXX_FLAGS " /MP")
endif()

if("${CMAKE_CXX_COMPILER_LAUNCHER}" STREQUAL "")
	find_program(CCACHE_PROGRAM ccache)
	if(CCACHE_PROGRAM)
		set(CMAKE_C_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
		set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
	endif()
endif()

option(VITA3K_SHACC_LTO "Enable link-time optimization in release builds" ON)
if(VITA3K_SHACC_LTO)
	include(CheckIPOSupported)
	check_ipo_supported(RESULT IPO_SUPPORTED OUTPUT IPO_ERROR)
	if(IPO_SUPPORTED)
		set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
	else()
		message(STATUS "IPO/LTO is unavailable: ${IPO_ERROR}")
	endif()
endif()

include(cmake/Boost.cmake)

add_subdirectory(external)
add_subdirectory(vita3k)
