set(SOURCE_LIST
	module_parent.cpp
	SceDriverUser/SceFios2User.cpp
	SceDriverUser/SceRtcUser.cpp
	SceIofilemgr/SceIofilemgr.cpp
	SceKernelModulemgr/SceModulemgr.cpp
	SceKernelThreadMgr/SceThreadmgr.cpp
	SceKernelThreadMgr/SceThreadmgrCoredumpTime.cpp
	SceKernelThreadMgr/SceThreadmgrForDriver.cpp
	SceLibKernel/SceLibKernel.cpp
	SceProcessmgr/SceProcessmgr.cpp
	SceProcessmgr/SceProcessmgrForDriver.cpp
	SceRtc/SceRtc.cpp
	SceSysmem/SceProcEventForDriver.cpp
	SceSysmem/SceSysmem.cpp
	SceSysmem/SceSysmemForDriver.cpp
	taiHEN/taiHEN.cpp)

add_library(modules STATIC ${SOURCE_LIST})
target_include_directories(modules
	PUBLIC include
	PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/taiHEN ${CMAKE_SOURCE_DIR}/tools/shacc-host)
target_link_libraries(modules
	PUBLIC module
	PRIVATE dlmalloc io kernel mem packages printf rtc SDL3::SDL3 substitute)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${SOURCE_LIST})
