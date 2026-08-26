include_guard(GLOBAL)

option(VITA3K_SHACC_FORCE_BUNDLED_BOOST "Always build the bundled Boost distribution" OFF)
option(VITA3K_SHACC_FORCE_SYSTEM_BOOST "Require a system Boost distribution" OFF)

set(Boost_USE_STATIC_LIBS ON)
set(Boost_USE_DEBUG_RUNTIME OFF)
set(Boost_NO_WARN_NEW_VERSIONS ON)
set(VITA3K_SHACC_BOOST_COMPONENTS filesystem)

if(NOT VITA3K_SHACC_FORCE_BUNDLED_BOOST)
	find_package(Boost 1.81 COMPONENTS ${VITA3K_SHACC_BOOST_COMPONENTS} QUIET)
endif()

if(NOT Boost_FOUND AND VITA3K_SHACC_FORCE_SYSTEM_BOOST)
	message(FATAL_ERROR "A system Boost 1.81 or newer with Boost.Filesystem is required")
endif()

if(NOT Boost_FOUND)
	set(BOOST_SOURCEDIR "${CMAKE_SOURCE_DIR}/external/boost")
	set(BOOST_INSTALLDIR "${CMAKE_BINARY_DIR}/external/boost")
	set(BOOST_ROOT "${BOOST_SOURCEDIR}")
	set(BOOST_INCLUDEDIR "${BOOST_SOURCEDIR}")
	set(BOOST_LIBRARYDIR "${BOOST_INSTALLDIR}/lib")

	find_package(Boost 1.81 COMPONENTS ${VITA3K_SHACC_BOOST_COMPONENTS}
		PATHS "${BOOST_INSTALLDIR}" NO_DEFAULT_PATH QUIET)
	if(NOT Boost_FOUND)
		if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Windows")
			set(BOOST_TOOLSET msvc)
			set(BOOST_BOOTSTRAP "${BOOST_SOURCEDIR}/bootstrap.bat")
		elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
			set(BOOST_TOOLSET clang-darwin)
			set(BOOST_BOOTSTRAP "${BOOST_SOURCEDIR}/bootstrap.sh")
		else()
			if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
				set(BOOST_TOOLSET clang)
			else()
				set(BOOST_TOOLSET gcc)
			endif()
			set(BOOST_BOOTSTRAP "${BOOST_SOURCEDIR}/bootstrap.sh")
		endif()

		if(WIN32)
			execute_process(
				COMMAND "${BOOST_BOOTSTRAP}" --with-toolset=${BOOST_TOOLSET}
				WORKING_DIRECTORY "${BOOST_SOURCEDIR}"
				RESULT_VARIABLE BOOST_BOOTSTRAP_RESULT)
			set(BOOST_B2 "${BOOST_SOURCEDIR}/b2.exe")
		else()
			# Upstream ships these scripts without executable bits. Invoke them
			# through the shell so configuring this project never dirties the
			# bundled Boost submodule.
			set(BOOST_ENGINE_SCRIPT "${BOOST_SOURCEDIR}/tools/build/src/engine/build.sh")
			execute_process(
				COMMAND sh "${BOOST_ENGINE_SCRIPT}" ${BOOST_TOOLSET}
				WORKING_DIRECTORY "${BOOST_SOURCEDIR}"
				RESULT_VARIABLE BOOST_ENGINE_RESULT)
			if(NOT BOOST_ENGINE_RESULT EQUAL 0)
				message(FATAL_ERROR "Failed to build the bundled Boost.Build engine")
			endif()
			set(BOOST_B2 "${BOOST_SOURCEDIR}/tools/build/src/engine/b2")
			execute_process(
				COMMAND sh "${BOOST_BOOTSTRAP}"
					--with-toolset=${BOOST_TOOLSET}
					--with-bjam=${BOOST_B2}
				WORKING_DIRECTORY "${BOOST_SOURCEDIR}"
				RESULT_VARIABLE BOOST_BOOTSTRAP_RESULT)
		endif()
		if(NOT BOOST_BOOTSTRAP_RESULT EQUAL 0)
			message(FATAL_ERROR "Failed to bootstrap bundled Boost")
		endif()

		set(BOOST_BUILD_ARGS
			--with-filesystem
			-j${CPU_COUNT}
			--build-dir=${BOOST_INSTALLDIR}
			--stagedir=${BOOST_INSTALLDIR}
			toolset=${BOOST_TOOLSET}
			variant=release
			link=static
			stage)
		if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
			list(INSERT BOOST_BUILD_ARGS 0 --ignore-site-config)
		endif()
		execute_process(
			COMMAND "${BOOST_B2}" ${BOOST_BUILD_ARGS}
			WORKING_DIRECTORY "${BOOST_SOURCEDIR}"
			RESULT_VARIABLE BOOST_BUILD_RESULT)
		if(NOT BOOST_BUILD_RESULT EQUAL 0)
			message(FATAL_ERROR "Failed to build bundled Boost.Filesystem")
		endif()

		find_package(Boost 1.81 COMPONENTS ${VITA3K_SHACC_BOOST_COMPONENTS}
			PATHS "${BOOST_INSTALLDIR}" NO_DEFAULT_PATH REQUIRED)
	endif()
endif()
