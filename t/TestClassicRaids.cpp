/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license, you may redistribute it
 * and/or modify it under version 3 of the License, or (at your option), any later version.
 */

// Authored-data lints for the classic raid patches that summon a boss with no
// creature spawn row: Zul'Gurub's Arlokk (the Gong of Bethekk) and Temple of
// Ahn'Qiraj's Ouro (his mound), plus the BWL panel placement of the Razorgore
// orb run and the two Ahn'Qiraj trash stages (below Skeram, before the Bug Trio). No world state: these pin the
// shapes the runtime relies on.

#include "gtest/gtest.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "Ai/Dungeon/DungeonClear/Data/DungeonEventRegistry.h"
#include "Ai/Dungeon/DungeonClear/Data/Events/DungeonEventTables.h"
#include "Ai/Dungeon/DungeonClear/Data/BossPullbackRegistry.h"
#include "Ai/Dungeon/DungeonClear/Data/ScriptedPullRegistry.h"
#include "Ai/Dungeon/DungeonClear/Overrides/BossRosterRegistry.h"
#include "Ai/Dungeon/DungeonClear/Util/DcDifficulty.h"
#include "Ai/Dungeon/DungeonClear/Util/DcPatrolGate.h"

namespace
{
    DungeonBossInfo Static(uint32 entry, uint32 index, uint32 mapId)
    {
        DungeonBossInfo b;
        b.entry = entry;
        b.encounterIndex = index;
        b.mapId = mapId;
        return b;
    }

    DungeonBossInfo const* FindEntry(std::vector<DungeonBossInfo> const& v, uint32 entry)
    {
        for (DungeonBossInfo const& b : v)
            if (b.entry == entry)
                return &b;
        return nullptr;
    }

    struct Point
    {
        float x, y, z;
    };

    // The two Obsidian Eradicators below Skeram, acore_world.waypoint_data 876520 and 876530.
    Point const kLowerPatrol[] = {
        {-8282.95f, 2093.24f, 118.3f}, {-8273.95f, 2106.07f, 118.3f}, {-8277.97f, 2116.79f, 118.3f},
        {-8292.52f, 2119.10f, 118.3f}, {-8307.77f, 2141.70f, 118.4f}, {-8277.30f, 2070.66f, 118.3f},
    };
    Point const kLoopPatrol[] = {
        {-8325.95f, 2055.94f, 133.1f}, {-8332.79f, 2047.07f, 133.1f}, {-8338.97f, 2041.95f, 136.5f},
        {-8347.22f, 2036.59f, 142.5f}, {-8357.45f, 2041.96f, 144.8f}, {-8368.56f, 2053.30f, 144.8f},
        {-8378.51f, 2073.50f, 144.8f}, {-8383.19f, 2096.75f, 144.8f}, {-8379.47f, 2113.17f, 143.7f},
        {-8368.37f, 2117.77f, 136.2f}, {-8356.40f, 2116.52f, 133.1f}, {-8342.34f, 2116.06f, 133.1f},
        {-8338.46f, 2108.83f, 132.7f}, {-8331.44f, 2092.25f, 125.6f}, {-8323.72f, 2093.62f, 125.6f},
        {-8316.98f, 2095.26f, 122.4f}, {-8311.38f, 2097.50f, 118.9f}, {-8302.85f, 2107.91f, 118.3f},
        {-8292.68f, 2108.07f, 118.3f}, {-8289.84f, 2100.81f, 118.3f}, {-8297.13f, 2093.87f, 118.3f},
        {-8310.04f, 2094.40f, 118.8f}, {-8315.77f, 2092.71f, 122.3f}, {-8322.37f, 2089.84f, 125.6f},
        {-8328.96f, 2085.23f, 125.6f}, {-8326.16f, 2076.21f, 126.8f}, {-8321.34f, 2065.85f, 133.0f},
    };

    float ToSkeram(float x, float y)
    {
        return std::hypot(x + 8346.05f, y - 2080.98f);
    }

    // Vem's path, acore_world.waypoint_data 876030: the part nearest the Brainwasher pack.
    Point const kVemPatrol[] = {
        {-8548.77f, 2163.43f, -3.6f}, {-8541.42f, 2166.77f, -3.4f}, {-8555.97f, 2160.38f, -4.6f},
        {-8570.55f, 2154.37f, -7.2f}, {-8590.43f, 2156.98f, -6.8f},
    };

