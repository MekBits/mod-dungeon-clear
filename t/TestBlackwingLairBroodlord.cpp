/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license, you may redistribute it
 * and/or modify it under version 3 of the License, or (at your option), any later version.
 */

#include "gtest/gtest.h"

#include <array>
#include <cmath>

#include "Ai/Dungeon/DungeonClear/Data/ScriptedPullRegistry.h"

// The pull of the first Death Talon pack before Broodlord (Blackwing Lair, 469).

namespace
{
    struct Spawn
    {
        float x, y, z;
    };

    // creature guids 84519, 84523-84526, 84530 and 84520-84522, 84527-84529.
    std::array<Spawn, 6> constexpr PACK = {{{-7525.7f, -925.2f, 427.9f}, {-7527.4f, -911.4f, 427.9f},
                                            {-7534.2f, -926.7f, 428.0f}, {-7540.0f, -921.6f, 428.0f},
                                            {-7524.0f, -917.9f, 427.9f}, {-7539.6f, -914.1f, 428.0f}}};
    std::array<Spawn, 6> constexpr OTHER = {{{-7590.3f, -930.1f, 428.3f}, {-7580.7f, -945.1f, 428.2f},
                                             {-7583.5f, -924.0f, 428.3f}, {-7573.8f, -927.0f, 428.3f},
                                             {-7590.2f, -939.6f, 428.2f}, {-7568.9f, -935.0f, 428.2f}}};

    float Dist(float x, float y, Spawn const& s) { return std::hypot(s.x - x, s.y - y); }
}

TEST(DungeonClearBwlBroodlordTest, TheRowHoldsOnePackAndKeepsItsDistance)
{
    ScriptedPullStage const* row = ScriptedPullRegistry::Find(469, 9);
    ASSERT_NE(row, nullptr);

    bool inOpenerRange = false;
    for (Spawn const& s : PACK)
    {
        EXPECT_TRUE(ScriptedPullRegistry::InPack(*row, s.x, s.y, s.z));
        EXPECT_GT(Dist(row->campX, row->campY, s), 60.0f);
        inOpenerRange = inOpenerRange || Dist(row->standX, row->standY, s) <= 30.0f;
    }
    EXPECT_TRUE(inOpenerRange);

    for (Spawn const& s : OTHER)
    {
        EXPECT_FALSE(ScriptedPullRegistry::InPack(*row, s.x, s.y, s.z));
        EXPECT_GT(Dist(row->campX, row->campY, s), 60.0f);
    }

    EXPECT_TRUE(ScriptedPullRegistry::InArmRange(*row, row->campX, row->campY, row->campZ));
    EXPECT_TRUE(ScriptedPullRegistry::InArmRange(*row, row->standX, row->standY, row->standZ));
}
