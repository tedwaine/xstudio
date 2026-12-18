// SPDX-License-Identifier: Apache-2.0
#include <caf/policy/select_all.hpp>
#include <caf/actor_registry.hpp>

#include <tuple>

#include "xstudio/atoms.hpp"
#include "xstudio/bookmark/enums.hpp"
#include "xstudio/bookmark/bookmark_actor.hpp"
#include "xstudio/broadcast/broadcast_actor.hpp"
#include "xstudio/json_store/json_store_actor.hpp"
#include "xstudio/media/media.hpp"
#include "xstudio/utility/helpers.hpp"
#include "xstudio/utility/logging.hpp"
#include "xstudio/utility/media_reference.hpp"
#include "xstudio/thumbnail/thumbnail.hpp"


using namespace xstudio;
using namespace xstudio::utility;
using namespace xstudio::bookmark;
using namespace nlohmann;
using namespace caf;

namespace {} // namespace

void BookmarkActor::on_exit() {
    leave_event_group(this, json_store_);
    json_store_ = caf::actor();
    XStudioActor::on_exit();
}

BookmarkActor::BookmarkActor(caf::actor_config &cfg, const utility::JsonStore &jsn)
    : core::XStudioActor(cfg, "BookmarkActor"), Bookmark(static_cast<utility::JsonStore>(jsn["base"])) {

    if (not jsn.count("store") or jsn["store"].is_null()) {
        json_store_ = spawn<json_store::JsonStoreActor>(
            utility::Uuid::generate(), utility::JsonStore(), std::chrono::milliseconds(50));
    } else {
        json_store_ = spawn<json_store::JsonStoreActor>(
            utility::Uuid::generate(),
            static_cast<JsonStore>(jsn["store"]),
            std::chrono::milliseconds(50));
    }
    link_to(json_store_);
    join_event_group(this, json_store_);
    init();

    if (jsn["base"].contains("annotation") and not jsn["base"]["annotation"].is_null()) {
        build_annotation_via_plugin(static_cast<utility::JsonStore>(jsn["base"]["annotation"]));
    }
}

BookmarkActor::BookmarkActor(
    caf::actor_config &cfg, const utility::Uuid &uuid, const Bookmark &base)
    : core::XStudioActor(cfg, "BookmarkActor"), Bookmark(base) {
    Bookmark::set_uuid(uuid);

    json_store_ = spawn<json_store::JsonStoreActor>(
        utility::Uuid::generate(), utility::JsonStore(), std::chrono::milliseconds(50));

    link_to(json_store_);
    join_event_group(this, json_store_);

    init();

    if (base.annotation_) {
        utility::Uuid plugin_uuid;
        utility::JsonStore anno_data = base.annotation_->serialise(plugin_uuid);
        anno_data["plugin_uuid"]     = plugin_uuid;
        build_annotation_via_plugin(anno_data);
    }
}

