// SPDX-License-Identifier: Apache-2.0

#include <caf/policy/select_all.hpp>
#include <caf/actor_registry.hpp>
#include <filesystem>

#include <tuple>

#include "xstudio/atoms.hpp"
#include "xstudio/broadcast/broadcast_actor.hpp"
#include "xstudio/global_store/global_store.hpp"
#include "xstudio/json_store/json_store_actor.hpp"
#include "xstudio/media/media_actor.hpp"
#include "xstudio/playhead/playhead_actor.hpp"
#include "xstudio/playhead/playhead_selection_actor.hpp"
#include "xstudio/playlist/playlist_actor.hpp"
#include "xstudio/utility/frame_list.hpp"
#include "xstudio/utility/helpers.hpp"
#include "xstudio/utility/logging.hpp"
#include "xstudio/utility/media_reference.hpp"
#include "xstudio/utility/string_helpers.hpp"

using namespace xstudio;
using namespace xstudio::global_store;
using namespace xstudio::playlist;
using namespace xstudio::utility;

namespace fs = std::filesystem;

const auto MEDIA_NOTIFY_DELAY_SLOW = std::chrono::seconds(2);
const auto MEDIA_NOTIFY_DELAY_FAST = std::chrono::milliseconds(100);

using namespace nlohmann;

void blocking_loader(
    blocking_actor *self,
    caf::typed_response_promise<std::vector<UuidActor>> rp,
    UuidActor dst,
    const caf::uri &path,
    const bool recursive,
    const FrameRate &default_rate,
    const bool auto_gather,
    const caf::actor &session,
    const utility::Uuid &before) {
    std::vector<UuidActor> result;
    std::vector<UuidActor> batched_media_to_add;

    // spdlog::error("blocking_loader uri {}", to_string(path));
    // spdlog::error("blocking_loader posix {}", uri_to_posix_path(path));

    anon_mail(playlist::loading_media_atom_v, true).send(dst.actor());

    // auto event_msg = event::Event("Loading Playlist Media {}", 0, 0, 1, {dst.uuid()});

    // event::send_event(self, event_msg);

    std::vector<std::pair<caf::uri, FrameList>> items;
    if (path.scheme() == "file" || path.scheme().empty()) {
        items = utility::scan_posix_path(uri_to_posix_path(path), recursive ? -1 : 0);
    } else {
        items.emplace_back(path, utility::FrameList());
    }
        
    std::sort(
        std::begin(items),
        std::end(items),
        [](std::pair<caf::uri, FrameList> a, std::pair<caf::uri, FrameList> b) {
            return a.first < b.first;
        });

    // event_msg.set_progress_maximum(items.size());
    // event::send_event(self, event_msg);

    for (const auto &i : items) {
        // event_msg.set_progress(event_msg.progress() + 1);
        // event::send_event(self, event_msg);

        try {
            if (is_file_supported(i.first)) {

                const caf::uri &uri         = i.first;
                const FrameList &frame_list = i.second;

                const auto uuid = Uuid::generate();
#ifdef _WIN32
                std::string ext = ltrim_char(
                    get_path_extension(to_upper_path(fs::path(uri_to_posix_path(uri)))), '.');
#else
                std::string ext =
                    ltrim_char(to_upper(fs::path(uri_to_posix_path(uri)).extension()), '.');
#endif
                const auto source_uuid = Uuid::generate();

                auto source =
                    frame_list.empty()
                        ? self->spawn<media::MediaSourceActor>(
                              (ext.empty() ? "UNKNOWN" : ext), uri, default_rate, source_uuid)
                        : self->spawn<media::MediaSourceActor>(
                              (ext.empty() ? "UNKNOWN" : ext),
                              uri,
                              frame_list,
                              default_rate,
                              source_uuid);

                // use the stem of the filepath as the name for the media item.
                // We do a further trim to the first . so that numbered paths
                // like 'some_exr.####.exr' becomes 'some_exr'
                const auto path    = fs::path(uri_to_posix_path(uri));
                auto filename_stem = path.stem().string();
                const auto dotpos  = filename_stem.find(".");
                if (dotpos && dotpos != std::string::npos) {
                    filename_stem = std::string(filename_stem, 0, dotpos);
                }

                // sometimes the frame numbers are a part of this stem, so remove them
                const std::regex spec_re("\\{[^}]+\\}");
                filename_stem = std::regex_replace(filename_stem, spec_re, "#");

                auto media =
                    self->spawn<media::MediaActor>(filename_stem, uuid, UuidActorVector());

                self->mail(

                        media::add_media_source_atom_v,
                        UuidActorVector({UuidActor(source_uuid, source)}))
                    .request(media, infinite)
                    .receive(
                        [=](bool) {},
                        [=](error &err) {
                            log_caf_error(err);
                        });

                if (auto_gather)
                    anon_mail(media_hook::gather_media_sources_atom_v, media, default_rate)
                        .send(session);

                UuidActor ua(uuid, media);

                result.emplace_back(ua);

                // this has to be done in the source creation...
                // fetching metadata can be done 'lazily' as we don't need it prior to
                // building the playlist
                // self->request(media, infinite, media_metadata::get_metadata_atom_v).receive(
                //     [=](bool){},
                //     [=](error &err) { spdlog::warn("{} {}", __PRETTY_FUNCTION__,
                //     to_string(err)); }
                // );
                // anon_mail(media_metadata::get_metadata_atom_v).send(media);

                batched_media_to_add.emplace_back(ua);

                // we batch to try and cut down thrashing..
                if (batched_media_to_add.size() == 1) {
                    anon_mail(playlist::loading_media_atom_v, true).send(dst.actor());
                    self->mail(playlist::add_media_atom_v, batched_media_to_add, before)
                        .request(dst.actor(), infinite)
                        .receive(
                            [=](const bool) mutable {},
                            [=](error &err) {
                                log_caf_error(err);
                            });
                    batched_media_to_add.clear();
                }
            } else {
                spdlog::warn("Unsupported file type {}.", to_string(i.first));
            }

        } catch (const std::exception &e) {
            spdlog::error("Failed to create media {} {}", __PRETTY_FUNCTION__, e.what());
        }
    }

    if (not batched_media_to_add.empty()) {
        self->mail(playlist::add_media_atom_v, batched_media_to_add, Uuid())
            .request(dst.actor(), infinite)
            .receive(
                [=](const bool) mutable {},
                [=](error &err) {
                    log_caf_error(err);
                });
    }
    // event_msg.set_complete();
    // event::send_event(self, event_msg);

    // this message will update the 'loading_media_atom' status of the playlist in the UI
    anon_mail(playlist::loading_media_atom_v, false).send(dst.actor());
    // self->anon_mail(//
    // media_content_changed_atom_v).delay(std::chrono::seconds(1)).send(dst.actor());
    rp.deliver(result);
}

void blocking_loader_other(
    blocking_actor *self,
    caf::typed_response_promise<std::vector<UuidActor>> rp,
    UuidActor dst,
    const caf::uri &path,
    const FrameRate &default_rate,
    const bool auto_gather,
    const caf::actor &session,
    const caf::actor &pm,
    const utility::Uuid &before) {

    anon_mail(playlist::loading_media_atom_v, true).send(dst.actor());

    self->mail(data_source::use_data_atom_v, path, default_rate, false)
        .request(pm, infinite)
        .receive(
            [=](const utility::UuidActorVector &uav) mutable {
                self->mail(playlist::add_media_atom_v, uav, before)
                    .request(dst.actor(), infinite)
                    .receive(
                        [=](const bool) mutable {
                            if (auto_gather) {
                                for (const auto &i : uav) {
                                    anon_mail(
                                        media_hook::gather_media_sources_atom_v,
                                        i.actor(),
                                        default_rate)
                                        .send(session);
                                }
                            }
                            anon_mail(loading_media_atom_v, false).send(dst.actor());
                            rp.deliver(uav);
                        },
                        [=](error &err) mutable {
                            anon_mail(loading_media_atom_v, false).send(dst.actor());
                            rp.deliver(std::move(err));
                        });
            },
            [=](error &err) mutable {
                anon_mail(loading_media_atom_v, false).send(dst.actor());
                rp.deliver(std::move(err));
            });
}


PlaylistActor::PlaylistActor(
    caf::actor_config &cfg, const utility::JsonStore &jsn, const caf::actor &session)
    : xstudio::utility::ObjectActor(cfg, "PlaylistActor"),
      Playlist(JsonStore(jsn.at("base"))),
      session_(caf::actor_cast<caf::actor_addr>(session)) {
    // deserialize actors..
    // and inject into maps..

    if (not jsn.count("store") or jsn.at("store").is_null()) {
        json_store_ = spawn<json_store::JsonStoreActor>(
            utility::Uuid::generate(), utility::JsonStore(), std::chrono::milliseconds(50));
    } else {
        json_store_ = spawn<json_store::JsonStoreActor>(
            utility::Uuid::generate(),
            JsonStore(jsn.at("store")),
            std::chrono::milliseconds(50));
    }

    if (jsn.contains("playhead")) {
        playhead_serialisation_ = jsn["playhead"];
    }

    link_to(json_store_);
    join_event_group(this, json_store_);
    // media needs to exist before we can deserialise containers.
    spdlog::stopwatch sw;

    for (const auto &[key, value] : jsn.at("actors").items()) {
        if (value.at("base").at("container").at("type") == "Media") {
            try {
                auto actor =
                    spawn<media::MediaActor>(static_cast<utility::JsonStore>(value), true);
                media_[key] = actor;
                link_to(actor);
                join_event_group(this, actor);
            } catch (const std::exception &e) {
                spdlog::error("{}", e.what());
            }
        }
    }

    set_data_value(session::mediaCountRole, int(media_.size()));
    set_data_value(session::expandedRole, Playlist::expanded());

    spdlog::debug("media loaded in {:.3} seconds.", sw);
    
    // deserialise containers
    for (const auto &[key, value] : jsn.at("actors").items()) {
        
        if (value.at("base").at("container").at("type") == "PlayheadSelection") {

            try {

                selection_actor_ = system().spawn<playhead::PlayheadSelectionActor>(
                    static_cast<utility::JsonStore>(value), caf::actor_cast<caf::actor>(this));
                link_to(selection_actor_);
                add_child(selection_actor_);

            } catch (const std::exception &e) {
                spdlog::error("{}", e.what());
            }

        } else if (value.at("base").at("container").at("type") != "Media") {

            try {

                auto actor = Container::create_session_object(
                    system(),
                    value.at("base").at("container").at("type"),
                    static_cast<utility::JsonStore>(value),
                    caf::actor_cast<caf::actor>(this));

                container_[key] = actor;
                link_to(actor);
                join_event_group(this, actor);
                if (value.at("base").at("container").at("type") == "Timeline") {
                    // link media to clips.
                    anon_mail(timeline::link_media_atom_v, media_, false).send(actor);
                }

            } catch (const std::exception &e) {
                spdlog::error("{}", e.what());
            }
        }
    }

    for (const auto &record : deserialise_legacy_container_order(
             static_cast<JsonStore>(jsn["base"]["container_tree"]))) {
        auto actor = container_.find(record.uuid_);
        if (actor != container_.end())
            anon_mail(playlist::reflag_container_atom_v, record.flag_).send(actor->second);
    }

    // Dividers have no regular actor entry, so recreate them from the
    // compatibility JSON used for playlist container order.
    for (const auto &playlist_item : deserialise_legacy_container_order(
             static_cast<JsonStore>(jsn["base"]["container_tree"]))) {
        if (playlist_item.type_ == "ContainerDivider") {

            try {

                // this is where Dividers are made
                auto actor = Container::create_session_object(
                    system(),
                    playlist_item.type_,
                    playlist_item.name_,
                    playlist_item.uuid_,
                    caf::actor_cast<caf::actor>(this));
                anon_mail(playlist::reflag_container_atom_v, playlist_item.flag_).send(actor);
                container_[playlist_item.uuid_] = actor;

                // Track dividers because they remain embedded in the legacy
                // compatibility JSON rather than the normal actor map on disk.
                dividers_.insert(playlist_item.uuid_);

            } catch (const std::exception &e) {
                spdlog::error("{}", e.what());
            }
        }
    }

    init();
}

