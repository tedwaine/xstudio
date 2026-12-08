// SPDX-License-Identifier: Apache-2.0
#include <algorithm>

#include "xstudio/subset/subset.hpp"
#include "xstudio/utility/helpers.hpp"
#include "xstudio/utility/json_store.hpp"

using namespace xstudio::subset;
using namespace xstudio::utility;

Subset::Subset(const std::string &name, const std::string &type, const utility::Uuid &uuid)
    : Container(name, type, uuid) {}

Subset::Subset(const JsonStore &jsn)
    : Container(static_cast<utility::JsonStore>(jsn["container"])),
      media_list_(static_cast<utility::JsonStore>(jsn["media"])) {
    // playhead_rate_ has been removed
}

JsonStore Subset::serialise() const {
    JsonStore jsn;

    jsn["container"]     = Container::serialise();
    // for backwards compatibility, but playhead_rate has been removed
    jsn["playhead_rate"] = timebase::k_flicks_24fps; 

    // identify actors that are media..
    jsn["media"] = media_list_.serialise();

    return jsn;
}
