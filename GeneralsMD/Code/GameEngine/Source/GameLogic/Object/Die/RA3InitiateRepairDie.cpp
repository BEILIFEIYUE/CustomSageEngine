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

// ---------------------------------------------------------------------------
// RA3InitiateRepairDie.cpp -- Red Alert 3 1.12 InitiateRepairDie (0x7E12A0 ctor,
// 0x73CC60 onDie, 0x798A10 update, 0x6F2E90 xfer; CC3 1.9 0x67082B ctor,
// 0x6012AC onDie, 0x634454 update, 0x5D977F xfer, 0x5E9BF5 disabledMask).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3InitiateRepairDie.h"
#include "GameLogic/Module/RA3RepairUpdate.h"
#include "GameLogic/Module/RA3SlavedUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

namespace
{

void parseInstantRepairMC(INI *ini, void *, void *store, const void *)
{
	const char *tok = ini->getNextToken();
	if (!tok || _stricmp(tok, "INVALID") == 0)
	{
		*static_cast<ModelConditionFlagType *>(store) = MODELCONDITION_INVALID;
		return;
	}
	const Int bit = ModelConditionFlags::getSingleBitFromName(tok);
	*static_cast<ModelConditionFlagType *>(store) = bit >= 0 ? (ModelConditionFlagType)bit : MODELCONDITION_INVALID;
}

} // namespace

