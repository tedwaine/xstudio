// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <list>
#include <memory>
#include <string>

#include "xstudio/utility/media_container.hpp"
#include "xstudio/utility/frame_rate.hpp"
#include "xstudio/utility/json_store.hpp"
#include "xstudio/utility/uuid.hpp"

namespace xstudio::playlist {
inline static const std::string PLAYLIST_FILE_VERSION = "3.0.0";

class Playlist {
  public:

    Playlist();
    Playlist(const utility::JsonStore &jsn);

    ~Playlist() = default;

    [[nodiscard]] utility::JsonStore serialise() const;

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
