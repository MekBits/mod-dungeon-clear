/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license, you may redistribute it
 * and/or modify it under version 3 of the License, or (at your option), any later version.
 */

#include "gtest/gtest.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <string>
#include <unordered_set>
#include <vector>

#include "BlackrockSpireRookeryEggs.h"

#include "Ai/Dungeon/DungeonClear/Data/BossPullbackRegistry.h"
#include "Ai/Dungeon/DungeonClear/Data/DcEventDoorRegistry.h"
#include "Ai/Dungeon/DungeonClear/Data/DcHazardRegistry.h"
#include "Ai/Dungeon/DungeonClear/Data/DcNavPenaltyRegistry.h"
#include "Ai/Dungeon/DungeonClear/Data/DcNeverTargetRegistry.h"
#include "Ai/Dungeon/DungeonClear/Data/DungeonClearRouteRegistry.h"
#include "Ai/Dungeon/DungeonClear/Data/DungeonEventRegistry.h"
#include "Ai/Dungeon/DungeonClear/Data/DungeonWingRegistry.h"
#include "Ai/Dungeon/DungeonClear/Data/RoomAggroRegistry.h"
#include "Ai/Dungeon/DungeonClear/Data/Events/DungeonEventTables.h"
#include "Ai/Dungeon/DungeonClear/Overrides/BossRosterRegistry.h"
#include "Ai/Dungeon/DungeonClear/Overrides/ObjectiveHookRegistry.h"
#include "Ai/Dungeon/DungeonClear/Util/DcBossOrdering.h"
#include "Ai/Dungeon/DungeonClear/Util/DcRunWing.h"
#include "Ai/Dungeon/DungeonClear/Util/DcUbrsDecision.h"
#include "Ai/Dungeon/DungeonClear/Util/DungeonEventExecutor.h"
#include "TestRun/DcTestDungeonRegistry.h"

// Upper Blackrock Spire (map 229): the event shapes, the roster order the wing
// filter leaves a UBRS run, the event-owned doors, and the pure kernels the hooks
// decide with (BlackrockSpireEvents.cpp, Util/DcUbrsDecision.h). All pure — no
// world, no bots.

namespace
{
    namespace B = DcBlackrockSpire;

    DungeonBossInfo Boss(uint32 entry, uint32 bit, float x, float y, float z)
    {
        DungeonBossInfo b;
        b.entry = entry;
        b.encounterIndex = bit;
        b.name = std::to_string(entry);
        b.mapId = B::MAP_ID;
        b.x = x;
        b.y = y;
        b.z = z;
        return b;
    }

    // BossSpawnIndex for 229 (Urok, Gizrul and Solakar are summoned), through the
    // map-229 roster patch.
    std::vector<DungeonBossInfo> BrsRoster()
    {
        std::vector<DungeonBossInfo> const index = {
            Boss(9196,  0,  -22.8f, -300.7f,  31.8f),   // Omokk
            Boss(9236,  1, -121.2f, -482.2f,  24.7f),   // Vosh'gajin
            Boss(9237,  2,  -17.0f, -459.1f, -18.6f),   // Voone
            Boss(10596, 3, -135.5f, -565.8f,  10.2f),   // Smolderweb
            Boss(9736,  5, -190.5f, -475.6f,  87.4f),   // Zigris
            Boss(10220, 7, -193.9f, -338.1f,  64.5f),   // Halycon
            Boss(9568,  8,  -22.6f, -486.2f,  90.8f),   // Wyrmthalak
            Boss(9816,  9,  144.4f, -258.0f,  96.4f),   // Emberseer
            Boss(10429, 11, 159.3f, -443.6f, 122.1f),   // Rend
            Boss(10430, 12, 124.2f, -563.8f, 107.4f),   // The Beast
            Boss(10363, 13,  36.5f, -286.0f, 111.0f),   // Drakkisath
        };
        return BossRosterRegistry::Apply(B::MAP_ID, DcDiffKey::Dungeon(DUNGEON_DIFFICULTY_NORMAL), index);
    }

    std::vector<DungeonBossInfo> Wing(char const* token)
    {
        DungeonWingLayout const* layout = DungeonWingRegistry::Get(B::MAP_ID);
        EXPECT_NE(layout, nullptr);
        return DcRunWing::FilterToWing(BrsRoster(), *DungeonWingRegistry::FindWing(*layout, token));
    }

    uint32 Obj(uint32 seq) { return BossRosterRegistry::ObjectiveEntry(seq); }

    DungeonEvent const& Event(uint32 id)
    {
        DungeonEvent const* e = DungeonEventRegistry::Find(B::MAP_ID, id);
        EXPECT_NE(e, nullptr) << "map 229 event " << id;
        return *e;
    }
}

// ---- the roster ------------------------------------------------------------------

// A UBRS run, in clear order: each gate objective just ahead of the boss it
// unlocks. Solakar has no spawn of his own: his row sits behind the Father Flame
// objective, which owns the whole event.
TEST(DcBlackrockSpireTest, UbrsRunOpensTheDoorThenClearsTheHallBeforeEmberseer)
{
    std::vector<DungeonBossInfo> const ubrs = Wing("ubrs");
    std::vector<uint32> const want = {
        Obj(B::OBJ_DRAGONSPINE_DOOR), Obj(B::OBJ_DRAGONSPIRE_HALL), Obj(B::OBJ_BLACKROCK_ALTAR),
        9816, Obj(B::OBJ_FATHER_FLAME), B::NPC_SOLAKAR, Obj(B::OBJ_BLACKROCK_STADIUM), 10429, 10430, 10363,
    };
    ASSERT_GE(ubrs.size(), want.size());
    // Only the door, the hall and the bosses are pinned here; later objectives
    // slot between them.
    std::vector<uint32> got;
    for (DungeonBossInfo const& b : ubrs)
        for (uint32 w : want)
            if (b.entry == w)
                got.push_back(b.entry);
    EXPECT_EQ(got, want);
    EXPECT_EQ(ubrs.front().eventId, B::EVENT_DRAGONSPINE_DOOR);
    EXPECT_EQ(ubrs.back().entry, 10363u) << "Drakkisath is terminal";
    for (DungeonBossInfo const& b : ubrs)
        if (b.entry == B::NPC_SOLAKAR)
        {
            EXPECT_EQ(b.kind, DungeonAnchorKind::Boss);
            EXPECT_EQ(b.encounterIndex, B::BIT_SOLAKAR) << "his own kill bit";
            EXPECT_EQ(b.summonedByObjective, Obj(B::OBJ_FATHER_FLAME));
            EXPECT_LT(std::hypot(b.x - B::FLAME_LANE[9].x, b.y - B::FLAME_LANE[9].y), 0.5f)
                << "anchored on the flame stand";
        }
}

TEST(DcBlackrockSpireTest, LbrsRunIsUntouchedByTheUbrsObjectives)
{
    std::vector<DungeonBossInfo> const lbrs = Wing("lbrs");
    ASSERT_EQ(lbrs.size(), 7u);
    for (DungeonBossInfo const& b : lbrs)
        EXPECT_NE(b.kind, DungeonAnchorKind::Objective) << b.name;
    EXPECT_EQ(lbrs.back().entry, 9568u);
}

TEST(DcBlackrockSpireTest, ObjectivesCarryTheirEventsAndAnchorAtTheirFirstStep)
{
    for (DungeonBossInfo const& b : BrsRoster())
    {
        if (b.kind != DungeonAnchorKind::Objective)
            continue;
        DungeonEvent const& e = Event(b.eventId);
        EXPECT_EQ(e.activation, EventActivation::Anchored) << b.name;
        EXPECT_EQ(e.orderIndex, b.encounterIndex) << b.name;
        ASSERT_FALSE(e.steps.empty());
        EXPECT_EQ(e.steps[0].kind, EventStepKind::MoveTo) << b.name;
        // The objective delivers the tank onto its event's first MoveTo.
        EXPECT_LT(std::hypot(e.steps[0].x - b.x, e.steps[0].y - b.y), 0.5f) << b.name;
    }
}

TEST(DcBlackrockSpireTest, UbrsTestRowHasTheLongNoProgressBudget)
{
    DcTestDungeonRegistry::Row const* row = DcTestDungeonRegistry::Find("ubrs");
    ASSERT_NE(row, nullptr);
    EXPECT_EQ(row->noProgressS, 900u);
}

// ---- event 1: the Dragonspine Door -------------------------------------------------

TEST(DcBlackrockSpireTest, DragonspineDoorEventShape)
{
    DungeonEvent const& e = Event(B::EVENT_DRAGONSPINE_DOOR);
    EXPECT_EQ(e.orderIndex, 9u);
    EXPECT_TRUE(e.persistent);
    // Completing on the door would skip the hall arming under the stock core,
    // where the door spawns open.
    EXPECT_EQ(e.completeGoEntry, 0u);

    ASSERT_EQ(e.steps.size(), 3u);
    EXPECT_EQ(e.steps[0].kind, EventStepKind::MoveTo);
    EXPECT_FLOAT_EQ(e.steps[0].x, B::DOOR_STAND_X);
    EXPECT_EQ(e.steps[1].kind, EventStepKind::Custom);
    EXPECT_EQ(e.steps[1].hookId, B::HOOK_OPEN_DRAGONSPINE_DOOR);
    EXPECT_GT(e.steps[1].timeoutMs, B::DOOR_SCRIPT_WAIT_MS + B::DOOR_CLICK_WAIT_MS)
        << "the hook must reach Blocked before the step times out";
    EXPECT_EQ(e.steps[2].kind, EventStepKind::WaitForGameObjectState);
    EXPECT_EQ(e.steps[2].goEntry, B::GO_DRAGONSPINE_DOOR);
    EXPECT_EQ(e.steps[2].wantState, B::GO_STATE_OPEN);
    // The door is 22yd from the stand point: past the 20yd default search.
    float const door = std::hypot(126.879f - B::DOOR_STAND_X, -319.109f - B::DOOR_STAND_Y);
    EXPECT_GT(door, 20.0f);
    EXPECT_GT(e.steps[2].radius, door);
    EXPECT_GT(B::DOOR_SCAN, door);
}

