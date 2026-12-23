include(CTest)

find_package(Qt6 COMPONENTS Core Gui Concurrent REQUIRED)

SET(LINK_DEPS
	xstudio::ui::qml::helper
	xstudio::timeline
	Qt6::Core
	Qt6::Gui
	Qt6::Concurrent
)

create_tests("${LINK_DEPS}")
