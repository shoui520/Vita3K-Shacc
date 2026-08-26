add_library(packages STATIC
	src/exfat.cpp
	src/pup.cpp
	src/sce_utils.cpp
	src/sfo.cpp
	include/packages/exfat.h
	include/packages/license.h
	include/packages/functions.h
	include/packages/sce_types.h
	include/packages/sfo.h)
target_include_directories(packages PUBLIC include)
target_link_libraries(packages PUBLIC emuenv util)
target_link_libraries(packages PRIVATE crypto FAT16 io miniz vita-toolchain)
