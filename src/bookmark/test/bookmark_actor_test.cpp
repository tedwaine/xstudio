// SPDX-License-Identifier: Apache-2.0
#include <caf/all.hpp>
#include <gtest/gtest.h>
#include <thread>

#include "xstudio/atoms.hpp"
#include "xstudio/playlist/playlist_actor.hpp"
#include "xstudio/bookmark/bookmark_actor.hpp"
#include "xstudio/bookmark/bookmarks_actor.hpp"
#include "xstudio/bookmark/enums.hpp"
#include "xstudio/utility/helpers.hpp"

using namespace std::chrono_literals;
using namespace xstudio::utility;
using namespace xstudio::playlist;
using namespace xstudio::bookmark;
using namespace xstudio;

using namespace caf;

#include "xstudio/utility/serialise_headers.hpp"


ACTOR_TEST_SETUP()

namespace {
struct ActorCleanup {
    caf::scoped_actor &self;
    std::vector<caf::actor> actors;

    ~ActorCleanup() {
        for (const auto &actor : actors)
            self->send_exit(actor, caf::exit_reason::user_shutdown);
    }
};
} // namespace

TEST(BookmarkActorTest, Test) { fixture f; }

TEST(BookmarkActorTest, PublishesAndUpdatesBookmarkProperties) {
    fixture f;
    const auto id = Uuid::generate();
    const auto actor = f.self->spawn<BookmarkActor>(id);
    ActorCleanup cleanup{f.self, {actor}};
    const auto subscriber = actor_cast<caf::actor>(f.self);
    auto snapshot = request_receive_wait<ObjectDataTreePtr>(
        *f.self, actor, 5s, property_atom_v, subscriber);
    EXPECT_EQ(snapshot->get_data_value<Uuid>(bookmark::uuidRole), id);
    EXPECT_EQ(snapshot->get_data_value<Uuid>(bookmark::ownerRole), Uuid());
    EXPECT_EQ(snapshot->get_data_value<bool>(bookmark::enabledRole), true);
    EXPECT_EQ(snapshot->get_data_value<bool>(bookmark::visibleRole), true);
    EXPECT_EQ(snapshot->get_data_value<bool>(bookmark::focusRole), false);
    EXPECT_EQ(snapshot->get_data_value<bool>(bookmark::hasNoteRole), false);
    EXPECT_EQ(snapshot->get_data_value<bool>(bookmark::hasAnnotationRole), false);
    EXPECT_FALSE(snapshot->has_data_value(bookmark::noteRole));

    BookmarkDetail visible_change;
    visible_change.visible_ = false;
    EXPECT_TRUE(request_receive_wait<bool>(
        *f.self, actor, 5s, bookmark_detail_atom_v, visible_change));
    bool received = false;
    f.self->receive(
        [&](event_atom, property_atom, const std::vector<int> &path, int role, const AnyPtr &value) {
            EXPECT_TRUE(path.empty());
            EXPECT_EQ(role, bookmark::visibleRole);
            ASSERT_TRUE(value);
            EXPECT_EQ(std::any_cast<bool>(*value), false);
            received = true;
        },
        after(5s) >> [] {});
    EXPECT_TRUE(received);

    const auto owner = Uuid::generate();
    const auto created = sys_time_point(std::chrono::milliseconds(1700000123456LL));
    BookmarkDetail detail;
    detail.owner_ = UuidActor(owner, caf::actor());
    detail.enabled_ = false;
    detail.has_focus_ = true;
    detail.start_ = timebase::to_flicks(1.5);
    detail.duration_ = timebase::to_flicks(2.5);
    detail.user_type_ = "Review";
    detail.user_data_ = JsonStore(nlohmann::json{{"key", "value"}});
    detail.author_ = "Author";
    detail.category_ = "Category";
    detail.colour_ = "#ff0000";
    detail.note_ = "Note";
    detail.subject_ = "Subject";
    detail.created_ = created;
    EXPECT_TRUE(request_receive_wait<bool>(*f.self, actor, 5s, bookmark_detail_atom_v, detail));

    snapshot = request_receive_wait<ObjectDataTreePtr>(
        *f.self, actor, 5s, property_atom_v, subscriber);
    EXPECT_EQ(snapshot->get_data_value<Uuid>(bookmark::ownerRole), owner);
    EXPECT_EQ(snapshot->get_data_value<bool>(bookmark::enabledRole), false);
    EXPECT_EQ(snapshot->get_data_value<bool>(bookmark::focusRole), true);
    EXPECT_EQ(snapshot->get_data_value<bool>(bookmark::visibleRole), false);
    EXPECT_EQ(snapshot->get_data_value<double>(bookmark::startRole), 1.5);
    EXPECT_EQ(snapshot->get_data_value<double>(bookmark::durationRole), 2.5);
    EXPECT_EQ(snapshot->get_data_value<std::string>(bookmark::userTypeRole), "Review");
    EXPECT_EQ(snapshot->get_data_value<JsonStore>(bookmark::userDataRole), detail.user_data_);
    EXPECT_EQ(snapshot->get_data_value<bool>(bookmark::hasNoteRole), true);
    EXPECT_EQ(snapshot->get_data_value<std::string>(bookmark::authorRole), "Author");
    EXPECT_EQ(snapshot->get_data_value<std::string>(bookmark::categoryRole), "Category");
    EXPECT_EQ(snapshot->get_data_value<std::string>(bookmark::colourRole), "#ff0000");
    EXPECT_EQ(snapshot->get_data_value<std::string>(bookmark::noteRole), "Note");
    EXPECT_EQ(snapshot->get_data_value<std::string>(bookmark::subjectRole), "Subject");
    EXPECT_EQ(snapshot->get_data_value<int64_t>(bookmark::createdEpochRole), 1700000123456LL);
    EXPECT_EQ(snapshot->get_data_value<std::string>(bookmark::createdRole), utility::to_string(created));

    detail = BookmarkDetail();
    detail.user_data_ = JsonStore(nlohmann::json("text"));
    EXPECT_TRUE(request_receive_wait<bool>(*f.self, actor, 5s, bookmark_detail_atom_v, detail));
    snapshot = request_receive_wait<ObjectDataTreePtr>(
        *f.self, actor, 5s, property_atom_v, subscriber);
    EXPECT_EQ(snapshot->get_data_value<JsonStore>(bookmark::userDataRole), detail.user_data_);
    detail.user_data_ = JsonStore();
    EXPECT_TRUE(request_receive_wait<bool>(*f.self, actor, 5s, bookmark_detail_atom_v, detail));
    snapshot = request_receive_wait<ObjectDataTreePtr>(
        *f.self, actor, 5s, property_atom_v, subscriber);
    EXPECT_EQ(snapshot->get_data_value<JsonStore>(bookmark::userDataRole), detail.user_data_);

    const auto saved = request_receive_wait<JsonStore>(*f.self, actor, 5s, serialise_atom_v);
    const auto restored = f.self->spawn<BookmarkActor>(saved);
    cleanup.actors.push_back(restored);
    snapshot = request_receive_wait<ObjectDataTreePtr>(
        *f.self, restored, 5s, property_atom_v, subscriber);
    EXPECT_EQ(snapshot->get_data_value<Uuid>(bookmark::uuidRole), id);
    EXPECT_EQ(snapshot->get_data_value<std::string>(bookmark::noteRole), "Note");
    EXPECT_EQ(snapshot->get_data_value<int64_t>(bookmark::createdEpochRole), 1700000123456LL);
}

