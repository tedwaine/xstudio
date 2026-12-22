// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <caf/all.hpp>
#include <limits>

namespace xstudio::media {

/**
 * MediaLoaderActor is a global singleton actor that handles messages related to creating
 * media actors. This can be from URIs, file paths, with or without FrameLists and also
 * including handling of recursive file-system scanning.
 *
 * Typically it is sent a message with an instruction to load media and this will be passed
 * with a playlist into which the loaded media will be inserted.
 *
 * The goal is to centralize media loading logic and provide a consistent interface
 * for creating media actors and adding to the session.
 */
class MediaLoaderActor : public caf::event_based_actor {
  public:

    MediaLoaderActor(caf::actor_config &cfg);
    ~MediaLoaderActor() override = default;

    caf::behavior make_behavior() override;

    void on_exit() override;

  private:

    caf::actor as_actor() { return caf::actor_cast<caf::actor>(this); }

    void recursive_add_media_with_subsets(
        caf::typed_response_promise<utility::UuidActorVector> rp,
        const caf::uri &path,
        const utility::Uuid &uuid_before,
        const utility::FrameRate &default_media_rate,
        caf::actor playlist_to_add_to);

};

} // namespace xstudio::media