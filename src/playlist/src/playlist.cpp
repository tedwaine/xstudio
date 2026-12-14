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
    jsn["expanded"] = expanded_;
    return jsn;
}