TEST(BookmarkActorTest, PublishesAnnotationPresence) {
    fixture f;
    const auto actor = f.self->spawn<BookmarkActor>();
    ActorCleanup cleanup{f.self, {actor}};
    const auto subscriber = actor_cast<caf::actor>(f.self);
    const AnnotationBasePtr annotation = std::make_shared<AnnotationBase>();
    EXPECT_TRUE(request_receive_wait<bool>(
        *f.self, actor, 5s, add_annotation_atom_v, annotation));
    auto snapshot = request_receive_wait<ObjectDataTreePtr>(
        *f.self, actor, 5s, property_atom_v, subscriber);
    EXPECT_EQ(snapshot->get_data_value<bool>(bookmark::hasAnnotationRole), true);
    EXPECT_TRUE(request_receive_wait<bool>(
        *f.self, actor, 5s, add_annotation_atom_v, AnnotationBasePtr()));
    snapshot = request_receive_wait<ObjectDataTreePtr>(
        *f.self, actor, 5s, property_atom_v, subscriber);
    EXPECT_EQ(snapshot->get_data_value<bool>(bookmark::hasAnnotationRole), false);
    EXPECT_TRUE(request_receive_wait<bool>(
        *f.self, actor, 5s, add_annotation_atom_v, JsonStore(nlohmann::json::object())));
    snapshot = request_receive_wait<ObjectDataTreePtr>(
        *f.self, actor, 5s, property_atom_v, subscriber);
    EXPECT_EQ(snapshot->get_data_value<bool>(bookmark::hasAnnotationRole), true);
}