    // The third Eradicator's path (waypoints 880740) where it comes down to the pull.
    Point const kThirdPatrolEnd{-8256.74f, 2124.26f, 120.3f};

    // 2D distance from (x, y) to the closed path.
    template <size_t N>
    float DistanceToPath(float x, float y, Point const (&path)[N])
    {
        float best = 1000.0f;
        for (size_t i = 0; i < N; ++i)
        {
            Point const& a = path[i];
            Point const& b = path[(i + 1) % N];
            float const dx = b.x - a.x, dy = b.y - a.y;
            float const len = dx * dx + dy * dy;
            float const t = len > 0.0f ? std::clamp(((x - a.x) * dx + (y - a.y) * dy) / len, 0.0f, 1.0f) : 0.0f;
            best = std::min(best, std::hypot(x - a.x - t * dx, y - a.y - t * dy));
        }
        return best;
    }

    ScriptedPullStage const* AhnQirajStage(uint32 bossEntry)
    {
        for (ScriptedPullStage const* s : ScriptedPullRegistry::Rows(531))
            if (s->bossEntry == bossEntry)
                return s;
        return nullptr;
    }

    ScriptedPullStage const* EradicatorStage()
    {
        return AhnQirajStage(15263);
    }
}

TEST(DcClassicRaidsTest, ZulGurubAddsArlokkOnTheGong)
{
    // The seven ZG bosses that do have spawn rows, at their DBC order.
    std::vector<DungeonBossInfo> base = {
        Static(14507, 0, 309), Static(14517, 1, 309), Static(14510, 2, 309),
        Static(11382, 3, 309), Static(14509, 5, 309), Static(11380, 8, 309),
        Static(14834, 9, 309),
    };
    auto const out = BossRosterRegistry::Apply(309, DcDiffKey::Raid(0), base);
    ASSERT_EQ(out.size(), 8u);

    DungeonBossInfo const* arlokk = FindEntry(out, 14515);
    ASSERT_NE(arlokk, nullptr);
    EXPECT_EQ(arlokk->kind, DungeonAnchorKind::Boss);
    EXPECT_EQ(arlokk->doneBossStateIndex, 3);  // DATA_ARLOKK
    EXPECT_GE(arlokk->encounterIndex, 32u);    // never aliases a DBC bit
    EXPECT_EQ(arlokk->orderOverride, 7);
    EXPECT_NEAR(arlokk->x, -11569.2f, 0.1f);   // on the gong
}

TEST(DcClassicRaidsTest, ZulGurubForcesJeklikOffHerLedge)
{
    // She waits passive on a ledge the navmesh can't reach, so the row has to
    // force her.
    BossPullback const* row = BossPullbackRegistry::Find(309, 14517);
    ASSERT_NE(row, nullptr);
    EXPECT_GT(row->forceAggroRange, 0.0f);
    EXPECT_FALSE(row->summonWhenStuckBelow);

    // Her roster anchor has to be the same camp, or boss navigation walks the
    // party under the ledge and the pull never arms (it gates on the anchor).
    std::vector<DungeonBossInfo> base = {
        Static(14507, 0, 309), Static(14517, 1, 309), Static(14510, 2, 309),
        Static(11382, 3, 309), Static(14509, 5, 309), Static(11380, 8, 309),
        Static(14834, 9, 309),
    };
    auto const out = BossRosterRegistry::Apply(309, DcDiffKey::Raid(0), base);
    DungeonBossInfo const* jeklik = FindEntry(out, 14517);
    ASSERT_NE(jeklik, nullptr);
    EXPECT_EQ(jeklik->kind, DungeonAnchorKind::Boss);
    EXPECT_EQ(jeklik->encounterIndex, 1u) << "keeps her own kill-bit";
    EXPECT_FLOAT_EQ(jeklik->x, row->campX);
    EXPECT_FLOAT_EQ(jeklik->y, row->campY);
    EXPECT_FLOAT_EQ(jeklik->z, row->campZ);
}