// The stand point is inside AT 2046 (r10 around (102.43,-319.17)), so arriving
// there trips it for a client — and the test relay — before the hook fires it.
TEST(DcBlackrockSpireTest, DoorStandIsInsideTheDragonspireHallTrigger)
{
    EXPECT_LT(std::hypot(B::DOOR_STAND_X - 102.43f, B::DOOR_STAND_Y - -319.17f), 10.0f);
}

// The three states mod-individual-progression can leave the door in.
TEST(DcBlackrockSpireTest, DoorDecisionCoversAllThreeIndividualProgressionStates)
{
    using DcUbrs::DoorStep;
    using DcUbrs::DecideDragonspineDoor;

    // Stock core: the door spawns open — Done on the first tick.
    EXPECT_EQ(DecideDragonspineDoor(true, 0), DoorStep::Done);
    EXPECT_STREQ(DcUbrs::DoorOpenedVia(0, false), "already-open");

    // IP compiled: shut, SetData opens it ~3s later — Wait, then Done.
    EXPECT_EQ(DecideDragonspineDoor(false, 0), DoorStep::Wait);
    EXPECT_EQ(DecideDragonspineDoor(false, 3000), DoorStep::Wait);
    EXPECT_EQ(DecideDragonspineDoor(true, 3200), DoorStep::Done);
    EXPECT_STREQ(DcUbrs::DoorOpenedVia(3200, false), "ip-script");

    // IP SQL without its code: shut forever — Click once the script had its
    // chance, Done if the click took, Blocked if nothing did.
    EXPECT_EQ(DecideDragonspineDoor(false, B::DOOR_SCRIPT_WAIT_MS), DoorStep::Click);
    EXPECT_EQ(DecideDragonspineDoor(true, B::DOOR_SCRIPT_WAIT_MS + 500), DoorStep::Done);
    EXPECT_STREQ(DcUbrs::DoorOpenedVia(B::DOOR_SCRIPT_WAIT_MS + 500, true), "click");
    EXPECT_EQ(DecideDragonspineDoor(false, B::DOOR_SCRIPT_WAIT_MS + B::DOOR_CLICK_WAIT_MS - 1), DoorStep::Click);
    EXPECT_EQ(DecideDragonspineDoor(false, B::DOOR_SCRIPT_WAIT_MS + B::DOOR_CLICK_WAIT_MS), DoorStep::Blocked);

    // An open door always wins, however late.
    EXPECT_EQ(DecideDragonspineDoor(true, 600000), DoorStep::Done);
}

// ---- event 2: the Dragonspire Hall -------------------------------------------------

TEST(DcBlackrockSpireTest, DragonspireHallEventShape)
{
    DungeonEvent const& e = Event(B::EVENT_DRAGONSPIRE_HALL);
    EXPECT_EQ(e.orderIndex, 9u);
    EXPECT_TRUE(e.persistent);
    EXPECT_EQ(e.completeGoEntry, B::GO_EMBERSEER_IN);
    EXPECT_EQ(e.completeGoState, B::GO_STATE_OPEN);
    EXPECT_GE(e.completeGoRadius, B::HALL_SCAN);

    constexpr std::size_t kRunes = sizeof(B::HALL_RUNES) / sizeof(B::HALL_RUNES[0]);
    ASSERT_EQ(kRunes, 7u);
    ASSERT_EQ(e.steps.size(), 1 + kRunes + 1);

    // Step 0 is Done anywhere in the hall, so a sweep Restart never walks the
    // tank back to the door.
    EXPECT_EQ(e.steps[0].kind, EventStepKind::MoveTo);
    EXPECT_GE(e.steps[0].radius, B::HALL_SCAN);

    for (std::size_t i = 0; i < kRunes; ++i)
    {
        EventStep const& s = e.steps[1 + i];
        EXPECT_EQ(s.kind, EventStepKind::ClearRadius) << "room " << B::HALL_RUNES[i].room;
        EXPECT_FLOAT_EQ(s.x, B::HALL_RUNES[i].x);
        EXPECT_FLOAT_EQ(s.radius, B::HALL_RUNE_CLEAR_RADIUS);
        EXPECT_GE(s.radius, 15.0f) << "the instance lists every pack mob within 15yd";
        EXPECT_EQ(s.entryFilter, (std::vector<uint32>{ B::NPC_BLACKHAND_DREADWEAVER,
                                                       B::NPC_BLACKHAND_SUMMONER,
                                                       B::NPC_BLACKHAND_VETERAN }));
    }
    EXPECT_EQ(e.steps.back().kind, EventStepKind::Custom);
    EXPECT_EQ(e.steps.back().hookId, B::HOOK_HALL_RUNES_SWEEP);
}

// The Veteran/Summoner pack at (217-226, -258..-266, z 82) is not rune-tied (30yd
// from rune 7); no room volume may reach it.
TEST(DcBlackrockSpireTest, RuneRoomVolumesStayOffTheUnlistedPack)
{
    for (B::HallRune const& r : B::HALL_RUNES)
        EXPECT_GT(std::hypot(217.0f - r.x, -258.0f - r.y), B::HALL_RUNE_CLEAR_RADIUS) << "room " << r.room;
}

TEST(DcBlackrockSpireTest, HallSweepDecision)
{
    using DcUbrs::HallStep;
    using DcUbrs::DecideHallSweep;

    // Emberseer In open: done, whatever else reads.
    EXPECT_EQ(DecideHallSweep(true, 3, 0), HallStep::Done);
    // A lit rune with its pack still at it: back over the rooms.
    EXPECT_EQ(DecideHallSweep(false, 1, 0), HallStep::Restart);
    // Nobody left at a lit rune: give CHECK (every 3s) time, then re-arm.
    EXPECT_EQ(DecideHallSweep(false, 0, 0), HallStep::Wait);
    EXPECT_EQ(DecideHallSweep(false, 0, B::HALL_REARM_AFTER_MS - 1), HallStep::Wait);
    EXPECT_EQ(DecideHallSweep(false, 0, B::HALL_REARM_AFTER_MS), HallStep::Rearm);
    EXPECT_GT(B::HALL_REARM_AFTER_MS, 3000u * 2) << "two CHECK periods before a re-arm";
}

// ---- event 3: the Blackrock Altar ---------------------------------------------------

TEST(DcBlackrockSpireTest, BlackrockAltarEventShape)
{
    DungeonEvent const& e = Event(B::EVENT_BLACKROCK_ALTAR);
    EXPECT_EQ(e.orderIndex, 9u);
    EXPECT_TRUE(e.persistent);
    EXPECT_EQ(e.completeGoEntry, B::GO_EMBERSEER_OUT);
    EXPECT_EQ(e.completeGoState, B::GO_STATE_OPEN);
    // Emberseer Out is 35yd from the stand point: past the 20yd default.
    EXPECT_GT(e.completeGoRadius, std::hypot(113.751f - B::ALTAR_STAND_X, -258.945f - B::ALTAR_STAND_Y));

    ASSERT_EQ(e.steps.size(), 5u);
    EXPECT_EQ(e.steps[0].kind, EventStepKind::MoveTo);
    // Muster BEFORE the altar: the incarcerators seal the room 2s after it.
    EXPECT_EQ(e.steps[1].kind, EventStepKind::Custom);
    EXPECT_EQ(e.steps[1].hookId, B::HOOK_MUSTER_HALL_OF_BINDING);
    EXPECT_GT(e.steps[1].timeoutMs, B::MUSTER_CAP_MS) << "the cap, not the timeout, ends the muster";
    EXPECT_EQ(e.steps[2].kind, EventStepKind::Custom);
    EXPECT_EQ(e.steps[2].hookId, B::HOOK_USE_BLACKROCK_ALTAR);
    EXPECT_GT(e.steps[2].timeoutMs, B::ALTAR_FALLBACK_MS) << "the fallback must fire before the timeout";
    EXPECT_EQ(e.steps[3].kind, EventStepKind::ClearRadius);
    EXPECT_EQ(e.steps[3].entryFilter, (std::vector<uint32>{ B::NPC_BLACKHAND_INCARCERATOR }));
    EXPECT_EQ(e.steps[4].kind, EventStepKind::Custom);
    EXPECT_EQ(e.steps[4].hookId, B::HOOK_EMBERSEER_FREED);
    EXPECT_GE(e.steps[4].timeoutMs, 69000u) << "his release takes ~69s from the altar";
}

// Every incarcerator corner of x 126-162, y -241..-277 is inside the clear, and the
// clear is judged from where it is centred: the stand point, not his platform.
TEST(DcBlackrockSpireTest, IncarceratorClearReachesAllSevenFromTheStandPoint)
{
    DungeonEvent const& e = Event(B::EVENT_BLACKROCK_ALTAR);
    EventStep const& c = e.steps[3];
    EXPECT_FLOAT_EQ(c.x, B::ALTAR_STAND_X);
    EXPECT_FLOAT_EQ(c.y, B::ALTAR_STAND_Y);
    for (float x : { 126.0f, 162.0f })
        for (float y : { -241.0f, -277.0f })
            EXPECT_LT(std::hypot(x - c.x, y - c.y), c.radius) << x << "," << y;
}

TEST(DcBlackrockSpireTest, HallOfBindingMusterBox)
{
    auto const in = [](float x, float y, float z) { return B::InBox(B::HALL_OF_BINDING, x, y, z); };
    EXPECT_TRUE(in(B::ALTAR_STAND_X, B::ALTAR_STAND_Y, B::ALTAR_STAND_Z));
    EXPECT_TRUE(in(144.4f, -258.0f, 96.4f)) << "Emberseer's platform";
    EXPECT_TRUE(in(126.0f, -241.0f, 91.6f)) << "an incarcerator";
    // The ramp foot inside the Doors (175.1,-258.9) is the way in, not the room.
    EXPECT_FALSE(in(176.0f, -258.9f, 91.6f));
    // The hall floor under the room is z 71: outside, however close in XY.
    EXPECT_FALSE(in(155.3f, -270.0f, 70.9f));
    // The Rookery floor west of Emberseer Out.
    EXPECT_FALSE(in(100.0f, -258.5f, 91.6f));
}

