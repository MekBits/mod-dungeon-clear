/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license, you may redistribute it
 * and/or modify it under version 3 of the License, or (at your option), any later version.
 */

#ifndef _PLAYERBOT_DCUBRSDECISION_H
#define _PLAYERBOT_DCUBRSDECISION_H

#include <cstdint>
#include <unordered_set>

#include "Define.h"

#include "Ai/Dungeon/DungeonClear/Data/Events/DungeonEventTables.h"
#include "Ai/Dungeon/DungeonClear/Overrides/BossRosterRegistry.h"

// PURE kernels for Upper Blackrock Spire's event hooks (BlackrockSpireEvents.cpp).
// The hooks read the world and act; what they decide lives here so the gtests can
// walk every branch — in particular the three states mod-individual-progression
// can leave the Dragonspine Door in (see the events file's header).
namespace DcUbrs
{
    // --- the Dragonspine Door (hook 56) -----------------------------------
    // The hook has already armed the hall (fired AT 2046's script and IP's
    // SetData(2046, 26)) on the step's first tick when this is asked.
    //
    //   stock core           the door spawns open           -> Done at once
    //   IP compiled          SetData opens it in ~3s        -> Wait, then Done
    //   IP SQL, no IP code   closed, and nothing opens it   -> Wait, Click, Done
    //
    // Blocked once even the click has had its time: a visible stall at the door
    // instead of a silent one.
    enum class DoorStep : uint8
    {
        Done,
        Wait,
        Click,
        Blocked,
    };

    inline DoorStep DecideDragonspineDoor(bool doorOpen, uint32 elapsedMs)
    {
        namespace B = DcBlackrockSpire;
        if (doorOpen)
            return DoorStep::Done;
        if (elapsedMs < B::DOOR_SCRIPT_WAIT_MS)
            return DoorStep::Wait;
        if (elapsedMs < B::DOOR_SCRIPT_WAIT_MS + B::DOOR_CLICK_WAIT_MS)
            return DoorStep::Click;
        return DoorStep::Blocked;
    }

    // Which path opened the door, for the "UBRS door opened via ..." line. A door
    // that reads open on the step's first tick was open before the hook did
    // anything; one that opened after the click was the click's.
    inline char const* DoorOpenedVia(uint32 elapsedMs, bool clicked)
    {
        if (clicked)
            return "click";
        return elapsedMs < 1000 ? "already-open" : "ip-script";
    }

    // --- the hall runes (hook 57) -----------------------------------------
    // One tick of the sweep, from what it counted:
    //   litWithPack   lit runes with a living 9817/9818/9819 within
    //                 HALL_RUNE_CLEAR_RADIUS — something the ClearRadius steps
    //                 let slip (a fleer back home, a Summoner add)
    enum class HallStep : uint8
    {
        Done,     // Emberseer In is open: the room is DONE
        Restart,  // rewind onto the ClearRadius steps to kill what is left
        Rearm,    // re-fire AT 2046's script (re-snapshot + restart CHECK)
        Wait,     // CHECK runs every 3s; let it catch up
    };

    //
    // Restart and Rearm are INTENTS: the hook floors each one (HALL_RESTART_FLOOR_MS,
    // HALL_REARM_FLOOR_MS) and waits instead while the floor holds.
    inline HallStep DecideHallSweep(bool emberseerInOpen, uint32 litWithPack, uint32 elapsedMs)
    {
        namespace B = DcBlackrockSpire;
        if (emberseerInOpen)
            return HallStep::Done;
        if (litWithPack > 0)
            return HallStep::Restart;
        // Every rune unlit and the door still shut, or runes lit with nobody
        // left at them: either way CHECK is not going to finish it alone.
        if (elapsedMs >= B::HALL_REARM_AFTER_MS)
            return HallStep::Rearm;
        return HallStep::Wait;
    }

