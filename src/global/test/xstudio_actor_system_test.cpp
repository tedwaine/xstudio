// SPDX-License-Identifier: Apache-2.0

#include <gtest/gtest.h>

#include "xstudio/global/xstudio_actor_system.hpp"

using namespace xstudio;

TEST(CafActorSystemTest, ExitsWithoutGlobalActor) {
    EXPECT_NO_THROW({
        CafActorSystem::instance();
        CafActorSystem::exit();
    });
}

TEST(CafActorSystemTest, ExitsWithGlobalActor) {
    EXPECT_NO_THROW({
        utility::start_logger();
        auto global_actor = CafActorSystem::global_actor(false, false, "XStudio");
        EXPECT_TRUE(global_actor);
        global_actor = caf::actor();
        CafActorSystem::exit();
    });
}