caf::message_handler BookmarkActor::message_handler() {
    return caf::message_handler{
        make_ignore_error_handler(),

        [=](xstudio::broadcast::broadcast_down_atom, const caf::actor_addr &) {},

        [=](json_store::get_json_atom atom,
            const std::string &path,
            const bool /*fanout*/) -> caf::result<std::pair<UuidActor, JsonStore>> {
            auto rp = make_response_promise<std::pair<UuidActor, JsonStore>>();
            mail(atom, path)
                .request(json_store_, infinite)
                .then(
                    [=](const JsonStore &jsn) mutable {
                        rp.deliver(std::make_pair(UuidActor(Bookmark::uuid(), this), jsn));
                    },
                    [=](error &err) mutable {
                        rp.deliver(std::make_pair(UuidActor(Bookmark::uuid(), this), JsonStore()));
                    });
            return rp;
        },


        // watch for events...
        [=](json_store::update_atom,
            const JsonStore &change,
            const std::string &path,
            const JsonStore &full) {
            if (current_sender() == json_store_) {
                mail(json_store::update_atom_v, change, path, full).send(Bookmark::event_group());
            }
        },

        [=](json_store::update_atom, const JsonStore &full) mutable {
            if (current_sender() == json_store_) {
                mail(json_store::update_atom_v, full).send(Bookmark::event_group());
            }
        },

        [=](json_store::get_json_atom atom) { return mail(atom).delegate(json_store_); },

        [=](json_store::get_json_atom atom, const std::string &path) {
            return mail(atom, path).delegate(json_store_);
        },

        [=](json_store::set_json_atom atom, const JsonStore &json) {
            return mail(atom, json).delegate(json_store_);
        },

        [=](json_store::merge_json_atom atom, const JsonStore &json) {
            return mail(atom, json).delegate(json_store_);
        },

        [=](json_store::set_json_atom atom, const JsonStore &json, const std::string &path) {
            return mail(atom, json, path).delegate(json_store_);
        },


        [=](utility::serialise_atom) -> result<JsonStore> {
            auto rp = make_response_promise<JsonStore>();

            mail(json_store::get_json_atom_v, "")
                .request(json_store_, infinite)
                .then(
                    [=](const JsonStore &meta) mutable {
                        JsonStore jsn;
                        jsn["store"] = meta;
                        jsn["base"]  = Bookmark::serialise();
                        rp.deliver(jsn);
                    },
                    [=](error &err) mutable { rp.deliver(std::move(err)); });
            return rp;
        },

        [=](associate_bookmark_atom) -> UuidUuidActor {
            return UuidUuidActor(
                Bookmark::uuid(), UuidActor(Bookmark::owner(), caf::actor_cast<caf::actor>(owner_)));
        },

        [=](associate_bookmark_atom, bool) -> result<bool> {
            // this 'reassociates' a bookmark with it's source media actor that
            // it is attached (associated) with.
            auto rp = make_response_promise<bool>();
            mail(session::session_atom_v)
                .request(
                    system().registry().template get<caf::actor>(studio_registry), infinite)
                .then(
                    [=](caf::actor session) mutable {
                        mail(playlist::get_media_atom_v, Bookmark::owner())
                            .request(session, infinite)
                            .then(
                                [=](caf::actor media) mutable {
                                    utility::UuidActor ua(Bookmark::owner(), media);
                                    mail(associate_bookmark_atom_v, ua)
                                        .request(caf::actor_cast<caf::actor>(this), infinite)
                                        .then(
                                            [=](bool r) mutable { rp.deliver(r); },
                                            [=](caf::error &err) mutable { rp.deliver(err); });
                                },
                                [=](caf::error &err) mutable { rp.deliver(err); });
                    },
                    [=](caf::error &err) mutable { rp.deliver(err); });
            return rp;
        },

        [=](bookmark_detail_atom, const bool fanout) -> result<std::pair<UuidActor, BookmarkDetail>> {
            auto rp = make_response_promise<std::pair<UuidActor, BookmarkDetail>>();

            mail(bookmark_detail_atom_v)
                .request(caf::actor_cast<caf::actor>(this), infinite)
                .then(
                    [=](const BookmarkDetail &detail) mutable {
                        rp.deliver(std::make_pair(
                            UuidActor(Bookmark::uuid(), caf::actor_cast<caf::actor>(this)), detail
                        ));
                    },
                    [=](caf::error &err) mutable {
                        rp.deliver(std::make_pair(UuidActor(), BookmarkDetail()));
                    }
            );

            return rp;
        },

        [=](bookmark_detail_atom) -> result<BookmarkDetail> {
            auto detail        = BookmarkDetail(*this);
            detail.actor_addr_ = caf::actor_cast<caf::actor_addr>(this);
            if (not owner_)
                return detail;

            auto rp = make_response_promise<BookmarkDetail>();

            mail(playlist::reflag_container_atom_v)
                .request(caf::actor_cast<caf::actor>(owner_), infinite)
                .then(
                    [=](const std::tuple<std::string, std::string> &flag) mutable {
                        detail.media_flag_ = std::get<1>(flag);
                        mail(media::media_reference_atom_v, utility::Uuid())
                            .request(caf::actor_cast<caf::actor>(owner_), infinite)
                            .then(
                                [=](const std::pair<Uuid, MediaReference> result) mutable {
                                    (*(detail.owner_)).actor() =
                                        caf::actor_cast<caf::actor>(owner_);
                                    detail.logical_start_frame_ =
                                        result.second.duration().frame(max(
                                            timebase::k_flicks_zero_seconds, Bookmark::start()));
                                    detail.media_reference_ = result.second;

                                    // init timecode
                                    if(not detail.owner_timecode_ or *(detail.owner_timecode_) == timebase::k_flicks_low) {
                                        Bookmark::set_owner_timecode(
                                            result.second.timecode().total_frames() * result.second.rate()
                                        );
                                        detail.owner_timecode_ = Bookmark::owner_timecode();
                                    }

                                    rp.deliver(detail);
                                },
                                [=](caf::error &err) mutable { rp.deliver(err); });
                    },
                    [=](caf::error &err) mutable { rp.deliver(err); });
            return rp;
        },

        [=](bookmark_detail_atom, const BookmarkDetail &detail) -> bool {
            auto changed = Bookmark::update(detail);
            if (detail.owner_) {
                Bookmark::set_owner((*detail.owner_).uuid());
                anon_mail(associate_bookmark_atom_v, *detail.owner_)
                    .send(caf::actor_cast<caf::actor>(this));
            }

            if (changed) {
                update_properties();
                mail(utility::event_atom_v, bookmark_change_atom_v, Bookmark::uuid())
                    .send(Bookmark::event_group());
                Bookmark::send_changed();
            }
            return changed;
        },
        // reconnect to owner actor.
        [=](associate_bookmark_atom, const UuidActor &src) -> bool {
            if (src.uuid() == Bookmark::owner()) {
                if (caf::actor_cast<caf::actor>(owner_) != src.actor()) {
                    set_owner(src.actor());
                }
                return true;
            }
            return false;
        },

        // reconnect to owner actor.
        [=](associate_bookmark_atom, const UuidActorVector &src) -> bool {
            for (const auto &i : src) {
                if (i.uuid() == Bookmark::owner()) {
                    if (caf::actor_cast<caf::actor>(owner_) != i.actor()) {
                        set_owner(i.actor());
                    }
                    return true;
                }
            }
            return false;
        },

        [=](add_annotation_atom, AnnotationBasePtr anno) -> bool {
            if (Bookmark::annotation_ == anno)
                return false;
            Bookmark::annotation_ = anno;
            set_ui_role_data(bookmark::hasAnnotationRole, Bookmark::has_annotation());
            mail(utility::event_atom_v, bookmark_change_atom_v, Bookmark::uuid())
                .send(Bookmark::event_group());
            get_data_value(bookmark::thumbnailRole);
            // Bookmark::send_changed();
            return true;
        },

        [=](add_annotation_atom, const utility::JsonStore &anno_data) -> bool {
            build_annotation_via_plugin(anno_data);
            return true;
        },

        [=](get_annotation_atom) -> AnnotationBasePtr {
            if (!Bookmark::annotation_) {
                // if there is no annotation on this note, we return a temporary empty
                // annotation base that just does the job of carrying the bookmark uuid through
                // to the annotation tools. We need this because when the user starts drawing on
                // screen on a frame where a note (bookmark) exists but there is as-yet no
                // annotation we want to add the new drawings to the note. The annotation tool
                // needs to know the uuid of the on-screen note to do this.
                return std::make_shared<bookmark::AnnotationBase>(
                    utility::JsonStore(), Bookmark::uuid());
            }
            return Bookmark::annotation_;
        },

        [=](bookmark_detail_atom, get_annotation_atom) -> result<BookmarkAndAnnotationPtr> {
            auto rp = make_response_promise<BookmarkAndAnnotationPtr>();
            mail(bookmark_detail_atom_v)
                .request(caf::actor_cast<caf::actor>(this), infinite)
                .then(
                    [=](const BookmarkDetail &detail) mutable {
                        auto data         = new BookmarkAndAnnotation;
                        data->detail_     = detail;
                        data->annotation_ = Bookmark::annotation_;
                        BookmarkAndAnnotationPtr ptr(data);
                        rp.deliver(ptr);
                    },
                    [=](const error &err) mutable { rp.deliver(err); });
            return rp;
        },

        [=](utility::duplicate_atom) -> result<utility::UuidActor> {
            auto rp = make_response_promise<UuidActor>();

            mail(json_store::get_json_atom_v)
                .request(json_store_, infinite)
                .then(
                    [=](const JsonStore &meta) mutable {
                        auto uuid  = utility::Uuid::generate();
                        auto actor = spawn<BookmarkActor>(uuid, (*this));

                        mail(json_store::set_json_atom_v, meta)
                            .request(actor, infinite)
                            .then(
                                [=](bool) mutable { rp.deliver(UuidActor(uuid, actor)); },
                                [=](const error &err) mutable { rp.deliver(err); });
                    },
                    [=](const error &err) mutable { rp.deliver(err); });

            return rp;
        },

        [=](media::media_reference_atom atom) -> caf::result<utility::MediaReference> {
            if (not owner_)
                return make_error(xstudio_error::error, "Bookmark unassociated.");

            auto rp = make_response_promise<utility::MediaReference>();
            mail(atom, utility::Uuid())
                .request(caf::actor_cast<caf::actor>(owner_), infinite)
                .then(
                    [=](const std::pair<Uuid, MediaReference> result) mutable {
                        rp.deliver(result.second);
                    },
                    [=](caf::error &err) mutable { rp.deliver(err); });
            return rp;
        },

        [=](media::get_media_pointer_atom) -> caf::result<media::AVFrameID> {
            if (not owner_)
                return make_error(xstudio_error::error, "Bookmark unassociated.");

            auto rp = make_response_promise<media::AVFrameID>();

            // need media ref
            mail(media::media_reference_atom_v)
                .request(caf::actor_cast<caf::actor>(this), infinite)
                .then(
                    [=](const utility::MediaReference &mediaref) mutable {
                        // also need bookmark detail
                        // for bookmark start.
                        // cache ?
                        auto lframe = mediaref.duration().frame(Bookmark::start());
                        rp.delegate(
                            caf::actor_cast<caf::actor>(owner_),
                            media::get_media_pointer_atom_v,
                            media::MediaType::MT_IMAGE,
                            lframe);
                    },
                    [=](caf::error &err) mutable { rp.deliver(err); });

            return rp;
        },
        
        [=](bookmark::render_annotations_atom,
            const int width
            ) -> result<thumbnail::ThumbnailBufferPtr> {
            // render the first frame of the given bookmark with overlay annotations
            auto rp = make_response_promise<thumbnail::ThumbnailBufferPtr>();
            mail(bookmark_detail_atom_v)
                .request(caf::actor_cast<caf::actor>(this), infinite)
                .then(
                    [=](const BookmarkDetail &detail) mutable {

                        if (not detail.owner_ or not detail.logical_start_frame_) {
                            rp.deliver(make_error(xstudio_error::error, "Bookmark unassociated."));
                            return;
                        }
                        caf::actor owner        = detail.owner_->actor();
                        auto offscreen_renderer = system().registry().template get<caf::actor>(
                            offscreen_viewport_registry);
                        if (not offscreen_renderer) {
                            rp.deliver(make_error(xstudio_error::error, "Offscreen renderer not available."));
                            return;
                        }

                        rp.delegate(
                            offscreen_renderer,
                            ui::viewport::render_viewport_to_image_atom_v,
                            owner,                                 // media used to fetch image
                            *(detail.logical_start_frame_),        // media frame
                            thumbnail::THUMBNAIL_FORMAT::TF_RGB24, // format
                            width,                                 // output width
                            false, // 'auto scale' (where width is set by source image)
                            true   // render annotations
                        );
                    },
                    [=](const caf::error &err) mutable { rp.deliver(err); });
            return rp;
        }

    };
}

