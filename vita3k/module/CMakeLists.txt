add_library(
	module
	STATIC
	src/load_module.cpp
	src/write_return_value.cpp
)

target_include_directories(module PUBLIC include)
target_link_libraries(module PUBLIC cpu emuenv kernel util)