TEST(DcBlackrockSpireTest, MusterDecision)
{
    using DcUbrs::MusterStep;
    EXPECT_EQ(DcUbrs::DecideMuster(0, 0, B::MUSTER_CAP_MS), MusterStep::Done);
    EXPECT_EQ(DcUbrs::DecideMuster(2, 0, B::MUSTER_CAP_MS), MusterStep::Wait);
    EXPECT_EQ(DcUbrs::DecideMuster(2, B::MUSTER_CAP_MS - 1, B::MUSTER_CAP_MS), MusterStep::Wait);
    EXPECT_EQ(DcUbrs::DecideMuster(1, B::MUSTER_CAP_MS, B::MUSTER_CAP_MS), MusterStep::CapReached);
}

TEST(DcBlackrockSpireTest, AltarDecisionHoldsTheRitualChannel)
{
    using DcUbrs::AltarStep;
    using DcUbrs::DecideAltar;
    // Released (or a human beat us to it): done.
    EXPECT_EQ(DecideAltar(B::STATE_IN_PROGRESS, false, false, 0), AltarStep::Done);
    EXPECT_EQ(DecideAltar(B::STATE_DONE, false, true, 0), AltarStep::Done);
    // Ready: use it; channelling: stand still — even past the fallback time, a
    // channel up is a ritual about to land.
    EXPECT_EQ(DecideAltar(B::STATE_NOT_STARTED, false, true, 0), AltarStep::Use);
    EXPECT_EQ(DecideAltar(B::STATE_NOT_STARTED, true, false, 2000), AltarStep::Hold);
    EXPECT_EQ(DecideAltar(B::STATE_NOT_STARTED, true, false, B::ALTAR_FALLBACK_MS + 1), AltarStep::Hold);
    // Busy (mid-ritual / reset cooldown): wait.
    EXPECT_EQ(DecideAltar(B::STATE_NOT_STARTED, false, false, 2000), AltarStep::Wait);
    // The ritual never took: the script's own entry point.
    EXPECT_EQ(DecideAltar(B::STATE_NOT_STARTED, false, true, B::ALTAR_FALLBACK_MS), AltarStep::Fallback);
}

TEST(DcBlackrockSpireTest, EmberseerFreedDecision)
{
    using DcUbrs::FreedStep;
    using DcUbrs::DecideEmberseerFreed;
    // Still bound (IN_PROGRESS, unselectable/immune): hold the roster's row back.
    EXPECT_EQ(DecideEmberseerFreed(B::STATE_IN_PROGRESS, true, false), FreedStep::Wait);
    EXPECT_EQ(DecideEmberseerFreed(B::STATE_IN_PROGRESS, true, true), FreedStep::Done);
    // An incarcerator's Reset put the encounter back: run it again.
    EXPECT_EQ(DecideEmberseerFreed(B::STATE_NOT_STARTED, true, false), FreedStep::Restart);
    // Dead or DONE: nothing to wait for.
    EXPECT_EQ(DecideEmberseerFreed(B::STATE_DONE, false, false), FreedStep::Done);
    EXPECT_EQ(DecideEmberseerFreed(B::STATE_IN_PROGRESS, false, false), FreedStep::Done);
}

// ---- the Rookery crossing ---------------------------------------------------------

// The measured lane is untaxed, and keeps 3.5yd+ off every north-floor egg.
TEST(DcBlackrockSpireTest, RookeryLaneIsUntaxedAndEggClear)
{
    for (B::LanePoint const& p : B::ROOKERY_LANE)
        for (char const* wing : { "", "ubrs" })
            EXPECT_FLOAT_EQ(DcNavPenaltyRegistry::PenaltyAt(B::MAP_ID, p.x, p.y, p.z, wing), 1.0f)
                << "(" << p.x << ", " << p.y << ") run wing '" << wing << "'";

    for (std::size_t i = 0; i + 1 < sizeof(B::ROOKERY_LANE) / sizeof(B::ROOKERY_LANE[0]); ++i)
    {
        B::LanePoint const& a = B::ROOKERY_LANE[i];
        B::LanePoint const& b = B::ROOKERY_LANE[i + 1];
        for (int k = 0; k <= 20; ++k)
        {
            float const t = k / 20.0f;
            float const x = a.x + (b.x - a.x) * t, y = a.y + (b.y - a.y) * t, z = a.z + (b.z - a.z) * t;
            for (DcRookeryEggs::Egg const& e : DcRookeryEggs::NORTH_FLOOR)
                if (std::fabs(z - e.z) < 4.0f)
                    EXPECT_GE(std::hypot(x - e.x, y - e.y), 3.5f)
                        << "lane segment " << i << " passes egg (" << e.x << ", " << e.y << ")";
        }
    }
}

// Nothing taxes the Rookery floor for a UBRS run: boxing its egg clusters pushed
// the corridor round the south half into the eggs (DcNavPenaltyRegistry's 229
// note). The fallback still reads the Rookery as UBRS.
TEST(DcBlackrockSpireTest, NoPenaltyRowTaxesTheRookeryFloor)
{
    for (DcRookeryEggs::Egg const& e : DcRookeryEggs::NORTH_FLOOR)
        EXPECT_FLOAT_EQ(DcNavPenaltyRegistry::PenaltyAt(B::MAP_ID, e.x, e.y, e.z, "ubrs"), 1.0f)
            << "egg (" << e.x << ", " << e.y << ")";
    char const* w = DcNavPenaltyRegistry::WingRegionAt(B::MAP_ID, 80.0f, -265.0f, 91.5f);
    ASSERT_NE(w, nullptr);
    EXPECT_STREQ(w, "ubrs");
}

// The authored crossing: registered for the leg out of Emberseer's room, every
// leg short, the measured lane walked point for point with a tight arrive radius.
// It starts at the Dragonspine Door: a new run with Emberseer dead comes from the
// instance portal, through the hall, and reads its progress off this route.
TEST(DcBlackrockSpireTest, RookeryAnchorRouteWalksTheLane)
{
    std::vector<WaypointHint> const* hints =
        DungeonClearRouteRegistry::Get(B::MAP_ID, DUNGEON_DIFFICULTY_NORMAL, Obj(B::OBJ_BLACKROCK_STADIUM));
    ASSERT_NE(hints, nullptr);
    constexpr std::size_t kHall = std::size(B::HALL_ROUTE);
    constexpr std::size_t kN = kHall + std::size(B::ROOKERY_ROUTE);
    ASSERT_EQ(hints->size(), kN);

    // Starts at the Dragonspine Door, passes Emberseer's room (where he dies),
    // ends on the stadium objective's anchor, the muster point.
    EXPECT_LT(std::hypot((*hints)[0].x - 126.9f, (*hints)[0].y - -319.1f), 5.0f) << "GO_DRAGONSPINE_DOOR";
    EXPECT_LT(std::hypot((*hints)[kHall].x - 144.4f, (*hints)[kHall].y - -258.0f), 12.0f);
    EXPECT_LT(std::hypot(hints->back().x - B::STADIUM_MUSTER_X, hints->back().y - B::STADIUM_MUSTER_Y), 0.5f);
    // The leg out of Emberseer's room leads to the stadium objective: right after
    // Solakar, who is never walked to alone.
    std::vector<DungeonBossInfo> const ubrs = Wing("ubrs");
    for (std::size_t i = 0; i + 1 < ubrs.size(); ++i)
        if (ubrs[i].entry == B::NPC_SOLAKAR)
            EXPECT_EQ(ubrs[i + 1].entry, Obj(B::OBJ_BLACKROCK_STADIUM));

    for (std::size_t i = 0; i + 1 < kN; ++i)
        EXPECT_LT(std::hypot((*hints)[i + 1].x - (*hints)[i].x, (*hints)[i + 1].y - (*hints)[i].y), 10.0f)
            << "leg " << i;

    // Every measured lane point is an anchor inside the tight-radius span.
    for (B::LanePoint const& l : B::ROOKERY_LANE)
    {
        bool found = false;
        for (std::size_t i = kHall + B::ROOKERY_ROUTE_LANE_FIRST; i <= kHall + B::ROOKERY_ROUTE_LANE_LAST; ++i)
            found = found || (std::fabs((*hints)[i].x - l.x) < 0.01f && std::fabs((*hints)[i].y - l.y) < 0.01f);
        EXPECT_TRUE(found) << "lane point (" << l.x << ", " << l.y << ")";
    }
    for (std::size_t i = 0; i < kN; ++i)
    {
        bool const lane = i >= kHall + B::ROOKERY_ROUTE_LANE_FIRST && i <= kHall + B::ROOKERY_ROUTE_LANE_LAST;
        EXPECT_FLOAT_EQ((*hints)[i].arriveRadius, lane ? B::ROOKERY_ANCHOR_ARRIVE : WaypointHint{}.arriveRadius)
            << "anchor " << i;
    }
    // The tight radius keeps a corner cut inside the lane's clearance.
    EXPECT_LT(B::ROOKERY_ANCHOR_ARRIVE, 3.8f - 1.5f);
}

TEST(DcBlackrockSpireTest, RookeryEggIsAKeepOutTrapWithNoVacate)
{
    DcTrapHazard const* egg = DcHazardRegistry::FindTrap(B::MAP_ID, B::GO_ROOKERY_EGG);
    ASSERT_NE(egg, nullptr);
    EXPECT_GT(egg->radius, 1.5f) << "wider than the egg's own trigger";
    EXPECT_FLOAT_EQ(egg->vacateRadius, 0.0f) << "a fired egg is gone; retreating hatches more";
    EXPECT_GT(egg->retreatSlack, egg->holdBand);
    EXPECT_TRUE(DcHazardRegistry::HasTrapHazards(B::MAP_ID));
}

