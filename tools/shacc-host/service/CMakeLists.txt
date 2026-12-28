cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    if(DEFINED ENV{VITASDK})
        set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "Vita toolchain")
    else()
        message(FATAL_ERROR "Set VITASDK before configuring the guest compiler service")
    endif()
endif()

project(vita3k-shacc-service C)
include("${VITASDK}/share/vita.cmake" REQUIRED)

set(SHACC_SERVICE_STACK_BYTES 0 CACHE STRING "Main stack override; zero keeps the SDK default")
set(SHACC_SERVICE_PRIVATE_ARENA_BYTES 0 CACHE STRING "Fixed Shacc mspace backing; zero keeps newlib allocation")
foreach(setting SHACC_SERVICE_STACK_BYTES SHACC_SERVICE_PRIVATE_ARENA_BYTES)
    if(NOT "${${setting}}" MATCHES "^[0-9]+$")
        message(FATAL_ERROR "${setting} must be an unsigned byte count")
    endif()
endforeach()
if(SHACC_SERVICE_PRIVATE_ARENA_BYTES GREATER 0)
    math(EXPR arena_remainder "${SHACC_SERVICE_PRIVATE_ARENA_BYTES} % 1048576")
    if(SHACC_SERVICE_PRIVATE_ARENA_BYTES LESS 1048576 OR
       SHACC_SERVICE_PRIVATE_ARENA_BYTES GREATER 134217728 OR arena_remainder)
        message(FATAL_ERROR "Private PHYCONT arena must be MiB-aligned and between 1 MiB and 128 MiB")
    endif()
endif()

add_executable(vita3k-shacc-service main.c)
target_compile_definitions(vita3k-shacc-service PRIVATE
    SHACC_SERVICE_STACK_BYTES=${SHACC_SERVICE_STACK_BYTES}
    SHACC_SERVICE_PRIVATE_ARENA_BYTES=${SHACC_SERVICE_PRIVATE_ARENA_BYTES})
target_compile_features(vita3k-shacc-service PRIVATE c_std_11)
target_compile_options(vita3k-shacc-service PRIVATE -O2 -Wall -Wextra -Werror)
target_include_directories(vita3k-shacc-service PRIVATE ..)
target_link_libraries(vita3k-shacc-service PRIVATE
    SceShaccCgExt
    SceShaccCg_stub
    SceLibKernel_stub
    SceIofilemgr_stub
    taihen_stub)

vita_create_self(eboot.bin vita3k-shacc-service UNSAFE)
set(VITA_MKSFOEX_FLAGS "-d ATTRIBUTE2=12")
vita_create_vpk(vita3k-shacc-service.vpk V3KSHACC1 eboot.bin
    VERSION 01.00
    NAME "Vita3K Shacc Service")
