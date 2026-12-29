#include "DcRunnerPets.h"

#include "Ai/Dungeon/DungeonClear/DcValueKeys.h"
#include "Ai/Dungeon/DungeonClear/Util/DcBossStandDown.h"
#include "Ai/Dungeon/DungeonClear/Util/DcTargeting.h"
#include "EncounterHelpers.h"
#include "Playerbots.h"

bool DungeonClearPetChasesRunnerTrigger::IsActive()
{
    if (!AI_VALUE(Player*, DcKey::PartyTank) || DcBossStandDown::IsActive(bot))
        return false;
    for (Unit* const pet : bot->m_Controlled)
        if (DcTargeting::IsRunningAway(pet->GetVictim()))
            return true;
    return false;
}

bool DungeonClearCallBackPetsAction::Execute(Event /*event*/)
{
    // A recalled pet takes no new target until it is back.
    EncounterHelpers::CallBackPets(bot);
    return true;
}
