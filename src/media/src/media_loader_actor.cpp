// SPDX-License-Identifier: Apache-2.0
#include "xstudio/atoms.hpp"
#include "xstudio/media/media_loader_actor.hpp"
#include "xstudio/media/media_actor.hpp"
#include "xstudio/utility/helpers.hpp"
#include "xstudio/utility/logging.hpp"

#include <caf/actor_registry.hpp>

using namespace xstudio;
using namespace xstudio::media;
using namespace xstudio::utility;

namespace {

void blocking_loader(
    blocking_actor *self,
    caf::typed_response_promise<UuidActorVector> rp,
    caf::actor playlist_to_add_to,
    const caf::uri &path,
    const bool recursive,
    const FrameRate &default_rate,
    const Uuid &before) {
    UuidActorVector result;
    UuidActorVector batched_media_to_add;

    // spdlog::error("blocking_loader uri {}", to_string(path));
    // spdlog::error("blocking_loader posix {}", uri_to_posix_path(path));

    utility::set_actor_ui_role_data(playlist_to_add_to, session::busyRole, true);

    std::vector<std::pair<caf::uri, FrameList>> items;
    if (path.scheme() == "file" || path.scheme().empty()) {
        items = scan_posix_path(uri_to_posix_path(path), recursive ? -1 : 0);
    } else {
        items.emplace_back(path, FrameList());
    }
        
    std::sort(
        std::begin(items),
        std::end(items),
        [](std::pair<caf::uri,  FrameList> a, std::pair<caf::uri, FrameList> b) {
            return a.first < b.first;
        });


    for (const auto &i : items) {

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
                    self->mail(playlist::add_media_atom_v, batched_media_to_add, before)
                        .request(playlist_to_add_to, infinite)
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
            .request(playlist_to_add_to, infinite)
            .receive(
                [=](const bool) mutable {},
                [=](error &err) {
                    log_caf_error(err);
                });
    }
    // event_msg.set_complete();
    // event::send_event(self, event_msg);

    // this message will update the 'loading_media_atom' status of the playlist in the UI
    utility::set_actor_ui_role_data(playlist_to_add_to, session::busyRole, false);
    // self->anon_mail(//
    // media_content_changed_atom_v).delay(std::chrono::seconds(1)).send(dst.actor());
    rp.deliver(result);
}

void blocking_loader_other(
    blocking_actor *self,
    caf::typed_response_promise<UuidActorVector> rp,
    caf::actor playlist_to_add_to,
    const caf::uri &path,
    const FrameRate &default_rate,
    const caf::actor &pm,
    const Uuid &before) {

    utility::set_actor_ui_role_data(playlist_to_add_to, session::busyRole, true);

    self->mail(data_source::use_data_atom_v, path, default_rate, false)
        .request(pm, infinite)
        .receive(
            [=](const UuidActorVector &uav) mutable {
                self->mail(playlist::add_media_atom_v, uav, before)
                    .request(playlist_to_add_to, infinite)
                    .receive(
                        [=](const bool) mutable {
                            utility::set_actor_ui_role_data(playlist_to_add_to, session::busyRole, false);
                            rp.deliver(uav);
                        },
                        [=](error &err) mutable {
                            utility::set_actor_ui_role_data(playlist_to_add_to, session::busyRole, false);
                            rp.deliver(std::move(err));
                        });
            },
            [=](error &err) mutable {
                utility::set_actor_ui_role_data(playlist_to_add_to, session::busyRole, false);
                rp.deliver(std::move(err));
            });
}

} // end anonymous namespace

MediaLoaderActor::MediaLoaderActor(caf::actor_config &cfg) : caf::event_based_actor(cfg) {
    system().registry().put(media_loader_registry, this);
}

void MediaLoaderActor::on_exit() {
    system().registry().erase(media_loader_registry);
}

