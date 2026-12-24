project(timeline)

find_package(Imath REQUIRED)
find_package(fmt REQUIRED)
find_package(CAF COMPONENTS core REQUIRED)
find_package(Qt6 COMPONENTS Core Gui Concurrent Widgets Qml Quick Test REQUIRED)

if(NOT ${OTIO_SUBMODULE})
	find_package(OpenTime REQUIRED)
	find_package(OpenTimelineIO REQUIRED)
else()
	include_directories(${CMAKE_SOURCE_DIR}/extern/otio/OpenTimelineIO/src)
endif()

file(GLOB UI_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/ui/*.cpp)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

###############################################################
#
# xSTUDIO Demo Plugin
#
###############################################################

QT6_WRAP_CPP(SESSION_MODEL_UI_MOC_SRC "${CMAKE_CURRENT_SOURCE_DIR}/ui/session_model_ui.hpp")
QT6_WRAP_CPP(CONFORM_UI_MOC_SRC "${CMAKE_CURRENT_SOURCE_DIR}/ui/conform_ui.hpp")
QT6_WRAP_CPP(CAF_RESPONSE_UI_MOC_SRC "${CMAKE_CURRENT_SOURCE_DIR}/ui/caf_response_ui.hpp")

list(APPEND UI_SOURCES ${SESSION_MODEL_UI_MOC_SRC} ${CONFORM_UI_MOC_SRC} ${CAF_RESPONSE_UI_MOC_SRC})

SET(LINK_DEPS
	xstudio::utility
	xstudio::core
	xstudio::media
	xstudio::playhead
	xstudio::ui::qml::helper
	Qt6::Concurrent
	Qt6::Gui
	Qt6::Core
	Qt6::Test
	Qt6::Quick
	Qt6::Widgets
	CAF::core
	Imath::Imath
	fmt::fmt
	OTIO::opentime
	OTIO::opentimelineio
)

SET(STATIC_LINK_DEPS
	xstudio::utility_static
	xstudio::media_static
	CAF::core
	Imath::Imath
	fmt::fmt
	OTIO::opentime
	OTIO::opentimelineio
)

# create_component_static(timeline ${XSTUDIO_GLOBAL_VERSION} "${LINK_DEPS}" "${STATIC_LINK_DEPS}")

create_plugin_with_alias(timeline xstudio::timeline ${XSTUDIO_GLOBAL_VERSION} "${LINK_DEPS}" ${UI_SOURCES})

target_compile_definitions(${PROJECT_NAME} PRIVATE PLUGIN_BUILD)
#find_package(xStudio REQUIRED)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

#SET(EXTRAMOC
#	"ui/session_model_ui.hpp"
#	"ui/caf_response_ui.hpp"
#	"ui/conform_ui.hpp"
#)

#create_qml_component(${PROJECT_NAME} ${XSTUDIO_GLOBAL_VERSION} "${LINK_DEPS}" "${EXTRAMOC}")

qt_add_qml_module(${PROJECT_NAME}
    URI Timeline
	OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/Timeline
	VERSION 1.0
	NO_GENERATE_PLUGIN_SOURCE 
	NO_PLUGIN_OPTIONAL 
	RESOURCE_PREFIX /
	PLUGIN_TARGET ${PROJECT_NAME}	
	QML_FILES
		Timeline/XsTimeline.qml
		Timeline/XsTimelinePanel.qml
		Timeline/XsTimelinePanelParent.qml
		Timeline/widgets/XsClipDragBoth.qml
		Timeline/widgets/XsClipDragReplace.qml
		Timeline/widgets/XsClipItem.qml
		Timeline/widgets/XsGapItem.qml
		Timeline/widgets/XsTickWidget.qml
		Timeline/widgets/XsTrackHeader.qml
		Timeline/widgets/XsClipDragLeft.qml
		Timeline/widgets/XsClipDragRight.qml
		Timeline/widgets/XsElideLabel.qml
		Timeline/widgets/XsMarkers.qml
		Timeline/widgets/XsTimelineCursor.qml
		Timeline/menus/XsMarkerMenu.qml
		Timeline/menus/XsNewTrackMenu.qml
		Timeline/menus/XsTimelineClipMenu.qml
		Timeline/menus/XsTimelineMenu.qml
		Timeline/menus/XsTimelineTrackMenu.qml
		Timeline/delegates/XsDelegateAudioTrack.qml
		Timeline/delegates/XsDelegateGap.qml
		Timeline/delegates/XsDelegateTrack.qml
		Timeline/delegates/XsDelegateClip.qml
		Timeline/delegates/XsDelegateStack.qml
		Timeline/delegates/XsDelegateVideoTrack.qml
		Timeline/data/XsSortFilterModel.qml
)

default_plugin_options(${PROJECT_NAME})

add_subdirectory(python)
