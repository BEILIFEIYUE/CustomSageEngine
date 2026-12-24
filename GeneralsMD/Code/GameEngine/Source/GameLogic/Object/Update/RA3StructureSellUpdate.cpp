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
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions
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

static Bool ra3RefundHealthPay( Object *obj );	// (rules 4, G2-6) below
Bool RA3StructureSellUpdate::begin()
{
	if (m_doneFrame != 0)
		return FALSE;
	const RA3StructureSellUpdateModuleData *d = getRA3StructureSellUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt sellTime = RA3StructureUnpackUpdate::truncTime(d->m_sellTime, d->m_sellTimeR4);	// (S-A3)
	m_doneFrame = TheGameLogic->getFrame() + (sellTime > 0 ? sellTime : 1);
	// (R6.9 (3)) the announcer: sold (its EvaEventArray)
	if (TheEva)
		RA3Eva::get()->playRA3Of(getObject()->getTemplate(), "soldOwner", getObject()->getControllingPlayer());
	const Int bit = d->m_activeCondition.isEmpty() ? -1 : ModelConditionFlags::getSingleBitFromName(d->m_activeCondition.str());
	if (bit >= 0)
		obj->setModelConditionState((ModelConditionFlagType)bit);
	// (what a yard was building: its money back now; a repair stops)
	if (RA3ConstructionQueue *cq = RA3ConstructionQueue::of(obj))
		cq->cancelAll();
	// OpenCNC (rules 4, G2-6) the money now, by its health (ra3RefundHealthPay; GGC_RA3_REFUND_HEALTH_OLD=1: at the end, as before)
	ra3RefundHealthPay(obj);
	setWakeFrame(obj, UPDATE_SLEEP(m_doneFrame - TheGameLogic->getFrame()));
	return TRUE;
}

/// OpenCNC (Red Alert 3, rules 4; XSD fixes package 1, M-08): a sale gives back the data's RefundValue when it has one
/// (ThingTemplate::getRA3RefundValue: the refineries 500 / 300 / 550, the Soviet bunker 250), under rules 4 only
/// (RA3Pathfinder::ra3Rules4Game, Red Alert 3 mode); GGC_RA3_REFUND_OLD=1: the SellPercentage of its cost, as before. First
/// version: the value as it is (IDA R34-12: whether the original scales it)
static Bool ra3RefundValueNew()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_REFUND_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, G2-6 / R41B-19; IDA round 41 B 1.7, E2: 544D10's machine code: the base its RefundValue, else int(the cost
/// kept at its making x SellPercentage), times the body's vt+0x40 (6D5BC0: health / max health; 1.0 with no body), truncated;
/// 54E400 pays it as the order is carried out, 84CA30 -> 8493A0, E1; t23c, E3: a whole battle lab (3000) sold at f8001, +1500
/// at f8003) the sale's money at the order, by its health, and none at its end (update). STAND-IN: the cost kept at its making
/// is not kept: the template's cost for the player now (as update's). Red Alert 3 under rules 4 unless GGC_RA3_REFUND_HEALTH_OLD=1
/// (the whole of it at the end, as before)
static Bool ra3RefundHealthOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_REFUND_HEALTH_OLD");
	return !(old != nullptr && old[0] == '1');
}