PlaylistActor::PlaylistActor(
    caf::actor_config &cfg,
    const std::string &name,
    const utility::Uuid &uuid,
    const caf::actor &session)
    : xstudio::utility::ObjectActor(cfg, "PlaylistActor", name, uuid),
      Playlist(name),
      session_(caf::actor_cast<caf::actor_addr>(session)) {

    if (not uuid.is_null())
        Playlist::set_uuid(uuid);

    json_store_ = spawn<json_store::JsonStoreActor>(
        utility::Uuid::generate(), utility::JsonStore(), std::chrono::milliseconds(50));
    link_to(json_store_);
    join_event_group(this, json_store_);
    init();
}

caf::message_handler PlaylistActor::default_event_handler() {
    return caf::message_handler(
               {[=](utility::event_atom, change_atom) {},
                [=](utility::event_atom, add_media_atom, const utility::UuidActorVector &) {},
                [=](utility::event_atom, loading_media_atom, const bool) {},
                [=](utility::event_atom, create_divider_atom, const utility::Uuid &) {},
                [=](utility::event_atom, create_group_atom, const utility::Uuid &) {},
                [=](utility::event_atom,
                    reflag_container_atom,
                    const utility::Uuid &,
                    const std::string &) {},
                [=](utility::event_atom, remove_container_atom, const utility::Uuid &) {},
                [=](utility::event_atom,
                    rename_container_atom,
                    const utility::Uuid &,
                    const std::string &) {},
                [=](json_store::update_atom,
                    const JsonStore &,
                    const std::string &,
                    const JsonStore &) {},
                [=](json_store::update_atom, const JsonStore &) {},
                [=](utility::event_atom,
                    create_session_object_atom,
                    const std::string &type,
                    const utility::UuidActor &) {},
                [=](utility::event_atom, notification_atom, const caf::actor &,const JsonStore &jsn) {},

                [=](utility::event_atom,
                    media_content_changed_atom,
                    const utility::UuidActorVector &) {},
                [=](utility::event_atom,
                    move_container_atom,
                    const Uuid &,
                    const Uuid &,
                    const bool) {}})
        .or_else(NotificationHandler::default_event_handler())
        .or_else(Container::default_event_handler());
}

