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

add_executable(vita3k-shacc-service main.c)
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
