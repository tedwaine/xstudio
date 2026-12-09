// SPDX-License-Identifier: Apache-2.0
#include <algorithm>

#include "xstudio/subset/subset.hpp"
#include "xstudio/utility/helpers.hpp"
#include "xstudio/utility/json_store.hpp"

using namespace xstudio::subset;
using namespace xstudio::utility;

Subset::Subset(const std::string &name, const std::string &type, const utility::Uuid &uuid)
    : MediaContainer(name, type, uuid) {}

Subset::Subset(const JsonStore &jsn)
    : MediaContainer(jsn) {
    // playhead_rate_ has been removed
}

JsonStore Subset::serialise() const {
    JsonStore jsn = MediaContainer::serialise();
    // for backwards compatibility, but playhead_rate has been removed
    jsn["playhead_rate"] = timebase::k_flicks_24fps; 
    return jsn;
}
