/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "PreRTS.h"

#include "GameLogic/Module/RA3CaptureAndGiveUpgrade.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3UpgradeTemplate.h"

// ================================================================================================
// RA3CaptureAndGiveUpgrade (R6.9 (4))
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3CaptureAndGiveUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CreateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Unification", RA3CaptureAndGiveUpgradeModuleData::parseUnification, nullptr, offsetof(RA3CaptureAndGiveUpgradeModuleData, m_allies) },
		{ "UpgradeMap", RA3CaptureAndGiveUpgradeModuleData::parseGrant, nullptr, offsetof(RA3CaptureAndGiveUpgradeModuleData, m_grants) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
/** "SAME_PLAYER" | "ALLIED_PLAYERS" */
void RA3CaptureAndGiveUpgradeModuleData::parseUnification(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	const char *t = ini->getNextToken();
	*static_cast<Bool *>(store) = t && stricmp(t, "ALLIED_PLAYERS") == 0;
}

//-------------------------------------------------------------------------------------------------
/** "<how many> <Upgrade>" */
void RA3CaptureAndGiveUpgradeModuleData::parseGrant(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	Grant g;
	g.count = INI::scanInt(ini->getNextToken());
	g.upgrade = ini->getNextToken();
	static_cast<std::vector<Grant> *>(store)->push_back(g);
}

//-------------------------------------------------------------------------------------------------
RA3CaptureAndGiveUpgrade::RA3CaptureAndGiveUpgrade( Thing *thing, const ModuleData *moduleData ) : CreateModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3CaptureAndGiveUpgrade::~RA3CaptureAndGiveUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
/// Red Alert 3's own steps (72ED70, 7B2080, 74B9D0). CSE_RA3_UNIFY_STEPS_OLD=1, Command & Conquer 3 and Kane's Wrath:
/// RA3CaptureAndGiveUpgradeOld.inl
static Bool ownStepsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_UNIFY_STEPS_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/// (the module of 1.12 has no create and no die interface: C2EB20. It looks at its going and at its taking only)
void RA3CaptureAndGiveUpgrade::onBuildComplete()
{
	if (!shouldDoOnBuildComplete())
		return;
	CreateModule::onBuildComplete();
	if (!ownStepsOn())
		recount(nullptr);
}

void RA3CaptureAndGiveUpgrade::onDie( const DamageInfo * )
{
	if (!ownStepsOn())
		recount(getObject());
}

//-------------------------------------------------------------------------------------------------
/// (72ED70, E1)
void RA3CaptureAndGiveUpgrade::onDelete()
{
	if (ownStepsOn())
		unify(getObject()->getControllingPlayer(), getObject());
	else
		recount(getObject());
	CreateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
/// (7B2080, E1) for the one who had it, then for the one who has it
void RA3CaptureAndGiveUpgrade::onCapture( Player *oldOwner, Player *newOwner )
{
	if (!ownStepsOn())
	{
		recount(nullptr);
		return;
	}
	unify(oldOwner, nullptr);
	unify(newOwner, nullptr);
}

//-------------------------------------------------------------------------------------------------
/** (74B9D0: 72ED90, then 6E2080 or 6E20F0, E1) how many living ones of its kind the player has, SAME_PLAYER, or he and his allies,
	* ALLIED_PLAYERS; each UpgradeMap in turn: enough of them, and he gets its upgrade if he has not got it; too few, and he loses it.
	* ALLIED_PLAYERS: his allies likewise, by the same number */
void RA3CaptureAndGiveUpgrade::unify(Player *player, const Object *gone) const
{
	if (player == nullptr || TheRA3UpgradeCenter == nullptr)
		return;
	const RA3CaptureAndGiveUpgradeModuleData *d = getRA3CaptureAndGiveUpgradeModuleData();
	const auto withHim = [=](const Player *other) { return other == player || (d->m_allies && other != nullptr && player->getRelationship(other->getDefaultTeam()) == ALLIES); };
	Int amount = 0;
	for (const Object *o = TheGameLogic->getFirstObject(); o != nullptr; o = o->getNextObject())
		if (o != gone && !o->isEffectivelyDead() && o->getTemplate()->isEquivalentTo(getObject()->getTemplate()) && withHim(o->getControllingPlayer()))
			++amount;
	const auto settle = [=](RA3Player *his)
	{
		for (const RA3CaptureAndGiveUpgradeModuleData::Grant &map : d->m_grants)
		{
			const RA3UpgradeTemplate *upgrade = TheRA3UpgradeCenter->findUpgrade(map.upgrade);
			if (upgrade == nullptr || his->hasRA3UpgradeComplete(upgrade) == (amount >= map.count))
				continue;
			if (amount >= map.count)
				his->addRA3Upgrade(upgrade, RA3_UPGRADE_STATUS_COMPLETE);
			else
				his->removeRA3Upgrade(upgrade);
		}
	};
	settle(RA3Player::of(player));
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *other = ThePlayerList->getNthPlayer(i);
		if (other != player && withHim(other))
			settle(RA3Player::of(other));
	}
}

//-------------------------------------------------------------------------------------------------
void RA3CaptureAndGiveUpgrade::crc( Xfer *xfer )
{
	CreateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
/// (6D5880, E1) its version, and its base's: what it counted is counted anew each time
void RA3CaptureAndGiveUpgrade::xfer( Xfer *xfer )
{
	XferVersion one = 1;
	xfer->xferVersion( &one, one );
	CreateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3CaptureAndGiveUpgrade::loadPostProcess()
{
	CreateModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
// CSE_RA3_UNIFY_STEPS_OLD=1, Command & Conquer 3 and Kane's Wrath
#include "RA3CaptureAndGiveUpgradeOld.inl"