//-------------------------------------------------------------------------------------------------
void RA3InitiateRepairDieModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "HasDieMux", INI::parseBool, nullptr, offsetof(RA3InitiateRepairDieModuleData, m_hasDieMux) },
		{ "DelayTimeSeconds", INI::parseReal, nullptr, offsetof(RA3InitiateRepairDieModuleData, m_delayTimeSeconds) },
		{ "MasterDeadDieFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3InitiateRepairDieModuleData, m_masterDeadDieFX) },
		{ "RepairInstant", INI::parseBool, nullptr, offsetof(RA3InitiateRepairDieModuleData, m_repairInstant) },
		{ "InstantRepairModelCondition", parseInstantRepairMC, nullptr, offsetof(RA3InitiateRepairDieModuleData, m_instantRepairModelCondition) },
		{ "InstantRepairAnimDurationSeconds", INI::parseReal, nullptr, offsetof(RA3InitiateRepairDieModuleData, m_instantRepairAnimDurationSeconds) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
	p.add(RA3DieMuxData::getFieldParse(), offsetof(RA3InitiateRepairDieModuleData, m_dieMuxData));
}

//-------------------------------------------------------------------------------------------------
RA3InitiateRepairDie::RA3InitiateRepairDie(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3InitiateRepairDie::~RA3InitiateRepairDie()
{
}

//-------------------------------------------------------------------------------------------------
/// 0x5E9BF5 (CC3 E2) / 0x6F2E70 (RA3 E2): processes while HELD / USER_PARALYZED (1) and UNDERPOWERED (6),
/// pauses while EMP'd.
DisabledMaskType RA3InitiateRepairDie::getDisabledTypesToProcess() const
{
	return MAKE_DISABLED_MASK2(RA3ObjectExtension::userParalyzed(), DISABLED_UNDERPOWERED);
}

//-------------------------------------------------------------------------------------------------
/// 0x73CC60 (RA3 E2) / 0x6012AC (CC3 E2): when DieMux applies, deselects, idles AI/weapons,
/// evacuates passengers if any, and schedules 1-second update polling until DelayTime elapses.
void RA3InitiateRepairDie::onDie(const DamageInfo *damageInfo)
{
	const RA3InitiateRepairDieModuleData *d = getRA3InitiateRepairDieModuleData();
	Object *obj = getObject();
	if (obj == nullptr || !d->m_hasDieMux || !d->m_dieMuxData.isDieApplicable(obj, damageInfo))
		return;

	if (TheInGameUI != nullptr && obj->getDrawable() != nullptr)
		TheInGameUI->deselectDrawable(obj->getDrawable());

	if (AIUpdateInterface *ai = obj->getAI())
		ai->aiIdle(CMD_FROM_AI);
	RA3ObjectExtension::clearWeaponFiringConditions(obj);

	if (ContainModuleInterface *contain = obj->getContain())
	{
		if (contain->getContainCount() > 0)
			contain->removeAllContained(FALSE);
	}

	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	const Int delayFrames = (Int)(d->m_delayTimeSeconds * (Real)LOGICFRAMES_PER_SECOND);
	m_dieFrame = now;
	m_repairFrame = now + (UnsignedInt)(delayFrames > 0 ? delayFrames : 0);
	setWakeFrame(obj, UPDATE_SLEEP(LOGICFRAMES_PER_SECOND));
}

//-------------------------------------------------------------------------------------------------
/// 0x798A10 (RA3 E2) / 0x634454 (CC3 E2):
/// 1. If no longer effectively dead, clears m_dieFrame and sleeps forever.
/// 2. If SlavedUpdate has DieOnMastersDeath and master is absent or effectively dead (0x602446),
///    plays MasterDeadDieFX, destroys self, sets m_masterDeadDestroyed, and sleeps forever.
/// 3. Once now >= m_repairFrame:
///    - REPAIR_INSTANT: resurrects to 100% initial health, sets timed NO_ATTACK + UNATTACKABLE
///      and InstantRepairModelCondition for InstantRepairAnimDuration frames.
///    - Otherwise: starts free repair via RA3RepairUpdate::startFromHusk(TRUE).
UpdateSleepTime RA3InitiateRepairDie::update()
{
	Object *obj = getObject();
	if (obj == nullptr || !obj->isEffectivelyDead())
	{
		m_dieFrame = 0;
		return UPDATE_SLEEP_FOREVER;
	}

	const RA3InitiateRepairDieModuleData *d = getRA3InitiateRepairDieModuleData();
	if (const RA3SlavedUpdate *slaved = RA3SlavedUpdate::of(obj))
	{
		if (slaved->isMasterDeadForHusk())
		{
			if (d->m_masterDeadDieFX != nullptr)
				SageFXList::doFXObj(d->m_masterDeadDieFX, obj);
			TheGameLogic->destroyObject(obj);
			m_masterDeadDestroyed = TRUE;
			return UPDATE_SLEEP_FOREVER;
		}
	}

	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_repairFrame)
		return UPDATE_SLEEP(LOGICFRAMES_PER_SECOND);

	if (d->m_repairInstant)
	{
		if (obj->getBodyModule() != nullptr && obj->getAI() != nullptr)
		{
			const Int animFrames = (Int)(d->m_instantRepairAnimDurationSeconds * (Real)LOGICFRAMES_PER_SECOND);
			RA3ObjectExtension::resurrectHusk(obj, 100);
			if (animFrames > 0)
			{
				RA3WeaponStatuses::addOrExtendTimedStatus(obj, "NO_ATTACK", (UnsignedInt)animFrames);
				RA3WeaponStatuses::addOrExtendTimedStatus(obj, "UNATTACKABLE", (UnsignedInt)animFrames);
				if (d->m_instantRepairModelCondition != MODELCONDITION_INVALID)
					RA3WeaponStatuses::setTimedCondition(obj, d->m_instantRepairModelCondition, now + (UnsignedInt)animFrames);
			}
		}
	}
	else if (RA3RepairUpdate *repair = RA3RepairUpdate::of(obj))
	{
		repair->startFromHusk(TRUE);
	}

	m_dieFrame = 0;
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3InitiateRepairDie::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3InitiateRepairDie::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
	xfer->xferUnsignedInt(&m_repairFrame);
	xfer->xferUnsignedInt(&m_dieFrame);
	xfer->xferBool(&m_masterDeadDestroyed);
}

//-------------------------------------------------------------------------------------------------
void RA3InitiateRepairDie::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
