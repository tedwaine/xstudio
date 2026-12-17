// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <caf/all.hpp>

#include "xstudio/subset/subset_actor.hpp"

namespace xstudio::contact_sheet {

class ContactSheetActor : public subset::SubsetActor {

  public:
    ContactSheetActor(
        caf::actor_config &cfg, const utility::JsonStore &jsn, caf::actor playlist);
    ContactSheetActor(caf::actor_config &cfg, const std::string &name, const utility::Uuid &uuid, caf::actor playlist);

    caf::message_handler message_handler() override;

  protected:

    void playhead_created() override;

  private:

  inline static const std::string NAME = "ContactSheetActor";

};
} // namespace xstudio::contact_sheet