    // --- musters (hooks 58, 60) -------------------------------------------
    // Done once nobody living is outside the room, or once the cap has run out
    // (CapReached: proceed, and say who is still outside).
    enum class MusterStep : uint8
    {
        Done,
        Wait,
        CapReached,
    };

    inline MusterStep DecideMuster(uint32 outside, uint32 elapsedMs, uint32 capMs)
    {
        if (outside == 0)
            return MusterStep::Done;
        return elapsedMs >= capMs ? MusterStep::CapReached : MusterStep::Wait;
    }

    // --- the Blackrock Altar (hook 62) ------------------------------------
    // The altar is a summoning ritual (type 18, one participant): Use() makes the
    // user channel 16532, and 5s later GameObject::Update casts 16533 -> event
    // 4884 -> Emberseer's release — but only if the user is STILL channelling.
    // A bot that moves or casts in those five seconds drops out and the altar
    // resets to READY.
    enum class AltarStep : uint8
    {
        Done,       // his release has started (IN_PROGRESS) or he is dead
        Hold,       // channelling: stand still
        Use,        // altar ready: use it
        Fallback,   // the ritual never took: ProcessEvent(4884) directly
        Wait,       // altar busy (mid-ritual or cooling down)
    };

    inline AltarStep DecideAltar(uint32 bossState, bool channelling, bool altarReady, uint32 elapsedMs)
    {
        namespace B = DcBlackrockSpire;
        if (bossState != B::STATE_NOT_STARTED)
            return AltarStep::Done;
        if (channelling)
            return AltarStep::Hold;
        if (elapsedMs >= B::ALTAR_FALLBACK_MS)
            return AltarStep::Fallback;
        return altarReady ? AltarStep::Use : AltarStep::Wait;
    }

    // --- Emberseer freed (hook 59) ----------------------------------------
    // He is unselectable and immune to players for ~69s after the altar; the
    // roster's Emberseer row must not be handed over before then. NOT_STARTED
    // here (after the altar has set IN_PROGRESS) is an incarcerator's Reset
    // putting the whole encounter back: rewind and run it again.
    enum class FreedStep : uint8
    {
        Done,
        Restart,
        Wait,
    };

    inline FreedStep DecideEmberseerFreed(uint32 bossState, bool alive, bool attackable)
    {
        namespace B = DcBlackrockSpire;
        if (bossState == B::STATE_DONE || !alive)
            return FreedStep::Done;
        if (bossState == B::STATE_NOT_STARTED)
            return FreedStep::Restart;
        return attackable ? FreedStep::Done : FreedStep::Wait;
    }

    // --- the stadium start (hook 61) --------------------------------------
    // Rend's state: IN_PROGRESS ~1s after AT 2026 fires, DONE on his death. FAIL
    // is transient — the instance respawns him and his Reset puts NOT_STARTED
    // back — so FAIL is waited out, and NOT_STARTED (a fresh stadium, or one that
    // has just reset) fires the area trigger.
    enum class StadiumStep : uint8
    {
        Done,
        Fire,
        Wait,
    };

    inline StadiumStep DecideStadiumStart(uint32 rendState)
    {
        namespace B = DcBlackrockSpire;
        if (rendState == B::STATE_IN_PROGRESS || rendState == B::STATE_DONE)
            return StadiumStep::Done;
        return rendState == B::STATE_NOT_STARTED ? StadiumStep::Fire : StadiumStep::Wait;
    }

    // --- Father Flame and Solakar (hooks 67-70) ---------------------------
    // `state` is GetData(DATA_SOLAKAR_FLAMEWREATH). Solakar counts as killed on his
    // kill bit or on state 3: the chest can be looted again after his death, which
    // sets state 1 again.
    inline bool SolakarKilled(uint32 completedMask, uint32 state)
    {
        namespace B = DcBlackrockSpire;
        return (completedMask & (1u << B::BIT_SOLAKAR)) != 0 || state == B::STATE_DONE;
    }

