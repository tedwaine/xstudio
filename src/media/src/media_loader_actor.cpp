// SPDX-License-Identifier: Apache-2.0
#include "xstudio/atoms.hpp"
#include "xstudio/media/media_loader_actor.hpp"
#include "xstudio/utility/helpers.hpp"
#include "xstudio/utility/logging.hpp"

using namespace xstudio;
using namespace xstudio::media;

MediaLoaderActor::MediaLoaderActor(caf::actor_config &cfg) : caf::event_based_actor(cfg) {
    system.registry().put(media_loader_actor, this);
}

void MediaLoaderActor::on_exit() {
    system.registry().erase(media_loader_actor);
}

caf::behavior MediaLoaderActor::make_behavior() {
    return {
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
            join_event_group(this, media);
            MediaContainerActor::insert_media(ua, uuid_before);
            link_to(media);

            delayed_add_media_.push_back(ua);
            mail(playlist::add_media_atom_v, utility::event_atom_v)
                .delay(MEDIA_NOTIFY_DELAY_FAST)
                .send(this);

            // mail(utility::event_atom_v, add_media_atom_v,
            // UuidActorVector({ua})).send(ContainerActor::event_group()); mail(utility::event_atom_v,
            // add_media_atom_v, UuidActorVector({ua})).send(playlist_broadcast_);
            // send_content_changed_event();
            ContainerActor::send_changed();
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
                join_event_group(this, media);
                MediaContainerActor::insert_media(ua, uuid_before);
                link_to(media);
            }

            delayed_add_media_.insert(delayed_add_media_.end(), result.begin(), result.end());

            mail(playlist::add_media_atom_v, utility::event_atom_v)
                .delay(MEDIA_NOTIFY_DELAY_FAST)
                .send(this);

            // mail(utility::event_atom_v, add_media_atom_v, result).send(ContainerActor::event_group());
            // mail(utility::event_atom_v, add_media_atom_v, result).send(playlist_broadcast_);

            send_content_changed_event();
            ContainerActor::send_changed();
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

            const utility::UuidList media = MediaContainerActor::media();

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

            mail(utility::event_atom_v, loading_media_atom_v, true).send(ContainerActor::event_group());

            if (path.scheme() == "file" or path.scheme().find("http") == 0 or path.scheme().find("xstudio") == 0) {
                spawn(
                    blocking_loader,
                    rp,
                    UuidActor(ContainerActor::uuid(), actor_cast<caf::actor>(this)),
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
                    UuidActor(ContainerActor::uuid(), actor_cast<caf::actor>(this)),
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
                if (!MediaContainerActor::contains_media(media.uuid())) {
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
                MediaContainerActor::insert_media(i, uuid_before);
                link_to(i.actor());
                join_event_group(this, i.actor());
            }


            // async caf system means we reverse iterate through our list and use 'await' so
            // that we are guaranteed to add them (in the innermost request response) in the
            // correct order
            for (auto i : media_actors) {
                mail(media::acquire_media_detail_atom_v, Playlist::media_rate())
                    .request(i.actor(), infinite)
                    .then(

                        [=](const bool) mutable {
                            mail(media_hook::get_media_hook_atom_v)
                                .request(i.actor(), infinite)
                                .then(
                                    [=](bool) mutable {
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
                                            //     media_actors).send(// ContainerActor::event_group());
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
        }

    };
}
