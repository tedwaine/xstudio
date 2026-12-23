// SPDX-License-Identifier: Apache-2.0
#include <caf/all.hpp>
#include <gtest/gtest.h>
#include <chrono>
#include <thread>

#include "xstudio/atoms.hpp"
#include "xstudio/timeline/clip_actor.hpp"
#include "xstudio/timeline/stack_actor.hpp"
#include "xstudio/timeline/timeline_actor.hpp"
#include "xstudio/timeline/track_actor.hpp"
#include "xstudio/ui/qml/helper_ui.hpp"
#include "session_model_ui.hpp"
#include "xstudio/utility/caf_helpers.hpp"
#include "xstudio/utility/serialise_headers.hpp"

CAF_PUSH_WARNINGS
#include <QCoreApplication>
#include <QEventLoop>
CAF_POP_WARNINGS

using namespace xstudio;
using namespace xstudio::utility;
using namespace xstudio::timeline;
using namespace xstudio::ui::qml;
using namespace std::chrono_literals;

namespace {

// The model is updated from the Qt event loop, driven here in place of the UI
template <class Condition> bool wait_for(Condition &&condition, const int timeout_ms = 4000) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    while (!condition()) {
        if (std::chrono::steady_clock::now() > end)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        std::this_thread::sleep_for(5ms);
    }
    return true;
}

QString type_of(const SessionModel &model, const QModelIndex &index) {
    return model.data(index, SessionModel::typeRole).toString();
}

// a timeline with one video track holding two clips
struct TimelineFixture {

    caf::actor_system &system = CafActorSystem::system();
    caf::scoped_actor self{system};

    caf::actor timeline;
    caf::actor track;

    TimelineFixture() {
        timeline    = self->spawn<TimelineActor>();
        auto stack  = request_receive<Item>(*self, timeline, item_atom_v, 0).actor();
        auto uuid   = Uuid::generate();
        track       = self->spawn<TrackActor>(
            "Track-001", FrameRate(), media::MediaType::MT_IMAGE, uuid);
        request_receive<JsonStore>(
            *self, stack, insert_item_atom_v, 0, UuidActorVector({UuidActor(uuid, track)}));
        add_clip("Clip-001");
        add_clip("Clip-002");
    }

    ~TimelineFixture() {
        self->send_exit(timeline, caf::exit_reason::user_shutdown);
        self->send_exit(track, caf::exit_reason::user_shutdown);
    }

    void add_clip(const std::string &name) {
        auto uuid = Uuid::generate();
        auto clip = self->spawn<ClipActor>(UuidActor(), name, uuid);
        request_receive<JsonStore>(
            *self,
            clip,
            active_range_atom_v,
            FrameRange(
                FrameRateDuration(0, timebase::k_flicks_24fps),
                FrameRateDuration(10, timebase::k_flicks_24fps)));
        request_receive<JsonStore>(
            *self, track, insert_item_atom_v, -1, UuidActorVector({UuidActor(uuid, clip)}));
    }
};

} // namespace

TEST(SessionModelTimelineTest, NoActorGivesEmptyModel) {
    SessionModel model;
    EXPECT_EQ(model.rowCount(), 0);
    EXPECT_FALSE(model.timelineIndex().isValid());
    EXPECT_FALSE(model.timelineItemIndex().isValid());
}