TEST(DcClassicRaidsTest, ZulGurubGongEventGatesArlokk)
{
    DungeonEvent const* ev = DungeonEventRegistry::Find(309, 1);
    ASSERT_NE(ev, nullptr);
    EXPECT_EQ(ev->activation, EventActivation::Conditional);
    // Repeatable keeps it pending (no not-spawned stall) until she dies.
    EXPECT_TRUE(ev->repeatable);
    EXPECT_EQ(ev->panelGatesBossEntry, 14515u);
    // The pull hold covers the gong platform only, not the ~58 elites within the
    // default 80yd.
    EXPECT_FLOAT_EQ(ev->summonHoldRadius, 20.0f);
    ASSERT_EQ(ev->steps.size(), 1u);
    EXPECT_EQ(ev->steps[0].kind, EventStepKind::UseGameObject);
    EXPECT_EQ(ev->steps[0].goEntry, 180526u);
}

TEST(DcClassicRaidsTest, AhnQirajAddsOuroOnHisMound)
{
    std::vector<DungeonBossInfo> base = {
        Static(15263, 0, 531), Static(15544, 1, 531), Static(15516, 2, 531),
        Static(15510, 3, 531), Static(15299, 4, 531), Static(15509, 5, 531),
        Static(15275, 6, 531), Static(15727, 8, 531),
    };
    auto const out = BossRosterRegistry::Apply(531, DcDiffKey::Raid(0), base);
    ASSERT_EQ(out.size(), 9u);

    DungeonBossInfo const* ouro = FindEntry(out, 15517);
    ASSERT_NE(ouro, nullptr);
    EXPECT_EQ(ouro->kind, DungeonAnchorKind::Boss);
    EXPECT_EQ(ouro->doneBossStateIndex, 7);  // DATA_OURO
    EXPECT_GE(ouro->encounterIndex, 32u);
    EXPECT_EQ(ouro->orderOverride, 7);
    EXPECT_NEAR(ouro->x, -9173.09f, 0.1f);   // on the spawner
}

TEST(DcClassicRaidsTest, AhnQirajMoundEventGarrisonsUntilOuroIsUp)
{
    DungeonEvent const* ev = DungeonEventRegistry::Find(531, 1);
    ASSERT_NE(ev, nullptr);
    EXPECT_EQ(ev->activation, EventActivation::Conditional);
    EXPECT_TRUE(ev->repeatable);
    EXPECT_EQ(ev->panelGatesBossEntry, 15517u);
    EXPECT_FLOAT_EQ(ev->summonHoldRadius, 0.0f);  // default 80yd: no trash near the mound
    ASSERT_EQ(ev->steps.size(), 1u);
    EXPECT_EQ(ev->steps[0].kind, EventStepKind::MoveTo);
    EXPECT_EQ(ev->steps[0].creatureEntry, 15517u);  // the spawn gate
}

TEST(DcClassicRaidsTest, RazorgoreOrbRunListsAfterGrethok)
{
    // Display placement only: it must NOT gate Razorgore, which would also stand
    // the pull pipeline down around him.
    DungeonEvent const* ev = DungeonEventRegistry::Find(469, DcBlackwingLair::EVENT_RAZORGORE_ORB);
    ASSERT_NE(ev, nullptr);
    EXPECT_EQ(ev->panelSortAfterBossEntry, DcBlackwingLair::NPC_GRETHOK_THE_CONTROLLER);
    EXPECT_EQ(ev->panelGatesBossEntry, 0u);
}

TEST(DcClassicRaidsTest, AhnQirajEradicatorStageHoldsBothPatrolsAndNotTheThird)
{
    ScriptedPullStage const* stage = EradicatorStage();
    ASSERT_NE(stage, nullptr);
    EXPECT_TRUE(ScriptedPullRegistry::IsPackEntry(*stage, 15262));

    for (Point const& p : kLowerPatrol)
        EXPECT_TRUE(ScriptedPullRegistry::InPack(*stage, p.x, p.y, p.z)) << p.x << ", " << p.y;
    for (Point const& p : kLoopPatrol)
        EXPECT_TRUE(ScriptedPullRegistry::InPack(*stage, p.x, p.y, p.z)) << p.x << ", " << p.y;

    // Spawn 88074, by the entrance.
    EXPECT_FALSE(ScriptedPullRegistry::InPack(*stage, -8181.45f, 2105.02f, 129.2f));
}

TEST(DcClassicRaidsTest, AhnQirajEradicatorStageCampsAndTagsOutOfSkeramsReach)
{
    ScriptedPullStage const* stage = EradicatorStage();
    ASSERT_NE(stage, nullptr);
    EXPECT_EQ(stage->gateBossEntry, 15263u);
    ASSERT_GT(stage->gateKeepOff, 0.0f);
    ASSERT_TRUE(stage->HasWaitPoint());

    EXPECT_GT(ToSkeram(stage->campX, stage->campY), stage->gateKeepOff);
    EXPECT_GT(ToSkeram(stage->standX, stage->standY), stage->gateKeepOff);
    EXPECT_GT(ToSkeram(stage->waitX, stage->waitY), stage->gateKeepOff);
}

