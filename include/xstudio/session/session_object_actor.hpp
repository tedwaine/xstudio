#pragma once

#include <chrono>

#include <caf/all.hpp>

#include "xstudio/session/session.hpp"
#include "xstudio/utility/json_store.hpp"
#include "xstudio/utility/uuid.hpp"
#include "xstudio/utility/notification_handler.hpp"
#include "xstudio/utility/xstudio_actor.hpp"

namespace xstudio::session {

/*
 * SessionObjectActor is a base class for session-related actors in XStudio.
 * It extends the XStudioActor class and provides common functionality for
 * managing session objects like Playlists, Subsets, Contact Sheets and Timelines,
 * including a JSON store actor, playhead creation playhead selection actor creation, 
 * media list management
 */
class SessionObjectActor : public xstudio::utility::XStudioActor {

public:

    SessionObjectActor(caf::actor_config &cfg, const std::string &name, const utility::JsonStore &jsn = utility::JsonStore());

    ~SessionObjectActor() override = default;

    caf::message_handler message_handler() override;

    utility::JsonStore serialise();

    void on_exit() override;


private:

    caf::actor json_store_;

};

} // namespace xstudio::session