TEST(SessionModelTimelineTest, RootedOnTimelineActor) {
    TimelineFixture f;
    SessionModel model;

    model.setTimelineActorAddr(actorToQString(f.system, f.timeline));

    // there is just the timeline at the top level, no session or playlists
    ASSERT_EQ(model.rowCount(), 1);
    const QModelIndex timeline_index = model.timelineIndex();
    ASSERT_TRUE(timeline_index.isValid());
    EXPECT_EQ(type_of(model, timeline_index), "Timeline");

    // same layout of child nodes as for a Timeline that is a child of a Playlist
    ASSERT_EQ(model.rowCount(timeline_index), 4);
    EXPECT_EQ(type_of(model, model.index(0, 0, timeline_index)), "Media List");
    EXPECT_EQ(type_of(model, model.index(1, 0, timeline_index)), "PlayheadSelection");
    EXPECT_EQ(type_of(model, model.index(2, 0, timeline_index)), "TimelineItem");
    EXPECT_EQ(type_of(model, model.index(3, 0, timeline_index)), "Playhead");
    EXPECT_EQ(model.timelineItemIndex(), model.index(2, 0, timeline_index));

    // content is fetched from the timeline actor: Stack -> Track -> 2 Clips
    const QModelIndex item_index = model.timelineItemIndex();
    ASSERT_TRUE(wait_for([&] { return model.rowCount(item_index) == 1; }));

    const auto stack_index = model.index(0, 0, item_index);
    EXPECT_EQ(type_of(model, stack_index), "Stack");
    ASSERT_EQ(model.rowCount(stack_index), 1);

    const auto track_index = model.index(0, 0, stack_index);
    EXPECT_EQ(type_of(model, track_index), "Video Track");
    ASSERT_EQ(model.rowCount(track_index), 2);

    const auto clip_index = model.index(1, 0, track_index);
    EXPECT_EQ(type_of(model, clip_index), "Clip");
    EXPECT_EQ(model.data(clip_index, SessionModel::nameRole).toString(), "Clip-002");

    // the timeline can be found from any of its items without a playlist
    EXPECT_EQ(model.getTimelineIndex(clip_index), timeline_index);
    EXPECT_EQ(model.getTimelineTrackIndex(clip_index), track_index);
}

TEST(SessionModelTimelineTest, BackendEditsAreReflected) {
    TimelineFixture f;
    SessionModel model;
    model.setTimelineActorAddr(actorToQString(f.system, f.timeline));

    const QModelIndex item_index = model.timelineItemIndex();
    ASSERT_TRUE(wait_for([&] { return model.rowCount(item_index) == 1; }));
    const auto track_index = model.index(0, 0, model.index(0, 0, item_index));
    ASSERT_EQ(model.rowCount(track_index), 2);

    // an edit made on the backend arrives in the model via the timeline's event group
    f.add_clip("Clip-003");
    ASSERT_TRUE(wait_for([&] { return model.rowCount(track_index) == 3; }));
    EXPECT_EQ(
        model.data(model.index(2, 0, track_index), SessionModel::nameRole).toString(),
        "Clip-003");
}

TEST(SessionModelTimelineTest, ChangingActorRebuildsModel) {
    TimelineFixture a;
    TimelineFixture b;
    b.add_clip("Clip-003");

    SessionModel model;
    model.setTimelineActorAddr(actorToQString(a.system, a.timeline));
    ASSERT_TRUE(wait_for([&] { return model.rowCount(model.timelineItemIndex()) == 1; }));
    auto track_index = model.index(0, 0, model.index(0, 0, model.timelineItemIndex()));
    ASSERT_EQ(model.rowCount(track_index), 2);

    model.setTimelineActorAddr(actorToQString(b.system, b.timeline));
    ASSERT_TRUE(wait_for([&] { return model.rowCount(model.timelineItemIndex()) == 1; }));
    track_index = model.index(0, 0, model.index(0, 0, model.timelineItemIndex()));
    EXPECT_EQ(model.rowCount(track_index), 3);

    // clearing it empties the model
    model.setTimelineActorAddr(QString());
    EXPECT_EQ(model.rowCount(), 0);
    EXPECT_FALSE(model.timelineIndex().isValid());
}

int main(int argc, char *argv[]) {
    ::testing::InitGoogleTest(&argc, argv);
    CafActorSystem::instance();

    QCoreApplication app(argc, argv);
    new CafSystemObject(&app, CafActorSystem::system());

    const auto result = RUN_ALL_TESTS();

    CafActorSystem::exit();
    return result;
}