void BookmarkActor::init() {
    print_on_create(this, *this);
    print_on_exit(this, *this);
    update_properties();

    attach_functor([=](const caf::error &reason) {
        // this sends a dummy change event that will propagate from the owner, to playhead
        // so that playhead knows bookmark frame ranges have changed, for example
        // monitor_.dispose();

        auto owner = caf::actor_cast<caf::actor>(owner_);
        if (owner) {
            mail(utility::event_atom_v, remove_bookmark_atom_v, Bookmark::uuid()).send(owner);
        }
    });
}

void BookmarkActor::update_properties() {
    set_ui_role_data(bookmark::uuidRole, Bookmark::uuid());
    set_ui_role_data(bookmark::ownerRole, Bookmark::owner());
    set_ui_role_data(bookmark::enabledRole, Bookmark::enabled());
    set_ui_role_data(bookmark::focusRole, Bookmark::has_focus());
    set_ui_role_data(bookmark::visibleRole, Bookmark::visible());
    set_ui_role_data(bookmark::userTypeRole, Bookmark::user_type());
    set_ui_role_data(
        bookmark::userDataRole, std::make_shared<const std::any>(Bookmark::user_data()));
    set_ui_role_data(bookmark::hasNoteRole, Bookmark::has_note());
    set_ui_role_data(bookmark::hasAnnotationRole, Bookmark::has_annotation());

    const auto note = Bookmark::note();
    const auto created = note ? note->created() : Bookmark::created();
    set_ui_role_data(bookmark::createdRole, utility::to_string(created));
    set_ui_role_data(
        bookmark::createdEpochRole,
        static_cast<int64_t>(utility::to_epoc_milliseconds(created)));
    if (note) {
        set_ui_role_data(bookmark::authorRole, note->author());
        set_ui_role_data(bookmark::categoryRole, note->category());
        set_ui_role_data(bookmark::colourRole, note->colour());
        set_ui_role_data(bookmark::noteRole, note->note());
        set_ui_role_data(bookmark::subjectRole, note->subject());
    }

    mail(bookmark_detail_atom_v).request(caf::actor_cast<caf::actor>(this), infinite).then(
        [=](const bookmark::BookmarkDetail &detail) {
            set_ui_role_data(bookmark::startTimecodeRole, detail.start_timecode());
            set_ui_role_data(bookmark::endTimecodeRole, detail.end_timecode());
            set_ui_role_data(bookmark::durationTimecodeRole, detail.duration_timecode());

            if (detail.media_reference_) {
                const auto &media_reference = (*detail.media_reference_);
                set_ui_role_data(bookmark::startFrameRole, Bookmark::start() / media_reference.duration().rate().to_flicks());
                set_ui_role_data(bookmark::durationFrameRole, Bookmark::duration() / media_reference.duration().rate().to_flicks());
                set_ui_role_data(bookmark::endFrameRole, (Bookmark::duration()+Bookmark::start()) / media_reference.duration().rate().to_flicks());
            }
        });
}

