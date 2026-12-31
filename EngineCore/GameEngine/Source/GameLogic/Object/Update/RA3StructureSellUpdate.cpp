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

#include "GameClient/RA3InGameUI.h"
#include "GameLogic/Module/CC3KWBodyFilterExtensions.h"
#include "GameLogic/Module/RA3StructureSellUpdate.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameClient/InGameUI.h"
#include "Common/LogicSwitch.h"
#include "Common/AudioEventRTS.h"
#include "Common/BuildAssistant.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3OriginalReplay.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/SageEnums.h"	// (rules 4, E134: KindOf ACTIVATE_AFTER_UNPACK in the current game's table)
#include "Common/Xfer.h"
#include "Common/SageGame.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3Eva.h"
#include "GameClient/RA3VisualSettings6.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/QueueProductionExitUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpawnBehavior.h"	// (the miner package 2, MR-12 / MR-12b: ra3WakeOnUnpack)
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include <cmath>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include "WWMath/DetMath.h"	// CustomSageEngine (M1): the logic's transcendental functions
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

// --- RA3StructureSellUpdate ----------------------------------------------------------------------

void RA3StructureSellUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SellTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3StructureSellUpdateModuleData, m_sellTime) },
		{ "SellTimeR4", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3StructureSellUpdateModuleData, m_sellTimeR4) },	// (S-A3)
		{ "ActiveCondition", INI::parseAsciiString, nullptr, offsetof(RA3StructureSellUpdateModuleData, m_activeCondition) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3StructureSellUpdate::RA3StructureSellUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	m_doneFrame = 0;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3StructureSellUpdate::~RA3StructureSellUpdate()
{
}

RA3StructureSellUpdate *RA3StructureSellUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3StructureSellUpdate");
	return obj ? static_cast<RA3StructureSellUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

/// CustomSageEngine (Red Alert 3, rules 4; XSD fixes package 1, M-08): a sale gives back the data's RefundValue when it has one
/// (ThingTemplate::getRA3RefundValue: the refineries 500 / 300 / 550, the Soviet bunker 250), under rules 4 only
/// (RA3Pathfinder::ra3Rules4Game, Red Alert 3 mode); CSE_RA3_REFUND_OLD=1: the SellPercentage of its cost, as before. The
/// value itself, less what it has lost of its health (544D10, E2)
static Bool ra3RefundValueNew()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_REFUND_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// CustomSageEngine (rules 4, G2-6 / R41B-19; IDA round 41 B 1.7, E2: 544D10's machine code: the base its RefundValue, else int(the cost
/// kept at its making x SellPercentage), times the body's vt+0x40 (6D5BC0: health / max health; 1.0 with no body), truncated;
/// 54E400 pays it as the order is carried out, 84CA30 -> 8493A0, E1; t23c, E3: a whole battle lab (3000) sold at f8001, +1500
/// at f8003) the sale's money at the order, by its health, and none at its end (update). The cost kept at its making
/// (+1072) is RA3ObjectExtension::purchasePrice, set wherever the original sets it. Red Alert 3 under rules 4 unless CSE_RA3_REFUND_HEALTH_OLD=1
/// (the whole of it at the end, as before)
static Bool ra3RefundHealthOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_REFUND_HEALTH_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// Red Alert 3's own steps (7BC6E0, 6D9D30, 544D10). CSE_RA3_SELL_STEPS_OLD=1, one of the older switches, Command & Conquer 3 and Kane's
/// Wrath: RA3StructureSellUpdateOld.inl
static Bool ownStepsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SELL_STEPS_OLD"), *rubble = CSE_LOGIC_ENV("CSE_RA3_SOLDRUBBLE");
	return Sage::isRedAlert3Family() && ra3RefundHealthOn() && ra3RefundValueNew() && !(old != nullptr && old[0] == '1') && !(rubble != nullptr && rubble[0] == '1');
}

Bool RA3StructureSellUpdate::diesAtOrder()
{
	return ownStepsOn();
}