TEST(DcBlackrockSpireTest, RookeryWhelpsAreNeverHunted)
{
    EXPECT_TRUE(DcNeverTargetRegistry::IsNeverTarget(B::MAP_ID, B::NPC_ROOKERY_WHELP));
    EXPECT_FALSE(DcNeverTargetRegistry::IsNeverTarget(230, B::NPC_ROOKERY_WHELP));
}

// ---- event 4: the Blackrock Stadium -------------------------------------------------

TEST(DcBlackrockSpireTest, BlackrockStadiumEventShape)
{
    DungeonEvent const& e = Event(B::EVENT_BLACKROCK_STADIUM);
    EXPECT_EQ(e.orderIndex, 11u) << "Rend's index";
    EXPECT_TRUE(e.persistent);

    ASSERT_EQ(e.steps.size(), 5u);
    EXPECT_EQ(e.steps[0].kind, EventStepKind::MoveTo);
    EXPECT_FLOAT_EQ(e.steps[0].x, B::STADIUM_MUSTER_X);
    EXPECT_EQ(e.steps[1].hookId, B::HOOK_MUSTER_IN_STADIUM);
    EXPECT_EQ(e.steps[2].kind, EventStepKind::MoveTo);
    EXPECT_FLOAT_EQ(e.steps[2].x, B::ARENA_STAND_X);
    EXPECT_EQ(e.steps[3].hookId, B::HOOK_ENSURE_STADIUM_STARTED);

    EventStep const& hold = e.steps[4];
    EXPECT_EQ(hold.kind, EventStepKind::MoveTo);
    EXPECT_EQ(hold.bossStateId, static_cast<int32>(B::DATA_WARCHIEF_REND_BLACKHAND));
    EXPECT_EQ(hold.bossStateClearMask, DcBossStateBit(B::STATE_DONE));
    // FAIL is overwritten by Rend's Reset (NOT_STARTED) within the tick: restart
    // on either, or the hold can miss the reset.
    EXPECT_EQ(hold.restartOnBossStateMask, DcBossStateBit(B::STATE_FAIL) | DcBossStateBit(B::STATE_NOT_STARTED));
    EXPECT_EQ(DecideBossStateGate(B::STATE_IN_PROGRESS, hold.bossStateClearMask, hold.restartOnBossStateMask),
              BossStateGateVerdict::Hold);
    EXPECT_EQ(DecideBossStateGate(B::STATE_DONE, hold.bossStateClearMask, hold.restartOnBossStateMask),
              BossStateGateVerdict::Clear);
    EXPECT_EQ(DecideBossStateGate(B::STATE_NOT_STARTED, hold.bossStateClearMask, hold.restartOnBossStateMask),
              BossStateGateVerdict::Restart);
    EXPECT_FLOAT_EQ(hold.x, B::ARENA_STAND_X);
    EXPECT_GE(hold.timeoutMs, 8u * 60u * 1000u);
}

TEST(DcBlackrockSpireTest, StadiumGeometry)
{
    auto const atDist = [](float x, float y) { return std::hypot(x - B::AT_STADIUM_X, y - B::AT_STADIUM_Y); };
    // The muster point is past the portcullis (x 108) and well outside AT 2026,
    // with room for a member a few yards off it.
    EXPECT_GT(B::STADIUM_MUSTER_X, 108.04f);
    EXPECT_GT(atDist(B::STADIUM_MUSTER_X, B::STADIUM_MUSTER_Y), B::AT_STADIUM_RADIUS + 10.0f);
    EXPECT_TRUE(B::InBox(B::STADIUM_ARENA, B::STADIUM_MUSTER_X, B::STADIUM_MUSTER_Y, B::STADIUM_MUSTER_Z));
    // The stand is inside the trigger, and the box holds everyone past the gate.
    EXPECT_LT(atDist(B::ARENA_STAND_X, B::ARENA_STAND_Y), B::AT_STADIUM_RADIUS - B::ARENA_HOLD_RADIUS);
    EXPECT_TRUE(B::InBox(B::STADIUM_ARENA, B::ARENA_STAND_X, B::ARENA_STAND_Y, B::ARENA_STAND_Z));
    EXPECT_GT(B::STADIUM_ARENA.minX, 108.04f) << "nobody counts as inside while still in the gateway";
    // A member on the upper floor or the z118 walkway outside is not inside.
    EXPECT_FALSE(B::InBox(B::STADIUM_ARENA, 133.7f, -362.8f, 118.0f));
    EXPECT_FALSE(B::InBox(B::STADIUM_ARENA, 95.5f, -406.0f, 112.7f));
    // The pen (175185 at 194.2,-420.2): summons despawn with no player in 100yd.
    EXPECT_LT(std::hypot(B::ARENA_STAND_X - 194.2f, B::ARENA_STAND_Y - -420.2f) + B::ARENA_HOLD_RADIUS, 100.0f);
    // The AT script looks for Rend within 100yd of the player (balcony 159.3,-443.6,122.1).
    EXPECT_LT(std::hypot(B::ARENA_STAND_X - 159.3f, B::ARENA_STAND_Y - -443.6f), 100.0f);
}

TEST(DcBlackrockSpireTest, StadiumStartDecision)
{
    using DcUbrs::StadiumStep;
    EXPECT_EQ(DcUbrs::DecideStadiumStart(B::STATE_NOT_STARTED), StadiumStep::Fire);
    EXPECT_EQ(DcUbrs::DecideStadiumStart(B::STATE_IN_PROGRESS), StadiumStep::Done);
    EXPECT_EQ(DcUbrs::DecideStadiumStart(B::STATE_DONE), StadiumStep::Done);
    EXPECT_EQ(DcUbrs::DecideStadiumStart(B::STATE_FAIL), StadiumStep::Wait) << "the respawn is a tick away";
}

TEST(DcBlackrockSpireTest, NefariusIsNeverTargetedButRendIs)
{
    EXPECT_TRUE(DcNeverTargetRegistry::IsNeverTarget(B::MAP_ID, B::NPC_LORD_VICTOR_NEFARIUS));
    EXPECT_FALSE(DcNeverTargetRegistry::IsNeverTarget(B::MAP_ID, B::NPC_WARCHIEF_REND_BLACKHAND));
}

// ---- The Beast and General Drakkisath --------------------------------------------

// The Beast is fought on his camp, and his roster row is anchored on it (or boss
// navigation walks the party to his live, patrolling position and the pull never
// arms).
TEST(DcBlackrockSpireTest, TheBeastIsFoughtOnHisCampSouthOfHisEvadeLine)
{
    BossPullback const* row = BossPullbackRegistry::Find(B::MAP_ID, B::NPC_THE_BEAST);
    ASSERT_NE(row, nullptr);
    EXPECT_FLOAT_EQ(row->campX, B::BEAST_CAMP_X);
    EXPECT_FLOAT_EQ(row->campY, B::BEAST_CAMP_Y);
    EXPECT_FLOAT_EQ(row->campZ, B::BEAST_CAMP_Z);
    EXPECT_FLOAT_EQ(row->forceAggroRange, 0.0f) << "he is hostile; tag him the normal way";
    EXPECT_FALSE(row->summonWhenStuckBelow);
    EXPECT_LE(row->campY, B::BEAST_EVADE_Y - 30.0f) << "he evades above y -505";
    // Inside AT 2066 (75.26,-547.68 r30): arriving starts his patrol.
    EXPECT_LT(std::hypot(row->campX - 75.26f, row->campY - -547.68f), 30.0f);

    bool found = false;
    for (DungeonBossInfo const& b : BrsRoster())
    {
        if (b.entry != B::NPC_THE_BEAST)
            continue;
        found = true;
        EXPECT_EQ(b.kind, DungeonAnchorKind::Boss);
        EXPECT_EQ(b.encounterIndex, 12u) << "keeps his kill-bit";
        EXPECT_FLOAT_EQ(b.x, row->campX);
        EXPECT_FLOAT_EQ(b.y, row->campY);
    }
    EXPECT_TRUE(found);
}

// Drakkisath's room pre-clear takes every pack around his room and stops at the
// corridors. Spawns from the base world SQL.
TEST(DcBlackrockSpireTest, DrakkisathRoomClearStopsAtTheCorridors)
{
    RoomAggroBoss const* row = RoomAggroRegistry::Find(B::MAP_ID, B::NPC_GENERAL_DRAKKISATH);
    ASSERT_NE(row, nullptr);
    EXPECT_FLOAT_EQ(row->radius, B::DRAKKISATH_ROOM_RADIUS);
    EXPECT_TRUE(row->memberEntries.empty());

    struct Mob { float x, y; char const* what; };
    Mob const in[] = {
        { 24.4f, -268.2f, "north pair Elite" }, { 23.7f, -258.2f, "north pair Fire Tongue" },
        { 34.0f, -327.5f, "south archway Captain" }, { 30.4f, -332.9f, "south archway Elite" },
        { 37.3f, -333.8f, "south archway Elite" }, { 40.7f, -330.5f, "south archway Iron Guard" },
        { -3.3f, -259.9f, "western Elite" }, { -16.0f, -263.3f, "western Captain" },
    };
    for (Mob const& m : in)
        EXPECT_LT(std::hypot(m.x - B::DRAKKISATH_X, m.y - B::DRAKKISATH_Y), row->radius) << m.what;
    Mob const out[] = {
        { -8.1f, -341.9f, "south-west corridor Iron Guard" }, { 30.5f, -381.2f, "south corridor pack" },
        { 102.1f, -255.0f, "Hall of Blackhand Dragonspawn" },
    };
    for (Mob const& m : out)
        EXPECT_GT(std::hypot(m.x - B::DRAKKISATH_X, m.y - B::DRAKKISATH_Y), row->radius) << m.what;
}

