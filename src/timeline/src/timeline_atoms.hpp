// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <caf/allowed_unsafe_message_type.hpp>
#include <caf/type_id.hpp>

#include "enums.hpp"

#ifdef __apple__
#undef nil
#endif

#define FIRST_CUSTOM_ID (first_custom_type_id + 1000 + 100)

namespace xstudio::utility {
class FrameRate;
class JsonStore;
} // namespace xstudio::utility

namespace xstudio::conform {
    struct ConformRequestItem;
    struct ConformRequest;
    struct ConformReply;
} // namespace conform

namespace xstudio::timeline {

class Item;
class Marker;

template <class Inspector> bool inspect(Inspector &f, ItemType &x) {
    using int_t = std::underlying_type_t<ItemType>;
    auto getter = [&x] { return static_cast<int_t>(x); };
    auto setter = [&x](int_t val) { x = static_cast<ItemType>(val); };
    return f.apply(getter, setter);
}
template <class Inspector> bool inspect(Inspector &f, AudioMode &x) {
    using int_t = std::underlying_type_t<AudioMode>;
    auto getter = [&x] { return static_cast<int_t>(x); };
    auto setter = [&x](int_t val) { x = static_cast<AudioMode>(val); };
    return f.apply(getter, setter);
}
} // namespace xstudio::timeline

CAF_BEGIN_TYPE_ID_BLOCK(xstudio_timeline, FIRST_CUSTOM_ID + 17000)
    CAF_ADD_TYPE_ID(xstudio_timeline, (xstudio::timeline::Item))
    CAF_ADD_TYPE_ID(xstudio_timeline, (std::vector<std::optional<std::pair<xstudio::timeline::Item, xstudio::utility::FrameRate>>>))
    CAF_ADD_TYPE_ID(xstudio_timeline, (std::pair<xstudio::timeline::Item, xstudio::utility::FrameRate>))
    CAF_ADD_TYPE_ID(xstudio_timeline, (std::vector<xstudio::timeline::Marker>))
    CAF_ADD_TYPE_ID(xstudio_timeline, (std::pair<xstudio::utility::JsonStore, xstudio::timeline::Item>))
    CAF_ADD_TYPE_ID(xstudio_timeline, (std::pair<xstudio::utility::JsonStore, std::vector<xstudio::timeline::Item>>))
    CAF_ADD_TYPE_ID(xstudio_timeline, (xstudio::timeline::ItemType))
    CAF_ADD_TYPE_ID(xstudio_timeline, (xstudio::timeline::AudioMode))
    CAF_ADD_TYPE_ID(xstudio_timeline, (xstudio::timeline::Marker))

    CAF_ADD_TYPE_ID(xstudio_timeline, (xstudio::conform::ConformRequest))
    CAF_ADD_TYPE_ID(xstudio_timeline, (xstudio::conform::ConformReply))
    CAF_ADD_TYPE_ID(xstudio_timeline, (xstudio::conform::ConformRequestItem))

//CAF_ADD_ATOM(xstudio_timeline, xstudio::timeline, database_record_from_uuid_atom)
CAF_END_TYPE_ID_BLOCK(xstudio_timeline)