void BookmarkActor::build_annotation_via_plugin(const utility::JsonStore &anno_data) {

    if (anno_data.contains("plugin_uuid")) {
        auto plugin_uuid = anno_data["plugin_uuid"].get<utility::Uuid>();
        if (plugin_uuid.is_null())
            return;
        auto pm = system().registry().template get<caf::actor>(plugin_manager_registry);

        mail(plugin_manager::spawn_plugin_atom_v, plugin_uuid, utility::JsonStore())
            .request(pm, infinite)
            .then(
                [=](caf::actor annotations_plugin) {
                    mail(build_annotation_atom_v, anno_data)
                        .request(annotations_plugin, infinite)
                        .then(
                            [=](AnnotationBasePtr &anno) {
                                // nobody else owns the content of anno yet so const cast is ok.
                                const_cast<AnnotationBase *>(anno.get())->bookmark_uuid_ =
                                    Bookmark::uuid();
                                Bookmark::annotation_ = anno;
                                set_ui_role_data(bookmark::hasAnnotationRole, Bookmark::has_annotation());
                                mail(
                                    utility::event_atom_v, bookmark_change_atom_v, Bookmark::uuid())
                                    .send(Bookmark::event_group());
                            },
                            [=](caf::error &err) mutable {
                                log_caf_error(err);
                                // use base annotation class - this does nothing but stores and
                                // will later serialise annotation data, so annotations aren't
                                // erased from the session even though we've failed to load
                                // the desired plugin.
                                Bookmark::annotation_.reset(
                                    new AnnotationBase(anno_data, Bookmark::uuid()));
                                set_ui_role_data(bookmark::hasAnnotationRole, Bookmark::has_annotation());
                                mail(
                                    utility::event_atom_v, bookmark_change_atom_v, Bookmark::uuid())
                                    .send(Bookmark::event_group());
                            });
                },
                [=](caf::error &err) mutable {
                    log_caf_error(err);
                    // see comment above.
                    Bookmark::annotation_.reset(new AnnotationBase(anno_data, Bookmark::uuid()));
                    set_ui_role_data(bookmark::hasAnnotationRole, Bookmark::has_annotation());
                    mail(utility::event_atom_v, bookmark_change_atom_v, Bookmark::uuid())
                        .send(Bookmark::event_group());
                });

    } else {
        if (not anno_data.is_null())
            spdlog::warn(
                "{} AnnotationBase serialised data does not include annotations plugin uuid",
                __PRETTY_FUNCTION__);
        Bookmark::annotation_.reset(new AnnotationBase(anno_data, Bookmark::uuid()));
        set_ui_role_data(bookmark::hasAnnotationRole, Bookmark::has_annotation());
        mail(utility::event_atom_v, bookmark_change_atom_v, Bookmark::uuid())
            .send(Bookmark::event_group());
    }
}