TEST(DcBlackrockSpireTest, UbrsRunEndsOnDrakkisath)
{
    std::vector<DungeonBossInfo> const ubrs = Wing("ubrs");
    ASSERT_FALSE(ubrs.empty());
    EXPECT_EQ(ubrs.back().entry, B::NPC_GENERAL_DRAKKISATH);
    std::size_t bosses = 0;
    for (DungeonBossInfo const& b : ubrs)
        bosses += b.kind == DungeonAnchorKind::Boss ? 1 : 0;
    EXPECT_EQ(bosses, 5u) << "Emberseer, Solakar, Rend, The Beast, Drakkisath";
    DungeonWing const* wing = DungeonWingRegistry::FindWing(*DungeonWingRegistry::Get(B::MAP_ID), "ubrs");
    ASSERT_NE(wing, nullptr);
    // A skipped or unlit Solakar (bit 10 unset) does not hold the wing open.
    EXPECT_TRUE(DcRunWing::TerminalDone(*wing, ubrs, 1u << 13, false));
    EXPECT_TRUE(DcRunWing::TerminalDone(*wing, ubrs, (1u << 9) | (1u << 11) | (1u << 12) | (1u << 13), false));
    EXPECT_FALSE(DcRunWing::TerminalDone(*wing, ubrs, (1u << 9) | (1u << 10) | (1u << 11) | (1u << 12), false));
}

// ---- Father Flame and Solakar (events 5 and 6) ---------------------------------------

namespace
{
    constexpr std::size_t kLane = sizeof(B::FLAME_LANE) / sizeof(B::FLAME_LANE[0]);

    // Every Rookery floor egg, both halves.
    template <typename Fn>
    void ForEachRookeryEgg(Fn&& fn)
    {
        for (DcRookeryEggs::Egg const& e : DcRookeryEggs::NORTH_FLOOR)
            fn(e);
        for (DcRookeryEggs::Egg const& e : DcRookeryEggs::SOUTH_FLOOR)
            fn(e);
    }

    float NearestEggOnLevel(float x, float y, float z)
    {
        float best = 1e30f;
        ForEachRookeryEgg([&](DcRookeryEggs::Egg const& e)
        {
            if (std::fabs(z - e.z) < 4.0f)
                best = std::min(best, std::hypot(x - e.x, y - e.y));
        });
        return best;
    }

    // The stadium route's nearest point, counted from ROOKERY_ROUTE[0]: HALL_ROUTE is below 0.
    int NearestRoutePoint(float x, float y, float z)
    {
        std::vector<B::LanePoint> route(std::begin(B::HALL_ROUTE), std::end(B::HALL_ROUTE));
        route.insert(route.end(), std::begin(B::ROOKERY_ROUTE), std::end(B::ROOKERY_ROUTE));
        auto const distSq = [x, y, z](B::LanePoint const& r)
        { return (r.x - x) * (r.x - x) + (r.y - y) * (r.y - y) + (r.z - z) * (r.z - z); };
        auto const nearest = std::min_element(route.begin(), route.end(), [&distSq](auto const& a, auto const& b)
        { return distSq(a) < distSq(b); });
        return static_cast<int>(nearest - route.begin()) - static_cast<int>(std::size(B::HALL_ROUTE));
    }

    // The event 6 walk in 0.5yd steps, straight at LaneBackTarget's point. `perStep`
    // asks for the target again every step; without it the target is only asked again
    // on arriving at it, as the hook does (a hop under way is not re-issued).
    struct Walk
    {
        bool left{false};
        bool rose{false};
        float exitX{0.0f}, exitY{0.0f};
        float nearestEgg{1e30f};
    };

    Walk WalkBack(float x, float y, bool perStep)
    {
        Walk w;
        uint32 prev = 1000;
        uint32 t = 1000;
        bool arrived = true;
        for (int n = 0; n < 4000; ++n)
        {
            if (!B::InBox(B::FLAME_LANE_AREA, x, y, B::FLAME_LANE[1].z))
            {
                w.left = true;
                w.exitX = x;
                w.exitY = y;
                return w;
            }
            if (perStep || arrived)
            {
                t = DcUbrs::LaneBackTarget(x, y);
                if (t > prev)
                    w.rose = true;
                prev = t;
            }
            B::LanePoint const& to = B::FLAME_LANE[t];
            float const d = std::hypot(to.x - x, to.y - y);
            float const step = std::min(0.5f, d);
            arrived = d <= 0.5f;
            if (d > 1e-4f)
            {
                x += (to.x - x) / d * step;
                y += (to.y - y) / d * step;
            }
            w.nearestEgg = std::min(w.nearestEgg, NearestEggOnLevel(x, y, B::FLAME_LANE[1].z));
        }
        return w;
    }
}

TEST(DcBlackrockSpireTest, SolakarIsABossRowBehindTheFatherFlameObjective)
{
    std::vector<DungeonBossInfo> const roster = BrsRoster();
    DungeonBossInfo const* flame = nullptr;
    DungeonBossInfo const* solakar = nullptr;
    for (DungeonBossInfo const& b : roster)
    {
        flame = b.entry == Obj(B::OBJ_FATHER_FLAME) ? &b : flame;
        solakar = b.entry == B::NPC_SOLAKAR ? &b : solakar;
    }
    ASSERT_NE(flame, nullptr);
    ASSERT_NE(solakar, nullptr);
    EXPECT_EQ(flame->kind, DungeonAnchorKind::Objective);
    EXPECT_EQ(flame->eventId, B::EVENT_FATHER_FLAME);
    EXPECT_EQ(flame->encounterIndex, 10u);
    EXPECT_FLOAT_EQ(flame->arriveRadius, 6.0f);
    // The anchor is the Rookery door, which the run passes anyway.
    EXPECT_FLOAT_EQ(flame->x, B::ROOKERY_ROUTE[8].x);
    EXPECT_FLOAT_EQ(flame->y, B::ROOKERY_ROUTE[8].y);
    EXPECT_EQ(solakar->summonedByObjective, flame->entry);
    EXPECT_EQ(solakar->encounterIndex, 10u);
}

TEST(DcBlackrockSpireTest, SolakarsWingsHoldTheObjectiveAndTheRow)
{
    DungeonWingLayout const& layout = *DungeonWingRegistry::Get(B::MAP_ID);
    DungeonWing const* ubrs = DungeonWingRegistry::FindWing(layout, "ubrs");
    DungeonWing const* lbrs = DungeonWingRegistry::FindWing(layout, "lbrs");
    ASSERT_NE(ubrs, nullptr);
    ASSERT_NE(lbrs, nullptr);
    auto const count = [](DungeonWing const& w, uint32 e)
    {
        return std::count(w.bossEntries.begin(), w.bossEntries.end(), e);
    };
    EXPECT_EQ(count(*ubrs, Obj(B::OBJ_FATHER_FLAME)), 1);
    EXPECT_EQ(count(*ubrs, B::NPC_SOLAKAR), 1);
    EXPECT_EQ(count(*lbrs, B::NPC_SOLAKAR), 0);
    EXPECT_EQ(count(*lbrs, Obj(B::OBJ_FATHER_FLAME)), 0);
    EXPECT_NE(ubrs->encounterMask & (1u << B::BIT_SOLAKAR), 0u);
}

TEST(DcBlackrockSpireTest, FatherFlameEventShape)
{
    DungeonEvent const& e = Event(B::EVENT_FATHER_FLAME);
    EXPECT_EQ(e.activation, EventActivation::Anchored);
    EXPECT_EQ(e.orderIndex, 10u);
    EXPECT_TRUE(e.persistent);
    EXPECT_FALSE(e.required) << "a step that times out lets the run go on";
    EXPECT_TRUE(e.stepsOwnMovement) << "the objective action would stop the tank before every step";
    EXPECT_EQ(e.packLeash, 0.0f) << "its hold restarts the step clock and the caps would never be reached";

    ASSERT_EQ(e.steps.size(), 2 + (kLane - 1) + 2);
    EXPECT_EQ(e.steps[0].kind, EventStepKind::MoveTo);
    EXPECT_FLOAT_EQ(e.steps[0].x, B::FLAME_LANE[0].x);
    EXPECT_FLOAT_EQ(e.steps[0].radius, 4.0f);
    EXPECT_EQ(e.steps[1].hookId, B::HOOK_FLAME_GATE);
    for (std::size_t i = 1; i < kLane; ++i)
    {
        EventStep const& s = e.steps[1 + i];
        EXPECT_EQ(s.kind, EventStepKind::MoveTo) << i;
        EXPECT_FLOAT_EQ(s.x, B::FLAME_LANE[i].x) << i;
        EXPECT_FLOAT_EQ(s.y, B::FLAME_LANE[i].y) << i;
        EXPECT_FLOAT_EQ(s.radius, B::FLAME_LANE_ARRIVE) << i;
        EXPECT_EQ(s.timeoutMs, B::LANE_STEP_TIMEOUT_MS) << i;
    }
    EventStep const& start = e.steps[e.steps.size() - 2];
    EventStep const& wait = e.steps.back();
    EXPECT_EQ(start.hookId, B::HOOK_FLAME_START);
    EXPECT_EQ(wait.hookId, B::HOOK_FLAME_WAIT);
    // Each cap must be reached by its hook before the executor times the step out.
    EXPECT_GT(start.timeoutMs, B::FLAME_START_CAP_MS);
    EXPECT_GT(wait.timeoutMs, B::SOLAKAR_WAIT_CAP_MS);
    EXPECT_EQ(start.timeoutMs, B::FLAME_START_CAP_MS + B::FLAME_CAP_STEP_SLACK_MS);
    EXPECT_EQ(wait.timeoutMs, B::SOLAKAR_WAIT_CAP_MS + B::FLAME_CAP_STEP_SLACK_MS);
    EXPECT_EQ(B::SOLAKAR_WAIT_CAP_MS, 180000u);
    EXPECT_GT(e.steps[1].timeoutMs, 0u);
}