/// 544D10 (E2): its RefundValue, or SellPercentage of the price it was made for; as much of it as it has of its health (6D5BC0: none, when
/// it can have none); whole dollars both times
static UnsignedInt saleMoney(const Object *obj, const Player *owner)
{
	UnsignedInt money = RA3ObjectResourceInfo::of(obj->getTemplate()).getRefundValue();
	if (money == 0)
	{
		const Real price = RA3ObjectExtension::purchasePriceOn() ? RA3ObjectExtension::purchasePrice(obj) : (Real)obj->getTemplate()->calcCostToBuild(owner);
		money = REAL_TO_UNSIGNEDINT(price * SageUnitAISettings::get().m_sellPercentage);
	}
	const BodyModuleInterface *body = obj->getBodyModule();
	if (body == nullptr)
		return money;
	const Real whole = body->getMaxHealth();
	return whole > 0.0f ? REAL_TO_UNSIGNEDINT((Real)money * (body->getHealth() / whole)) : 0;
}

UnsignedInt RA3StructureSellUpdate::refundOf(const Object *obj)
{
	return obj != nullptr ? saleMoney(obj, obj->getControllingPlayer()) : 0;
}

//-------------------------------------------------------------------------------------------------
/// 7BC6E0 (E1), asked by the sale's order 54E400: its look (ActiveCondition) is on, it dies at once (7AC220 -> 79ECB0: only the death, SUICIDED,
/// its health is not touched; so the one who lived in it comes out now), and SellTime from now it is gone. Then the order's own: the money
/// (84CA30) and the announcer
Bool RA3StructureSellUpdate::begin()
{
	if (!ownStepsOn())
		return beginOld();
	if (m_doneFrame != 0)
		return FALSE;
	const RA3StructureSellUpdateModuleData *d = getRA3StructureSellUpdateModuleData();
	Object *obj = getObject();
	CC3KWBodyFilterExtensions::onCaptureTargetInvalidated(obj);
	Player *owner = obj->getControllingPlayer();
	if (RA3ConstructionQueue *yard = RA3ConstructionQueue::of(obj))		// (6DA6A0)
		yard->cancelAll();

	const Int look = d->m_activeCondition.isNotEmpty() ? ModelConditionFlags::getSingleBitFromName(d->m_activeCondition.str()) : -1;
	if (look >= 0)
		obj->setModelConditionState((ModelConditionFlagType)look);
	DamageInfo end;
	end.in.m_damageType = DAMAGE_UNRESISTABLE;
	end.in.m_deathType = DEATH_SUICIDED;
	end.in.m_sourceID = INVALID_ID;
	obj->onDie(&end);
	const UnsignedInt now = TheGameLogic->getFrame(), wait = std::max(RA3StructureUnpackUpdate::truncTime(d->m_sellTime, d->m_sellTimeR4), 1u);
	m_doneFrame = now + wait;
	setWakeFrame(obj, UPDATE_SLEEP(wait));

	const UnsignedInt money = owner != nullptr ? saleMoney(obj, owner) : 0;
	if (owner != nullptr)
		owner->getMoney()->deposit(money, TRUE, FALSE);
	if (money > 0)
		RA3InGameUI::addCashFloatingText(obj, (Int)money, owner, RA3InGameUI::CASH_AT_TOP);		// (86A7F0)
	if (TheEva != nullptr)
		RA3Eva::get()->playRA3Of(obj->getTemplate(), "soldOwner", owner);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// 6D9D30 (E1): SellTime is over, it is gone
UpdateSleepTime RA3StructureSellUpdate::update()
{
	if (!ownStepsOn())
		return updateOld();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_doneFrame > now)
		return UPDATE_SLEEP(m_doneFrame - now);
	if (m_doneFrame != 0)
		TheGameLogic->destroyObject(getObject());
	return UPDATE_SLEEP_FOREVER;
}

void RA3StructureSellUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferUnsignedInt( &m_doneFrame );
}

//-------------------------------------------------------------------------------------------------
/** (6E0380, E1: its version and its base's; the original's timer is saved with the base) Version Info:
	* 1: when it is gone */
void RA3StructureSellUpdate::xfer( Xfer *xfer )
{
	XferVersion one = 1;
	xfer->xferVersion( &one, one );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_doneFrame );
}

void RA3StructureSellUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
// CSE_RA3_SELL_STEPS_OLD=1, Command & Conquer 3 and Kane's Wrath
#include "RA3StructureSellUpdateOld.inl"
