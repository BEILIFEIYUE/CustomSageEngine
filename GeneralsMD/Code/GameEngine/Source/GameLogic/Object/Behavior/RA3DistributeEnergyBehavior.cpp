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

#include "GameLogic/Module/RA3DistributeEnergyBehavior.h"
#include "Common/Energy.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include <algorithm>
#include <cmath>
#include "WWMath/DetMath.h"

// =================================================================================================
// 10. RA3DistributeEnergyBehavior (DistributeEnergyToAlliesBehavior, RAU 0x007C18C0 / 0x006E39B0)
// =================================================================================================
void RA3DistributeEnergyBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	CreateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "ComradePercentage", INI::parsePercentToReal, nullptr, offsetof(RA3DistributeEnergyBehaviorModuleData, m_comradePercentage) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3DistributeEnergyBehavior::RA3DistributeEnergyBehavior(Thing *thing, const ModuleData *moduleData)
	: CreateModule(thing, moduleData)
{
}

RA3DistributeEnergyBehavior::~RA3DistributeEnergyBehavior() {}

void RA3DistributeEnergyBehavior::revokeAll()
{
	if (!ThePlayerList)
		return;
	for (const auto &kv : m_granted)
	{
		if (Player *ally = ThePlayerList->getNthPlayer(kv.first))
			if (Energy *en = ally->getEnergy())
				en->adjustPower(kv.second, FALSE);
	}
	m_granted.clear();
}

void RA3DistributeEnergyBehavior::grantToAlliesOf(Player *owner)
{
	revokeAll();
	if (!owner || !ThePlayerList || owner == ThePlayerList->getNeutralPlayer())
		return;
	const char *infOld = GGC_LOGIC_ENV("GGC_RA3_INFILTRATE_HELPER_OLD");
	const Bool ra3Inf = TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(infOld != nullptr && infOld[0] == '1');
	const Int baseProd = getObject()->getTemplate()->getEnergyProduction();
	const Int bonus = ra3Inf
		? (Int)((Real)baseProd * getRA3DistributeEnergyBehaviorModuleData()->m_comradePercentage)
		: (Int)floorf((Real)baseProd * getRA3DistributeEnergyBehaviorModuleData()->m_comradePercentage + 0.5f);
	if (bonus <= 0)
		return;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!p || p == owner || p == ThePlayerList->getNeutralPlayer())
			continue;
		const Bool isAlly = owner->getRelationship(p->getDefaultTeam()) == ALLIES &&
			(!ra3Inf || p->getRelationship(owner->getDefaultTeam()) == ALLIES);
		if (isAlly)
		{
			if (Energy *en = p->getEnergy())
			{
				en->adjustPower(bonus, TRUE);
				m_granted.emplace_back(i, bonus);
			}
		}
	}
}

void RA3DistributeEnergyBehavior::onBuildComplete()
{
	if (!shouldDoOnBuildComplete())
		return;
	CreateModule::onBuildComplete();
	grantToAlliesOf(getObject()->getControllingPlayer());
}

void RA3DistributeEnergyBehavior::onCapture(Player *, Player *newOwner)
{
	grantToAlliesOf(newOwner);
}

void RA3DistributeEnergyBehavior::onDelete()
{
	revokeAll();
	CreateModule::onDelete();
}

void RA3DistributeEnergyBehavior::crc(Xfer *xfer) { CreateModule::crc(xfer); }
void RA3DistributeEnergyBehavior::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	CreateModule::xfer(xfer);
	UnsignedShort count = (UnsignedShort)m_granted.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_granted.resize(count);
	for (UnsignedShort i = 0; i < count; ++i)
	{
		xfer->xferInt(&m_granted[i].first);
		xfer->xferInt(&m_granted[i].second);
	}
}
void RA3DistributeEnergyBehavior::loadPostProcess() { CreateModule::loadPostProcess(); }

