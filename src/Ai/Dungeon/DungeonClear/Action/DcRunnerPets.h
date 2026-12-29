#pragma once

#include "Action.h"
#include "Trigger.h"

// A pet chases its victim on the core's PetAI, so the bars on the bots' own movement never reach it.
class DungeonClearPetChasesRunnerTrigger : public Trigger
{
public:
    DungeonClearPetChasesRunnerTrigger(PlayerbotAI* botAI) : Trigger(botAI, "dungeon clear pet chases runner", 1) {}
    bool IsActive() override;
};

class DungeonClearCallBackPetsAction : public Action
{
public:
    DungeonClearCallBackPetsAction(PlayerbotAI* botAI) : Action(botAI, "dungeon clear call back pets") {}
    bool Execute(Event event) override;
};