TEST(DcBlackrockSpireTest, BackFromFatherFlameEventShape)
{
    DungeonEvent const& e = Event(B::EVENT_FLAME_LANE_BACK);
    EXPECT_EQ(e.activation, EventActivation::Conditional);
    EXPECT_TRUE(e.repeatable) << "a latch would fire it once; the position is the gate";
    EXPECT_TRUE(e.required) << "a walk stuck for a minute says so";
    EXPECT_FALSE(e.stepsOwnMovement) << "the action then leaves the hops alone and only cancels a route glide";
    EXPECT_EQ(e.panelSortAfterBossEntry, B::NPC_SOLAKAR);
    EXPECT_EQ(e.panelGatesBossEntry, 0u) << "a BeforeBoss gate on a repeatable event holds the pull for good";
    ASSERT_EQ(e.steps.size(), 1u);
    EXPECT_EQ(e.steps[0].kind, EventStepKind::Custom);
    EXPECT_EQ(e.steps[0].hookId, B::HOOK_FLAME_LANE_BACK);
    EXPECT_EQ(e.steps[0].timeoutMs, B::LANE_BACK_TIMEOUT_MS);
}

TEST(DcBlackrockSpireTest, FatherFlameHooksAreRegisteredAndFree)
{
    for (uint32 h : { B::HOOK_FLAME_GATE, B::HOOK_FLAME_START, B::HOOK_FLAME_WAIT, B::HOOK_FLAME_LANE_BACK })
        EXPECT_TRUE(ObjectiveHookRegistry::Has(h)) << h;
    EXPECT_EQ(B::HOOK_FLAME_GATE, 67u);
    EXPECT_EQ(B::HOOK_FLAME_LANE_BACK, 70u);
}

// ---- the lane ---------------------------------------------------------------------

TEST(DcBlackrockSpireTest, FlameLaneRunsFromTheDoorToTheChest)
{
    // The door is a point the stadium route already passes; the stand is next to the chest.
    EXPECT_FLOAT_EQ(B::FLAME_LANE[0].x, B::ROOKERY_ROUTE[8].x);
    EXPECT_FLOAT_EQ(B::FLAME_LANE[0].y, B::ROOKERY_ROUTE[8].y);
    EXPECT_LT(std::hypot(B::FLAME_LANE[B::FLAME_LANE_LAST].x - 76.0f, B::FLAME_LANE[B::FLAME_LANE_LAST].y - -334.7f),
              3.5f) << "Father Flame is at (76.0, -334.7)";
    EXPECT_LT(B::FLAME_MUSTER_RADIUS, 40.0f) << "the first wave meets a party within 40yd";
    for (std::size_t i = 0; i + 1 < kLane; ++i)
        EXPECT_LT(std::hypot(B::FLAME_LANE[i + 1].x - B::FLAME_LANE[i].x, B::FLAME_LANE[i + 1].y - B::FLAME_LANE[i].y),
                  10.0f) << "leg " << i;
}

// The lane passes an egg at 2.78yd and an egg hatches within 3.39yd: it cannot avoid them.
TEST(DcBlackrockSpireTest, FlameLanePassesEggsWithinTheirHatchRange)
{
    constexpr float kHatchRadius = 3.39f;
    float nearest = 1e30f;
    for (std::size_t i = 0; i + 1 < kLane; ++i)
    {
        B::LanePoint const& a = B::FLAME_LANE[i];
        B::LanePoint const& b = B::FLAME_LANE[i + 1];
        for (int k = 0; k <= 400; ++k)
        {
            float const t = k / 400.0f;
            nearest = std::min(nearest, NearestEggOnLevel(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z));
        }
    }
    EXPECT_NEAR(nearest, 2.78f, 0.01f);
    EXPECT_LT(nearest, kHatchRadius);
}

TEST(DcBlackrockSpireTest, FlameLaneAreaIsTheSouthHalfAndNoRouteCrossesIt)
{
    for (std::size_t i = 1; i < kLane; ++i)
        EXPECT_TRUE(B::InBox(B::FLAME_LANE_AREA, B::FLAME_LANE[i].x, B::FLAME_LANE[i].y, B::FLAME_LANE[i].z)) << i;
    EXPECT_FALSE(B::InBox(B::FLAME_LANE_AREA, B::FLAME_LANE[0].x, B::FLAME_LANE[0].y, B::FLAME_LANE[0].z))
        << "at the door the stadium route takes over";
    for (B::LanePoint const& r : B::ROOKERY_ROUTE)
        EXPECT_FALSE(B::InBox(B::FLAME_LANE_AREA, r.x, r.y, r.z)) << "(" << r.x << ", " << r.y << ")";
    // Emberseer's room and the upper floor are not the Rookery floor.
    EXPECT_FALSE(B::InBox(B::FLAME_LANE_AREA, 143.0f, -265.75f, 95.66f));
    EXPECT_FALSE(B::InBox(B::FLAME_LANE_AREA, 108.1f, -266.0f, 106.7f));
    // The area holds the whole south half of the floor (the 102 south eggs) and the
    // north eggs below y -262.
    std::size_t inside = 0, total = 0;
    ForEachRookeryEgg([&](DcRookeryEggs::Egg const& e)
    {
        ++total;
        inside += B::InBox(B::FLAME_LANE_AREA, e.x, e.y, e.z) ? 1 : 0;
    });
    EXPECT_EQ(total, 149u);
    EXPECT_GE(inside, 102u);
}

TEST(DcBlackrockSpireTest, FlameLaneBackTargetHeadsForTheDoor)
{
    EXPECT_EQ(DcUbrs::LaneBackTarget(B::FLAME_LANE[9].x, B::FLAME_LANE[9].y), 8u);
    EXPECT_EQ(DcUbrs::LaneBackTarget(B::FLAME_LANE[4].x, B::FLAME_LANE[4].y), 3u);
    // Between two points: the door-side one.
    EXPECT_EQ(DcUbrs::LaneBackTarget((B::FLAME_LANE[4].x + B::FLAME_LANE[5].x) / 2,
                                     (B::FLAME_LANE[4].y + B::FLAME_LANE[5].y) / 2), 4u);
    EXPECT_EQ(DcUbrs::LaneBackTarget(B::FLAME_LANE[1].x, B::FLAME_LANE[1].y), 0u);
    EXPECT_EQ(DcUbrs::LaneBackTarget(B::FLAME_LANE[0].x, B::FLAME_LANE[0].y), 0u);
}

TEST(DcBlackrockSpireTest, TheWayBackLeavesTheAreaAtTheDoorFromTheLane)
{
    for (std::size_t i = 0; i < kLane; ++i)
    {
        Walk const w = WalkBack(B::FLAME_LANE[i].x, B::FLAME_LANE[i].y, true);
        EXPECT_TRUE(w.left) << "lane point " << i;
        EXPECT_FALSE(w.rose) << "lane point " << i;
        EXPECT_GE(w.nearestEgg, 2.5f) << "lane point " << i;
        if (w.left)
        {
            int const near = NearestRoutePoint(w.exitX, w.exitY, B::FLAME_LANE[1].z);
            EXPECT_TRUE(near == 8 || near == 9) << "lane point " << i << " leaves nearest to route point " << near;
        }
        if (i + 1 < kLane)
        {
            float const mx = (B::FLAME_LANE[i].x + B::FLAME_LANE[i + 1].x) / 2;
            float const my = (B::FLAME_LANE[i].y + B::FLAME_LANE[i + 1].y) / 2;
            Walk const m = WalkBack(mx, my, true);
            EXPECT_TRUE(m.left) << "middle of leg " << i;
            EXPECT_FALSE(m.rose) << "middle of leg " << i;
            EXPECT_GE(m.nearestEgg, 2.5f) << "middle of leg " << i;
            int const near = NearestRoutePoint(m.exitX, m.exitY, B::FLAME_LANE[1].z);
            EXPECT_TRUE(near == 8 || near == 9) << "middle of leg " << i << " leaves nearest to route point " << near;
        }
    }
}

// A 2yd grid over the south half, in straight lines: every start leaves, and the
// target index never rises from one hop to the next (asked again only on arriving,
// as the hook does: re-asking every 0.5yd flips the target at the 2yd ring). Where it leaves, the stadium route's nearest point is
// on the door side (7 to 9; only the strip east of x 100 reaches 7).
TEST(DcBlackrockSpireTest, TheWayBackLeavesTheAreaFromAnywhereOnTheFloor)
{
    std::size_t starts = 0;
    for (float x = B::FLAME_LANE_AREA.minX; x <= B::FLAME_LANE_AREA.maxX; x += 2.0f)
        for (float y = B::FLAME_LANE_AREA.minY; y <= B::FLAME_LANE_AREA.maxY; y += 2.0f)
        {
            ++starts;
            Walk const w = WalkBack(x, y, false);
            EXPECT_TRUE(w.left) << "(" << x << ", " << y << ")";
            EXPECT_FALSE(w.rose) << "(" << x << ", " << y << ")";
            if (w.left)
            {
                int const near = NearestRoutePoint(w.exitX, w.exitY, B::FLAME_LANE[1].z);
                EXPECT_GE(near, 7) << "(" << x << ", " << y << ")";
                EXPECT_LE(near, 9) << "(" << x << ", " << y << ")";
            }
        }
    EXPECT_GT(starts, 1000u);
}

// A tank who stands in Emberseer's room joins the stadium route there, past the hall.
TEST(DcBlackrockSpireTest, FromEmberseersRoomTheRouteIsJoinedPastTheHall)
{
    int const near = NearestRoutePoint(143.0f, -265.75f, 95.66f);
    EXPECT_GE(near, 0);
    EXPECT_LE(near, 5);
    EXPECT_FALSE(B::InBox(B::FLAME_LANE_AREA, 143.0f, -265.75f, 95.66f));
}

// ---- the rules ---------------------------------------------------------------------

TEST(DcBlackrockSpireTest, SolakarKilledOnHisBitOrStateThree)
{
    EXPECT_FALSE(DcUbrs::SolakarKilled(0, B::STATE_NOT_STARTED));
    EXPECT_FALSE(DcUbrs::SolakarKilled(0, B::STATE_IN_PROGRESS));
    EXPECT_FALSE(DcUbrs::SolakarKilled(0, B::STATE_FAIL));
    EXPECT_TRUE(DcUbrs::SolakarKilled(0, B::STATE_DONE));
    EXPECT_TRUE(DcUbrs::SolakarKilled(1u << B::BIT_SOLAKAR, B::STATE_IN_PROGRESS))
        << "the chest can be looted again after his death, which sets 1";
    EXPECT_FALSE(DcUbrs::SolakarKilled(~(1u << B::BIT_SOLAKAR), B::STATE_NOT_STARTED));
}

