// SPDX-License-Identifier: Apache-2.0
#include <algorithm>

#include "xstudio/playlist/playlist.hpp"
#include "xstudio/utility/helpers.hpp"
#include "xstudio/utility/json_store.hpp"

using namespace xstudio::playlist;
using namespace xstudio::utility;

Playlist::Playlist(const std::string &name)
    : Container(name, "Playlist"),
      media_rate_(timebase::k_flicks_24fps),
      playhead_rate_(timebase::k_flicks_24fps) {
    set_version(PROJECT_VERSION);
    set_file_version(PLAYLIST_FILE_VERSION);
}

Playlist::Playlist(const JsonStore &jsn)
    : Container(static_cast<utility::JsonStore>(jsn["container"])),
      media_list_(static_cast<utility::JsonStore>(jsn["media"])) {
    media_rate_    = jsn["media_rate"];
    playhead_rate_ = jsn["playhead_rate"];
    for (const auto &record : deserialise_legacy_container_order(
             static_cast<utility::JsonStore>(jsn["container_tree"]))) {
        containers_.push_back(record.uuid_);
    }
    expanded_ = jsn.value("expanded", false);

    set_version(PROJECT_VERSION);
    set_file_version(PLAYLIST_FILE_VERSION, true);
}

JsonStore Playlist::serialise() const {
    JsonStore jsn;

    jsn["container"]    = Container::serialise();
    jsn["media_rate"]   = media_rate_;
    jsn["playhead_rate"] = playhead_rate_;
    jsn["media"]        = media_list_.serialise();
    std::vector<LegacyContainerRecord> records;
    for (const auto &uuid : containers_)
        records.push_back({uuid, "", "", "#00000000"});
    jsn["container_tree"] = serialise_legacy_container_order(
        Container::name(), Container::type(), Container::uuid(), records);
    jsn["expanded"] = expanded_;
    return jsn;
}

bool Playlist::has_container(const utility::Uuid &uuid) const {
    return std::find(containers_.begin(), containers_.end(), uuid) != containers_.end();
}

bool Playlist::insert_container(
    const utility::Uuid &uuid, const utility::Uuid &uuid_before) {
    if (uuid.is_null() || has_container(uuid))
        return false;

    auto before = std::find(containers_.begin(), containers_.end(), uuid_before);
    containers_.insert(before == containers_.end() ? containers_.end() : before, uuid);
    return true;
}

bool Playlist::remove_container(const utility::Uuid &uuid) {
    auto found = std::find(containers_.begin(), containers_.end(), uuid);
    if (found == containers_.end())
        return false;
    containers_.erase(found);
    return true;
}

bool Playlist::move_container(
    const utility::Uuid &uuid, const utility::Uuid &uuid_before) {
    if (uuid == uuid_before || !has_container(uuid))
        return false;

    containers_.erase(std::find(containers_.begin(), containers_.end(), uuid));
    auto before = std::find(containers_.begin(), containers_.end(), uuid_before);
    containers_.insert(before == containers_.end() ? containers_.end() : before, uuid);
    return true;
}
