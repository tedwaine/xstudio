// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <caf/all.hpp>
#include <chrono>

#include "xstudio/core/container_actor.hpp"

namespace xstudio {

namespace playlist {

    class PlaylistDividerActor : public xstudio::core::ContainerActor {
        public:

        PlaylistDividerActor(
            caf::actor_config &cfg,
            const utility::JsonStore &jsn,
            const caf::actor &parent = caf::actor());

        PlaylistDividerActor(
            caf::actor_config &cfg,
            const std::string &name,
            const utility::Uuid &uuid = utility::Uuid(),
            const caf::actor &parent = caf::actor());

        ~PlaylistDividerActor() override = default;
        
        protected:

    };

} // namespace playlist

} // namespace xstudio