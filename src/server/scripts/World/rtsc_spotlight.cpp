/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "AllCreatureScript.h"
#include "Creature.h"
#include "GameTime.h"
#include "Group.h"
#include "Player.h"
#include "TemporarySummon.h"
#include <unordered_map>

enum RtscSpotlight
{
    NPC_RTSC_SPOTLIGHT = 15631
};

namespace
{
// Playerbots summons one Spotlight per bot that stores an RTSC point. Keep the first of a burst.
constexpr Milliseconds RTSC_SPOTLIGHT_BURST = Milliseconds(2000);

std::unordered_map<ObjectGuid, Milliseconds> rtscSpotlightBurst;
}

class RtscSpotlightScript : public AllCreatureScript
{
public:
    RtscSpotlightScript() : AllCreatureScript("RtscSpotlightScript")
    {
    }

    void OnCreatureAddWorld(Creature* creature) override
    {
        if (creature->GetEntry() != NPC_RTSC_SPOTLIGHT)
            return;

        TempSummon* summon = creature->ToTempSummon();
        if (!summon)
            return;

        Unit* owner = summon->GetSummonerUnit();
        if (!owner || !owner->IsPlayer())
            return;

        Player* bot = owner->ToPlayer();
        ObjectGuid key = bot->GetGUID();
        if (Group* group = bot->GetGroup())
            key = group->GetGUID();

        Milliseconds now = GameTime::GetGameTimeMS();
        for (auto it = rtscSpotlightBurst.begin(); it != rtscSpotlightBurst.end();)
        {
            if (now - it->second > RTSC_SPOTLIGHT_BURST)
                it = rtscSpotlightBurst.erase(it);
            else
                ++it;
        }

        auto itr = rtscSpotlightBurst.find(key);
        if (itr != rtscSpotlightBurst.end())
        {
            creature->DespawnOrUnsummon(Milliseconds(1));
            return;
        }

        rtscSpotlightBurst[key] = now;
    }
};

void AddSC_rtsc_spotlight()
{
    new RtscSpotlightScript();
}
