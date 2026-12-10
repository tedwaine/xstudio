// SPDX-License-Identifier: Apache-2.0
#include <algorithm>

#include "xstudio/playlist/playlist.hpp"
#include "xstudio/utility/helpers.hpp"
#include "xstudio/utility/json_store.hpp"

using namespace xstudio::playlist;
using namespace xstudio::utility;

Playlist::Playlist()
    : media_rate_(timebase::k_flicks_24fps) {
}

Playlist::Playlist(const JsonStore &jsn) {
    media_rate_    = jsn["media_rate"];
    expanded_ = jsn.value("expanded", false);
}

JsonStore Playlist::serialise() const {
    JsonStore jsn;
    jsn["media_rate"]   = media_rate_;
    jsn["playhead_rate"] = timebase::k_flicks_24fps; // retain backwards compatibility
    /*std::vector<LegacyContainerRecord> records;
    for (const auto &uuid : containers_)
        records.push_back({uuid, "", "", "#00000000"});*/
    /*jsn["container_tree"] = serialise_legacy_container_order(
        utility::MediaContainer::name(), utility::MediaContainer::type(), utility::MediaContainer::uuid(), records);*/
    jsn["expanded"] = expanded_;
    return jsn;
}