    // Hook 67, at the door: go on to the flame, or leave the objective. A failed
    // event cannot be started again (the script sets 2 last), so it is not tried.
    enum class GateStep : uint8
    {
        Go,
        LeaveQuiet,    // he is dead already
        LeaveFailed,   // state 2: say so
        LeaveNoChest,  // state 0 and no spawned, ready chest in reach: say so
    };

    inline GateStep DecideFlameGate(bool killed, uint32 state, bool chestReady)
    {
        namespace B = DcBlackrockSpire;
        if (killed)
            return GateStep::LeaveQuiet;
        if (state == B::STATE_FAIL)
            return GateStep::LeaveFailed;
        if (state == B::STATE_IN_PROGRESS)
            return GateStep::Go;
        return chestReady ? GateStep::Go : GateStep::LeaveNoChest;
    }

    // Hook 68, at the flame. `outside` counts living members off the flame stand,
    // `anyInCombat` any living member in combat, `atStand` the tank within reach of the chest.
    enum class FlameStartStep : uint8
    {
        Done,            // the event is running (or over)
        Wait,
        Return,          // out of combat but off the stand: walk back so the spell can reach the chest
        Cast,            // everyone is there: open the chest
        CapReached,      // the party never came together: say so, go on
        CapChestClosed,  // everyone was there out of combat but the chest never opened: say so, go on
    };

    // The spell reaches the chest from about 2.2yd on its short side, so the tank
    // must be within the lane's arrive radius of the stand, not just in the muster.
    inline bool AtFlameStand(float x, float y)
    {
        namespace B = DcBlackrockSpire;
        B::LanePoint const& stand = B::FLAME_LANE[B::FLAME_LANE_LAST];
        float const dx = x - stand.x, dy = y - stand.y;
        return dx * dx + dy * dy <= B::FLAME_LANE_ARRIVE * B::FLAME_LANE_ARRIVE;
    }

    inline FlameStartStep DecideFlameStart(uint32 state, uint32 outside, bool anyInCombat, uint32 elapsedMs,
                                           bool atStand)
    {
        namespace B = DcBlackrockSpire;
        if (state != B::STATE_NOT_STARTED)
            return FlameStartStep::Done;
        if (elapsedMs >= B::FLAME_START_CAP_MS)
            return (outside == 0 && !anyInCombat) ? FlameStartStep::CapChestClosed : FlameStartStep::CapReached;
        if (anyInCombat)
            return FlameStartStep::Wait;
        if (!atStand)
            return FlameStartStep::Return;
        return outside > 0 ? FlameStartStep::Wait : FlameStartStep::Cast;
    }

    // Hook 69: hold the tank at the flame while the waves come. `quietMs` is the
    // out-of-combat time on the step.
    enum class SolakarWaitStep : uint8
    {
        Done,
        Failed,       // state 2: say so
        Wait,
        CapReached,   // state 1 for too long: say so, go on
    };

    inline SolakarWaitStep DecideSolakarWait(bool killed, uint32 state, uint32 quietMs)
    {
        namespace B = DcBlackrockSpire;
        if (killed || state == B::STATE_NOT_STARTED)
            return SolakarWaitStep::Done;
        if (state == B::STATE_FAIL)
            return SolakarWaitStep::Failed;
        return quietMs >= B::SOLAKAR_WAIT_CAP_MS ? SolakarWaitStep::CapReached : SolakarWaitStep::Wait;
    }

    // A member counts as at the flame inside the muster radius and z band.
    inline bool InFlameMuster(float x, float y, float z)
    {
        namespace B = DcBlackrockSpire;
        B::LanePoint const& stand = B::FLAME_LANE[B::FLAME_LANE_LAST];
        float const dx = x - stand.x, dy = y - stand.y;
        return dx * dx + dy * dy <= B::FLAME_MUSTER_RADIUS * B::FLAME_MUSTER_RADIUS &&
               z >= stand.z - B::FLAME_MUSTER_ZBAND && z <= stand.z + B::FLAME_MUSTER_ZBAND;
    }

