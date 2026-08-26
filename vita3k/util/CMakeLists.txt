add_library(
	util
	STATIC
	src/arm.cpp
	src/fs_utils.cpp
	src/instrset_detect.cpp
	src/logging.cpp
	src/string_utils.cpp
)

# vc_runtime_checker.cpp is directly added from the main CMakeList (for some reason adding it here doesn't work)

target_include_directories(util PUBLIC include)
target_link_libraries(util PUBLIC ${Boost_LIBRARIES} fmt spdlog)
target_link_libraries(util PRIVATE SDL3::SDL3)
