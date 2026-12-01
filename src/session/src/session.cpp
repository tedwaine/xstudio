// SPDX-License-Identifier: Apache-2.0
#include <algorithm>

#include "xstudio/session/session.hpp"
#include "xstudio/utility/helpers.hpp"
#include "xstudio/utility/json_store.hpp"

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
    for (const auto &record :
         deserialise_legacy_container_order(static_cast<utility::JsonStore>(jsn["playlists"]))) {
        playlists_.push_back(record.uuid_);
    }
    current_playlist_uuid_ = jsn.value("current_playlist_uuid", utility::Uuid());
    viewed_playlist_uuid_  = jsn.value("viewed_playlist_uuid", utility::Uuid());
}

JsonStore Session::serialise() const {
    JsonStore jsn;

    jsn["container"]     = Container::serialise();
    jsn["media_rate"]    = media_rate_;
    jsn["playhead_rate"] = playhead_rate_;
    std::vector<LegacyContainerRecord> records;
    for (const auto &uuid : playlists_)
        records.push_back({uuid, "", "", "#00000000"});
    jsn["playlists"] = serialise_legacy_container_order(
        "New Session", "Session", Container::uuid(), records);
    jsn["current_playlist_uuid"] = current_playlist_uuid_;
    jsn["viewed_playlist_uuid"]  = viewed_playlist_uuid_;

    return jsn;
}

void Session::set_filepath(const caf::uri &path) {
    filepath_           = path;
    session_file_mtime_ = get_file_mtime(filepath_);
}

bool Session::has_container(const utility::Uuid &uuid) const {
    return std::find(playlists_.begin(), playlists_.end(), uuid) != playlists_.end();
}

bool Session::insert_container(
    const utility::Uuid &uuid, const utility::Uuid &uuid_before) {
    if (uuid.is_null() || has_container(uuid))
        return false;

    auto before = std::find(playlists_.begin(), playlists_.end(), uuid_before);
    playlists_.insert(before == playlists_.end() ? playlists_.end() : before, uuid);
    return true;
}

bool Session::remove_container(const utility::Uuid &uuid) {
    auto found = std::find(playlists_.begin(), playlists_.end(), uuid);
    if (found == playlists_.end())
        return false;
    playlists_.erase(found);
    return true;
}

bool Session::move_container(
    const utility::Uuid &uuid, const utility::Uuid &uuid_before) {
    if (uuid == uuid_before || !has_container(uuid))
        return false;

    playlists_.erase(std::find(playlists_.begin(), playlists_.end(), uuid));
    auto before = std::find(playlists_.begin(), playlists_.end(), uuid_before);
    playlists_.insert(before == playlists_.end() ? playlists_.end() : before, uuid);
    return true;
}