caf::behavior MediaLoaderActor::make_behavior() {
    return {

        [=](playlist::add_media_atom,
            const std::string &name,
            const caf::uri &uri,
            const FrameList &frame_list,
            const UuidActor &uuid_before,
            const FrameRate &default_media_rate,
            caf::actor container_to_add_to) {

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
                          (ext.empty() ? "UNKNOWN" : ext), uri, default_media_rate, source_uuid)
                    : spawn<media::MediaSourceActor>(
                          (ext.empty() ? "UNKNOWN" : ext), uri, frame_list, default_media_rate, source_uuid);

            auto media = spawn<media::MediaActor>(
                name, uuid, UuidActorVector({UuidActor(source_uuid, source)}));

            return mail(playlist::add_media_atom_v, UuidActor(uuid, media), uuid_before)
                .delegate(container_to_add_to);
        },

        [=](playlist::add_media_atom,
            const std::string &name,
            const caf::uri &uri,
            const Uuid &uuid_before,
            const FrameRate &default_media_rate,
            caf::actor container_to_add_to) {
            return mail(playlist::add_media_atom_v, name, uri, FrameList(), uuid_before, default_media_rate, container_to_add_to)
                .delegate(as_actor());
        },

        [=](playlist::add_media_with_subsets_atom,
            const caf::uri &path,
            const Uuid &uuid_before, 
            const FrameRate &default_media_rate,
            caf::actor container_to_add_to) -> result<UuidActorVector> {
            auto rp = make_response_promise<UuidActorVector>();

            mail(type_atom_v).request(container_to_add_to, infinite).then(
                [=](const std::string &container_typ) mutable {
                    if (container_typ == "Playlist") {
                        // only playlists can have subsets
                        recursive_add_media_with_subsets(rp, path, uuid_before, default_media_rate, container_to_add_to);
                    } else {
                        // a non-playlist container cannot have subsets, so we fall back to adding media normally
                        rp.delegate(as_actor(), playlist::add_media_atom_v, path, true, uuid_before, default_media_rate, container_to_add_to);
                    }
                },
                [=](const caf::error &err) mutable {
                    rp.deliver(err);
                });
            return rp;
        },

        [=](playlist::add_media_atom atom,
            const std::string &name,
            const UuidActor &uuid_before,
            const FrameRate &default_media_rate,
            caf::actor container_to_add_to)  {

            // make an empty media actor with the given name and add it to the container
            const auto uuid   = Uuid::generate();
            auto media        = spawn<media::MediaActor>(name, uuid, UuidActorVector());
            auto ua           = UuidActor(uuid, media);
            
            return mail(playlist::add_media_atom_v, ua, uuid_before)
                .delegate(container_to_add_to);
        },


        [=](playlist::add_media_atom atom,
            const std::vector<std::string> &names,
            const UuidActor &uuid_before,
            const FrameRate &default_media_rate,
            caf::actor container_to_add_to) {

            // This makes empty named media actors, adds them to the playlist, and returns them as a vector.
            // Used for creating placeholder media actors that can be populated later.

            UuidActorVector new_media;
            for (const auto &name : names) {
                const auto uuid = Uuid::generate();
                auto media      = spawn<media::MediaActor>(name, uuid, UuidActorVector());
                new_media.emplace_back(UuidActor(uuid, media));
            }
            
            return mail(playlist::add_media_atom_v, new_media, uuid_before)
                .delegate(container_to_add_to);
        },

        [=](playlist::add_media_atom,
            const caf::uri &path,
            const bool recursive,
            const Uuid &uuid_before,
            const FrameRate &default_media_rate,
            caf::actor container_to_add_to
            ) -> result<UuidActorVector> {
            auto rp = make_response_promise<UuidActorVector>();

            if (path.scheme() == "file" or path.scheme().find("http") == 0 or path.scheme().find("xstudio") == 0) {
                spawn(
                    blocking_loader,
                    rp,
                    container_to_add_to,
                    path,
                    recursive,
                    default_media_rate,
                    uuid_before);

            } else {
                // Unrecognised URI scheme, so see if one of the plugins can do something with
                // it
                auto pm = system().registry().template get<caf::actor>(plugin_manager_registry);
                spawn(
                    blocking_loader_other,
                    rp,
                    container_to_add_to,
                    path,
                    default_media_rate,
                    pm,
                    uuid_before);
            }

            return rp;
        }

    };
}

void MediaLoaderActor::recursive_add_media_with_subsets(
    caf::typed_response_promise<UuidActorVector> rp,
    const caf::uri &path,
    const Uuid &uuid_before,
    const FrameRate &default_media_rate,
    caf::actor playlist_to_add_to) {

    // 'path' should be a directory. Media directly within the directory
    // will be added to this playlsit only.
    // Any subdirectories in path will create a named subset, and the media
    // within that subdirectory will be added to this subset

    auto result = std::make_shared<UuidActorVector>();
    utility::set_actor_ui_role_data(playlist_to_add_to, session::busyRole, true);

    // First add media items that are directly inside 'path'
    mail(
        playlist::add_media_atom_v,
        path,
        false, // not recursive
        uuid_before,
        default_media_rate,
        playlist_to_add_to)
        .request(as_actor(), infinite)
        .then(
            [=](const UuidActorVector &media) mutable {
                result->insert(result->end(), media.begin(), media.end());

                // find child folders
                std::vector<caf::uri> subfolders = uri_subfolders(path);
                auto auto_responder = AutoResponder<UuidActorVector>(subfolders.size(), rp);
                auto_responder.set_callback([=](UuidActorVector &result) mutable {
                    utility::set_actor_ui_role_data(playlist_to_add_to, session::busyRole, false);
                });

                for (auto subfolder : subfolders) {

                    // now add the media from the subfolders
                    mail(
                        playlist::add_media_atom_v,
                        subfolder,
                        true, // recursive yes!
                        uuid_before,
                        default_media_rate,
                        playlist_to_add_to)
                        .request(as_actor(), infinite)
                        .then(
                            [=](const UuidActorVector &media) mutable {
                                result->insert(result->end(), media.begin(), media.end());
                                if (media.size()) {

                                    // make the subset and add the media into that.
                                    fs::path p(uri_to_posix_path(subfolder));
                                    const auto subset_name = std::string(p.filename().string());
                                    mail(
                                        playlist::create_session_object_atom_v,
                                        "Subset",
                                        subset_name,
                                        Uuid())
                                        .request(playlist_to_add_to, infinite)
                                        .then(
                                            [=](UuidActor subset) mutable {
                                                mail(playlist::add_media_atom_v, media, Uuid())
                                                    .request(subset, infinite)
                                                    .then(
                                                        [=](bool) mutable { auto_responder.decrement(); },
                                                        [=](caf::error &err) mutable {
                                                            log_caf_error(err);
                                                            auto_responder.decrement(err);
                                                        });
                                            },
                                            [=](caf::error &err) mutable {
                                                log_caf_error(err);
                                                auto_responder.decrement();
                                            });
                                } else {
                                    auto_responder.decrement();
                                }
                            },
                            [=](caf::error &err) mutable {
                                log_caf_error(err);
                                auto_responder.decrement();
                            });
                }
            },
            [=](caf::error &err) mutable { rp.deliver(err); });

}