TEST(DcBlackrockSpireTest, FlameGateDecision)
{
    using DcUbrs::GateStep;
    using DcUbrs::DecideFlameGate;
    // Dead: leave quietly, whatever else reads.
    EXPECT_EQ(DecideFlameGate(true, B::STATE_DONE, true), GateStep::LeaveQuiet);
    EXPECT_EQ(DecideFlameGate(true, B::STATE_IN_PROGRESS, true), GateStep::LeaveQuiet) << "killed, chest looted again";
    EXPECT_EQ(DecideFlameGate(true, B::STATE_NOT_STARTED, false), GateStep::LeaveQuiet);
    // Failed: it cannot be started again, so say so and leave, chest or not.
    EXPECT_EQ(DecideFlameGate(false, B::STATE_FAIL, true), GateStep::LeaveFailed);
    EXPECT_EQ(DecideFlameGate(false, B::STATE_FAIL, false), GateStep::LeaveFailed);
    // Running: go on to the flame, to wait for it.
    EXPECT_EQ(DecideFlameGate(false, B::STATE_IN_PROGRESS, true), GateStep::Go);
    EXPECT_EQ(DecideFlameGate(false, B::STATE_IN_PROGRESS, false), GateStep::Go);
    // Not started: only with a spawned, ready chest.
    EXPECT_EQ(DecideFlameGate(false, B::STATE_NOT_STARTED, true), GateStep::Go);
    EXPECT_EQ(DecideFlameGate(false, B::STATE_NOT_STARTED, false), GateStep::LeaveNoChest);
}

TEST(DcBlackrockSpireTest, FlameStartDecision)
{
    using DcUbrs::FlameStartStep;
    using DcUbrs::DecideFlameStart;
    uint32 const cap = B::FLAME_START_CAP_MS;
    // Not 0: somebody started it (or it is over).
    for (uint32 s : { B::STATE_IN_PROGRESS, B::STATE_FAIL, B::STATE_DONE })
        EXPECT_EQ(DecideFlameStart(s, 3, true, 0, false), FlameStartStep::Done) << s;
    // Everyone there, out of combat and the tank on the stand: open the chest.
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 0, false, 0, true), FlameStartStep::Cast);
    // Someone outside, or anyone in combat: wait.
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 1, false, 0, true), FlameStartStep::Wait);
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 0, true, 0, true), FlameStartStep::Wait);
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 2, true, cap - 1, true), FlameStartStep::Wait);
    // The cap: say so and go on, even if the party gathered at the last moment.
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 1, false, cap, true), FlameStartStep::CapReached);
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 1, true, cap + 1, true), FlameStartStep::CapReached);
    // A started event wins over the cap.
    EXPECT_EQ(DecideFlameStart(B::STATE_IN_PROGRESS, 1, true, cap + 1, true), FlameStartStep::Done);
    EXPECT_EQ(B::FLAME_START_CAP_MS, 120000u) << "stranded recovery needs 60s";
}

// A whelp fight can leave the tank a few yards off the stand, out of the spell's reach.
TEST(DcBlackrockSpireTest, FlameStartWalksTheTankBackToTheStand)
{
    using DcUbrs::FlameStartStep;
    using DcUbrs::DecideFlameStart;
    uint32 const cap = B::FLAME_START_CAP_MS;
    // Gathered and quiet, but off the stand: go back; on it: cast.
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 0, false, 0, false), FlameStartStep::Return);
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 0, false, 0, true), FlameStartStep::Cast);
    // Off the stand with someone still outside: go back while the rest gather.
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 2, false, 1000, false), FlameStartStep::Return);
    // In combat: neither walk nor cast.
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 0, true, 0, false), FlameStartStep::Wait);
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 0, true, 0, true), FlameStartStep::Wait);
    // The cap beats both, so a tank that cannot get back is not held for ever.
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 0, false, cap, false), FlameStartStep::CapChestClosed);
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 0, false, cap, true), FlameStartStep::CapChestClosed);
    // A started event still wins.
    EXPECT_EQ(DecideFlameStart(B::STATE_IN_PROGRESS, 0, false, 0, false), FlameStartStep::Done);
}

// The cap's text depends on why it was reached.
TEST(DcBlackrockSpireTest, FlameStartCapSaysWhyItWasReached)
{
    using DcUbrs::FlameStartStep;
    using DcUbrs::DecideFlameStart;
    uint32 const cap = B::FLAME_START_CAP_MS;
    // Everyone there and quiet: the party did come together.
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 0, false, cap, true), FlameStartStep::CapChestClosed);
    // Someone outside, or anyone still fighting: it did not.
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 1, false, cap, true), FlameStartStep::CapReached);
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 0, true, cap, true), FlameStartStep::CapReached);
    EXPECT_EQ(DecideFlameStart(B::STATE_NOT_STARTED, 3, true, cap, false), FlameStartStep::CapReached);
}

TEST(DcBlackrockSpireTest, TankIsAtTheFlameStandWithinTheLaneArriveRadius)
{
    B::LanePoint const& s = B::FLAME_LANE[B::FLAME_LANE_LAST];
    EXPECT_TRUE(DcUbrs::AtFlameStand(s.x, s.y));
    EXPECT_TRUE(DcUbrs::AtFlameStand(s.x + B::FLAME_LANE_ARRIVE, s.y));
    EXPECT_FALSE(DcUbrs::AtFlameStand(s.x + B::FLAME_LANE_ARRIVE + 0.1f, s.y));
    // The 3yd a whelp fight can cost, in any direction.
    EXPECT_FALSE(DcUbrs::AtFlameStand(s.x, s.y + 3.0f));
    EXPECT_FALSE(DcUbrs::AtFlameStand(s.x - 3.0f, s.y));
}

TEST(DcBlackrockSpireTest, SolakarWaitDecision)
{
    using DcUbrs::SolakarWaitStep;
    using DcUbrs::DecideSolakarWait;
    uint32 const cap = B::SOLAKAR_WAIT_CAP_MS;
    // Dead, or never started: nothing to wait for. Killed beats state 1 (looted again).
    EXPECT_EQ(DecideSolakarWait(true, B::STATE_DONE, 0), SolakarWaitStep::Done);
    EXPECT_EQ(DecideSolakarWait(true, B::STATE_IN_PROGRESS, cap * 2), SolakarWaitStep::Done);
    EXPECT_EQ(DecideSolakarWait(false, B::STATE_NOT_STARTED, cap * 2), SolakarWaitStep::Done);
    // Failed: say so.
    EXPECT_EQ(DecideSolakarWait(false, B::STATE_FAIL, 0), SolakarWaitStep::Failed);
    // Running: wait for 180s out of combat, then say so and go on.
    EXPECT_EQ(DecideSolakarWait(false, B::STATE_IN_PROGRESS, 0), SolakarWaitStep::Wait);
    EXPECT_EQ(DecideSolakarWait(false, B::STATE_IN_PROGRESS, cap - 1), SolakarWaitStep::Wait);
    EXPECT_EQ(DecideSolakarWait(false, B::STATE_IN_PROGRESS, cap), SolakarWaitStep::CapReached);
    EXPECT_EQ(DecideSolakarWait(false, B::STATE_IN_PROGRESS, cap + 1), SolakarWaitStep::CapReached);
}

TEST(DcBlackrockSpireTest, FlameMusterIsTheStandWithAZBand)
{
    B::LanePoint const& s = B::FLAME_LANE[B::FLAME_LANE_LAST];
    EXPECT_TRUE(DcUbrs::InFlameMuster(s.x, s.y, s.z));
    EXPECT_TRUE(DcUbrs::InFlameMuster(s.x + 29.0f, s.y, s.z + 7.0f));
    EXPECT_FALSE(DcUbrs::InFlameMuster(s.x + 31.0f, s.y, s.z));
    EXPECT_FALSE(DcUbrs::InFlameMuster(s.x, s.y, s.z + 9.0f)) << "the upper floor over the Rookery";
    EXPECT_FALSE(DcUbrs::InFlameMuster(B::FLAME_LANE[0].x, B::FLAME_LANE[0].y, B::FLAME_LANE[0].z))
        << "the door is 73yd off";
}

// ---- skip and the picker -----------------------------------------------------------

TEST(DcBlackrockSpireTest, SkippedObjectiveTakesSolakarsRowWithIt)
{
    std::vector<DungeonBossInfo> const ubrs = Wing("ubrs");
    uint32 const flame = Obj(B::OBJ_FATHER_FLAME);
    std::unordered_set<uint32> const none;
    DungeonBossInfo const* row = nullptr;
    for (DungeonBossInfo const& b : ubrs)
        row = b.entry == B::NPC_SOLAKAR ? &b : row;
    ASSERT_NE(row, nullptr);

    EXPECT_FALSE(SummonObjectiveGone(*row, none, none));
    EXPECT_TRUE(SummonObjectiveGone(*row, { flame }, none)) << "cleared";
    EXPECT_TRUE(SummonObjectiveGone(*row, none, { flame })) << "dc skip";
    EXPECT_FALSE(SummonObjectiveGone(*row, { Obj(B::OBJ_BLACKROCK_ALTAR) }, none));
    EXPECT_FALSE(CandidateDropped(*row, none, none, 0));
    EXPECT_TRUE(CandidateDropped(*row, { flame }, none, 0)) << "the picker drops it with its objective";
    for (DungeonBossInfo const& b : ubrs)
        if (b.entry != B::NPC_SOLAKAR)
            EXPECT_FALSE(SummonObjectiveGone(b, { flame }, { flame })) << b.name;

    // The picker over CandidateDropped, the filter NextDungeonBossValue runs: Emberseer
    // is dead and the door, hall and altar done.
    auto const pick = [&](std::unordered_set<uint32> const& cleared, std::unordered_set<uint32> const& skipped)
    {
        std::vector<DungeonBossInfo> cands;
        for (DungeonBossInfo const& b : ubrs)
            if (!CandidateDropped(b, cleared, skipped, 1u << 9))
                cands.push_back(b);
        return DcBossOrdering::PickTarget(cands, 0, 0, false);
    };
    std::unordered_set<uint32> cleared = { Obj(B::OBJ_DRAGONSPINE_DOOR), Obj(B::OBJ_DRAGONSPIRE_HALL),
                                           Obj(B::OBJ_BLACKROCK_ALTAR) };
    ASSERT_TRUE(pick(cleared, {}).has_value());
    EXPECT_EQ(pick(cleared, {})->entry, flame) << "the objective, never the row";
    ASSERT_TRUE(pick(cleared, { flame }).has_value());
    EXPECT_EQ(pick(cleared, { flame })->entry, Obj(B::OBJ_BLACKROCK_STADIUM)) << "one dc skip skips both";
    cleared.insert(flame);
    ASSERT_TRUE(pick(cleared, {}).has_value());
    EXPECT_EQ(pick(cleared, {})->entry, Obj(B::OBJ_BLACKROCK_STADIUM)) << "event over (or failed): on";
}

