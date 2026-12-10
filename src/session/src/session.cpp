// SPDX-License-Identifier: Apache-2.0
#include <algorithm>

#include "xstudio/session/session.hpp"
#include "xstudio/utility/helpers.hpp"
#include "xstudio/utility/json_store.hpp"

using namespace xstudio;
using namespace xstudio::session;
using namespace xstudio::utility;


Session::Session(const JsonStore &jsn, caf::uri filepath)
    : filepath_(std::move(filepath)) {

    session_file_mtime_    = get_file_mtime(filepath_);
    media_rate_            = jsn["media_rate"];
    current_playlist_uuid_ = jsn.value("current_playlist_uuid", utility::Uuid());
    viewed_playlist_uuid_  = jsn.value("viewed_playlist_uuid", utility::Uuid());
}

JsonStore Session::serialise() const {

    JsonStore jsn;
    jsn["media_rate"]    = media_rate_;
    jsn["playhead_rate"] = timebase::k_flicks_24fps; // retain backwards compatibility
    jsn["current_playlist_uuid"] = current_playlist_uuid_;
    jsn["viewed_playlist_uuid"]  = viewed_playlist_uuid_;
    return jsn;
}

void Session::set_filepath(const caf::uri &path) {
    filepath_           = path;
    session_file_mtime_ = get_file_mtime(filepath_);
}