caf::message_handler PlaylistActor::message_handler() {
    return caf::message_handler{
        [=](xstudio::broadcast::broadcast_down_atom, const caf::actor_addr &) {},

        make_ignore_error_handler(),

        [=](broadcast::join_broadcast_atom) -> caf::actor { return playlist_broadcast_; },

        [=](playlist::add_media_atom, utility::event_atom) {
            // delayed add media event..
            if (not delayed_add_media_.empty()) {
                mail(utility::event_atom_v, add_media_atom_v, delayed_add_media_)
                    .send(Playlist::event_group());
                mail(utility::event_atom_v, add_media_atom_v, delayed_add_media_)
                    .send(playlist_broadcast_);
                // spdlog::warn("delayed update {}", delayed_add_media_.size());
                delayed_add_media_.clear();
            }
        },

        [=](utility::event_atom, notification_atom, const JsonStore &jsn) {
            auto src     = caf::actor_cast<caf::actor>(current_sender());
            mail(utility::event_atom_v, notification_atom_v, src, jsn).send(Playlist::event_group());
        },

        [=](utility::event_atom,
            timeline::item_atom,
            const utility::JsonStore &update,
            const bool hidden) {},

        [=](add_media_atom,
            const std::string &name,
            const caf::uri &uri,
            const FrameList &frame_list,
            const utility::FrameRate &rate,
            const utility::UuidActor &uuid_before) {
            const auto uuid = Uuid::generate();
#ifdef _WIN32
            std::string ext =
                ltrim_char(to_upper_path(fs::path(uri_to_posix_path(uri)).extension()), '.');
#else
            std::string ext =
                ltrim_char(to_upper(fs::path(uri_to_posix_path(uri)).extension()), '.');
#endif
            const auto source_uuid = Uuid::generate();

            auto source =
                frame_list.empty()
                    ? spawn<media::MediaSourceActor>(
                          (ext.empty() ? "UNKNOWN" : ext), uri, rate, source_uuid)
                    : spawn<media::MediaSourceActor>(
                          (ext.empty() ? "UNKNOWN" : ext), uri, frame_list, rate, source_uuid);

            auto media = spawn<media::MediaActor>(
                name, uuid, UuidActorVector({UuidActor(source_uuid, source)}));

            if (auto_gather_sources_)
                anon_mail(media_hook::gather_media_sources_atom_v, media, rate)
                    .send(actor_cast<caf::actor>(session_));

            return mail(add_media_atom_v, UuidActor(uuid, media), uuid_before)
                .delegate(actor_cast<caf::actor>(this));
        },

        [=](add_media_atom,
            const std::string &name,
            const caf::uri &uri,
            const utility::Uuid &uuid_before) {
            return mail(add_media_atom_v, name, uri, FrameList(), uuid_before)
                .delegate(actor_cast<caf::actor>(this));
        },

        // this should not be required... we should be able to delegate, but it doesn't work..
        [=](add_media_atom atom,
            const std::string &name,
            const caf::uri &uri,
            const FrameList &frame_list,
            const utility::Uuid &uuid_before) {
            // delegate(
            //     actor_cast<caf::actor>(this),
            //     atom,
            //     name,
            //     uri,
            //     frame_list,
            //     Playlist::media_rate(),
            //     uuid_before);

            const auto uuid = Uuid::generate();
            std::string ext = ltrim_char(
                to_upper(fs::path(uri_to_posix_path(uri)).extension().string()), '.');
            const auto source_uuid = Uuid::generate();

            auto source =
                frame_list.empty()
                    ? spawn<media::MediaSourceActor>(
                          (ext.empty() ? "UNKNOWN" : ext), uri, Playlist::media_rate(), source_uuid)
                    : spawn<media::MediaSourceActor>(
                          (ext.empty() ? "UNKNOWN" : ext),
                          uri,
                          frame_list,
                          Playlist::media_rate(),
                          source_uuid);

            auto media = spawn<media::MediaActor>(
                name, uuid, UuidActorVector({UuidActor(source_uuid, source)}));

            if (auto_gather_sources_)
                anon_mail(media_hook::gather_media_sources_atom_v, media, Playlist::media_rate())
                    .send(actor_cast<caf::actor>(session_));

            return mail(add_media_atom_v, UuidActor(uuid, media), uuid_before)
                .delegate(actor_cast<caf::actor>(this));
        },

        [=](add_media_atom atom,
            const caf::uri &path,
            const bool recursive,
            const utility::Uuid &uuid_before) {
            return mail(atom, path, recursive, Playlist::media_rate(), uuid_before)
                .delegate(actor_cast<caf::actor>(this));
        },

        [=](add_media_with_subsets_atom,
            const caf::uri &path,
            const utility::Uuid &uuid_before) -> result<std::vector<UuidActor>> {
            auto rp = make_response_promise<std::vector<utility::UuidActor>>();
            recursive_add_media_with_subsets(rp, path, uuid_before);
            return rp;
        },

        [=](add_media_atom atom,
            const std::string &name,
            const utility::UuidActor &uuid_before) -> UuidActor {
            const auto uuid   = Uuid::generate();
            auto media        = spawn<media::MediaActor>(name, uuid, UuidActorVector());
            auto ua           = UuidActor(uuid, media);
            media_[ua.uuid()] = media;
            join_event_group(this, media);
            link_to(media);
            Playlist::insert_media(uuid, uuid_before);
            anon_mail(utility::add_children_atom_v, ua, uuid_before).send(media_list_);
            set_data_value(session::mediaCountRole, int(Playlist::num_media_items()));

            delayed_add_media_.push_back(ua);
            mail(playlist::add_media_atom_v, utility::event_atom_v)
                .delay(MEDIA_NOTIFY_DELAY_FAST)
                .send(this);

            // mail(utility::event_atom_v, add_media_atom_v,
            // UuidActorVector({ua})).send(Playlist::event_group()); mail(utility::event_atom_v,
            // add_media_atom_v, UuidActorVector({ua})).send(playlist_broadcast_);
            // send_content_changed_event();
            Playlist::send_changed();
            return ua;
        },


        [=](add_media_atom atom,
            const std::vector<std::string> &names,
            const utility::UuidActor &uuid_before) -> UuidActorVector {
            UuidActorVector result;
            for (const auto &name : names) {
                const auto uuid = Uuid::generate();
                auto media      = spawn<media::MediaActor>(name, uuid, UuidActorVector());
                auto ua         = UuidActor(uuid, media);
                result.emplace_back(ua);
                media_[ua.uuid()] = media;
                join_event_group(this, media);
                link_to(media);
                Playlist::insert_media(uuid, uuid_before);
            }

            anon_mail(utility::add_children_atom_v, result, uuid_before).send(media_list_);
            set_data_value(session::mediaCountRole, int(Playlist::num_media_items()));

            delayed_add_media_.insert(delayed_add_media_.end(), result.begin(), result.end());

            mail(playlist::add_media_atom_v, utility::event_atom_v)
                .delay(MEDIA_NOTIFY_DELAY_FAST)
                .send(this);

            // mail(utility::event_atom_v, add_media_atom_v, result).send(Playlist::event_group());
            // mail(utility::event_atom_v, add_media_atom_v, result).send(playlist_broadcast_);

            send_content_changed_event();
            Playlist::send_changed();
            return result;
        },

        [=](add_media_atom atom,
            UuidActor ua, // the MediaActor
            const utility::UuidList &final_ordered_uuid_list,
            utility::Uuid before) -> result<UuidActor> {
            auto rp = make_response_promise<UuidActor>();
            // This handler lets us build a playlist of a given order, even when
            // we add the media in an out of order way. We generate Uuids for the
            // MediaActors that will be used to build the playlist *before* the
            // actual MediaActors are built and added - we pass in the ordered
            // list of Uuids when adding each MediaActor so we can insert it
            // into the correct point as the playlist is being built.
            //
            // This is used in ShotgunDataSourceActor, for example

            const utility::UuidList media = Playlist::media();

            // get an iterator to the uuid of the next MediaActor item that has
            // been (or will be) added to this playlist
            auto next = std::find(
                final_ordered_uuid_list.begin(), final_ordered_uuid_list.end(), ua.uuid());
            if (next != final_ordered_uuid_list.end())
                next++;

            while (next != final_ordered_uuid_list.end()) {

                // has 'next' already been added to this playlist?
                auto q = std::find(media.begin(), media.end(), *next);
                if (q != media.end()) {
                    // yes - we know where to insert the incoming MediaActor
                    before = *q;
                    break;
                }
                // keep looking
                next++;
            }

            // Note we can't use delegate(this, add_media_atom_v, ua, before)
            // to enact the adding, because it might happen *after* we get
            // another of these add_media messages which would then mess up the
            // ordering algorithm
            // we batch notifying of media if size if greater than 50
            add_media(ua, before, final_ordered_uuid_list.size() > 50, rp);

            return rp;
        },

        [=](add_media_atom,
            UuidActor ua,
            const utility::Uuid &uuid_before) -> result<UuidActor> {
            auto rp = make_response_promise<UuidActor>();
            add_media(ua, uuid_before, false, rp);
            return rp;
        },

        [=](add_media_atom,
            caf::actor actor,
            const utility::Uuid &uuid_before) -> result<UuidActor> {
            auto rp = make_response_promise<UuidActor>();
            // we block other requests, as we don't wat the order beening messed up.
            mail(uuid_atom_v)
                .request(actor, infinite)
                .await(
                    [=](const utility::Uuid &uuid) mutable {
                        // hmm this is going to knacker ordering..
                        mail(add_media_atom_v, UuidActor(uuid, actor), uuid_before)
                            .request(actor_cast<caf::actor>(this), infinite)
                            .then(
                                [=](const utility::UuidActor &ua) mutable { rp.deliver(ua); },
                                [=](error &err) mutable { rp.deliver(std::move(err)); });
                    },
                    [=](error &err) mutable { rp.deliver(std::move(err)); });

            return rp;
        },

        [=](add_media_atom,
            const caf::uri &path,
            const bool recursive,
            const utility::FrameRate &rate,
            const utility::Uuid &uuid_before) -> result<std::vector<UuidActor>> {
            auto rp = make_response_promise<std::vector<UuidActor>>();

            mail(utility::event_atom_v, loading_media_atom_v, true).send(Playlist::event_group());

            if (path.scheme() == "file" or path.scheme().find("http") == 0 or path.scheme().find("xstudio") == 0) {
                spawn(
                    blocking_loader,
                    rp,
                    UuidActor(Playlist::uuid(), actor_cast<caf::actor>(this)),
                    path,
                    recursive,
                    rate,
                    auto_gather_sources_,
                    actor_cast<caf::actor>(session_),
                    uuid_before);

            } else {
                // Unrecognised URI scheme, so see if one of the plugins can do something with
                // it
                auto pm = system().registry().template get<caf::actor>(plugin_manager_registry);
                spawn(
                    blocking_loader_other,
                    rp,
                    UuidActor(Playlist::uuid(), actor_cast<caf::actor>(this)),
                    path,
                    rate,
                    auto_gather_sources_,
                    actor_cast<caf::actor>(session_),
                    pm,
                    uuid_before);
            }

            return rp;
        },

        [=](add_media_atom,
            const std::vector<UuidActor> &ma,
            const utility::Uuid &uuid_before) -> result<bool> {
            // before we can add media actors, we have to make sure the detail has been acquired
            // so that the duration of the media is known. This is because the playhead will
            // update and build a timeline as soon as the playlist notifies of change, so the
            // duration and frame rate must be known up-front
            auto rp           = make_response_promise<bool>();
            std::vector<UuidActor> media_actors;
            for (const auto &media : ma) {
                if (!media_.count(media.uuid())) {
                    media_actors.push_back(media);
                }
            }
            if (media_actors.empty()) {
                rp.deliver(true);
                return rp;
            }
            auto source_count = std::make_shared<int>();
            (*source_count)   = media_actors.size();

            // add to lis first, then lazy update..

            for (auto i : media_actors) {
                media_[i.uuid()] = i.actor();
                link_to(i.actor());
                Playlist::insert_media(i.uuid(), uuid_before);
                join_event_group(this, i.actor());
            }
            anon_mail(utility::add_children_atom_v, media_actors, uuid_before).send(media_list_);
            set_data_value(session::mediaCountRole, int(Playlist::num_media_items()));


            // async caf system means we reverse iterate through our list and use 'await' so
            // that we are guaranteed to add them (in the innermost request response) in the
            // correct order
            for (auto i : media_actors) {
                mail(media::acquire_media_detail_atom_v, Playlist::playhead_rate())
                    .request(i.actor(), infinite)
                    .then(

                        [=](const bool) mutable {
                            mail(media_hook::get_media_hook_atom_v)
                                .request(i.actor(), infinite)
                                .then(
                                    [=](bool) mutable {
                                        // media_[media_actor.first] = media_actor.second;
                                        // link_to(media_actor.second);
                                        // Playlist::insert_media(media_actor.first, uuid_before);

                                        (*source_count)--;
                                        if (!(*source_count)) {
                                            // we're done!
                                            // send_content_changed_event();
                                            if (is_in_viewer_)
                                                open_media_reader(media_actors[0].actor());
                                            rp.deliver(true);

                                            delayed_add_media_.insert(
                                                delayed_add_media_.end(),
                                                media_actors.begin(),
                                                media_actors.end());

                                            mail(
                                                playlist::add_media_atom_v,
                                                utility::event_atom_v)
                                                .delay(MEDIA_NOTIFY_DELAY_FAST)
                                                .send(this);

                                            // mail(//     utility::event_atom_v,
                                            //     add_media_atom_v,
                                            //     media_actors).send(// Playlist::event_group());
                                            // mail(//     utility::event_atom_v,
                                            //     add_media_atom_v,
                                            //     media_actors).send(// playlist_broadcast_);
                                        }
                                    },
                                    [=](error &err) mutable {
                                        log_caf_error(err);
                                        (*source_count)--;
                                        if (!(*source_count)) {
                                            // we're done!
                                            // send_content_changed_event();
                                            if (is_in_viewer_)
                                                open_media_reader(media_actors[0].actor());
                                            rp.deliver(true);
                                        }
                                    });
                        },
                        [=](error &err) mutable {
                            log_caf_error(err);
                            (*source_count)--;
                            if (!(*source_count)) {
                                // we're done!
                                // send_content_changed_event();
                                if (is_in_viewer_)
                                    open_media_reader(media_actors[0].actor());
                                rp.deliver(true);
                            }
                            // rp.deliver(std::move(err));
                        });
            }
            return rp;
        },

        [=](utility::event_atom,
            media::add_media_source_atom,
            const utility::UuidActorVector &) {},

        [=](convert_session_object_atom,
            const std::string &type,
            utility::Uuid uuid,
            const std::string &name,
            const utility::Uuid &uuid_before) -> result<utility::UuidUuidActor> {
            auto rp = make_response_promise<utility::UuidUuidActor>();

            mail(create_session_object_atom_v, type, name, uuid_before, false)
                .request(actor_cast<caf::actor>(this), infinite)
                .then(
                    [=](const utility::UuidUuidActor &result) mutable {
                        rp.deliver(result);
                        // clone data from target and inject into new actor
                        auto src_container = container_.find(uuid);
                        if (src_container != container_.end()) {
                            auto source_actor = src_container->second;
                            mail(get_media_atom_v)
                                .request(source_actor, infinite)
                                .then(
                                    [=](const std::vector<UuidActor> &media) mutable {
                                        anon_mail(add_media_atom_v, media, Uuid())
                                            .send(result.second.actor());
                                        mail(detail_atom_v)
                                            .request(source_actor, infinite)
                                            .then(
                                                [=](const ContainerDetail &detail) mutable {
                                                    anon_mail(
                                                        reflag_container_atom_v,
                                                        detail.flag_,
                                                        result.first)
                                                        .send(actor_cast<caf::actor>(this));
                                                },
                                                [=](error &err) mutable {
                                                    log_caf_error(err);
                                                });
                                    },
                                    [=](error &err) mutable {
                                        log_caf_error(err);
                                    });
                        }
                    },

                    [=](error &err) mutable { rp.deliver(std::move(err)); });

            return rp;
        },

        [=](copy_container_atom atom, caf::actor bookmarks) -> result<utility::CopyResult> {
            auto rp = make_response_promise<utility::CopyResult>();

            copy_container(std::vector<utility::Uuid>(), bookmarks, rp);
            return rp;
        },

        [=](copy_container_atom,
            const std::vector<utility::Uuid> &cuuids,
            caf::actor bookmarks) -> result<utility::CopyResult> {
            auto rp = make_response_promise<utility::CopyResult>();

            copy_container(cuuids, bookmarks, rp);

            return rp;
        },

        [=](create_session_object_atom,
            const std::string &type,
            const std::string &name,
            const utility::Uuid &uuid_before,
            const bool into) -> result<utility::UuidUuidActor> {
            // try insert as requested, but add to end if it fails.
            auto rp    = make_response_promise<utility::UuidUuidActor>();
            const auto uuid = utility::Uuid::generate();
            auto actor = Container::create_session_object(
                system(),
                type,
                name,
                uuid,
                caf::actor_cast<caf::actor>(this)
            );
            anon_mail(playhead::playhead_rate_atom_v, Playlist::playhead_rate()).send(actor);
            create_container(actor, rp, uuid_before, into);
            return rp;
        },

        [=](create_container_atom,
            caf::actor actor,
            const utility::Uuid &uuid_before,
            const bool into) -> result<utility::UuidUuidActor> {
            // try insert as requested, but add to end if it fails.
            auto rp = make_response_promise<utility::UuidUuidActor>();
            create_container(actor, rp, uuid_before, into);
            return rp;
        },

        [=](create_divider_atom,
            const std::string &name,
            const utility::Uuid &uuid_before,
            const bool into) -> result<Uuid> {
            if (into)
                return make_error(xstudio_error::error, "Nested containers are unsupported");
            auto uuid  = Uuid::generate();
            auto actor = Container::create_session_object(
                system(),
                "ContainerDivider",
                name,
                uuid,
                caf::actor_cast<caf::actor>(this));
            container_[uuid] = actor;
            dividers_.insert(uuid);
            link_to(actor);
            Playlist::insert_container(uuid, uuid_before);
            anon_mail(
                utility::add_children_atom_v, utility::UuidActor(uuid, actor), uuid_before)
                .send(child_containers_);
            mail(utility::event_atom_v, create_divider_atom_v, uuid)
                .send(Playlist::event_group());
            Playlist::send_changed();
            return uuid;
        },

        [=](create_group_atom, const std::string &, const utility::Uuid &) -> result<Uuid> {
            return make_error(xstudio_error::error, "ContainerGroup is no longer supported");
        },

        [=](create_session_object_atom,
            const std::string &type,
            const std::string &name,
            const utility::FrameRate &rate,
            const utility::Uuid &uuid_before,
            const bool into,
            const bool with_tracks) -> result<utility::UuidUuidActor> {

            // try insert as requested, but add to end if it fails.
            auto rp    = make_response_promise<utility::UuidUuidActor>();
            const auto uuid = utility::Uuid::generate();

            auto actor = Container::create_session_object(
                    system(),
                    type,
                    name,
                    uuid,
                    caf::actor_cast<caf::actor>(this));

            if (type == "Timeline") {
                mail(rate_atom_v, (rate == timebase::k_flicks_zero_seconds ? Playlist::media_rate() : rate), true).request(actor, caf::infinite).then(
                    [=](bool) mutable {
                        if (with_tracks) {
                            anon_mail(timeline::insert_item_atom_v, true).send(actor);
                        }
                        create_container(actor, rp, uuid_before, into);
                    },
                    [=](const caf::error &err) mutable {
                        rp.deliver(err);
                    });
            } else {
                create_container(actor, rp, uuid_before, into);
            }
            // anon_mail(playhead::playhead_rate_atom_v, Playlist::playhead_rate()).send(actor);
            return rp;
        },

        [=](create_session_object_atom,
            const std::string &type,
            const std::string &name,
            const utility::Uuid &uuid_before,
            const bool into,
            const bool with_tracks) {
            return mail(
                create_session_object_atom_v,
                type,
                name,
                Playlist::media_rate(),
                uuid_before,
                into,
                with_tracks).delegate(caf::actor_cast<caf::actor>(this));
        },

        [=](json_store::get_json_atom atom, const std::string &path) {
            return mail(atom, path).delegate(json_store_);
        },

        [=](json_store::get_json_atom atom) { return mail(atom).delegate(json_store_); },

        [=](json_store::set_json_atom atom, const JsonStore &json, const std::string &path) {
            return mail(atom, json, path).delegate(json_store_);
        },

        [=](duplicate_atom,
            caf::actor src_bookmarks,
            caf::actor dst_bookmarks) -> result<UuidActor> {
            auto rp = make_response_promise<UuidActor>();

            duplicate(rp, src_bookmarks, dst_bookmarks);

            return rp;
        },

        // is this actually used ?
        [=](duplicate_atom,
            caf::actor src_bookmarks,
            caf::actor dst_bookmarks,
            const bool /*include_self*/) -> result<std::pair<UuidActor, UuidActor>> {
            auto rp = make_response_promise<std::pair<UuidActor, UuidActor>>();
            mail(duplicate_atom_v, src_bookmarks, dst_bookmarks)
                .request(actor_cast<caf::actor>(this), infinite)
                .then(
                    [=](const UuidActor &result) mutable {
                        rp.deliver(
                            std::make_pair(
                                UuidActor(Playlist::uuid(), actor_cast<caf::actor>(this)), result));
                    },

                    [=](error &err) mutable { rp.deliver(std::move(err)); });

            return rp;
        },

        [=](duplicate_container_atom,
            const utility::Uuid &uuid,
            const utility::Uuid &uuid_before,
            const bool into) -> result<UuidVector> {
            // may just be cosmetic, or possible involve actors.
            auto rp = make_response_promise<UuidVector>();
            if (Playlist::has_container(uuid)) {
                duplicate_container(rp, uuid, uuid_before, into);
                return rp;
            }
            return make_error(xstudio_error::error, "Invalid uuid");
        },

        [=](utility::event_atom,
            playlist::reflag_container_atom,
            const utility::Uuid &,
            const std::tuple<std::string, std::string> &) {},

        [=](utility::event_atom,
            bookmark::bookmark_change_atom,
            const utility::Uuid & /*bookmark_uuid*/) {},
        [=](utility::event_atom,
            bookmark::bookmark_change_atom,
            const utility::Uuid &,
            const utility::UuidList &) {},
        [=](utility::event_atom, media::media_status_atom, const media::MediaStatus ms) {},

        [=](utility::event_atom,
            media::media_display_info_atom,
            const utility::JsonStore &,
            caf::actor_addr &) {},

        [=](utility::event_atom, timeline::audio_mode_atom, const timeline::AudioMode am) {
            // forwarding audio mode change event from timeline to session
            mail(
                utility::event_atom_v,
                timeline::audio_mode_atom_v,
                am,
                caf::actor_cast<caf::actor>(current_sender()),
                caf::actor_cast<caf::actor>(this))
                .send(Playlist::event_group());
        },

        [=](xstudio::utility::event_atom atom1,
            xstudio::utility::change_atom atom2,
            xstudio::timeline::clip_edited_status_atom atom3,
            const utility::Uuid &clip_id,
            const int status,
            const utility::Uuid &track_id,
            const utility::Uuid &stack_id,
            const utility::Uuid &timeline_id) {
            // forwarding clip edited status change event from timeline to session
            // there MUST be a better way!!!
            /*mail(atom1, atom2, atom3, clip_id, status, track_id, stack_id, timeline_id, Playlist::uuid())
                .send(Playlist::event_group());*/
        },        

        [=](utility::event_atom, utility::change_atom, media::rotation_atom, float) {},

        [=](utility::event_atom, media::media_display_info_atom, const utility::JsonStore &a) {
            mail(
                utility::event_atom_v,
                media::media_display_info_atom_v,
                a,
                caf::actor_cast<caf::actor_addr>(current_sender()))
                .send(Playlist::event_group());
        },

        [=](utility::event_atom,
            media::current_media_source_atom,
            UuidActor &,
            const media::MediaType) {
            Playlist::send_changed();
            mail(utility::event_atom_v, utility::change_atom_v).send(change_event_group_);
        },

        [=](get_change_event_group_atom) -> caf::actor { return change_event_group_; },

        [=](get_container_atom) -> JsonStore { return container_model_json(); },

        // unused..// [=](get_container_atom, const utility::Uuid &uuid) -> result<caf::actor>
        // {// if(container_.count(uuid))//         return container_[uuid];//  return
        // make_error(xstudio_error::error, "Invalid uuid");// },
        [=](get_container_atom, const Uuid &uuid) -> caf::result<UuidActor> {
            auto found = container_.find(uuid);
            if (found == container_.end())
                return make_error(xstudio_error::error, "Container not found");
            return UuidActor(uuid, found->second);
        },

        [=](get_container_atom, const bool) -> std::vector<UuidActor> {
            std::vector<UuidActor> actors;
            for (const auto &uuid : Playlist::containers()) {
                auto found = container_.find(uuid);
                if (found != container_.end())
                    actors.emplace_back(uuid, found->second);
            }
            return actors;
        },

        [=](get_media_atom) -> std::vector<UuidActor> {
            std::vector<UuidActor> actors;
            for (const auto &i : Playlist::media())
                actors.emplace_back(i, media_.at(i));
            return actors;
        },

        [=](media::current_media_source_atom)
            -> caf::result<std::vector<std::pair<UuidActor, std::pair<UuidActor, UuidActor>>>> {
            auto rp = make_response_promise<
                std::vector<std::pair<UuidActor, std::pair<UuidActor, UuidActor>>>>();
            if (not media_.empty()) {
                fan_out_request<policy::select_all>(
                    map_value_to_vec(media_), infinite, media::current_media_source_atom_v)
                    .then(
                        [=](const std::vector<
                            std::pair<UuidActor, std::pair<UuidActor, UuidActor>>>
                                details) mutable { rp.deliver(details); },
                        [=](error &err) mutable { rp.deliver(std::move(err)); });
            } else {
                rp.deliver(
                    std::vector<std::pair<UuidActor, std::pair<UuidActor, UuidActor>>>());
            }
            return rp;
        },

        [=](get_media_atom,
            const utility::UuidList &selection) -> result<std::vector<UuidActor>> {
            std::vector<UuidActor> actors;
            for (const auto &i : selection) {
                if (media_.find(i) == media_.end()) {
                    return make_error(
                        xstudio_error::error,
                        "Request for media with given uuid not found in this playlist.");
                }
                actors.emplace_back(i, media_.at(i));
            }
            return actors;
        },

        [=](get_media_atom, const bool) -> result<std::vector<ContainerDetail>> {
            if (not media_.empty()) {
                auto rp = make_response_promise<std::vector<ContainerDetail>>();
                // collect media data..
                fan_out_request<policy::select_all>(
                    map_value_to_vec(media_), infinite, utility::detail_atom_v)
                    .then(
                        [=](const std::vector<ContainerDetail> details) mutable {
                            std::vector<ContainerDetail> reordered_details;

                            for (const auto &i : Playlist::media()) {
                                for (const auto &ii : details) {
                                    if (ii.uuid_ == i) {
                                        reordered_details.push_back(ii);
                                        break;
                                    }
                                }
                            }

                            rp.deliver(reordered_details);
                        },
                        [=](error &err) mutable { rp.deliver(std::move(err)); });

                return rp;
            }
            std::vector<ContainerDetail> result;
            return result;
        },

        [=](get_media_atom, const utility::Uuid &uuid) -> result<caf::actor> {
            if (media_.count(uuid))
                return media_.at(uuid);
            return make_error(xstudio_error::error, "Invalid uuid");
        },

        [=](get_media_atom, const utility::Uuid &uuid, bool /*return_null*/) -> caf::actor {
            if (media_.count(uuid))
                return media_.at(uuid);
            return caf::actor();
        },

        [=](media::get_media_source_atom,
            const utility::Uuid &uuid,
            bool return_null) -> result<caf::actor> {
            auto rp = make_response_promise<caf::actor>();
            // collect media data..
            std::vector<caf::actor> actors;
            for (const auto &i : media_)
                actors.push_back(i.second);

            if (actors.empty()) {
                if (return_null) {
                    rp.deliver(caf::actor());
                } else {
                    rp.deliver(make_error(xstudio_error::error, "No matching media source"));
                }
                return rp;
            }

            fan_out_request<policy::select_all>(
                actors, infinite, media::get_media_source_atom_v, uuid, true)
                .then(
                    [=](const std::vector<caf::actor> matching_sources) mutable {
                        for (auto &a : matching_sources) {
                            if (a) {
                                rp.deliver(a);
                                return;
                            }
                        }
                        if (return_null) {
                            rp.deliver(caf::actor());
                        } else {
                            rp.deliver(
                                make_error(xstudio_error::error, "No matching media source"));
                        }
                    },
                    [=](caf::error &err) mutable { rp.deliver(err); });

            return rp;
        },

        [=](filter_media_atom, const std::string &filter_string) -> result<utility::UuidList> {
            // for each media item in the playlist, check if any fields in the
            // 'media display info' for the media matches filter_string. If
            // it does, include it in the result. We have to do some awkward
            // shenanegans thanks to async requests ... the usual stuff!!

            if (filter_string.empty())
                return Playlist::media();

            auto rp = make_response_promise<utility::UuidList>();
            // share ptr to store result for each media piece (in order)
            auto vv = std::make_shared<std::vector<Uuid>>(Playlist::media().size());
            // keep count of responses with this
            auto ct                        = std::make_shared<int>(Playlist::media().size());
            const auto filter_string_lower = utility::to_lower(filter_string);

            int idx = 0;
            for (const auto &uuid : Playlist::media()) {
                UuidActor media(uuid, media_.at(uuid));
                mail(media::media_display_info_atom_v)
                    .request(media.actor(), infinite)
                    .then(
                        [=](const utility::JsonStore &media_display_info) mutable {
                            if (media_display_info.is_array()) {
                                for (size_t i = 0; i < media_display_info.size(); ++i) {
                                    std::string data = media_display_info[i].dump();
                                    if (utility::to_lower(data).find(filter_string_lower) !=
                                        std::string::npos) {
                                        (*vv)[idx] = media.uuid();
                                        break;
                                    }
                                }
                            }
                            (*ct)--;
                            if (*ct == 0) {
                                utility::UuidList r;
                                for (const auto &v : *vv) {
                                    if (!v.is_null()) {
                                        r.push_back(v);
                                    }
                                }
                                rp.deliver(r);
                            }
                        },
                        [=](caf::error &err) mutable {
                            (*ct)--;
                            if (*ct == 0) {
                                utility::UuidList r;
                                for (const auto &v : *vv) {
                                    if (!v.is_null()) {
                                        r.push_back(v);
                                    }
                                }
                                rp.deliver(r);
                            }
                        });
                idx++;
            }
            return rp;
        },

        [=](get_next_media_atom,
            const utility::Uuid &after_this_uuid,
            int skip_by,
            const std::string &filter_string) -> result<UuidActor> {
            auto rp = make_response_promise<UuidActor>();

            mail(filter_media_atom_v, filter_string)
                .request(caf::actor_cast<caf::actor>(this), infinite)
                .then(
                    [=](const utility::UuidList &media) mutable {
                        if (skip_by > 0) {
                            auto i = std::find(media.begin(), media.end(), after_this_uuid);
                            if (i == media.end()) {
                                // not found!
                                rp.deliver(make_error(
                                    xstudio_error::error,
                                    "playlist::get_next_media_atom called with uuid that is "
                                    "not in "
                                    "playlist"));
                            }
                            while (skip_by--) {
                                i++;
                                if (i == media.end()) {
                                    i--;
                                    break;
                                }
                            }
                            if (media_.count(*i))
                                rp.deliver(UuidActor(*i, media_.at(*i)));

                        } else {
                            auto i = std::find(media.rbegin(), media.rend(), after_this_uuid);
                            if (i == media.rend()) {
                                // not found!
                                rp.deliver(make_error(
                                    xstudio_error::error,
                                    "playlist::get_next_media_atom called with uuid that is "
                                    "not in "
                                    "playlist"));
                            }
                            while (skip_by++) {
                                i++;
                                if (i == media.rend()) {
                                    i--;
                                    break;
                                }
                            }

                            if (media_.count(*i))
                                rp.deliver(UuidActor(*i, media_.at(*i)));
                        }
                    },
                    [=](caf::error &err) mutable { rp.deliver(err); });
            return rp;
        },

        [=](insert_container_atom,
            const utility::CopyResult &cr,
            const utility::Uuid &before,
            const bool into) -> result<UuidVector> {
            auto rp = make_response_promise<UuidVector>();
            if (into) {
                rp.deliver(make_error(
                    xstudio_error::error, "Nested containers are unsupported"));
                return rp;
            }

            // for(const auto &m : cr.media_)
            //     spdlog::warn("add new media {} {}", to_string(m.first), to_string(m.second));

            mail(playlist::add_media_atom_v, cr.media_, utility::Uuid())
                .request(actor_cast<caf::actor>(this), infinite)
                .then(
                    [=](const bool) mutable {
                        // now add containers actors and remap sources.
                        caf::scoped_actor sys(system());
                        for (const auto &i : cr.containers_) {
                            container_[i.uuid()] = i.actor();
                            link_to(i.actor());
                            join_event_group(this, i.actor());
                            auto detail = request_receive<ContainerDetail>(
                                *sys, i.actor(), detail_atom_v);
                            if (detail.type_ == "ContainerDivider")
                            {
                                dividers_.insert(i.uuid());
                                mail(
                                    utility::event_atom_v,
                                    create_divider_atom_v,
                                    i.uuid())
                                    .send(Playlist::event_group());
                            } else {
                                mail(
                                    utility::event_atom_v,
                                    create_session_object_atom_v,
                                    detail.type_,
                                    i)
                                    .send(Playlist::event_group());
                            }
                            if (cr.container_uuids_.size() == cr.containers_.size()) {
                                Playlist::insert_container(i.uuid(), before);
                                anon_mail(
                                    utility::add_children_atom_v, i, before)
                                    .send(child_containers_);
                            }
                            anon_mail(
                                playhead::source_atom_v,
                                actor_cast<caf::actor>(this),
                                cr.media_map_)
                                .send(i.actor());
                        }
                        Playlist::send_changed();
                        rp.deliver(cr.container_uuids_);
                    },
                    [=](error &err) mutable {
                        log_caf_error(err);
                    });
            return rp;
        },

        [=](loading_media_atom atom, bool is_loading) {
            mail(utility::event_atom_v, atom, is_loading).send(Playlist::event_group());
        },

        [=](media::media_reference_atom) -> result<std::vector<MediaReference>> {
            std::vector<caf::actor> actors;
            for (const auto &i : Playlist::media())
                actors.push_back(media_.at(i));

            if (not actors.empty()) {
                auto rp = make_response_promise<std::vector<MediaReference>>();
                fan_out_request<policy::select_all>(
                    actors, infinite, media::media_reference_atom_v)
                    .then(
                        [=](std::vector<std::vector<MediaReference>> refs) mutable {
                            // flatten...
                            std::vector<MediaReference> flat_refs;
                            for (const auto &r : refs)
                                flat_refs.insert(flat_refs.end(), r.begin(), r.end());
                            rp.deliver(flat_refs);
                        },
                        [=](error &err) mutable { rp.deliver(std::move(err)); });

                return rp;
            }
            return result<std::vector<MediaReference>>(std::vector<MediaReference>());
        },

        [=](media_content_changed_atom) {
            // send_content_changed_event();
            send_content_changed_event(false);
        },

        [=](move_container_atom,
            const utility::Uuid &uuid,
            const utility::Uuid &uuid_before,
            const bool into) -> bool {

            if (into)
                return false;
            bool result = Playlist::move_container(uuid, uuid_before);
            if (result) {
                anon_mail(utility::move_children_atom_v, uuid, uuid_before)
                    .send(child_containers_);

                mail(utility::event_atom_v, move_container_atom_v, uuid, uuid_before, into)
                    .send(Playlist::event_group());
                Playlist::send_changed();
            }
            return result;
        },

        [=](playlist::move_media_atom atom, const Uuid &uuid, const Uuid &uuid_before) {
            return mail(atom, utility::UuidVector({uuid}), uuid_before)
                .delegate(actor_cast<caf::actor>(this));
        },

        [=](playlist::move_media_atom atom,
            const UuidList &media_uuids,
            const Uuid &uuid_before) {
            return mail(
                       atom,
                       utility::UuidVector(media_uuids.begin(), media_uuids.end()),
                       uuid_before)
                .delegate(actor_cast<caf::actor>(this));
        },

        [=](playlist::move_media_atom,
            const UuidVector &media_uuids,
            const Uuid &uuid_before) -> bool {
            bool result = false;
            for (auto uuid : media_uuids) {
                result |= Playlist::move_media(uuid, uuid_before);
            }
            if (result) {
                Playlist::send_changed();
                send_content_changed_event();
            }
            return result;
        },

        [=](playhead::playhead_rate_atom) -> FrameRate { return Playlist::playhead_rate(); },

        [=](playhead::playhead_rate_atom, const FrameRate &rate) {
            Playlist::set_playhead_rate(rate);
            Playlist::send_changed();
        },

        // create a new timeline, attach it to new playhead.
        [=](playlist::create_playhead_atom) -> result<utility::UuidActor> {
            if (playhead_)
                return playhead_;

            std::stringstream ss;
            ss << Playlist::name() << " Playhead";
            auto uuid  = utility::Uuid::generate();
            auto actor = spawn<playhead::PlayheadActor>(
                ss.str(),
                playhead::GLOBAL_AUDIO,
                selection_actor_,
                uuid,
                caf::actor_cast<caf::actor_addr>(this));
            add_child(utility::UuidActor(uuid, actor));
            set_data_value(session::activePlayheadActorRole, actor);

            anon_mail(playhead::playhead_rate_atom_v, Playlist::playhead_rate()).send(actor);
            playhead_ = UuidActor(uuid, actor);
            link_to(playhead_.actor());

            monitor(actor, [this, addr = actor.address()](const error &) {
                if (addr == playhead_.actor()) {
                    mail(utility::event_atom_v, change_atom_v).send(Playlist::event_group());
                    Playlist::send_changed();
                }
            });

            Playlist::send_changed();

            auto rp = make_response_promise<UuidActor>();

            mail(module::deserialise_atom_v, playhead_serialisation_)
                .request(playhead_.actor(), infinite)
                .then(
                    [=](bool) mutable { rp.deliver(playhead_); },
                    [=](caf::error &err) mutable {
                        log_caf_error(err);
                        rp.deliver(playhead_);
                    });

            // have we actually selected anything for initial view/playback?
            // If not, make the selection actor select something
            mail(playhead::get_selection_atom_v)
                .request(selection_actor_, infinite)
                .then(
                    [=](const UuidList &selection) {
                        if (!selection.size()) {
                            // by sending an empty list this will force the
                            // selection actor to select the first item in this playlist
                            anon_mail(playlist::select_media_atom_v, utility::UuidVector())
                                .send(selection_actor_);
                        }
                    },
                    [=](error &err) mutable {
                        log_caf_error(err);
                    });

            return rp;
        },

        [=](playlist::get_playhead_atom) {
            return mail(playlist::create_playhead_atom_v)
                .delegate(caf::actor_cast<caf::actor>(this));
        },

        [=](playlist::selection_actor_atom) -> caf::actor { return selection_actor_; },

        // Get global reader to open readers for all media in this playlist - this// should mean
        // user can jump through media more quickly as ffmpeg handles// will already be open.
        [=](playlist::set_playlist_in_viewer_atom, const bool is_in_viewer) {
            is_in_viewer_ = is_in_viewer;
            if (is_in_viewer)
                open_media_readers();
        },

        [=](reflag_container_atom, const std::string &flag, const utility::Uuid &uuid) -> bool {

            auto found = container_.find(uuid);
            if (uuid == Playlist::uuid() || found != container_.end()) {
                if (uuid == Playlist::uuid()) {
                    Playlist::set_flag(flag);
                    set_data_value(session::flagColourRole, flag);
                } else {
                    anon_mail(reflag_container_atom_v, flag).send(found->second);
                }
                mail(utility::event_atom_v, reflag_container_atom_v, uuid, flag)
                    .send(Playlist::event_group());
                Playlist::send_changed();
                return true;
            }
            return false;
        },

        [=](remove_container_atom atom, const utility::Uuid &uuid) {
            return mail(atom, uuid, false).delegate(actor_cast<caf::actor>(this));
        },

        [=](remove_container_atom,
            const utility::UuidVector &cuuids,
            const bool remove_orphans) -> bool {
            bool something_removed = false;

            for (const auto &i : cuuids) {
                if (Playlist::has_container(i)) {
                    something_removed = true;
                    anon_mail(remove_container_atom_v, i, remove_orphans)
                        .send(actor_cast<caf::actor>(this));
                }
            }

            return something_removed;
        },

        [=](remove_container_atom,
            const utility::Uuid &cuuid,
            const bool remove_orphans) -> bool {
            bool result = false;
            UuidVector check_media;
            caf::scoped_actor sys(system());

            if (Playlist::remove_container(cuuid)) {
                result = true;
                if (container_.count(cuuid)) {
                    auto a = container_[cuuid];
                    if (remove_orphans) {
                        try {
                            auto uv =
                                request_receive<UuidVector>(*sys, a, get_media_uuid_atom_v);
                            check_media.insert(check_media.end(), uv.begin(), uv.end());
                        } catch (const std::exception &err) {
                            spdlog::warn("{} {}", __PRETTY_FUNCTION__, err.what());
                        }
                    }

                    unlink_from(a);
                    container_.erase(container_.find(cuuid));
                    dividers_.erase(cuuid);
                    send_exit(a, caf::exit_reason::user_shutdown);
                }
            }

            if (result) {
                if (remove_orphans && not check_media.empty()) {
                    // for (const auto &i : check_media)
                    //     spdlog::info("candiate {}", to_string(i));
                    anon_mail(remove_orphans_atom_v, check_media)
                        .send(actor_cast<caf::actor>(this));
                }
                mail(utility::event_atom_v, remove_container_atom_v, cuuid)
                    .send(Playlist::event_group());
                Playlist::send_changed();
            }

            return result;
        },

        [=](media_hook::gather_media_sources_atom, const utility::UuidVector &uuids) {
            for (const auto &uuid : uuids) {
                if (media_.count(uuid)) {
                    anon_mail(
                        media_hook::gather_media_sources_atom_v,
                        media_.at(uuid),
                        Playlist::media_rate())
                        .send(caf::actor_cast<caf::actor>(session_));
                }
            }
        },

        [=](media_hook::gather_media_sources_atom, const utility::UuidList &uuids) {
            for (const auto &uuid : uuids) {
                if (media_.count(uuid)) {
                    anon_mail(
                        media_hook::gather_media_sources_atom_v,
                        media_.at(uuid),
                        Playlist::media_rate())
                        .send(caf::actor_cast<caf::actor>(session_));
                }
            }
        },

        [=](remove_media_atom, const utility::Uuid &uuid) -> caf::result<bool> {
            // this needs to propergate to children somehow..
            auto rp = make_response_promise<bool>();

            if (Playlist::remove_media(uuid)) {

                auto removed_media = media_.at(uuid);
                media_.erase(media_.find(uuid));
                unlink_from(removed_media);
                set_data_value(session::mediaCountRole, int(Playlist::num_media_items()));

                std::vector<caf::actor> actors;
                for (const auto &i : container_)
                    actors.push_back(i.second);

                if (actors.empty()) {
                    send_exit(removed_media, caf::exit_reason::user_shutdown);
                    rp.deliver(true);
                    send_content_changed_event();
                    Playlist::send_changed();
                } else {
                    fan_out_request<policy::select_all>(
                        actors, infinite, remove_media_atom_v, uuid)
                        .await(
                            [=](std::vector<bool>) mutable {
                                send_exit(removed_media, caf::exit_reason::user_shutdown);
                                rp.deliver(true);
                                send_content_changed_event();
                                Playlist::send_changed();
                            },
                            [=](error &) mutable {
                                send_exit(removed_media, caf::exit_reason::user_shutdown);
                                rp.deliver(true);
                                send_content_changed_event();
                                Playlist::send_changed();
                            });
                }
            } else {
                rp.deliver(false);
            }

            return rp;
        },

        [=](media::rescan_atom atom,
            const utility::Uuid &media_uuid) -> result<MediaReference> {
            if (not media_.count(media_uuid))
                return make_error(xstudio_error::error, "Invalid Uuid.");
            auto rp = make_response_promise<MediaReference>();
            rp.delegate(media_.at(media_uuid), atom);
            return rp;
        },

        [=](media::decompose_atom, const utility::Uuid &media_uuid) -> result<UuidActorVector> {
            if (not media_.count(media_uuid))
                return make_error(xstudio_error::error, "Invalid Uuid.");
            auto rp = make_response_promise<UuidActorVector>();

            mail(media::decompose_atom_v)
                .request(media_.at(media_uuid), infinite)
                .then(
                    [=](const UuidActorVector &result) mutable {
                        if (not result.empty())
                            anon_mail(add_media_atom_v, result, Playlist::next_media(media_uuid))
                                .send(caf::actor_cast<caf::actor>(this));
                        rp.deliver(result);
                    },
                    [=](const caf::error &err) mutable { rp.deliver(err); });

            return rp;
        },

        [=](remove_media_atom atom, const utility::UuidList &uuids) {
            return mail(atom, utility::UuidVector(uuids.begin(), uuids.end()))
                .delegate(actor_cast<caf::actor>(this));
        },

        [=](remove_media_atom, const utility::UuidVector &uuids, const bool destroy) -> bool {
            // this needs to propergate to children somehow..
            bool changed = false;
            for (const auto &uuid : uuids) {
                if (Playlist::remove_media(uuid)) {
                    changed = true;
                    set_data_value(session::mediaCountRole, int(Playlist::num_media_items()));
                    auto a  = media_.at(uuid);
                    media_.erase(media_.find(uuid));
                    unlink_from(a);
                    if (destroy) {
                        send_exit(a, caf::exit_reason::user_shutdown);
                    } else {
                        anon_mail(utility::remove_children_atom_v, utility::UuidActor(uuid, a)).send(media_list_);
                    }
                }
            }
            if (changed) {
                send_content_changed_event();
                Playlist::send_changed();
            }
            return changed;
        },

        [=](remove_media_atom, const utility::UuidVector &uuids) {
            // calls handler above with destroy flag set to true
            return mail(remove_media_atom_v, uuids, true).delegate(actor_cast<caf::actor>(this));
        },

        [=](remove_orphans_atom, const utility::UuidVector &uuids) {
            // scan all our children to compile list of media that are in use.
            std::vector<caf::actor> actors;
            for (const auto &i : container_)
                actors.push_back(i.second);
            if (!actors.empty()) {
                // turn into set..
                std::set<utility::Uuid> candidates;
                if (uuids.empty()) {
                    auto media_uuids = map_key_to_vec(media_);
                    std::copy(
                        media_uuids.begin(),
                        media_uuids.end(),
                        std::inserter(candidates, candidates.end()));
                } else
                    std::copy(
                        uuids.begin(),
                        uuids.end(),
                        std::inserter(candidates, candidates.end()));

                // for (const auto &i : candidates)
                //     spdlog::info("candidates {}", to_string(i));

                // request all container media..
                fan_out_request<policy::select_all>(actors, infinite, get_media_uuid_atom_v)
                    .then(
                        [=](const std::vector<UuidVector> media_uuids) mutable {
                            std::set<utility::Uuid> not_candidates;
                            for (const auto &i : media_uuids)
                                std::copy(
                                    i.begin(),
                                    i.end(),
                                    std::inserter(not_candidates, not_candidates.end()));

                            // for (const auto &i : not_candidates)
                            //     spdlog::info("used {}", to_string(i));

                            std::set<utility::Uuid> result;
                            std::set_difference(
                                candidates.begin(),
                                candidates.end(),
                                not_candidates.begin(),
                                not_candidates.end(),
                                std::inserter(result, result.end()));

                            // for (const auto &i : result)
                            //     spdlog::info("to_remove {}", to_string(i));

                            // list of media to remove
                            for (const auto &i : result)
                                anon_mail(remove_media_atom_v, i)
                                    .send(actor_cast<caf::actor>(this));
                        },
                        [=](error &err) mutable {
                            log_caf_error(err);
                        });
            } else {
                for (const auto &i : uuids)
                    anon_mail(remove_media_atom_v, i).send(actor_cast<caf::actor>(this));
            }
        },

        [=](rename_container_atom, const std::string &name, const utility::Uuid &uuid) -> bool {
            auto found = container_.find(uuid);
            if (found != container_.end()) {
                anon_mail(name_atom_v, name).send(found->second);
                mail(utility::event_atom_v, rename_container_atom_v, uuid, name)
                    .send(Playlist::event_group());
                Playlist::send_changed();
                return true;
            }
            return false;
        },

        [=](session::media_rate_atom) -> FrameRate { return Playlist::media_rate(); },
        [=](session::session_atom) -> caf::actor {
            return caf::actor_cast<caf::actor>(session_);
        },

        // ignore child events..
        [=](session::media_rate_atom, const FrameRate &rate) {
            Playlist::set_media_rate(rate);
            Playlist::send_changed();
        },

        [=](sort_by_media_display_info_atom,
            const int sort_column_index,
            const bool ascending) { sort_by_media_display_info(sort_column_index, ascending); },

        [=](utility::event_atom, playlist::remove_media_atom, const UuidVector &) {},

        [=](utility::event_atom,
            playlist::add_media_atom,
            const utility::UuidActorVector &uav) {
            mail(utility::event_atom_v, add_media_atom_v, uav).send(Playlist::event_group());
        },

        [=](utility::event_atom, playlist::move_media_atom, const UuidVector &, const Uuid &) {
        },

        [=](utility::event_atom,
            media_reader::get_thumbnail_atom,
            const thumbnail::ThumbnailBufferPtr &buf) {},

        [=](utility::event_atom, utility::change_atom) {
            // one of our media changed..
            // this gets spammy...
            // buffer it ?
            // send_content_changed_event();
        },

        // watch for events...
        [=](json_store::update_atom,
            const JsonStore &change,
            const std::string &path,
            const JsonStore &full) {
            if (current_sender() == global_prefs_actor_) {
                try {
                    auto_gather_sources_ =
                        preference_value<bool>(full, "/core/media_reader/auto_gather_sources");
                } catch (...) {
                }
            } else if (current_sender() == json_store_)
                mail(json_store::update_atom_v, change, path, full).send(Playlist::event_group());
        },

        [=](json_store::update_atom, const JsonStore &full) mutable {
            if (current_sender() == global_prefs_actor_) {
                try {
                    auto_gather_sources_ =
                        preference_value<bool>(full, "/core/media_reader/auto_gather_sources");
                } catch (...) {
                }
            } else if (current_sender() == json_store_)
                mail(json_store::update_atom_v, full).send(Playlist::event_group());
        },

        [=](session::import_atom,
            const caf::uri &path,
            const Uuid &uuid_before,
            const bool wait) -> result<UuidActor> {
            auto rp = make_response_promise<UuidActor>();

            try {
                caf::scoped_actor sys(system());

                if (path.scheme() != "file") {

                    // Send path URI to data_source plugins to create and populate the timeline.
                    auto pm =
                        system().registry().template get<caf::actor>(plugin_manager_registry);
                    mail(
                        data_source::use_data_atom_v,
                        path,
                        caf::actor_cast<caf::actor>(this),
                        Playlist::media_rate(),
                        uuid_before,
                        wait)
                        .request(pm, infinite)
                        .then(
                            [=](const UuidActor &ua) mutable { rp.deliver(ua); },
                            [=](error &err) mutable { rp.deliver(std::move(err)); });

                } else {

                    auto global = system().registry().template get<caf::actor>(global_registry);
                    auto epa =
                        request_receive<caf::actor>(*sys, global, global::get_python_atom_v);
                    // spdlog::warn("Load from python");
                    // request otio xml from embedded_python.
                    mail(session::import_atom_v, path)
                        .request(epa, infinite)
                        .then(
                            [=](const std::string &data) mutable {
                                // got data create timeline and load it..
                                const auto name =
                                    fs::path(uri_to_posix_path(path)).stem().string();
                                // spdlog::warn("Loaded from python {}", name);
                                mail(create_session_object_atom_v, "Timeline", name, uuid_before, false, false)
                                    .request(actor_cast<caf::actor>(this), infinite)
                                    .then(
                                        [=](const utility::UuidUuidActor &uua) mutable {
                                            // request loading of timeline
                                            if (not wait) {
                                                anon_mail(session::import_atom_v, path, data)
                                                    .send(uua.second.actor());
                                                rp.deliver(uua.second);
                                            } else {
                                                mail(session::import_atom_v, path, data)
                                                    .request(uua.second.actor(), infinite)
                                                    .then(
                                                        [=](const bool) mutable {
                                                            rp.deliver(uua.second);
                                                        },

                                                        [=](error &err) mutable {
                                                            log_caf_error(err);
                                                            rp.deliver(std::move(err));
                                                        });
                                            }
                                        },
                                        [=](error &err) mutable {
                                            log_caf_error(err);
                                            rp.deliver(std::move(err));
                                        });
                            },
                            [=](error &err) mutable { rp.deliver(std::move(err)); });
                }
            } catch (const std::exception &err) {
                rp.deliver(make_error(xstudio_error::error, err.what()));
            }

            return rp;
        },

        [=](expanded_atom) -> bool { return Playlist::expanded(); },

        [=](expanded_atom, const bool expanded) { 
            set_data_value(session::expandedRole, expanded);
            Playlist::set_expanded(expanded); 
        },

        // handle child change events.
        [=](utility::event_atom, utility::name_atom, const std::string & /*name*/) {},

        [=](utility::serialise_atom) {
            return mail(utility::serialise_atom_v, utility::Uuid())
                .delegate(actor_cast<caf::actor>(this));
        },

        [=](utility::serialise_atom,
            const utility::Uuid only_this_container) -> result<JsonStore> {
            auto rp = make_response_promise<JsonStore>();

            mail(json_store::get_json_atom_v, "")
                .request(json_store_, infinite)
                .then(
                    [=](const JsonStore &meta) mutable {
                        std::vector<caf::actor> clients;
                        for (const auto &i : media_)
                            clients.push_back(i.second);

                        for (const auto &i : container_) {
                            if ((only_this_container.is_null() ||
                                only_this_container == i.first) && dividers_.find(i.first) == dividers_.end()) {
                                clients.push_back(i.second);
                            }
                        }
                        clients.push_back(selection_actor_);

                        if (not clients.empty()) {

                            fan_out_request<policy::select_all>(
                                clients, infinite, serialise_atom_v)
                                .then(
                                    [=](std::vector<JsonStore> json) mutable {
                                        JsonStore jsn;
                                        jsn["store"]  = meta;
                                        jsn["base"]   = Playlist::serialise();
                                        jsn["base"]["container_tree"] =
                                            serialise_legacy_container_order(
                                                Playlist::name(),
                                                Playlist::type(),
                                                Playlist::uuid(),
                                                legacy_container_records());
                                        jsn["actors"] = {};
                                        for (const auto &j : json) {
                                            jsn["actors"][static_cast<std::string>(
                                                j["base"]["container"]["uuid"])] = j;
                                        }
                                        if (playhead_) {
                                            mail(utility::serialise_atom_v)
                                                .request(playhead_.actor(), infinite)
                                                .then(
                                                    [=](const utility::JsonStore
                                                            &playhead_state) mutable {
                                                        playhead_serialisation_ =
                                                            playhead_state;
                                                        jsn["playhead"] = playhead_state;
                                                        rp.deliver(jsn);
                                                    },
                                                    [=](caf::error &err) mutable {
                                                        log_caf_error(err);
                                                        rp.deliver(jsn);
                                                    });

                                        } else {
                                            if (!playhead_serialisation_.is_null()) {
                                                jsn["playhead"] = playhead_serialisation_;
                                            }
                                            rp.deliver(jsn);
                                        }
                                    },
                                    [=](error &err) mutable { rp.deliver(std::move(err)); });

                        } else {
                            JsonStore jsn;
                            jsn["store"]  = meta;
                            jsn["base"]   = Playlist::serialise();
                            jsn["base"]["container_tree"] =
                                serialise_legacy_container_order(
                                    Playlist::name(),
                                    Playlist::type(),
                                    Playlist::uuid(),
                                    legacy_container_records());
                            jsn["actors"] = {};
                            rp.deliver(jsn);
                        }
                    },
                    [=](error &err) mutable { rp.deliver(std::move(err)); });

            return rp;
        }};
}