// ---- a new dc on, dc go and the leave --------------------------------------------

TEST(DcBlackrockSpireTest, ANewRunRestartsOnlyTheFatherFlameEvent)
{
    EXPECT_TRUE(DcUbrs::RestartsOnNewRun(229, B::EVENT_FATHER_FLAME));
    for (uint32 e : { 0u, 1u, 2u, 3u, 4u, 6u })
        EXPECT_FALSE(DcUbrs::RestartsOnNewRun(229, e)) << e;
    EXPECT_FALSE(DcUbrs::RestartsOnNewRun(230, B::EVENT_FATHER_FLAME));
    EXPECT_FALSE(DcUbrs::RestartsOnNewRun(48, 5));
}

TEST(DcBlackrockSpireTest, ResetFlameProgressDropsAProgressAtHookSixtyNine)
{
    auto const atTheWait = []
    {
        DungeonEventProgress p;
        p.eventId = B::EVENT_FATHER_FLAME;
        p.stepIndex = 12;
        p.maxStepIndex = 12;
        p.instanceId = 77;
        p.stepStartMs = 123456;
        return p;
    };

    DungeonEventProgress p = atTheWait();
    EXPECT_TRUE(DcUbrs::ResetFlameProgress(B::MAP_ID, p));
    EXPECT_EQ(p.eventId, 0u);
    EXPECT_EQ(p.stepIndex, 0u);
    EXPECT_EQ(p.maxStepIndex, 0u);

    // Not another event, not another map.
    DungeonEventProgress stadium;
    stadium.eventId = B::EVENT_BLACKROCK_STADIUM;
    stadium.stepIndex = 3;
    EXPECT_FALSE(DcUbrs::ResetFlameProgress(B::MAP_ID, stadium));
    EXPECT_EQ(stadium.stepIndex, 3u);
    DungeonEventProgress elsewhere = atTheWait();
    EXPECT_FALSE(DcUbrs::ResetFlameProgress(230, elsewhere));
    EXPECT_EQ(elsewhere.stepIndex, 12u);
}

TEST(DcBlackrockSpireTest, DcGoToFatherFlameIsTheObjectiveNotTheRow)
{
    EXPECT_TRUE(DcUbrs::IsFlameObjective(B::MAP_ID, Obj(B::OBJ_FATHER_FLAME)));
    EXPECT_FALSE(DcUbrs::IsFlameObjective(B::MAP_ID, B::NPC_SOLAKAR));
    EXPECT_FALSE(DcUbrs::IsFlameObjective(B::MAP_ID, Obj(B::OBJ_BLACKROCK_STADIUM)));
    // Objective 5 of another map is not Father Flame.
    EXPECT_FALSE(DcUbrs::IsFlameObjective(230, Obj(B::OBJ_FATHER_FLAME)));
}

TEST(DcBlackrockSpireTest, TheGateLeavesOnceNoMatterHowOftenItIsTicked)
{
    std::unordered_set<uint32> cleared;
    EXPECT_TRUE(DcUbrs::MarkFlameLeft(cleared)) << "the first tick speaks and drops the cached target";
    EXPECT_EQ(cleared.count(Obj(B::OBJ_FATHER_FLAME)), 1u);
    for (int tick = 0; tick < 5; ++tick)
        EXPECT_FALSE(DcUbrs::MarkFlameLeft(cleared)) << "tick " << tick << " must stay silent";
    // A new run clears the set and the gate speaks again.
    cleared.clear();
    EXPECT_TRUE(DcUbrs::MarkFlameLeft(cleared));
}

// A lane step that timed out is Skipped, and no hook has spoken: Solakar was dropped in silence.
TEST(DcBlackrockSpireTest, AFlameStepThatTimedOutSaysSoOnce)
{
    using DcUbrs::ArrivalLine;
    EXPECT_EQ(DcUbrs::DecideArrivalLine(true, true, true), ArrivalLine::FlameNotReached);
}

TEST(DcBlackrockSpireTest, FatherFlamesHooksSpeakForThemselves)
{
    using DcUbrs::ArrivalLine;
    // Completed: hook 68 or 69 has spoken, or Solakar is dead or never started.
    EXPECT_EQ(DcUbrs::DecideArrivalLine(true, false, true), ArrivalLine::None);

    // Hook 67 latches the objective before it speaks, so a later arrival finds it latched.
    std::unordered_set<uint32> cleared;
    ASSERT_TRUE(DcUbrs::MarkFlameLeft(cleared));
    bool const firstLatch = cleared.insert(Obj(B::OBJ_FATHER_FLAME)).second;
    EXPECT_FALSE(firstLatch);
    EXPECT_EQ(DcUbrs::DecideArrivalLine(true, true, firstLatch), ArrivalLine::None) << "Skipped after hook 67's line";
    EXPECT_EQ(DcUbrs::DecideArrivalLine(true, false, firstLatch), ArrivalLine::None);
}

TEST(DcBlackrockSpireTest, AnotherObjectiveKeepsItsReachedLine)
{
    using DcUbrs::ArrivalLine;
    EXPECT_FALSE(DcUbrs::IsFlameObjective(B::MAP_ID, Obj(B::OBJ_BLACKROCK_STADIUM)));
    for (bool skipped : { false, true })
    {
        EXPECT_EQ(DcUbrs::DecideArrivalLine(false, skipped, true), ArrivalLine::Reached) << skipped;
        EXPECT_EQ(DcUbrs::DecideArrivalLine(false, skipped, false), ArrivalLine::None) << "latched already";
    }
}

// ---- hooks and doors -------------------------------------------------------------

TEST(DcBlackrockSpireTest, HooksAreRegistered)
{
    EXPECT_TRUE(ObjectiveHookRegistry::Has(B::HOOK_OPEN_DRAGONSPINE_DOOR));
    EXPECT_TRUE(ObjectiveHookRegistry::Has(B::HOOK_HALL_RUNES_SWEEP));
    EXPECT_TRUE(ObjectiveHookRegistry::Has(B::HOOK_MUSTER_HALL_OF_BINDING));
    EXPECT_TRUE(ObjectiveHookRegistry::Has(B::HOOK_USE_BLACKROCK_ALTAR));
    EXPECT_TRUE(ObjectiveHookRegistry::Has(B::HOOK_EMBERSEER_FREED));
    EXPECT_TRUE(ObjectiveHookRegistry::Has(B::HOOK_MUSTER_IN_STADIUM));
    EXPECT_TRUE(ObjectiveHookRegistry::Has(B::HOOK_ENSURE_STADIUM_STARTED));
    EXPECT_TRUE(ObjectiveHookRegistry::Has(B::HOOK_FLAME_GATE));
    EXPECT_TRUE(ObjectiveHookRegistry::Has(B::HOOK_FLAME_START));
    EXPECT_TRUE(ObjectiveHookRegistry::Has(B::HOOK_FLAME_WAIT));
    EXPECT_TRUE(ObjectiveHookRegistry::Has(B::HOOK_FLAME_LANE_BACK));
}

TEST(DcBlackrockSpireTest, EventOwnedDoorsAreScriptOnly)
{
    EXPECT_TRUE(DcEventDoorRegistry::IsScriptOnly(B::GO_DRAGONSPINE_DOOR));
    EXPECT_TRUE(DcEventDoorRegistry::IsScriptOnly(B::GO_EMBERSEER_IN));
    EXPECT_TRUE(DcEventDoorRegistry::IsScriptOnly(B::GO_DOORS));
    // Under IP a bare click would open the door without the braziers or its
    // saved flag; the event, not the walker, owns it.
    EXPECT_FALSE(DcEventDoorRegistry::IsLockFreeClickable(B::GO_DRAGONSPINE_DOOR));
    // Real gates: navigation must still see them shut.
    EXPECT_TRUE(DcEventDoorRegistry::IsScriptOnly(B::GO_EMBERSEER_OUT));
    for (uint32 go : { B::GO_GYTH_ENTRY_DOOR, B::GO_GYTH_COMBAT_DOOR, B::GO_GYTH_EXIT_DOOR,
                       B::GO_DRAKKISATH_DOOR_1, B::GO_DRAKKISATH_DOOR_2 })
        EXPECT_TRUE(DcEventDoorRegistry::IsScriptOnly(go)) << go;
    for (uint32 go : { B::GO_DRAGONSPINE_DOOR, B::GO_EMBERSEER_IN, B::GO_DOORS, B::GO_EMBERSEER_OUT,
                       B::GO_GYTH_ENTRY_DOOR, B::GO_GYTH_EXIT_DOOR })
        EXPECT_FALSE(DcEventDoorRegistry::IsNavigationIgnored(go)) << go;
}
