include_directories(
	${Boost_INCLUDE_DIRS}
	${CMAKE_CURRENT_SOURCE_DIR}/config/include)

if(NOT MSVC)
	add_compile_options(-Wformat -Werror=format-security)
endif()

add_subdirectory(util)
add_subdirectory(mem)
add_subdirectory(rtc)
add_subdirectory(io)
add_subdirectory(nids)
add_subdirectory(cpu)
add_subdirectory(kernel)
add_subdirectory(emuenv)
add_subdirectory(module)
add_subdirectory(modules)
add_subdirectory(packages)

add_executable(vita3k-shacc
	${CMAKE_SOURCE_DIR}/tools/shacc-host/main.cpp
	${CMAKE_SOURCE_DIR}/tools/shacc-host/protocol.h
	${CMAKE_SOURCE_DIR}/tools/shacc-host/runtime.cpp
	${CMAKE_SOURCE_DIR}/tools/shacc-host/runtime.h)

target_include_directories(vita3k-shacc PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}
	${CMAKE_SOURCE_DIR}/tools/shacc-host)
target_link_libraries(vita3k-shacc PRIVATE
	emuenv io kernel mem miniz module modules packages util)

if(WIN32)
	target_sources(vita3k-shacc PRIVATE util/src/vc_runtime_checker.cpp)
endif()

set_target_properties(vita3k-shacc PROPERTIES
	ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
	LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
	RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

include(GNUInstallDirs)
install(TARGETS vita3k-shacc RUNTIME
	COMPONENT Vita3KShacc
	PERMISSIONS
		OWNER_EXECUTE OWNER_WRITE OWNER_READ
		GROUP_EXECUTE GROUP_READ
		WORLD_EXECUTE WORLD_READ)