void PlaylistActor::init() {
    print_on_create(this, *this);
    print_on_exit(this, *this);

    // for the class hierarchy that is reflecgted in the UI we add an ObjectActor that groups all the
    // media items in this playlist. This allows us to separate from other children, namely sub-containers
    // like Subset, COntactSheet, Timeline etc.
    const auto media_list_uuid = utility::Uuid::generate();
    media_list_ = utility::UuidActor(media_list_uuid, spawn<utility::ObjectActor>("MediaList", "Media List", media_list_uuid));
    add_child(utility::UuidActor(media_list_uuid, media_list_));
    link_to(media_list_.actor());

    // we need to add media already added to the PlaylistActor (in the constructor) to the media_list_ (if any)
    utility::UuidActorVector all_media;
    for (auto & m: Playlist::media()) {
        all_media.push_back(utility::UuidActor(m, media_[m]));
    }
    anon_mail(utility::add_children_atom_v, all_media).send(media_list_);

    const auto child_containers_uuid = utility::Uuid::generate();
    child_containers_ = utility::UuidActor(child_containers_uuid, spawn<utility::ObjectActor>("ChildContainers", "Child Containers", child_containers_uuid));
    add_child(utility::UuidActor(child_containers_uuid, child_containers_));
    link_to(child_containers_.actor());

    // Add all child containers (that may have been added in the constructor if the PlaylistActor
    // was constructed from JsonStore serialisation) to the child_containers_ ObjectActor.
    utility::UuidActorVector containers;
    for (const auto &uuid : Playlist::containers()) {
        auto it = container_.find(uuid);
        if (it != container_.end()) {
            containers.push_back(utility::UuidActor(it->first, it->second));
        }
    }
    anon_mail(utility::add_children_atom_v, containers).send(child_containers_);

    // Playlist::event_group() =
    // system().groups().get_local(to_string(actor_cast<caf::actor>(this)));//system().groups().anonymous();
    change_event_group_ = spawn<broadcast::BroadcastActor>(this);
    link_to(change_event_group_);

    playlist_broadcast_ = spawn<broadcast::BroadcastActor>(this);

    if (!selection_actor_) {
        selection_actor_ = spawn<playhead::PlayheadSelectionActor>(
            Playlist::name() + " SelectionActor", caf::actor_cast<caf::actor>(this));
        add_child(selection_actor_);
        link_to(selection_actor_);
    }

    join_broadcast(
        caf::actor_cast<caf::event_based_actor *>(selection_actor_), playlist_broadcast_);

    global_prefs_actor_ = caf::actor();

    try {
        auto prefs = GlobalStoreHelper(system());
        JsonStore j;
        global_prefs_actor_ = prefs.get_jsonactor();
        join_broadcast(this, prefs.get_group(j));
        auto_gather_sources_ =
            preference_value<bool>(j, "/core/media_reader/auto_gather_sources");
    } catch (...) {
    }

    // side step problem with anon_send..
    // set_default_handler(skip);
}