TEST(DcClassicRaidsTest, AhnQirajEradicatorStageCampStaysClearOfTheLowerPatrol)
{
    ScriptedPullStage const* stage = EradicatorStage();
    ASSERT_NE(stage, nullptr);

    // The raid waits passive on the camp: an Eradicator's aggro reach is ~22yd under mod-individual-progression
    // (more on the core's data).
    EXPECT_GT(DistanceToPath(stage->campX, stage->campY, kLowerPatrol), 25.0f);
}

TEST(DcClassicRaidsTest, AhnQirajEradicatorStageArmsBeyondTheThirdEradicator)
{
    ScriptedPullStage const* stage = EradicatorStage();
    ASSERT_NE(stage, nullptr);
    ASSERT_TRUE(stage->HasArmAnchor());

    float const toPath = std::hypot(stage->armX - kThirdPatrolEnd.x, stage->armY - kThirdPatrolEnd.y);
    EXPECT_GT(toPath - stage->armRadius, 15.0f);
    // The tank waits on the stand spot with the row latched.
    EXPECT_TRUE(ScriptedPullRegistry::InArmRange(*stage, stage->standX, stage->standY, stage->standZ));
}

TEST(DcClassicRaidsTest, AhnQirajLoopingEradicatorIsTaggedOnlyOnTheLowerFloor)
{
    ScriptedPullStage const* stage = EradicatorStage();
    ASSERT_NE(stage, nullptr);
    float const keepOff = stage->gateKeepOff;

    for (Point const& p : kLowerPatrol)
        EXPECT_FALSE(DcKeepOffHolds(ToSkeram(p.x, p.y), true, keepOff)) << p.x << ", " << p.y;

    // Waypoints 18-21 of 876530 are the stretch clear of him.
    for (size_t i = 0; i < std::size(kLoopPatrol); ++i)
    {
        bool const clear = i + 1 >= 18 && i + 1 <= 21;
        EXPECT_EQ(DcKeepOffHolds(ToSkeram(kLoopPatrol[i].x, kLoopPatrol[i].y), true, keepOff), !clear)
            << "waypoint " << i + 1;
    }

    EXPECT_TRUE(DcKeepOffHolds(100.0f, false, keepOff));
}

TEST(DcClassicRaidsTest, AhnQirajBrainwasherStageHoldsItsFivePackSpawns)
{
    ScriptedPullStage const* stage = AhnQirajStage(15544);
    ASSERT_NE(stage, nullptr);

    // acore_world.creature, formation 87604.
    Point const kSpawns[] = {
        {-8548.2f, 2130.4f, -2.7f}, {-8551.4f, 2118.2f, -1.7f}, {-8541.6f, 2134.8f, -2.5f},
        {-8550.4f, 2110.0f, -0.9f}, {-8544.8f, 2124.6f, -1.8f},
    };
    for (Point const& p : kSpawns)
        EXPECT_TRUE(ScriptedPullRegistry::InPack(*stage, p.x, p.y, p.z)) << p.x << ", " << p.y;
    EXPECT_TRUE(ScriptedPullRegistry::IsPackEntry(*stage, 15233));
    EXPECT_TRUE(ScriptedPullRegistry::IsPackEntry(*stage, 15247));

    // The tank tags from the stand spot without stepping off it, so one has to be in cast range.
    float nearest = 100.0f;
    for (Point const& p : kSpawns)
        nearest = std::min(nearest, std::hypot(stage->standX - p.x, stage->standY - p.y));
    EXPECT_LT(nearest, 30.0f);
}

TEST(DcClassicRaidsTest, AhnQirajBrainwasherStageFightsOutOfTheBugTriosReach)
{
    ScriptedPullStage const* stage = AhnQirajStage(15544);
    ASSERT_NE(stage, nullptr);

    for (Point const& p : kVemPatrol)
    {
        EXPECT_GT(std::hypot(stage->campX - p.x, stage->campY - p.y), 100.0f);
        EXPECT_GT(std::hypot(stage->standX - p.x, stage->standY - p.y), 60.0f);
    }
}