TEST(BookmarkActorTest, PropagatesBookmarkPropertiesToManager) {
    fixture f;
    const auto manager = f.self->spawn<BookmarksActor>();
    ActorCleanup cleanup{f.self, {manager}};
    const auto child = request_receive_wait<UuidActor>(
        *f.self, manager, 5s, add_bookmark_atom_v);
    const auto subscriber = actor_cast<caf::actor>(f.self);
    auto snapshot = request_receive_wait<ObjectDataTreePtr>(
        *f.self, manager, 5s, property_atom_v, subscriber);
    ASSERT_EQ(snapshot->num_nodes(), 1);
    EXPECT_EQ(snapshot->get_node(0)->get_data_value<bool>(bookmark::enabledRole), true);

    BookmarkDetail detail;
    detail.enabled_ = false;
    EXPECT_TRUE(request_receive_wait<bool>(
        *f.self, child.actor(), 5s, bookmark_detail_atom_v, detail));
    bool received = false;
    f.self->receive(
        [&](event_atom, property_atom, const std::vector<int> &path, int role, const AnyPtr &value) {
            EXPECT_EQ(path, (std::vector<int>{0}));
            EXPECT_EQ(role, bookmark::enabledRole);
            ASSERT_TRUE(value);
            EXPECT_EQ(std::any_cast<bool>(*value), false);
            received = true;
        },
        after(5s) >> [] {});
    EXPECT_TRUE(received);
    snapshot = request_receive_wait<ObjectDataTreePtr>(
        *f.self, manager, 5s, property_atom_v, subscriber);
    EXPECT_EQ(snapshot->get_node(0)->get_data_value<bool>(bookmark::enabledRole), false);
}

TEST(BookmarkActorTest, BookmarkChildrenTrackAdditionAndExitInAncestorSnapshots) {
    fixture f;
    const auto manager_uuid = Uuid::generate();
    const auto manager = f.self->spawn<BookmarksActor>(manager_uuid);
    const auto root = f.self->spawn<ObjectActor>("root", Uuid::generate());
    const auto sibling_uuid = Uuid::generate();
    const auto sibling = f.self->spawn<ObjectActor>("sibling", sibling_uuid);
    ActorCleanup cleanup{f.self, {root, sibling, manager}};
    EXPECT_TRUE(request_receive_wait<bool>(
        *f.self, root, 5s, add_children_atom_v, UuidActor(sibling_uuid, sibling)));
    EXPECT_TRUE(request_receive_wait<bool>(
        *f.self, root, 5s, add_children_atom_v, UuidActor(manager_uuid, manager)));
    const auto subscriber = actor_cast<actor>(f.self);
    auto snapshot = request_receive_wait<ObjectDataTreePtr>(
        *f.self, root, 5s, property_atom_v, subscriber);
    ASSERT_EQ(snapshot->num_nodes(), 2);
    EXPECT_EQ(snapshot->get_node(1)->num_nodes(), 0);

    auto wait_for_add = [&] {
        bool received = false;
        f.self->receive(
            [&](event_atom, add_children_atom, const std::vector<int> &path, int,
                const ObjectDataTreePtr &, const Uuid &, const std::string &) {
                EXPECT_EQ(path, (std::vector<int>{1}));
                received = true;
            },
            after(5s) >> [] {});
        EXPECT_TRUE(received);
    };
    auto wait_for_remove = [&] {
        bool received = false;
        f.self->receive(
            [&](event_atom, remove_children_atom, const std::vector<int> &path) {
                EXPECT_EQ(path, (std::vector<int>{1, 0}));
                received = true;
            },
            after(5s) >> [] {});
        EXPECT_TRUE(received);
    };

    const auto first = request_receive_wait<UuidActor>(*f.self, manager, 5s, add_bookmark_atom_v);
    wait_for_add();
    const auto second_id = Uuid::generate();
    const auto second = request_receive_wait<UuidActor>(
        *f.self, manager, 5s, add_bookmark_atom_v, second_id);
    wait_for_add();
    snapshot = request_receive_wait<ObjectDataTreePtr>(*f.self, root, 5s, property_atom_v, subscriber);
    ASSERT_EQ(snapshot->get_node(1)->num_nodes(), 2);
    EXPECT_EQ(snapshot->get_node(1)->get_node(0)->get_data_value<Uuid>(session::uuidRole), first.uuid());
    EXPECT_EQ(snapshot->get_node(1)->get_node(1)->get_data_value<Uuid>(session::uuidRole), second.uuid());
    EXPECT_EQ(snapshot->get_node(1)->get_node(0)->get_data_value<std::string>(session::typeRole), "Bookmark");

    const auto manager_events = request_receive_wait<actor>(
        *f.self, manager, 5s, get_event_group_atom_v);
    EXPECT_TRUE(request_receive_wait<bool>(
        *f.self, manager_events, 5s, broadcast::join_broadcast_atom_v));
    const auto child_events = request_receive_wait<actor>(
        *f.self, second.actor(), 5s, get_event_group_atom_v);
    int subscribers = 0;
    for (int attempt = 0; attempt < 100 && subscribers == 0; ++attempt) {
        subscribers = request_receive_wait<int>(*f.self, child_events, 5s, true);
        if (!subscribers)
            std::this_thread::sleep_for(5ms);
    }
    ASSERT_GT(subscribers, 0);
    BookmarkDetail detail;
    detail.subject_ = "Changed";
    EXPECT_TRUE(request_receive_wait<bool>(
        *f.self, second.actor(), 5s, bookmark_detail_atom_v, detail));
    bool changed = false;
    f.self->receive(
        [&](event_atom, bookmark_change_atom, const UuidActor &bookmark) {
            EXPECT_EQ(bookmark, second);
            changed = true;
        },
        after(5s) >> [] {});
    EXPECT_TRUE(changed);
    EXPECT_TRUE(request_receive_wait<bool>(
        *f.self, manager, 5s, remove_bookmark_atom_v, first.uuid()));
    wait_for_remove();
    snapshot = request_receive_wait<ObjectDataTreePtr>(*f.self, root, 5s, property_atom_v, subscriber);
    ASSERT_EQ(snapshot->get_node(1)->num_nodes(), 1);
    EXPECT_EQ(snapshot->get_node(1)->get_node(0)->get_data_value<Uuid>(session::uuidRole), second.uuid());

    f.self->send_exit(second.actor(), exit_reason::user_shutdown);
    wait_for_remove();
    snapshot = request_receive_wait<ObjectDataTreePtr>(*f.self, root, 5s, property_atom_v, subscriber);
    EXPECT_EQ(snapshot->get_node(1)->num_nodes(), 0);
    EXPECT_TRUE(request_receive_wait<UuidActorVector>(*f.self, manager, 5s, get_bookmarks_atom_v).empty());

}