void PlaylistActor::on_exit() {
    // shutdown playhead
    send_exit(playhead_.actor(), caf::exit_reason::user_shutdown);
    ObjectActor::on_exit();
}

void PlaylistActor::create_container(
    caf::actor actor,
    caf::typed_response_promise<UuidUuidActor> rp,
    const utility::Uuid &uuid_before,
    const bool into) {
    if (into) {
        send_exit(actor, caf::exit_reason::user_shutdown);
        rp.deliver(make_error(xstudio_error::error, "Nested containers are unsupported"));
        return;
    }
    mail(detail_atom_v)
        .request(actor, infinite)
        .await(
            [=](const ContainerDetail &detail) mutable {
                container_[detail.uuid_] = actor;
                link_to(actor);
                join_event_group(this, actor);
                Playlist::insert_container(detail.uuid_, uuid_before);
                if (detail.type_ == "ContainerDivider") {
                    dividers_.insert(detail.uuid_);
                }
                
                anon_mail(utility::add_children_atom_v, UuidActor(detail.uuid_, actor), uuid_before)
                    .send(child_containers_);

                mail(
                    utility::event_atom_v,
                    create_session_object_atom_v,
                    detail.type_,
                    UuidActor(detail.uuid_, actor))
                    .send(Playlist::event_group());

                Playlist::send_changed();
                rp.deliver(std::make_pair(detail.uuid_, UuidActor(detail.uuid_, actor)));
            },
            [=](error &err) mutable { rp.deliver(err); });
}

