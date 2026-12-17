// SPDX-License-Identifier: Apache-2.0
#include <caf/policy/select_all.hpp>

#include "xstudio/atoms.hpp"
#include "xstudio/broadcast/broadcast_actor.hpp"
#include "xstudio/contact_sheet/contact_sheet_actor.hpp"
#include "xstudio/media/media_actor.hpp"
#include "xstudio/playhead/sub_playhead.hpp"
#include "xstudio/playhead/playhead_actor.hpp"
#include "xstudio/playhead/playhead_selection_actor.hpp"
#include "xstudio/utility/helpers.hpp"
#include "xstudio/utility/logging.hpp"
#include "xstudio/utility/uuid.hpp"

using namespace xstudio;
using namespace xstudio::utility;
using namespace xstudio::contact_sheet;
using namespace xstudio::playlist;
using namespace xstudio::subset;

ContactSheetActor::ContactSheetActor(
    caf::actor_config &cfg, const utility::JsonStore &jsn, caf::actor playlist)
    : SubsetActor(cfg, jsn, playlist) {

    Container::override_type("ContactSheet");
    init();
}

ContactSheetActor::ContactSheetActor(
    caf::actor_config &cfg, const std::string &name, const utility::Uuid &uuid, caf::actor playlist)
    : SubsetActor(cfg, name, uuid, playlist) {
    Container::override_type("ContactSheet");
    init();
}

caf::message_handler ContactSheetActor::message_handler() {

    // here we join our own events channel. The 'change_event_group' just emits
    // change events when the underlying container (i.e. the SubSet base class)
    // changes, i.e. when media is added, removed or re-ordered
    mail(get_change_event_group_atom_v)
        .request(caf::actor_cast<caf::actor>(this), infinite)
        .then(
            [=](caf::actor grp) { join_broadcast(this, grp); },
            [=](caf::error &err) {
                log_caf_error(err);
            });

    return caf::message_handler({

        [=](duplicate_atom) -> result<UuidActor> {
            // TODO
            return make_error(xstudio_error::error, "Invalid uuid");
        },
        [=](utility::event_atom, utility::change_atom) {
            // our own change event will get run when media is added, removed, or re-ordered
            // so we re-trigger the 'source_atom' call to the playhead to update its media sources
            // and therefore the compare mode for display
            playhead_created();
        }}).or_else(subset::SubsetActor::message_handler());
}

void ContactSheetActor::playhead_created() {
    if (!playhead())
        return;
    mail(playlist::get_media_atom_v)
        .request(caf::actor_cast<caf::actor>(this), infinite)
        .then(
            [=](const UuidActorVector &media) mutable {
                anon_mail(playhead::source_atom_v, media).send(playhead());
            },
            [=](caf::error &err) {
                log_caf_error(err);
            });
}

namespace {
static const char * session_list_qml = R"qml(
    import QtQuick
    import xStudio 1.0

    XsPlaylistItemBase {
        anchors.fill: parent
        iconSource: "qrc:/icons/grid_view.svg"
    }
)qml";
}

REGISTER_SESSION_OBJECT(ContactSheetActor, ContactSheet, session_list_qml)