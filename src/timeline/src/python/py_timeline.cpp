// SPDX-License-Identifier: Apache-2.0
#ifdef __GNUC__ // Check if GCC compiler is being used
#pragma GCC diagnostic ignored "-Wattributes"
#endif

#include "xstudio/python_module/py_opaque.hpp"
#include "xstudio/python_module/py_extension.hpp"

#include "xstudio/atoms.hpp"
#include "../timeline_atoms.hpp"
#include "xstudio/media/media.hpp"
#include "../item.hpp"
#include "xstudio/utility/frame_range.hpp"
#include "xstudio/utility/json_store.hpp"
#include "xstudio/utility/serialise_headers.hpp"
#include "xstudio/utility/uuid.hpp"

namespace py = pybind11;

using namespace xstudio;
using namespace caf::python;

namespace {

void register_item_class(py::module &m, const std::string &name) {
    py::class_<timeline::Item>(m, name.c_str())
        .def(py::init<>())
        .def("uuid", &timeline::Item::uuid)
        .def("item_type", &timeline::Item::item_type)
        .def("actor_addr", &timeline::Item::actor_addr)
        .def("actor", &timeline::Item::actor)
        .def("uuid_actor", &timeline::Item::uuid_actor)
        .def("enabled", &timeline::Item::enabled)
        .def("transparent", &timeline::Item::transparent)
        .def("rate", &timeline::Item::rate)
        .def("name", &timeline::Item::name)
        .def("flag", &timeline::Item::flag)
        .def("prop", &timeline::Item::prop)
        .def("locked", &timeline::Item::locked)

        .def("active_range", &timeline::Item::active_range)
        .def("active_duration", &timeline::Item::active_duration)
        .def("active_start", &timeline::Item::active_start)

        .def("available_range", &timeline::Item::available_range)
        .def("available_duration", &timeline::Item::available_duration)
        .def("available_start", &timeline::Item::available_start)

        .def("trimmed_range", &timeline::Item::trimmed_range)
        .def("trimmed_duration", &timeline::Item::trimmed_duration)
        .def("trimmed_start", &timeline::Item::trimmed_start)
        .def(
            "frame_at_index",
            [](timeline::Item &v, const int frame) { return v.frame_at_index(frame); })
        .def("range_at_index", &timeline::Item::range_at_index)
        .def(
            "item_at_frame",
            [](timeline::Item &v, const int frame) {
                auto tmp = v.item_at_frame(frame);
                if (tmp)
                    return std::optional<timeline::Item>(*(tmp->first));
                return std::optional<timeline::Item>();
            })
        .def(
            "resolve_time",
            &timeline::Item::resolve_time,
            py::arg("time")            = utility::FrameRate(),
            py::arg("media_type")      = media::MediaType::MT_IMAGE,
            py::arg("focus")           = utility::UuidSet(),
            py::arg("must_have_focus") = false)

        .def("children", py::overload_cast<>(&timeline::Item::children), "Get children")
        .def("__len__", [](timeline::Item &v) { return v.size(); });
}

#define ADD_TIMELINE_ATOM(atom_name)                                                           \
    add_extension_message_type<xstudio::timeline::atom_name>(                                  \
        m,                                                                                     \
        #atom_name,                                                                            \
        "xstudio::timeline::" #atom_name,                                                      \
        [](py::module &mod, const std::string &name) {                                         \
            py::class_<xstudio::timeline::atom_name>(mod, name.c_str()).def(py::init<>());     \
        })

} // namespace

// This module relies on the xstudio.core module for the CAF type-id/meta object
// initialisation and for the types (Uuid, FrameRate, JsonStore etc.) that the
// timeline classes use. add_extension_message_type imports xstudio.core.
PYBIND11_MODULE(__pybind_xstudio_timeline, m) {

    m.doc() = "Pybind11 xStudio timeline module";

    py::enum_<timeline::ItemType>(m, "ItemType")
        .value("IT_NONE", timeline::ItemType::IT_NONE)
        .value("IT_GAP", timeline::ItemType::IT_GAP)
        .value("IT_CLIP", timeline::ItemType::IT_CLIP)
        .value("IT_AUDIO_TRACK", timeline::ItemType::IT_AUDIO_TRACK)
        .value("IT_VIDEO_TRACK", timeline::ItemType::IT_VIDEO_TRACK)
        .value("IT_STACK", timeline::ItemType::IT_STACK)
        .value("IT_TIMELINE", timeline::ItemType::IT_TIMELINE)
        .export_values();

    py::enum_<timeline::AudioMode>(m, "AudioMode")
        .value("AM_USE_AUDIO_STACK", timeline::AudioMode::AM_USE_AUDIO_STACK)
        .value("AM_USE_VIDEO_STACK", timeline::AudioMode::AM_USE_VIDEO_STACK)
        .export_values();

    ADD_TIMELINE_ATOM(active_range_atom);
    ADD_TIMELINE_ATOM(available_range_atom);
    ADD_TIMELINE_ATOM(bake_atom);
    ADD_TIMELINE_ATOM(duration_atom);
    ADD_TIMELINE_ATOM(erase_item_at_frame_atom);
    ADD_TIMELINE_ATOM(erase_item_atom);
    ADD_TIMELINE_ATOM(insert_item_at_frame_atom);
    ADD_TIMELINE_ATOM(insert_item_atom);
    ADD_TIMELINE_ATOM(item_atom);
    ADD_TIMELINE_ATOM(item_name_atom);
    ADD_TIMELINE_ATOM(item_lock_atom);
    ADD_TIMELINE_ATOM(item_flag_atom);
    ADD_TIMELINE_ATOM(item_marker_atom);
    ADD_TIMELINE_ATOM(item_prop_atom);
    ADD_TIMELINE_ATOM(focus_atom);
    ADD_TIMELINE_ATOM(move_item_atom);
    ADD_TIMELINE_ATOM(move_item_at_frame_atom);
    ADD_TIMELINE_ATOM(remove_item_at_frame_atom);
    ADD_TIMELINE_ATOM(remove_item_atom);
    ADD_TIMELINE_ATOM(split_item_atom);
    ADD_TIMELINE_ATOM(split_item_at_frame_atom);
    ADD_TIMELINE_ATOM(trimmed_range_atom);
    ADD_TIMELINE_ATOM(item_selection_atom);
    ADD_TIMELINE_ATOM(item_type_atom);
    ADD_TIMELINE_ATOM(audio_mode_atom);
    ADD_TIMELINE_ATOM(link_media_atom);

    add_extension_message_type<timeline::Item>(
        m, "Item", "xstudio::timeline::Item", &register_item_class);

    add_extension_message_type<timeline::ItemType>(
        m, "ItemType", "xstudio::timeline::ItemType", nullptr);

    add_extension_message_type<timeline::AudioMode>(
        m, "AudioMode", "xstudio::timeline::AudioMode", nullptr);

    add_extension_message_type<std::pair<utility::JsonStore, timeline::Item>>(
        m,
        "std::pair<xstudio::utility::JsonStore, xstudio::timeline::Item>",
        "std::pair<xstudio::utility::JsonStore, xstudio::timeline::Item>",
        nullptr);
}
