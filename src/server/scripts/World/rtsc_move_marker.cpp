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

#include "Group.h"
#include "Player.h"
#include "PlayerScript.h"
#include "SharedDefines.h"
#include "Util.h"

enum RtscMoveMarker
{
    // SpellVisualKit played by playerbots on "rtsc select": a downward arrow over the head.
    SPELL_VISUAL_RTSC_SELECTED = 5036,
    SPELL_DK_FROST_PRESENCE_TANK = 48263
};

enum RtscGoRole
{
    RTSC_GO_ROLE_ALL,
    RTSC_GO_ROLE_TANK,
    RTSC_GO_ROLE_DPS,
    RTSC_GO_ROLE_HEAL,
    RTSC_GO_ROLE_MELEE,
    RTSC_GO_ROLE_RANGED
};

namespace
{
void TrimEdgeSpaces(std::string& text)
{
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t'))
        text.erase(text.begin());

    while (!text.empty() && (text.back() == ' ' || text.back() == '\t'))
        text.pop_back();
}

bool TryParseRtscGo(std::string const& message, RtscGoRole& role)
{
    std::string text = message;
    TrimEdgeSpaces(text);
    if (text.empty())
        return false;

    role = RTSC_GO_ROLE_ALL;
    if (text.front() == '@')
    {
        size_t space = text.find(' ');
        if (space == std::string::npos || space == 1)
            return false;

        std::string token = text.substr(1, space - 1);
        text = text.substr(space + 1);
        TrimEdgeSpaces(text);

        if (StringEqualI(token, "tank"))
            role = RTSC_GO_ROLE_TANK;
        else if (StringEqualI(token, "dps"))
            role = RTSC_GO_ROLE_DPS;
        else if (StringEqualI(token, "heal") || StringEqualI(token, "healer"))
            role = RTSC_GO_ROLE_HEAL;
        else if (StringEqualI(token, "melee"))
            role = RTSC_GO_ROLE_MELEE;
        else if (StringEqualI(token, "ranged"))
            role = RTSC_GO_ROLE_RANGED;
        else
            return false;
    }

    if (!StringStartsWithI(text, "rtsc go"))
        return false;

    if (text.size() > 7 && text[7] != ' ')
        return false;

    return true;
}

bool IsRtscRanged(Player* player)
{
    switch (player->getClass())
    {
        case CLASS_WARRIOR:
        case CLASS_ROGUE:
        case CLASS_DEATH_KNIGHT:
            return false;
        case CLASS_MAGE:
        case CLASS_WARLOCK:
        case CLASS_HUNTER:
        case CLASS_PRIEST:
            return true;
        case CLASS_DRUID:
            return player->GetSpec() != TALENT_TREE_DRUID_FERAL_COMBAT;
        case CLASS_PALADIN:
            return player->GetSpec() == TALENT_TREE_PALADIN_HOLY;
        case CLASS_SHAMAN:
            return player->GetSpec() != TALENT_TREE_SHAMAN_ENHANCEMENT;
        default:
            return false;
    }
}

bool IsRtscTank(Player* player)
{
    if (player->HasTankSpec())
        return true;

    return player->getClass() == CLASS_DEATH_KNIGHT && player->HasAura(SPELL_DK_FROST_PRESENCE_TANK);
}

bool MatchesRtscGoRole(Player* player, RtscGoRole role)
{
    switch (role)
    {
        case RTSC_GO_ROLE_ALL:
            return true;
        case RTSC_GO_ROLE_TANK:
            return IsRtscTank(player);
        case RTSC_GO_ROLE_HEAL:
            return player->HasHealSpec();
        case RTSC_GO_ROLE_DPS:
            return !IsRtscTank(player) && !player->HasHealSpec();
        case RTSC_GO_ROLE_MELEE:
            return !IsRtscRanged(player);
        case RTSC_GO_ROLE_RANGED:
            return IsRtscRanged(player);
        default:
            return false;
    }
}

bool HearsGroupLine(Group* group, Player* sender, Player* member, uint32 type)
{
    if (type != CHAT_MSG_PARTY && type != CHAT_MSG_PARTY_LEADER)
        return true;

    return group->GetMemberGroup(sender->GetGUID()) == group->GetMemberGroup(member->GetGUID());
}

void MarkRtscGoRecipients(Player* sender, uint32 type, std::string const& message, Group* group)
{
    RtscGoRole role;
    if (!sender || !group || !TryParseRtscGo(message, role))
        return;

    for (GroupReference* itr = group->GetFirstMember(); itr != nullptr; itr = itr->next())
    {
        Player* member = itr->GetSource();
        if (!member || member == sender || !member->IsInWorld() || !member->IsAlive())
            continue;

        if (!HearsGroupLine(group, sender, member, type))
            continue;

        if (!MatchesRtscGoRole(member, role))
            continue;

        member->SendPlaySpellVisual(SPELL_VISUAL_RTSC_SELECTED);
    }
}
}

class RtscMoveMarkerScript : public PlayerScript
{
public:
    RtscMoveMarkerScript() : PlayerScript("RtscMoveMarkerScript",
        {
            PLAYERHOOK_CAN_PLAYER_USE_GROUP_CHAT,
            PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT
        })
    {
    }

    bool OnPlayerCanUseChat(Player* player, uint32 type, uint32 /*language*/, std::string& msg, Group* group) override
    {
        MarkRtscGoRecipients(player, type, msg, group);
        return true;
    }

    bool OnPlayerCanUseChat(Player* player, uint32 /*type*/, uint32 /*language*/, std::string& msg,
        Player* receiver) override
    {
        RtscGoRole role;
        if (!receiver || receiver == player || !receiver->IsInWorld() || !receiver->IsAlive())
            return true;

        if (!TryParseRtscGo(msg, role) || !MatchesRtscGoRole(receiver, role))
            return true;

        receiver->SendPlaySpellVisual(SPELL_VISUAL_RTSC_SELECTED);
        return true;
    }
};

void AddSC_rtsc_move_marker()
{
    new RtscMoveMarkerScript();
}