TEST(BookmarkActorTest, AdoptedAndRestoredBookmarksAppearOnceInTree) {
    fixture f;
    const auto manager = f.self->spawn<BookmarksActor>();
    const auto id = Uuid::generate();
    const UuidActor bookmark(id, f.self->spawn<BookmarkActor>(id));
    ActorCleanup cleanup{f.self, {manager, bookmark.actor()}};
    const UuidActorVector bookmarks{bookmark};
    EXPECT_TRUE(request_receive_wait<bool>(*f.self, manager, 5s, add_bookmark_atom_v, bookmarks));
    EXPECT_TRUE(request_receive_wait<bool>(*f.self, manager, 5s, add_bookmark_atom_v, bookmarks));
    const auto subscriber = actor_cast<actor>(f.self);
    auto snapshot = request_receive_wait<ObjectDataTreePtr>(
        *f.self, manager, 5s, property_atom_v, subscriber);
    ASSERT_EQ(snapshot->num_nodes(), 1);
    EXPECT_EQ(snapshot->get_node(0)->get_data_value<Uuid>(session::uuidRole), id);

    const UuidActor replacement(id, f.self->spawn<BookmarkActor>(id));
    cleanup.actors.push_back(replacement.actor());
    EXPECT_TRUE(request_receive_wait<bool>(
        *f.self, manager, 5s, add_bookmark_atom_v, UuidActorVector{replacement}));
    f.self->monitor(bookmark.actor());
    f.self->send_exit(bookmark.actor(), exit_reason::user_shutdown);
    bool old_exited = false;
    f.self->receive(
        [&](const down_msg &message) {
            EXPECT_EQ(message.source, bookmark.actor());
            old_exited = true;
        },
        after(5s) >> [] {});
    EXPECT_TRUE(old_exited);
    snapshot = request_receive_wait<ObjectDataTreePtr>(
        *f.self, manager, 5s, property_atom_v, subscriber);
    ASSERT_EQ(snapshot->num_nodes(), 1);
    EXPECT_EQ(
        snapshot->get_node(0)->get_data_value<actor_addr>(session::actorRole),
        replacement.actor().address());
    EXPECT_EQ(
        request_receive_wait<UuidActor>(*f.self, manager, 5s, get_bookmark_atom_v, id),
        replacement);

    const auto serialized = request_receive_wait<JsonStore>(*f.self, manager, 5s, serialise_atom_v);
    const auto restored = f.self->spawn<BookmarksActor>(serialized);
    cleanup.actors.push_back(restored);
    snapshot = request_receive_wait<ObjectDataTreePtr>(
        *f.self, restored, 5s, property_atom_v, subscriber);
    ASSERT_EQ(snapshot->num_nodes(), 1);
    EXPECT_EQ(snapshot->get_node(0)->get_data_value<Uuid>(session::uuidRole), id);
    EXPECT_EQ(request_receive_wait<UuidActorVector>(
        *f.self, restored, 5s, get_bookmarks_atom_v).size(), 1);

}

TEST(BookmarkSerializerTest, Test) {
    fixture f;

    binary_serializer::container_type buf;
    binary_serializer bs{f.system, buf};
}