void BookmarkActor::set_owner(caf::actor owner, const bool dead) {

    // Note, owner is a MediaActor
    if (owner_) {
        monitor_.dispose();
        if (not dead) {
            auto src = caf::actor_cast<caf::event_based_actor *>(owner_);
            if (src)
                utility::leave_event_group(src, caf::actor_cast<caf::actor>(this));
        }
    }

    owner_ = caf::actor_cast<caf::actor_addr>(owner);

    if (owner) {
        monitor_ = monitor(owner, [this, addr = owner.address()](const error &) {
            if (addr == owner_) {
                // stop msg to media on killing bookmakr
                owner_ = caf::actor_addr();
                quit();
            }
        });

        mail(broadcast::join_broadcast_atom_v, owner)
            .request(Bookmark::event_group(), infinite)
            .then(
                [=](const bool) mutable {
                    mail(utility::event_atom_v, bookmark_change_atom_v, Bookmark::uuid())
                        .send(Bookmark::event_group());
                    update_properties();
                },
                [=](const error &err) mutable {
                    log_caf_error(err);
                });
        
    }
}

bool BookmarkActor::ui_request_to_set_role_data(const int key, const utility::AnyPtr &value) {

    // TODO: looking at this makes me feel like the bookmark data should just be stored in the XStudioActor data values
    // full stop. We can drop bookmark detail and simplify the class massively.

    static const std::set<int> user_set_roles = {startFrameRole, endFrameRole, durationFrameRole, noteRole, subjectRole, colourRole, authorRole, categoryRole};
    if (user_set_roles.contains(key)) {

        // this bookmark detail business is pretty weird. Why not store it as part of the bookmark itself?
        mail(media::media_reference_atom_v).request(caf::actor_cast<caf::actor>(this), infinite).then(
            [=](const utility::MediaReference &media_reference) {
                
                bookmark::BookmarkDetail detail;

                if (key == startFrameRole) {
                    // FIXME - better casting of numbers
                    try {
                        // qml passes numbers as double, so we need to handle both int and double types
                        detail.start_ = media_reference.rate().to_flicks()*int(round(std::any_cast<const double &>(*value)));
                    } catch (const std::bad_any_cast &e) {
                        spdlog::warn("Failed to cast value to double: {}", e.what());
                    }
                } else if (key == durationFrameRole) {
                    try {
                        // qml passes numbers as double, so we need to handle both int and double types
                        detail.duration_ = media_reference.rate().to_flicks()*int(round(std::any_cast<const double &>(*value)));
                    } catch (const std::bad_any_cast &e) {
                        try {
                            detail.duration_ = media_reference.rate().to_flicks()*(std::any_cast<const int &>(*value));
                        } catch (const std::bad_any_cast &e) {
                            spdlog::warn("Failed to cast value to int: {}", e.what());
                        }
                    }
                } else if (key == authorRole && typeid(std::string) == value->type()) {
                    const std::string &author = std::any_cast<const std::string &>(*value);
                    detail.author_ = author;
                } else if (key == noteRole && typeid(std::string) == value->type()) {
                    const std::string &note = std::any_cast<const std::string &>(*value);
                    detail.note_ = note;
                } else if (key == subjectRole && typeid(std::string) == value->type()) {
                    const std::string &subject = std::any_cast<const std::string &>(*value);
                    detail.subject_ = subject;
                } else if (key == colourRole) {
                    const std::string &colour = std::any_cast<const std::string &>(*value);
                    detail.colour_ = colour;
                } else if (key == categoryRole && typeid(std::string) == value->type()) {
                    const std::string &category = std::any_cast<const std::string &>(*value);
                    detail.category_ = category;
                }

                anon_mail(bookmark_detail_atom_v, detail).send(caf::actor_cast<caf::actor>(this));

            },
            [=](const error &err) mutable {
                log_caf_error(err);
            });
        return false;

    } 
    return XStudioActor::ui_request_to_set_role_data(key, value);
}

utility::AnyPtr BookmarkActor::get_data_value(const int key) {
    
    if (key == thumbnailRole) {

        std::cerr << "Requesting thumbnail..." << std::endl;
        mail(render_annotations_atom_v, 256).request(caf::actor_cast<caf::actor>(this), infinite).then(
            [=](const thumbnail::ThumbnailBufferPtr &thumbnail) {

                set_ui_role_data(thumbnailRole, thumbnail);

            },
            [=](const error &err) {
                log_caf_error(err);
            });

    }    
    return XStudioActor::get_data_value(key);
}