void PlaylistActor::add_media(
    UuidActor &ua,
    const utility::Uuid &uuid_before,
    const bool delayed,
    caf::typed_response_promise<UuidActor> rp) {

    media_[ua.uuid()] = ua.actor();
    join_event_group(this, ua.actor());
    link_to(ua.actor());
    Playlist::insert_media(ua.uuid(), uuid_before);
    anon_mail(utility::add_children_atom_v, ua, uuid_before).send(media_list_);
    set_data_value(session::mediaCountRole, int(Playlist::num_media_items()));

    if (delayed and delayed_add_media_.empty()) {
        delayed_add_media_.push_back(ua);

        mail(playlist::add_media_atom_v, utility::event_atom_v)
            .delay(MEDIA_NOTIFY_DELAY_SLOW)
            .send(this);

    } else {
        delayed_add_media_.push_back(ua);
        mail(playlist::add_media_atom_v, utility::event_atom_v)
            .delay(MEDIA_NOTIFY_DELAY_FAST)
            .send(this);
    }

    mail(media::acquire_media_detail_atom_v, Playlist::playhead_rate())
        .request(ua.actor(), infinite)
        .then(
            [=](const bool) mutable {
                mail(media_hook::get_media_hook_atom_v)
                    .request(ua.actor(), infinite)
                    .then(
                        [=](bool) {},
                        [=](error &err) mutable {
                            log_caf_error(err, spdlog::level::debug);
                        });

                // mail(utility::event_atom_v, add_media_atom_v,
                // UuidActorVector({ua})).send(Playlist::event_group());
                send_content_changed_event();
                Playlist::send_changed();
                rp.deliver(ua);
                if (is_in_viewer_)
                    open_media_reader(ua.actor());
            },
            [=](error &err) mutable {
                // silence as it's spammy when media has no sources.
                // log_caf_error(err, spdlog::level::warn, to_string(ua.actor()));
                send_content_changed_event();
                Playlist::send_changed();
                rp.deliver(ua);
            });
}