    // A new `dc on` starts the Father Flame event over wherever the tank stands:
    // a persistent event counts as arrived at any distance and would go on at its
    // old step from the entrance.
    inline bool RestartsOnNewRun(uint32 mapId, uint32 eventId)
    {
        namespace B = DcBlackrockSpire;
        return mapId == B::MAP_ID && eventId == B::EVENT_FATHER_FLAME;
    }

    // The roster entry of the Father Flame objective on its map (`dc go` redirects Solakar to it).
    inline bool IsFlameObjective(uint32 mapId, uint32 entry)
    {
        return mapId == DcBlackrockSpire::MAP_ID &&
               entry == BossRosterRegistry::ObjectiveEntry(DcBlackrockSpire::OBJ_FATHER_FLAME);
    }

    // The one line a player gets when an objective latches on the arrive action. Father Flame's
    // hooks say what happened themselves: 68 and 69 speak and return Done (Completed), and 67
    // latches the objective before it speaks, so `firstLatch` is false for anything after it.
    // That leaves Skipped, a lane step or the door timing out before any hook ran: the one
    // case with no line of its own. Every other objective keeps "Reached ...".
    enum class ArrivalLine : uint8
    {
        None,
        Reached,
        FlameNotReached,
    };

    inline ArrivalLine DecideArrivalLine(bool flameObjective, bool skipped, bool firstLatch)
    {
        if (!firstLatch)
            return ArrivalLine::None;
        if (!flameObjective)
            return ArrivalLine::Reached;
        return skipped ? ArrivalLine::FlameNotReached : ArrivalLine::None;
    }

    // `dc on` and `dc go` to the flame both drop the event's old progress, through
    // this one helper. `Progress` is DungeonEventProgress (a template so the rule is
    // testable without the executor's game types). True when it was reset.
    template <typename Progress>
    inline bool ResetFlameProgress(uint32 mapId, Progress& prog)
    {
        if (!RestartsOnNewRun(mapId, prog.eventId))
            return false;
        prog.Reset();
        return true;
    }

    // Hook 67's leave: true only the first time, so its message is sent once even
    // while the cached next target still names the objective for a tick or two.
    inline bool MarkFlameLeft(std::unordered_set<uint32>& cleared)
    {
        return cleared.insert(BossRosterRegistry::ObjectiveEntry(DcBlackrockSpire::OBJ_FATHER_FLAME)).second;
    }

    // Hook 70, the way back: the lane point to hop to. The leg nearest the tank
    // (the one closer to the door on a tie), at its door-side end; the point before
    // it while the tank stands within 2yd of it.
    inline uint32 LaneBackTarget(float x, float y)
    {
        namespace B = DcBlackrockSpire;
        auto const& lane = B::FLAME_LANE;
        float best = 1e30f;
        uint32 leg = 0;
        for (uint32 i = 0; i < B::FLAME_LANE_LAST; ++i)
        {
            float const ax = lane[i].x, ay = lane[i].y;
            float const bx = lane[i + 1].x - ax, by = lane[i + 1].y - ay;
            float const len2 = bx * bx + by * by;
            float t = len2 > 0.0f ? ((x - ax) * bx + (y - ay) * by) / len2 : 0.0f;
            t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
            float const dx = x - (ax + bx * t), dy = y - (ay + by * t);
            float const d2 = dx * dx + dy * dy;
            if (d2 < best)
            {
                best = d2;
                leg = i;
            }
        }
        uint32 target = leg;
        while (target > 0)
        {
            float const dx = x - lane[target].x, dy = y - lane[target].y;
            if (dx * dx + dy * dy >= 2.0f * 2.0f)
                break;
            --target;
        }
        return target;
    }
}

#endif  // _PLAYERBOT_DCUBRSDECISION_H
