// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <caf/all.hpp>

#include "xstudio/bookmark/bookmark.hpp"
#include "xstudio/utility/uuid.hpp"
#include "xstudio/core/xstudio_actor.hpp"


namespace xstudio::bookmark {

class BookmarkActor : public core::XStudioActor, public Bookmark {
  public:
    BookmarkActor(caf::actor_config &cfg, const utility::JsonStore &jsn);
    BookmarkActor(
        caf::actor_config &cfg,
        const utility::Uuid &uuid = utility::Uuid::generate(),
        const Bookmark &base      = Bookmark());

    ~BookmarkActor() override = default;

    [[nodiscard]] const char *name() const override { return NAME.c_str(); }

    void on_exit() override;

  protected:

    bool ui_request_to_set_role_data(const int key, const utility::AnyPtr &value) override;
    utility::AnyPtr get_data_value(const int key) override;

  private:
    inline static const std::string NAME = "BookmarkActor";
    void init();
    void update_properties();
    caf::message_handler message_handler() override;

    caf::message_handler extra_message_handlers() override {
        return Bookmark::container_message_handler(this, true);
    }

    void build_annotation_via_plugin(const utility::JsonStore &anno_data);

    void set_owner(caf::actor owner, const bool dead = false);


  private:
    caf::actor_addr owner_;
    caf::actor json_store_;
    caf::disposable monitor_;
};

} // namespace xstudio::bookmark