// this is gonna be fun...
// we need to serialise all items under and including uuid
// and also change uuids, and update linkage..
// not sure how we deal with hidden children
// I think the actors themselves need to support a clone atom..

void PlaylistActor::duplicate_container(
    caf::typed_response_promise<UuidVector> rp,
    const utility::Uuid &uuid,
    const utility::Uuid &uuid_before,
    const bool into) {
    if (into) {
        rp.deliver(make_error(xstudio_error::error, "Nested containers are unsupported"));
        return;
    }
    auto found = container_.find(uuid);
    if (found == container_.end()) {
        rp.deliver(make_error(xstudio_error::error, "Container not found"));
        return;
    }

    caf::scoped_actor sys(system());
    try {
        auto detail =
            request_receive<ContainerDetail>(*sys, found->second, detail_atom_v);
        UuidActor duplicate;
        if (detail.type_ == "ContainerDivider") {
            auto new_uuid = Uuid::generate();
            auto actor    = Container::create_session_object(
                system(),
                detail.type_,
                detail.name_ + " - copy",
                new_uuid,
                caf::actor_cast<caf::actor>(this));
            anon_mail(reflag_container_atom_v, detail.flag_).send(actor);
            duplicate = UuidActor(new_uuid, actor);
            dividers_.insert(new_uuid);
        } else {
            duplicate =
                request_receive<UuidActor>(*sys, found->second, duplicate_atom_v);
            auto name =
                request_receive<std::string>(*sys, duplicate.actor(), name_atom_v);
            anon_mail(name_atom_v, name + " - copy").send(duplicate.actor());
        }

        container_[duplicate.uuid()] = duplicate.actor();
        link_to(duplicate.actor());
        Playlist::insert_container(duplicate.uuid(), uuid_before);
        anon_mail(utility::add_children_atom_v, duplicate, uuid_before)
            .send(child_containers_);
        mail(
            utility::event_atom_v,
            create_session_object_atom_v,
            detail.type_,
            duplicate)
            .send(Playlist::event_group());
        Playlist::send_changed();
        rp.deliver(UuidVector{duplicate.uuid()});
    } catch (const std::exception &err) {
        rp.deliver(make_error(xstudio_error::error, err.what()));
    }
}

// void PlaylistActor::load_from_path(const caf::uri &path, const bool recursive) {
//     auto items = utility::scan_posix_path(uri_to_posix_path(path), recursive ? -1 : 0);
//     std::sort(
//         std::begin(items),
//         std::end(items),
//         []( std::pair<caf::uri, FrameList> a, std::pair<caf::uri, FrameList> b) {return
//         a.first < b.first; }
//     );

//     for(const auto &i : items) {
//         try {
//         	if(is_file_supported(i.first)){
// 	            anon_mail(// 	            	playlist::add_media_atom_v,
// 	                "New media",
// 	                i.first,
// 	                i.second
// 	            ).send(// 	            	actor_cast<caf::actor>(this));
// 	        } else {
// 	        	spdlog::warn("Unsupported file type {}.", to_string(i.first));
// 	        }
//         } catch(const std::exception &e) {
//             spdlog::error("Failed to create media {}", e.what());
//         }
//     }
// }

void PlaylistActor::open_media_readers() {

    const utility::UuidList media = Playlist::media();
    for (auto i : media) {
        if (media_.count(i)) {
            open_media_reader(media_.at(i));
        }
    }
}

void PlaylistActor::open_media_reader(caf::actor media_actor) {
    return;

    auto global_reader = system().registry().template get<caf::actor>(media_reader_registry);
    if (not global_reader)
        return;

    /*
    // Disabling this idea for now - gets too heavy on IO front if the playlist
    // contains a lot of items.
    //
    // force load the first frame of every source in the playlist. This will open
    // the 'urgent' media reader for the media source ready for switching the source
    // in the UI

    mail(media::get_media_pointer_atom_v, 0).request(media_actor, infinite).then(

            [=](const media::AVFrameID &media) mutable {

                    if (!media.is_nil()) {

                            anon_mail(media_reader::get_image_atom_v, media,
    true).send(global_reader); std::string path = uri_to_posix_path(media.uri_);

                    }
            },
            [=](error&) mutable {
            }
    );

    // force cache the first frame of every source in the playlist. This will open
    // the precache media reader for the media source ready for playback
    mail(media::get_media_pointer_atom_v, 0)
        .request(media_actor, infinite).then(

            [=](const media::AVFrameID &media) mutable {
                if (!media.is_nil()) {

                    anon_mail(media_reader::playback_precache_atom_v,
                        media,
                        utility::clock::now() +
                            std::chrono::seconds(
                                60), // saying we need this in 1 minute hence low priority
                        utility::Uuid()).send(global_reader);
                }
            },
            [=](error &) mutable {});*/
}

void PlaylistActor::send_content_changed_event(const bool queue) {
    if (not queue) {
        std::vector<UuidActor> actors;
        for (const auto &i : Playlist::media())
            actors.emplace_back(i, media_.at(i));

        mail(utility::event_atom_v, media_content_changed_atom_v, actors)
            .send(Playlist::event_group());
        mail(utility::event_atom_v, utility::change_atom_v).send(change_event_group_);
        content_changed_ = false;
        // spdlog::warn("{} {}", __PRETTY_FUNCTION__,
        // to_string(caf::actor_cast<caf::actor>(this)));

    } else {
        if (not content_changed_) {
            content_changed_ = true;
            anon_mail(media_content_changed_atom_v)
                .delay(std::chrono::milliseconds(100))
                .send(this);
        }
    }
}

std::vector<LegacyContainerRecord> PlaylistActor::legacy_container_records() const {
    caf::scoped_actor sys(system());
    std::vector<LegacyContainerRecord> result;
    for (const auto &uuid : Playlist::containers()) {
        auto found = container_.find(uuid);
        if (found == container_.end())
            throw std::runtime_error("Ordered child actor is missing");
        auto detail =
            request_receive<ContainerDetail>(*sys, found->second, utility::detail_atom_v);
        result.push_back(
            LegacyContainerRecord{uuid, detail.name_, detail.type_, detail.flag_});
    }
    return result;
}

JsonStore PlaylistActor::container_model_json() const {
    caf::scoped_actor sys(system());
    JsonStore result;
    result["id"]       = Uuid::generate();
    result["type"]     = Playlist::type();
    result["name"]     = Playlist::name();
    result["children"] = JsonStore::array();

    for (const auto &uuid : Playlist::containers()) {
        auto found = container_.find(uuid);
        if (found == container_.end())
            continue;
        auto detail = request_receive<ContainerDetail>(*sys, found->second, utility::detail_atom_v);
        auto actor  = actor_to_string(system(), detail.actor_);
        JsonStore child;
        child["id"]             = Uuid::generate();
        child["type"]           = detail.type_;
        child["name"]           = detail.name_;
        child["flag"]           = detail.flag_;
        child["actor_uuid"]     = detail.uuid_;
        child["container_uuid"] = detail.uuid_;
        child["group_actor"]    = nullptr;
        child["actor"]          = actor;
        child["children"]       = JsonStore::array();
        if (detail.type_ == "ContainerDivider") {
            child.erase("children");
        } else {
            child["flag_text"]   = nullptr;
            child["busy"]        = false;
            child["media_count"] = 0;
            child["error_count"] = 0;
            child["audio_mode"]  = nullptr;

            JsonStore media_list;
            media_list["id"]          = Uuid::generate();
            media_list["type"]        = "Media List";
            media_list["actor_owner"] = actor;
            child["children"].push_back(media_list);

            JsonStore selection;
            selection["id"]                 = Uuid::generate();
            selection["type"]               = "PlayheadSelection";
            selection["playhead_selection"] = nullptr;
            selection["name"]               = nullptr;
            selection["actor_owner"]        = actor;
            selection["actor_uuid"]         = nullptr;
            selection["actor"]              = nullptr;
            selection["group_actor"]        = nullptr;
            child["children"].push_back(selection);

            if (detail.type_ == "Timeline") {
                JsonStore timeline;
                timeline["id"]          = Uuid::generate();
                timeline["type"]        = "TimelineItem";
                timeline["name"]        = nullptr;
                timeline["actor_owner"] = actor;
                child["children"].push_back(timeline);
                child["notification"] = nullptr;
            }

            JsonStore playhead;
            playhead["id"]          = Uuid::generate();
            playhead["type"]        = "Playhead";
            playhead["actor"]       = nullptr;
            playhead["actor_owner"] = actor;
            playhead["actor_uuid"]  = nullptr;
            child["children"].push_back(playhead);
        }
        result["children"].push_back(std::move(child));
    }
    return result;
}

// how do we rewrite the media ids on the sub items, as they'll need to change, ah uuiduuidmap..
// need to pass that as well.. ? copy selection.. find items add to new tree. create new actors
// as required and build list of referenced media clone media and regenerate uuids. wonder if
// sub items should own their own media.. add media before reparenting, as that'll handle the
// relinking. this should support cloning entire content.. (no cuuids)

