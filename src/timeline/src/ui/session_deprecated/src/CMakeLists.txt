
###############################################################
#
# Find Dependencies
#
###############################################################

project(timeline_ui_plugin VERSION ${XSTUDIO_GLOBAL_VERSION} LANGUAGES CXX)

#find_package(xStudio REQUIRED)
find_package(CAF COMPONENTS core REQUIRED)
find_package(Qt6 COMPONENTS Core Concurrent Widgets Qml Quick REQUIRED)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

###############################################################
#
# xSTUDIO Demo Plugin
#
###############################################################

QT6_WRAP_CPP(SYNC_UI_MOC_SRC "${CMAKE_CURRENT_SOURCE_DIR}/session_model_ui.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/caf_response_ui.hpp")

set(SOURCES 
	caf_response_ui.cpp
	session_model_ui.cpp
	session_model_core_ui.cpp
	session_model_handler_ui.cpp
	session_model_manip_ui.cpp
	session_model_methods_ui.cpp
	session_model_timeline_ui.cpp
	${SYNC_UI_MOC_SRC}) 

add_library(${PROJECT_NAME} SHARED ${SOURCES})

SET(LINK_DEPS
	CAF::core
	Qt6::Core
	Qt6::Test
	xstudio::ui::qml::helper
	xstudio::timeline
	xstudio::utility
	xstudio::session
	xstudio::ui::qml::session_v2
	xstudio::plugin_manager
)

target_link_libraries(${PROJECT_NAME} PUBLIC ${LINK_DEPS})

message("Building timeline UI plugin for xSTUDIO version ${XSTUDIO_GLOBAL_VERSION}")

target_compile_definitions(${PROJECT_NAME}
		PRIVATE XSTUDIO_GLOBAL_VERSION=\"${XSTUDIO_GLOBAL_VERSION}\")

set_target_properties(${PROJECT_NAME} PROPERTIES LINK_DEPENDS_NO_SHARED true)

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


