// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <list>
#include <memory>
#include <string>
#include <filesystem>


#include "xstudio/utility/container.hpp"
#include "xstudio/utility/json_store.hpp"
#include "xstudio/utility/uuid.hpp"
#include "xstudio/utility/lock_file.hpp"
#include "xstudio/utility/frame_rate.hpp"

namespace xstudio::session {

namespace fs = std::filesystem;


class Session : public utility::Container {
  public:
    Session(const std::string &name = "Session");
    Session(const utility::JsonStore &jsn, caf::uri filepath = caf::uri());

    ~Session() override = default;
    // ~Session() override {spdlog::warn("~Session");}

    [[nodiscard]] utility::JsonStore serialise() const override;

    [[nodiscard]] bool empty() const { return playlists_.size() <= 1; }

    [[nodiscard]] const utility::UuidVector &containers() const { return playlists_; }
    bool insert_container(
        const utility::Uuid &uuid,
        const utility::Uuid &uuid_before = utility::Uuid());
    bool remove_container(const utility::Uuid &uuid);
    bool move_container(
        const utility::Uuid &uuid,
        const utility::Uuid &uuid_before = utility::Uuid());
    [[nodiscard]] bool has_container(const utility::Uuid &uuid) const;
    [[nodiscard]] utility::FrameRate media_rate() const { return media_rate_; }
    [[nodiscard]] utility::FrameRate playhead_rate() const { return playhead_rate_; }
    [[nodiscard]] bool push_to_current_playlist() const { return push_to_current_; }
    [[nodiscard]] const std::string &push_playlist_name() const { return push_playlist_name_; }

    [[nodiscard]] utility::Uuid current_playlist_uuid() const { return current_playlist_uuid_; }
    void set_current_playlist_uuid(const utility::Uuid &uuid) { current_playlist_uuid_ = uuid; }

    [[nodiscard]] utility::Uuid viewed_playlist_uuid() const { return viewed_playlist_uuid_; }
    void set_viewed_playlist_uuid(const utility::Uuid &uuid) { viewed_playlist_uuid_ = uuid; }

    void set_media_rate(const utility::FrameRate &rate) { media_rate_ = rate; }
    void set_playhead_rate(const utility::FrameRate &rate) { playhead_rate_ = rate; }
    void set_filepath(const caf::uri &path);
    void set_push_to_current_playlist(const bool push_to_current) {
        push_to_current_ = push_to_current;
    }
    void set_push_playlist_name(const std::string &push_playlist_name) {
        push_playlist_name_ = push_playlist_name;
    }

    [[nodiscard]] caf::uri filepath() const { return filepath_; }
    [[nodiscard]] fs::file_time_type session_file_mtime() const { return session_file_mtime_; }

    void set_containers(const utility::UuidVector &containers) { playlists_ = containers; }

  private:
    utility::UuidVector playlists_;
    utility::FrameRate media_rate_;
    utility::FrameRate playhead_rate_;
    utility::Uuid current_playlist_uuid_;
    utility::Uuid viewed_playlist_uuid_;
    caf::uri filepath_;
    fs::file_time_type session_file_mtime_{fs::file_time_type::min()};
    bool push_to_current_           = {true};
    std::string push_playlist_name_ = {"Pushed Media"};
};
} // namespace xstudio::session