void PlaylistActor::copy_container(
    const std::vector<utility::Uuid> &cuuids,
    caf::actor bookmarks,
    caf::typed_response_promise<utility::CopyResult> rp) {
    UuidVector selected = cuuids;
    if (selected.empty())
        selected = Playlist::containers();

    caf::scoped_actor sys(system());
    std::set<Uuid> media_uuids;
    UuidActorVector duplicated_containers;
    UuidVector duplicate_order;

    if (cuuids.empty()) {
        const auto media = Playlist::media();
        media_uuids = std::set<Uuid>(media.begin(), media.end());
    } else {
        for (const auto &uuid : selected) {
            auto actor = container_.find(uuid);
            if (actor == container_.end())
                continue;
            auto result = request_receive<UuidActorVector>(
                *sys, actor->second, get_media_atom_v);
            for (const auto &item : result)
                media_uuids.insert(item.uuid());
        }
    }

    for (const auto &uuid : selected) {
        auto actor = container_.find(uuid);
        if (actor == container_.end())
            continue;
        auto detail =
            request_receive<ContainerDetail>(*sys, actor->second, detail_atom_v);
        UuidActor duplicate;
        if (detail.type_ == "ContainerDivider") {
            const auto new_uuid = Uuid::generate();
            duplicate = UuidActor(
                new_uuid,
                Container::create_session_object(
                    system(),
                    detail.type_,
                    detail.name_,
                    new_uuid,
                    caf::actor_cast<caf::actor>(this)));
            anon_mail(reflag_container_atom_v, detail.flag_).send(duplicate.actor());
        } else {
            duplicate =
                request_receive<UuidActor>(*sys, actor->second, duplicate_atom_v);
        }
        duplicated_containers.push_back(duplicate);
        duplicate_order.push_back(duplicate.uuid());
    }

    UuidActorVector media;
    UuidUuidMap media_map;
    for (const auto &uuid : Playlist::media()) {
        if (!media_uuids.count(uuid))
            continue;
        auto result = request_receive<UuidUuidActor>(
            *sys, media_.at(uuid), utility::duplicate_atom_v, bookmarks, bookmarks);
        media_map[uuid] = result.second.uuid();
        media.push_back(result.second);
    }

    rp.deliver(CopyResult(duplicate_order, duplicated_containers, media, media_map));
}

void PlaylistActor::sort_by_media_display_info(
    const int sort_column_index, const bool ascending) {

    using SourceAndUuid     = std::pair<nlohmann::json, utility::Uuid>;
    auto sort_keys_vs_uuids = std::make_shared<std::vector<SourceAndUuid>>();

    int idx = 0;
    for (const auto &i : media_) {

        // Pro tip: because i is a reference, it's the reference that is captured in our lambda
        // below and therefore it is 'unstable' so we make a copy here and use that in the
        // lambda as this is object-copied in the capture instead.
        UuidActor media_actor(i.first, i.second);
        idx++;
        mail(media::media_display_info_atom_v)
            .request(media_actor.actor(), infinite)
            .await(

                [=](const utility::JsonStore &media_display_info) mutable {
                    // media_display_info should be an array of arrays. Each
                    // array is the data shown in the media list columns.
                    // So info_set_idx corresponds to the media list (in the UI)
                    // from which the sort was requested. And the info_item_idx
                    // corresponds to the column of that media list.

                    // default sort key keeps current sorting but should always
                    // put it after the last element that did have a sort key
                    auto sort_key = nlohmann::json(fmt::format("ZZZZZZ{}", idx));

                    if (media_display_info.is_array() &&
                        sort_column_index < static_cast<int>(media_display_info.size())) {
                        sort_key = media_display_info[sort_column_index];
                    }

                    (*sort_keys_vs_uuids)
                        .push_back(std::make_pair(sort_key, media_actor.uuid()));

                    if (sort_keys_vs_uuids->size() == media_.size()) {

                        std::sort(
                            sort_keys_vs_uuids->begin(),
                            sort_keys_vs_uuids->end(),
                            [ascending](
                                const SourceAndUuid &a, const SourceAndUuid &b) -> bool {
                                return ascending ? a.first < b.first : a.first > b.first;
                            });

                        utility::UuidList ordered_uuids;
                        for (const auto &p : (*sort_keys_vs_uuids)) {
                            ordered_uuids.push_back(p.second);
                        }

                        anon_mail(move_media_atom_v, ordered_uuids, utility::Uuid())
                            .send(caf::actor_cast<caf::actor>(this));
                    }
                },
                [=](error &err) mutable {
                    log_caf_error(err);
                });
    }
}


void PlaylistActor::duplicate(
    caf::typed_response_promise<UuidActor> rp,
    caf::actor src_bookmarks,
    caf::actor dst_bookmarks) {
    // spdlog::stopwatch sw;

    auto uuid = utility::Uuid::generate();
    auto actor =
        spawn<PlaylistActor>(Playlist::name(), uuid, caf::actor_cast<caf::actor>(session_));

    anon_mail(session::media_rate_atom_v, Playlist::media_rate()).send(actor);
    anon_mail(playhead::playhead_rate_atom_v, Playlist::playhead_rate()).send(actor);

    {
        caf::scoped_actor sys(system());
        auto json = request_receive<JsonStore>(*sys, json_store_, json_store::get_json_atom_v);
        anon_mail(json_store::set_json_atom_v, json, "").send(actor);
    }

    // clone media into new playlist
    // store mapping from old to new uuids

    // spdlog::info("duplicate {:.3} seconds.", sw);

    if (not media_.empty()) {
        fan_out_request<policy::select_all>(
            map_value_to_vec(media_),
            infinite,
            utility::duplicate_atom_v,
            src_bookmarks,
            dst_bookmarks)
            .then(
                [=](const std::vector<UuidUuidActor> dmedia) mutable {
                    std::map<Uuid, UuidActor> dmedia_map;

                    // spdlog::info("cloned media {:.3} seconds.", sw);

                    for (const auto &i : dmedia)
                        dmedia_map[i.first] = i.second;

                    UuidUuidMap media_map;
                    UuidActorVector new_media;

                    for (const auto &i : Playlist::media()) {
                        media_map[i] = dmedia_map[i].uuid();
                        new_media.push_back(dmedia_map[i]);
                    }

                    {
                        caf::scoped_actor sys(system());
                        request_receive<bool>(*sys, actor, add_media_atom_v, new_media, Uuid());
                    }

                    // spdlog::info("added media {:.3} seconds.", sw);

                    // handle containers.
                    duplicate_containers(rp, UuidActor(uuid, actor), media_map);
                    // spdlog::info("duplicate_containers {:.3} seconds.", sw);
                },
                [=](error &err) mutable {
                    log_caf_error(err);
                });
    } else {
        duplicate_containers(rp, UuidActor(uuid, actor), UuidUuidMap());
    }
}

void PlaylistActor::duplicate_containers(
    caf::typed_response_promise<UuidActor> rp,
    const utility::UuidActor &new_playlist,
    const utility::UuidUuidMap &media_map) {

    try {
        caf::scoped_actor sys(system());

        for (const auto &uuid : Playlist::containers()) {
            auto source = container_.find(uuid);
            if (source == container_.end())
                continue;
            auto detail =
                request_receive<ContainerDetail>(*sys, source->second, detail_atom_v);
            if (detail.type_ == "ContainerDivider") {
                auto created = request_receive<Uuid>(
                    *sys,
                    new_playlist.actor(),
                    create_divider_atom_v,
                    detail.name_,
                    Uuid(),
                    false);
                request_receive<bool>(
                    *sys,
                    new_playlist.actor(),
                    reflag_container_atom_v,
                    detail.flag_,
                    created);
            } else {
                auto duplicate = request_receive<UuidActor>(
                    *sys, source->second, utility::duplicate_atom_v);
                auto created = request_receive<UuidUuidActor>(
                    *sys,
                    new_playlist.actor(),
                    create_container_atom_v,
                    duplicate.actor(),
                    Uuid(),
                    false);
                request_receive<bool>(
                    *sys,
                    created.second.actor(),
                    playhead::source_atom_v,
                    new_playlist.actor(),
                    media_map);
                request_receive<bool>(
                    *sys,
                    new_playlist.actor(),
                    reflag_container_atom_v,
                    detail.flag_,
                    created.first);
            }
        }

        // have we really changed ?
        Playlist::send_changed();
        rp.deliver(new_playlist);

    } catch (const std::exception &err) {
        spdlog::warn("{} {}", __PRETTY_FUNCTION__, err.what());
        rp.deliver(make_error(xstudio_error::error, err.what()));
    }
}

void PlaylistActor::recursive_add_media_with_subsets(
    caf::typed_response_promise<std::vector<utility::UuidActor>> rp,
    const caf::uri &path,
    const utility::Uuid &uuid_before) {

    // 'path' should be a directory. Media directly within the directory
    // will be added to this playlsit only.
    // Any subdirectories in path will create a named subset, and the media
    // within that subdirectory will be added to this subset

    auto result = std::make_shared<std::vector<UuidActor>>();

    // First add media items that are directly inside 'path'
    mail(
        add_media_atom_v,
        path,
        false, // not recursive
        uuid_before)
        .request(caf::actor_cast<caf::actor>(this), infinite)
        .then(
            [=](const std::vector<UuidActor> &media) mutable {
                result->insert(result->end(), media.begin(), media.end());

                // find child folders
                std::vector<caf::uri> subfolders = utility::uri_subfolders(path);
                if (!subfolders.size()) {
                    rp.deliver(*result);
                }

                auto result_counter = std::make_shared<int>(subfolders.size());

                // func to decrement result_counter and deliver on the RP when
                // we've finished
                auto check_deliver = [result_counter, result, rp]() mutable {
                    (*result_counter)--;
                    if (!(*result_counter)) {
                        rp.deliver(*result);
                    }
                };

                for (auto subfolder : subfolders) {

                    // now add the media from the subfolders
                    mail(
                        add_media_atom_v,
                        subfolder,
                        true, // recursive yes!
                        uuid_before)
                        .request(caf::actor_cast<caf::actor>(this), infinite)
                        .then(
                            [=](const std::vector<UuidActor> &media) mutable {
                                result->insert(result->end(), media.begin(), media.end());
                                if (media.size()) {

                                    // make the subset and add the media into that.
                                    fs::path p(uri_to_posix_path(subfolder));
                                    const auto subset_name = std::string(p.filename().string());
                                    mail(
                                        create_session_object_atom_v,
                                        "Subset",
                                        subset_name,
                                        utility::Uuid(),
                                        false)
                                        .request(caf::actor_cast<caf::actor>(this), infinite)
                                        .then(
                                            [=](utility::UuidUuidActor subset) mutable {
                                                mail(add_media_atom_v, media, utility::Uuid())
                                                    .request(subset.second.actor(), infinite)
                                                    .then(
                                                        [=](bool) mutable { check_deliver(); },
                                                        [=](caf::error &err) mutable {
                                                            log_caf_error(err);
                                                            check_deliver();
                                                        });
                                            },
                                            [=](caf::error &err) mutable {
                                                log_caf_error(err);
                                                check_deliver();
                                            });
                                }
                            },
                            [=](caf::error &err) mutable {
                                log_caf_error(err);
                                check_deliver();
                            });
                }
            },
            [=](caf::error &err) mutable { rp.deliver(err); });

    mail(utility::event_atom_v, loading_media_atom_v, true).send(Playlist::event_group());
}

bool PlaylistActor::request_to_set_data_value(const int key, const utility::AnyPtr &value) {

    if (key == session::flagColourRole) {
        // TODO: ditch reflag_container_atom_v and handle flag setting differently
        if (value && value->type() == typeid(std::string)) {
            auto flag = std::any_cast<const std::string &>(*value);
            // Handle the flag value as needed
            anon_mail(reflag_container_atom_v, flag, Playlist::uuid()).send(caf::actor_cast<caf::actor>(this));
            return false;
        }
    }
    return ObjectActor::request_to_set_data_value(key, value);

}


namespace {
static const char * session_list_qml = R"qml(
    import QtQuick
    import xStudio 1.0

    XsPlaylistItemDelegate {
        anchors.fill: parent
    }
)qml";
}
    

REGISTER_SESSION_OBJECT(PlaylistActor, Playlist, session_list_qml)
