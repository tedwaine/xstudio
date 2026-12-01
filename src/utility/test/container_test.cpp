// SPDX-License-Identifier: Apache-2.0
#include "xstudio/utility/container.hpp"
#include <gtest/gtest.h>

using namespace xstudio::utility;
using namespace nlohmann;

TEST(UuidTreeTest, Test) {
    UuidTree<int> u(0);

    EXPECT_FALSE(u.uuid().is_null());
    EXPECT_EQ(u.value(), 0);
    EXPECT_EQ(u.size(), size_t(0));
    EXPECT_TRUE(u.empty());
    EXPECT_FALSE(u.count(Uuid()));
    EXPECT_TRUE(u.count(u.uuid()));

    auto new_uid = u.insert(2);
    EXPECT_EQ(u.size(), size_t(1));
    EXPECT_FALSE(u.empty());
    EXPECT_TRUE(u.count(*new_uid));

    UuidTree<int> uu = *u.copy(*new_uid);
    EXPECT_EQ(uu.uuid(), *new_uid);


    EXPECT_TRUE(u.remove(*new_uid));
    EXPECT_EQ(u.size(), size_t(0));
    EXPECT_TRUE(u.empty());
    EXPECT_FALSE(u.count(*new_uid));

    // UuidTree<int> uu(u.serialise());
    // EXPECT_EQ(u.value(), uu.value());

    EXPECT_TRUE(u.find(u.uuid()));

    std::cout << u << std::endl;
}

TEST(ContainerTest, Test) {
    Container c{"test", "unknown"};

    EXPECT_EQ(c.name(), "test");

    c.set_name("test2");
    EXPECT_EQ(c.name(), "test2");

    EXPECT_FALSE(c.uuid().is_null());

    Container c2{c.serialise()};
    EXPECT_EQ(c2.name(), "test2");
    EXPECT_EQ(c.uuid(), c.uuid());
}

TEST(LegacyContainerOrderTest, RoundTrip) {
    const auto root = Uuid::generate();
    const auto playlist = Uuid::generate();
    std::vector<LegacyContainerRecord> records{
        {playlist, "Review", "Playlist", "#FF0000FF"}};

    const auto json = serialise_legacy_container_order(
        "Session", "Session", root, records);
    EXPECT_EQ(json.at("uuid").get<Uuid>(), root);
    EXPECT_EQ(json.at("value").at("uuid").get<Uuid>(), root);
    EXPECT_EQ(json.at("children").at(0).at("uuid").get<Uuid>(), playlist);
    EXPECT_EQ(deserialise_legacy_container_order(json), records);
}

TEST(LegacyContainerOrderTest, IgnoresOldNodeUuid) {
    const auto actor_uuid = Uuid::generate();
    auto json = serialise_legacy_container_order(
        "Playlist", "Playlist", Uuid::generate(),
        {{actor_uuid, "Divider", "ContainerDivider", "#00FF00FF"}});
    json["children"][0]["uuid"] = Uuid::generate();

    const auto records = deserialise_legacy_container_order(json);
    ASSERT_EQ(records.size(), 1);
    EXPECT_EQ(records[0].uuid_, actor_uuid);
}

TEST(LegacyContainerOrderTest, RejectsGroupsAndNesting) {
    const auto json = serialise_legacy_container_order(
        "Session", "Session", Uuid::generate(),
        {{Uuid::generate(), "Group", "ContainerGroup", "#00000000"}});
    EXPECT_THROW(deserialise_legacy_container_order(json), std::runtime_error);

    auto nested = serialise_legacy_container_order(
        "Session", "Session", Uuid::generate(),
        {{Uuid::generate(), "Playlist", "Playlist", "#00000000"}});
    nested["children"][0]["children"].push_back(nlohmann::json::object());
    EXPECT_THROW(deserialise_legacy_container_order(nested), std::runtime_error);
}
