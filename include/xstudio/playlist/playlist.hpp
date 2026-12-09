// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <list>
#include <memory>
#include <string>

#include "xstudio/session/media_container.hpp"
#include "xstudio/utility/frame_rate.hpp"
#include "xstudio/utility/json_store.hpp"
#include "xstudio/utility/uuid.hpp"

namespace xstudio::playlist {
inline static const std::string PLAYLIST_FILE_VERSION = "0.1.0";

class Playlist : public session::MediaContainer {
  public:
    Playlist(const std::string &name = "Playlist");
    Playlist(const utility::JsonStore &jsn);

    ~Playlist() override = default;

    [[nodiscard]] utility::JsonStore serialise() const override;

    [[nodiscard]] const utility::UuidVector &containers() const { return containers_; }
    bool insert_container(
        const utility::Uuid &uuid, const utility::Uuid &uuid_before = utility::Uuid());
    bool remove_container(const utility::Uuid &uuid);
    bool move_container(
        const utility::Uuid &uuid, const utility::Uuid &uuid_before = utility::Uuid());
    [[nodiscard]] bool has_container(const utility::Uuid &uuid) const;

    [[nodiscard]] bool empty() const { return session::MediaContainer::empty() && containers_.empty(); }

    [[nodiscard]] utility::FrameRate media_rate() const { return media_rate_; }
    void set_media_rate(const utility::FrameRate &rate) { media_rate_ = rate; }

    [[nodiscard]] bool expanded() const { return expanded_; }
    void set_expanded(const bool expanded) { 
        expanded_ = expanded; 
    }

  private:
    utility::UuidVector containers_;
    utility::FrameRate media_rate_;
    bool expanded_ = {false};

};
} // namespace xstudio::playlist