static Bool ra3RefundHealthPay( Object *obj )
{
	if (!ra3RefundHealthOn())
		return FALSE;
	Player *player = obj->getControllingPlayer();
	if (player == nullptr)
		return TRUE;
	// the base as update's: its refund value, else the SellPercentage of its cost; the data's RefundValue under rules 4 (M-08)
	const Real recordedCost = RA3ObjectExtension::purchasePriceOn() ? RA3ObjectExtension::purchasePrice(obj) : (Real)obj->getTemplate()->calcCostToBuild(player);
	UnsignedInt base = obj->getTemplate()->getRefundValue() != 0 ? obj->getTemplate()->getRefundValue() :
	                 REAL_TO_UNSIGNEDINT(recordedCost * SageUnitAISettings::get().m_sellPercentage);
	if (RA3ObjectResourceInfo::of(obj->getTemplate()).getRefundValue() != 0 && ra3RefundValueNew())
		base = RA3ObjectResourceInfo::of(obj->getTemplate()).getRefundValue();
	Real share = 1.0f;
	if (const BodyModuleInterface *body = obj->getBodyModule())
		if (body->getMaxHealth() > 0.0f)
			share = body->getHealth() / body->getMaxHealth();
	const UnsignedInt refund = REAL_TO_UNSIGNEDINT((Real)base * share);
	player->getMoney()->deposit(refund, TRUE, FALSE);
	// OpenCNC (Soviet Playtest-20 S20b: retail 0x0054E400 -> 0x007524C0 -> 0x0086A630 "+$%d" floating callout on structure sell)
	if (refund > 0 && TheInGameUI)
		RA3InGameUI::addCashFloatingText(obj, (Int)refund, player);
	return TRUE;
}

UpdateSleepTime RA3StructureSellUpdate::update()
{
	if (m_doneFrame == 0)
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_doneFrame)
		return UPDATE_SLEEP(m_doneFrame - now);
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	// (as BuildAssistant gives back a sold building's money: its refund value, else the SellPercentage of its cost)
	// (rules 4, G2-6) not when it was paid at the order (begin: ra3RefundHealthPay)
	if (Player *player = ra3RefundHealthOn() ? nullptr : obj->getControllingPlayer())
	{
		const Real recordedCost = RA3ObjectExtension::purchasePriceOn() ? RA3ObjectExtension::purchasePrice(obj) : (Real)obj->getTemplate()->calcCostToBuild(player);
		UnsignedInt refund = obj->getTemplate()->getRefundValue() != 0 ? obj->getTemplate()->getRefundValue() :
		                     REAL_TO_UNSIGNEDINT(recordedCost * SageUnitAISettings::get().m_sellPercentage);
		// (XSD fixes package 1, M-08) the data's RefundValue, under rules 4
		if (RA3ObjectResourceInfo::of(obj->getTemplate()).getRefundValue() != 0 && ra3RefundValueNew())
			refund = RA3ObjectResourceInfo::of(obj->getTemplate()).getRefundValue();
		player->getMoney()->deposit(refund, TRUE, FALSE);
		if (refund > 0 && TheInGameUI)
			RA3InGameUI::addCashFloatingText(obj, (Int)refund, player);
	}
	if (ProductionUpdateInterface *pui = obj->getProductionUpdateInterface())
		pui->cancelAndRefundAllProduction();
	// (Red Alert 3 ends a sale as a death of its own, SUICIDED: the building's "suicide" CreateObjectDie lets out an
	// infantryman -- the construction yard an engineer --, its BuildingDestruction does not happen)
	obj->kill(DAMAGE_UNRESISTABLE, DEATH_SUICIDED);
	// (V3 of the comparison with the original) and then it is gone: nothing of a sold building stays. It stayed dead in
	// the world, drawn as its RUBBLE state -- on the water the packed crate, floating there for good (the original's
	// test2: the naval yard's crate gone 32 frames after the order, ours never). GGC_RA3_SOLDRUBBLE=1: as before
	const Bool soldRubble = GGC_LOGIC_ENV("GGC_RA3_SOLDRUBBLE") && GGC_LOGIC_ENV("GGC_RA3_SOLDRUBBLE")[0] == '1';
	if (!soldRubble)
		TheGameLogic->destroyObject(obj);
	return UPDATE_SLEEP_FOREVER;
}

void RA3StructureSellUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferUnsignedInt( &m_doneFrame );
}

/** Xfer method
	* Version Info:
	* 1: Initial version: when it is gone */
void RA3StructureSellUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_doneFrame );
}

void RA3StructureSellUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
