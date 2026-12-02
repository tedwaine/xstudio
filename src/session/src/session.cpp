// SPDX-License-Identifier: Apache-2.0
#include <algorithm>

#include "xstudio/session/session.hpp"
#include "xstudio/utility/helpers.hpp"
#include "xstudio/utility/json_store.hpp"

using namespace xstudio;
using namespace xstudio::session;
using namespace xstudio::utility;

Session::Session(const std::string &name)
    : Container(name, "Session"),
      media_rate_(timebase::k_flicks_24fps),
      playhead_rate_(timebase::k_flicks_24fps) {}

Session::Session(const JsonStore &jsn, caf::uri filepath)
    : Container(static_cast<utility::JsonStore>(jsn["container"])),
      filepath_(std::move(filepath)) {

    session_file_mtime_    = get_file_mtime(filepath_);
    media_rate_            = jsn["media_rate"];
    playhead_rate_         = jsn["playhead_rate"];
    current_playlist_uuid_ = jsn.value("current_playlist_uuid", utility::Uuid());
    viewed_playlist_uuid_  = jsn.value("viewed_playlist_uuid", utility::Uuid());
}

JsonStore Session::serialise() const {
    JsonStore jsn;

    jsn["container"]     = Container::serialise();
    jsn["media_rate"]    = media_rate_;
    jsn["playhead_rate"] = playhead_rate_;
    jsn["current_playlist_uuid"] = current_playlist_uuid_;
    jsn["viewed_playlist_uuid"]  = viewed_playlist_uuid_;

    return jsn;
}

void Session::set_filepath(const caf::uri &path) {
    filepath_           = path;
    session_file_mtime_ = get_file_mtime(filepath_);
}

std::vector<caf::actor> Session::playlist_actors() const {
    std::vector<caf::actor> result;
    for (const auto &p : plsts_) {
        if (playlist_uuids_.count(p.uuid()) == 0)
            continue;
        result.push_back(p.actor());
    }
    return result;
}

utility::UuidActorVector Session::playlists() const {
    utility::UuidActorVector result;
    for (const auto &p : plsts_) {
        if (playlist_uuids_.count(p.uuid()) == 0)
            continue;
        result.push_back(p);
    }
    return result;
}

std::vector<caf::actor> Session::container_actors() const {
    std::vector<caf::actor> result;
    for (const auto &p : plsts_) {
        result.push_back(p.actor());
    }
    return result;
}

utility::UuidActor Session::get_playlist(const utility::Uuid &uuid) const {
    return get_container(uuid, true);
}

utility::UuidActor Session::get_container(const utility::Uuid &uuid, const bool only_if_playlist) const {
    auto it = std::find_if(
        plsts_.begin(),
        plsts_.end(),
        [&uuid](const utility::UuidActor &p) { return p.uuid() == uuid; });
    if (it != plsts_.end()) {
        if (only_if_playlist && playlist_uuids_.count(it->uuid()) == 0)
            return {};
        return *it;
    }
    return {};
}

void Session::insert_container(const utility::UuidActor &playlist, const bool is_playlist, const utility::Uuid &before) {
    auto it = std::find_if(
        plsts_.begin(),
        plsts_.end(),
        [&before](const utility::UuidActor &p) { return p.uuid() == before; });
    if (it != plsts_.end()) {
        plsts_.insert(it, playlist);
    } else {
        plsts_.push_back(playlist);
    }
    if (is_playlist)
        playlist_uuids_.insert(playlist.uuid());
}

std::map<utility::Uuid, caf::actor> Session::playlists_map() {
    std::map<utility::Uuid, caf::actor> result;
    for (const auto &p : plsts_) {
        if (playlist_uuids_.count(p.uuid()) == 0)
            continue;
        result[p.uuid()] = p.actor();
    }
    return result;
}

bool Session::move_container(const utility::Uuid &uuid, const utility::Uuid &uuid_before) {
    auto p = std::find_if(
        plsts_.begin(),
        plsts_.end(),
        [&uuid](const utility::UuidActor &playlist) { return playlist.uuid() == uuid; });

    std::cerr << "Moving container with UUID: " << to_string(uuid) << " before UUID: " << to_string(uuid_before) << std::endl;
    if (p != plsts_.end()) {
        auto p_copy = *p;
        plsts_.erase(p);
        auto before_it = std::find_if(
            plsts_.begin(),
            plsts_.end(),
            [&uuid_before](const utility::UuidActor &playlist) { return playlist.uuid() == uuid_before; });
        if (before_it != plsts_.end()) {
            plsts_.insert(before_it, p_copy);
        } else {
            plsts_.push_back(p_copy);
        }
        return true;
    }
    return false;
}

void Session::remove_container(const utility::Uuid &uuid) {
    auto it = std::find_if(
        plsts_.begin(),
        plsts_.end(),
        [&uuid](const utility::UuidActor &p) { return p.uuid() == uuid; });
    if (it != plsts_.end()) {
        plsts_.erase(it);
        playlist_uuids_.erase(uuid);
    }
}
