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

// RA3Intel.cpp -- what a player knows, what the tech buildings give (RA3Intel.h, R6.9)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3Intel.h"
#include "GameLogic/Object.h"

// ================================================================================================
// RA3RadarBehavior
// ================================================================================================

//-------------------------------------------------------------------------------------------------
RA3RadarBehavior::RA3RadarBehavior( Thing *thing, const ModuleData *moduleData ) : CreateModule( thing, moduleData ),
	m_giving(FALSE)
{
}

//-------------------------------------------------------------------------------------------------
RA3RadarBehavior::~RA3RadarBehavior()
{
}

//-------------------------------------------------------------------------------------------------
void RA3RadarBehavior::onBuildComplete()
{
	if (!shouldDoOnBuildComplete())
		return;
	CreateModule::onBuildComplete();
	Player *owner = getObject()->getControllingPlayer();
	if (owner && !m_giving)
	{
		owner->addRadar(FALSE);
		m_giving = TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3RadarBehavior::onDelete()
{
	Player *owner = getObject()->getControllingPlayer();
	if (owner && m_giving)
		owner->removeRadar(FALSE);
	m_giving = FALSE;
	CreateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3RadarBehavior::onCapture( Player *oldOwner, Player *newOwner )
{
	if (!m_giving)
		return;
	if (oldOwner)
		oldOwner->removeRadar(FALSE);
	if (newOwner)
		newOwner->addRadar(FALSE);
	else
		m_giving = FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3RadarBehavior::crc( Xfer *xfer )
{
	CreateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3RadarBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	CreateModule::xfer( xfer );
	xfer->xferBool( &m_giving );
}

//-------------------------------------------------------------------------------------------------
void RA3RadarBehavior::loadPostProcess()
{
	CreateModule::loadPostProcess();
}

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
void RA3CaptureAndGiveUpgrade::onBuildComplete()
{
	if (!shouldDoOnBuildComplete())
		return;
	CreateModule::onBuildComplete();
	recount(nullptr);
}

//-------------------------------------------------------------------------------------------------
void RA3CaptureAndGiveUpgrade::onDelete()
{
	recount(getObject());
	CreateModule::onDelete();
}

//-------------------------------------------------------------------------------------------------
void RA3CaptureAndGiveUpgrade::onCapture( Player * /*oldOwner*/, Player * /*newOwner*/ )
{
	recount(nullptr);
}

//-------------------------------------------------------------------------------------------------
void RA3CaptureAndGiveUpgrade::onDie( const DamageInfo * /*damageInfo*/ )
{
	recount(getObject());
}

//-------------------------------------------------------------------------------------------------
void RA3CaptureAndGiveUpgrade::recount(const Object *gone) const
{
	const RA3CaptureAndGiveUpgradeModuleData *d = getRA3CaptureAndGiveUpgradeModuleData();
	if (!ThePlayerList || !TheGameLogic || !TheUpgradeCenter || d->m_grants.empty())
		return;
	const ThingTemplate *kind = getObject()->getTemplate();
	const Int players = ThePlayerList->getPlayerCount();
	// the buildings of this kind each player has (built, alive, not the one that is going)
	std::vector<Int> own(players, 0);
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o == gone || o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || !o->getTemplate()->isEquivalentTo(kind))
			continue;
		const Player *p = o->getControllingPlayer();
		if (p && p->getPlayerIndex() >= 0 && p->getPlayerIndex() < players)
			++own[p->getPlayerIndex()];
	}
	for (Int i = 0; i < players; ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!p || !p->isPlayableSide())
			continue;
		Int total = own[i];
		if (d->m_allies)
			for (Int j = 0; j < players; ++j)
			{
				const Player *q = ThePlayerList->getNthPlayer(j);
				if (j != i && q && q->isPlayableSide() && p->getRelationship(q->getDefaultTeam()) == ALLIES &&
				    q->getRelationship(p->getDefaultTeam()) == ALLIES)
					total += own[j];
			}
		for (const RA3CaptureAndGiveUpgradeModuleData::Grant &g : d->m_grants)
		{
			const UpgradeTemplate *up = TheUpgradeCenter->findUpgrade(g.upgrade);
			if (!up || up->getUpgradeType() != UPGRADE_TYPE_PLAYER)
				continue;
			const Bool want = total >= g.count;
			const Bool has = p->hasUpgradeComplete(up);
			if (want && !has)
				p->addUpgrade(up, UPGRADE_STATUS_COMPLETE);
			else if (!want && has)
				p->removeUpgrade(up);
		}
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
void RA3CaptureAndGiveUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	CreateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3CaptureAndGiveUpgrade::loadPostProcess()
{
	CreateModule::loadPostProcess();
}
