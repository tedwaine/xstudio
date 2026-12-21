// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <chrono>

#include <caf/all.hpp>

#include "xstudio/session/session.hpp"
#include "xstudio/core/container_actor.hpp"
#include "xstudio/utility/json_store.hpp"
#include "xstudio/utility/uuid.hpp"
#include "xstudio/utility/notification_handler.hpp"
#include "xstudio/core/xstudio_actor.hpp"

namespace xstudio::session {

class SessionActor : public core::ContainerActor, protected Session {
  public:
    SessionActor(
        caf::actor_config &cfg,
        const utility::JsonStore &jsn,
        const caf::uri &path = caf::uri());
    SessionActor(caf::actor_config &cfg, const std::string &name);
    ~SessionActor() override;
    // ~SessionActor() override {spdlog::warn("~SessionActor");}
    void on_exit() override;
    [[nodiscard]] const char *name() const override { return NAME.c_str(); }

    bool ui_request_to_set_role_data(const int key, const utility::AnyPtr &value) override;

  private:

    inline static const std::string NAME = "SessionActor";

    void init(const utility::JsonStore &jsn=utility::JsonStore());

    caf::message_handler message_handler() override;

    caf::message_handler extra_message_handlers() override;

    void create_container(
        caf::actor actor,
        caf::typed_response_promise<std::pair<utility::Uuid, utility::UuidActor>> rp,
        const utility::Uuid &uuid_before,
        const bool into);

    utility::UuidVector duplicate_containers(
        const utility::UuidVector &containers,
        caf::actor source_session,
        const utility::Uuid &uuid_before = utility::Uuid(),
        const bool rename                = true,
        const bool kill_source           = false);

    void duplicate_playlists(
        const utility::UuidVector &container_uuids,
        const utility::Uuid &uuid_before,
        caf::typed_response_promise<utility::UuidActorVector> &rp);

    void create_playlist(
        caf::typed_response_promise<std::pair<utility::Uuid, utility::UuidActor>> &rp,
        const std::string name,
        const utility::Uuid &uuid_before = utility::Uuid(),
        const bool into                  = false);

    void insert_playlist(
        caf::typed_response_promise<std::pair<utility::Uuid, utility::UuidActor>> &rp,
        caf::actor actor,
        const utility::Uuid &uuid_before = utility::Uuid(),
        const bool into                  = false);

    void copy_containers_to(
        caf::typed_response_promise<utility::UuidVector> &rp,
        const utility::Uuid &playlist,
        const utility::UuidVector &containers,
        const utility::Uuid &uuid_before = utility::Uuid(),
        const bool into                  = false);

    void move_containers_to(
        caf::typed_response_promise<utility::UuidVector> &rp,
        const utility::Uuid &playlist,
        const utility::UuidVector &containers,
        const bool with_media            = false,
        const utility::Uuid &uuid_before = utility::Uuid(),
        const bool into                  = false);

    void associate_bookmarks(caf::typed_response_promise<int> &rp);

    void sync_to_json_store(caf::typed_response_promise<bool> &rp);

    utility::JsonStore container_model_json() const;

    [[nodiscard]] std::string get_next_name(const std::string &name_template) const;

    void gather_media_sources(
        caf::typed_response_promise<utility::UuidActorVector> &rp,
        const caf::actor &media,
        const utility::FrameRate &media_rate);
    void gather_media_sources_media_hook(
        caf::typed_response_promise<utility::UuidActorVector> &rp,
        const caf::actor &media,
        const utility::FrameRate &media_rate,
        utility::UuidActorVector &sources);
    void gather_media_sources_data_source(
        caf::typed_response_promise<utility::UuidActorVector> &rp,
        const caf::actor &media,
        const utility::FrameRate &media_rate,
        utility::UuidActorVector &sources);
    void gather_media_sources_add_media(
        caf::typed_response_promise<utility::UuidActorVector> &rp,
        const caf::actor &media,
        utility::UuidActorVector &sources);

  private:

    std::vector<utility::UuidActor> playlists() const {
        std::vector<utility::UuidActor> r;
        for (const auto &c: ContainerActor::containers()) {
            if (!is_divider(c.uuid()))
                r.push_back(c);
        }
        return r;
    }

    std::vector<caf::actor> playlist_actors() const {
        std::vector<caf::actor> r;
        for (const auto &c: ContainerActor::containers()) {
            if (!is_divider(c.uuid()))
                r.push_back(c.actor());
        }
        return r;
    }

    std::map<utility::Uuid, caf::actor> playlists_map() const {
        std::map<utility::Uuid, caf::actor> r;
        for (const auto &c: ContainerActor::containers()) {
            if (!is_divider(c.uuid()))
                r[c.uuid()] = c.actor();
        }
        return r;
    }

    void add_divider(const utility::Uuid &uuid) {
        dividers_.insert(uuid);
    }

    bool is_divider(const utility::Uuid &uuid) const {
        if (dividers_.find(uuid) != dividers_.end())
            return true;
        return false;
    }

    void check_media_hook_plugin_version(const utility::JsonStore &jsn, const caf::uri &path);
    void check_multi_timeline_mode();
    void setOnScreenPlayhead(const bool check_if_current_session);
    void serialise(caf::typed_response_promise<utility::JsonStore> rp);
    void deserialise_session(const utility::JsonStore &jsn);


    utility::NotificationHandler notification_;

    std::set<utility::Uuid> dividers_;

    caf::behavior behavior_;
    caf::actor bookmarks_;
    caf::actor ioactor_;

    // store gui conext information
    utility::UuidActor viewedContainer_;
    utility::UuidActor inspectedContainer_;
    utility::UuidActor timeline_compare_playhead_;

    utility::UuidActorVector selection_;

    caf::disposable viewed_monitor_;
    caf::disposable inspected_monitor_;
    std::map<caf::actor_addr, caf::disposable> serialise_monitor_;
};
} // namespace xstudio::session
