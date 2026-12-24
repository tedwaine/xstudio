# The timeline component is always built, but the python module is only wanted
# when the python module is (see src/CMakeLists.txt for python_module).
if(NOT (INSTALL_PYTHON_MODULE OR BUILD_DOCS))
	return()
endif()

project(__pybind_xstudio_timeline VERSION ${XSTUDIO_GLOBAL_VERSION} LANGUAGES CXX)

find_package(Python COMPONENTS Interpreter Development)
find_package(pybind11 CONFIG)

set(PYTHONVP "python${Python_VERSION_MAJOR}.${Python_VERSION_MINOR}")

if(WIN32)
  add_compile_options("/bigobj")
  set(PYTHON_MODULE_EXTENSION .pyd)
endif()

file(GLOB TIMELINE_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/../*.cpp)
LIST(APPEND TIMELINE_SOURCES py_timeline.cpp)
add_library(
	${PROJECT_NAME}
	MODULE
	${TIMELINE_SOURCES}
)

add_library(xstudio::timeline_python_module ALIAS ${PROJECT_NAME})

default_options_local(${PROJECT_NAME})

set_python_to_proper_build_type()

# This is the xstudio.timeline_core python package, a sibling of xstudio.core
if (APPLE)
	# Note - for Apple we install into the vcpkg installation structure at build time.
	# Our install commands will copy the entire python3.X folder into the app bundle
	# when making the re-locatable .app structure
	set(OUTPUT_DIR "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/lib/${PYTHONVP}/site-packages/xstudio/timeline_core")
else()
	set(OUTPUT_DIR "${CMAKE_BINARY_DIR}/bin/python/lib/${PYTHONVP}/site-packages/xstudio/timeline_core")
endif()

target_link_libraries(
	${PROJECT_NAME}
	PUBLIC
		pybind11::module
		xstudio::utility_static
		xstudio::json_store_static
		xstudio::media_static
		CAF::core
		CAF::io
)

if(INSTALL_XSTUDIO)
	set_target_properties(
		${PROJECT_NAME}
		PROPERTIES
		PREFIX "${PYTHON_MODULE_PREFIX}"
		SUFFIX "${PYTHON_MODULE_EXTENSION}"
		LIBRARY_OUTPUT_DIRECTORY ${OUTPUT_DIR}
	)
else()
	set_target_properties(
		${PROJECT_NAME}
		PROPERTIES
		PREFIX "${PYTHON_MODULE_PREFIX}"
		SUFFIX "${PYTHON_MODULE_EXTENSION}"
	)

	install(TARGETS ${PROJECT_NAME}
	        LIBRARY DESTINATION lib/python/xstudio/timeline_core)

endif(INSTALL_XSTUDIO)

if(WIN32)
install(TARGETS ${PROJECT_NAME} DESTINATION bin/python3/Lib/site-packages/xstudio/timeline_core)
endif()
