SET(LINK_DEPS
	xstudio::utility
	xstudio::json_store
	CAF::core
)

create_component(core ${XSTUDIO_GLOBAL_VERSION} "${LINK_DEPS}")
