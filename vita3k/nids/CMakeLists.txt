add_library(
	nids
	STATIC
	include/nids/functions.h
	src/nids.cpp
)

target_include_directories(nids PUBLIC include)
target_include_directories(nids PRIVATE ${CMAKE_SOURCE_DIR}/tools/shacc-host)
