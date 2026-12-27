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

// CC3StructureCollapseUpdate.cpp -- Command & Conquer 3 1.9 StructureCollapseUpdate
// (0x6707EC, 0x656A56, 0x65698A, 0x5C86E7, 0x656B10, 0x64E4EE, 0x64E5AC, 0x5EB4D7, 0x5EB4EF)

#include "PreRTS.h"

#include <algorithm>

#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/RandomValue.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3StructureCollapseUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

namespace
{

static const char *const kCC3CollapsePhaseNames[] =
{
	"INITIAL",
	"DELAY",
	"BURST",
	"ALMOST_FINAL",
	"FINAL",
	nullptr
};
static_assert(ARRAY_SIZE(kCC3CollapsePhaseNames) == CC3_SC_PHASE_COUNT + 1, "Wrong CC3 collapse phase array size");

static Bool cc3StructureCollapseRuntimeOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_STRUCTURECOLLAPSE_OLD");
	return Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

static void parseCollapseFX(INI *ini, void *instance, void *, const void *)
{
	CC3StructureCollapseUpdateModuleData *self = static_cast<CC3StructureCollapseUpdateModuleData *>(instance);
	const Int phase = INI::scanIndexList(ini->getNextToken(), kCC3CollapsePhaseNames);
	if (phase < 0 || phase >= CC3_SC_PHASE_COUNT)
		return;
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
	{
		const SageFXList *fx = TheSageFXListStore ? TheSageFXListStore->findFXList(tok) : nullptr;
		self->m_fxs[phase].push_back(fx);
	}
}

static void parseCollapseOCL(INI *ini, void *instance, void *, const void *)
{
	CC3StructureCollapseUpdateModuleData *self = static_cast<CC3StructureCollapseUpdateModuleData *>(instance);
	const Int phase = INI::scanIndexList(ini->getNextToken(), kCC3CollapsePhaseNames);
	if (phase < 0 || phase >= CC3_SC_PHASE_COUNT)
		return;
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
	{
		const RA3ObjectCreationList *ocl = TheRA3ObjectCreationListStore ? TheRA3ObjectCreationListStore->findObjectCreationList(tok) : nullptr;
		self->m_ocls[phase].push_back(ocl);
	}
}

} // namespace

//-------------------------------------------------------------------------------------------------
void CC3StructureCollapseUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "MinCollapseDelay", INI::parseUnsignedInt, nullptr, offsetof(CC3StructureCollapseUpdateModuleData, m_minCollapseDelay) },
		{ "MaxCollapseDelay", INI::parseUnsignedInt, nullptr, offsetof(CC3StructureCollapseUpdateModuleData, m_maxCollapseDelay) },
		{ "MinBurstDelay", INI::parseUnsignedInt, nullptr, offsetof(CC3StructureCollapseUpdateModuleData, m_minBurstDelay) },
		{ "MaxBurstDelay", INI::parseUnsignedInt, nullptr, offsetof(CC3StructureCollapseUpdateModuleData, m_maxBurstDelay) },
		{ "BigBurstFrequency", INI::parseInt, nullptr, offsetof(CC3StructureCollapseUpdateModuleData, m_bigBurstFrequency) },
		{ "CollapseDamping", INI::parseReal, nullptr, offsetof(CC3StructureCollapseUpdateModuleData, m_collapseDamping) },
		{ "MaxShudder", INI::parseReal, nullptr, offsetof(CC3StructureCollapseUpdateModuleData, m_maxShudder) },
		{ "CollapseHeight", INI::parseReal, nullptr, offsetof(CC3StructureCollapseUpdateModuleData, m_collapseHeight) },
		{ "CrushingWeapon", INI::parseWeaponTemplate, nullptr, offsetof(CC3StructureCollapseUpdateModuleData, m_crushingWeapon) },
		{ "CollapseOCL", parseCollapseOCL, nullptr, 0 },
		{ "CollapseFX", parseCollapseFX, nullptr, 0 },
		{ "HasDieMux", INI::parseBool, nullptr, offsetof(CC3StructureCollapseUpdateModuleData, m_hasDieMux) },
		{ "DestroyObjectWhenDone", INI::parseBool, nullptr, offsetof(CC3StructureCollapseUpdateModuleData, m_destroyObjectWhenDone) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
	p.add(RA3DieMuxData::getFieldParse(), offsetof(CC3StructureCollapseUpdateModuleData, m_dieMuxData));
}

//-------------------------------------------------------------------------------------------------
/// 6707EC (E2)
CC3StructureCollapseUpdate::CC3StructureCollapseUpdate(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	m_initialPosition.zero();
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
CC3StructureCollapseUpdate::~CC3StructureCollapseUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/// 5EB4D7 (E2): sub_4C4001(0, 1, 6, 2) -> DEFAULT, USER_PARALYZED, UNDERPOWERED, EMP
DisabledMaskType CC3StructureCollapseUpdate::getDisabledTypesToProcess() const
{
	DisabledMaskType mask = MAKE_DISABLED_MASK3(DISABLED_DEFAULT, DISABLED_UNDERPOWERED, DISABLED_EMP);
	mask.set(RA3ObjectExtension::userParalyzed(), 1);
	if (RA3ObjectExtension::freezeTypeOn())
		mask.set(DISABLED_PARALYZED, 1);
	return mask;
}

//-------------------------------------------------------------------------------------------------
/// 5C86E7 (E2): when DestroyObjectWhenDone is set, collapse at least by template geometry max height above position
Real CC3StructureCollapseUpdate::getCollapseHeight() const
{
	const CC3StructureCollapseUpdateModuleData *d = getCC3StructureCollapseUpdateModuleData();
	Real height = d->m_collapseHeight;
	if (d->m_destroyObjectWhenDone)
	{
		const Object *obj = getObject();
		if (obj != nullptr && obj->getTemplate() != nullptr)
		{
			const Real geomHeight = obj->getTemplate()->getTemplateGeometryInfo().getMaxHeightAbovePosition();
			if (height <= geomHeight)
				height = geomHeight;
		}
	}
	return height;
}

//-------------------------------------------------------------------------------------------------
/// 64E4EE (E2): picks 1 random FX (0x481875) and 1 random OCL (0x6464C6) from the phase's lists
void CC3StructureCollapseUpdate::doPhaseStuff(CC3StructureCollapsePhaseType phase, const Coord3D *targetPos)
{
	if (phase < 0 || phase >= CC3_SC_PHASE_COUNT)
		return;
	const CC3StructureCollapseUpdateModuleData *d = getCC3StructureCollapseUpdateModuleData();
	const Int fxSize = (Int)d->m_fxs[phase].size();
	if (fxSize > 0)
	{
		const Int idx = GameLogicRandomValue(0, fxSize - 1);
		if (idx >= 0 && idx < fxSize)
			SageFXList::doFXPos(d->m_fxs[phase][idx], targetPos);
	}

	const Int oclSize = (Int)d->m_ocls[phase].size();
	if (oclSize > 0)
	{
		const Int idx = GameLogicRandomValue(0, oclSize - 1);
		if (idx >= 0 && idx < oclSize && d->m_ocls[phase][idx] != nullptr)
			RA3ObjectCreationList::create(d->m_ocls[phase][idx], getObject(), targetPos, nullptr, INVALID_ANGLE, 0);
	}
}

//-------------------------------------------------------------------------------------------------
/// 64E5AC (E2): fires CrushingWeapon if not yet fired, and destroys object when DestroyObjectWhenDone is set
void CC3StructureCollapseUpdate::doCollapseDoneStuff()
{
	const CC3StructureCollapseUpdateModuleData *d = getCC3StructureCollapseUpdateModuleData();
	Object *obj = getObject();
	if (d->m_crushingWeapon != nullptr && !m_crushingWeaponFired)
	{
		m_crushingWeaponFired = TRUE;
		if (TheWeaponStore != nullptr && obj != nullptr)
			TheWeaponStore->createAndFireTempWeapon(d->m_crushingWeapon, obj, obj->getPosition());
	}
	if (d->m_destroyObjectWhenDone && TheGameLogic != nullptr && obj != nullptr)
		TheGameLogic->destroyObject(obj);
}

//-------------------------------------------------------------------------------------------------
/// 65698A (E2)
void CC3StructureCollapseUpdate::beginStructureCollapse(const DamageInfo * /*damageInfo*/)
{
	const CC3StructureCollapseUpdateModuleData *d = getCC3StructureCollapseUpdateModuleData();
	Object *obj = getObject();
	m_initialPosition = *obj->getPosition();

	const UnsignedInt now = TheGameLogic->getFrame();
	m_collapseFrame = now + (UnsignedInt)GameLogicRandomValue((Int)d->m_minCollapseDelay, (Int)d->m_maxCollapseDelay);
	doPhaseStuff(CC3_SCPHASE_INITIAL, obj->getPosition());

	m_collapseState = COLLAPSESTATE_WAITINGFORCOLLAPSESTART;
	m_currentHeight = 0.0f;

	// 6569EB..656A43: model condition 334 DESTROYED_WHILST_BEING_CONSTRUCTED pre-sinks by (1 - constructionPercent * 0.01)
	const Drawable *draw = obj->getDrawable();
	if (draw != nullptr && draw->getModelConditionFlags().test(MODELCONDITION_DESTROYED_WHILST_BEING_CONSTRUCTED))
	{
		m_currentHeight = -(getCollapseHeight() * (1.0f - obj->getConstructionPercent() * 0.01f));
		Coord3D pos = m_initialPosition;
		pos.z += m_currentHeight;
		obj->setPosition(&pos);
	}

	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/// 656A56 (E2)
void CC3StructureCollapseUpdate::onDie(const DamageInfo *damageInfo)
{
	if (!cc3StructureCollapseRuntimeOn())
		return;
	const CC3StructureCollapseUpdateModuleData *d = getCC3StructureCollapseUpdateModuleData();
	Object *obj = getObject();
	if (d->m_hasDieMux && !d->m_dieMuxData.isDieApplicable(obj, damageInfo))
		return;

	if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
		ai->markAsDead();

	if (TheGameLogic != nullptr)
		TheGameLogic->deselectObject(obj, PLAYERMASK_ALL, TRUE);

	beginStructureCollapse(damageInfo);
}

//-------------------------------------------------------------------------------------------------
/// 656B10 (E2)
UpdateSleepTime CC3StructureCollapseUpdate::update()
{
	if (!cc3StructureCollapseRuntimeOn())
		return UPDATE_SLEEP_FOREVER;

	const CC3StructureCollapseUpdateModuleData *d = getCC3StructureCollapseUpdateModuleData();
	Object *obj = getObject();
	if (obj == nullptr || m_collapseState == COLLAPSESTATE_STANDING)
		return UPDATE_SLEEP_FOREVER;

	if (m_collapseState == COLLAPSESTATE_WAITINGFORCOLLAPSESTART)
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		if (Drawable *draw = obj->getDrawable())
		{
			const Real rx = GameClientRandomValueReal(-d->m_maxShudder, d->m_maxShudder);
			const Real ry = GameClientRandomValueReal(-d->m_maxShudder, d->m_maxShudder);
			Matrix3D newInstMatrix = *draw->getInstanceMatrix();
			newInstMatrix.Set_Translation(Vector3(rx, ry, 0.0f));
			draw->setInstanceMatrix(&newInstMatrix);
		}
		if (now >= m_collapseFrame)
		{
			m_collapseState = COLLAPSESTATE_COLLAPSING;
			doPhaseStuff(CC3_SCPHASE_BURST, obj->getPosition());
			m_burstFrame = now + (UnsignedInt)GameLogicRandomValue((Int)d->m_minBurstDelay, (Int)d->m_maxBurstDelay);
		}
	}

	if (m_collapseState != COLLAPSESTATE_COLLAPSING)
		return UPDATE_SLEEP_NONE;

	const UnsignedInt now = TheGameLogic->getFrame();
	m_currentHeight -= m_collapseVelocity;
	m_collapseVelocity -= TheGlobalData->m_gravity * (1.0f - d->m_collapseDamping);

	const Real dx = GameLogicRandomValueReal(-d->m_maxShudder, d->m_maxShudder);
	const Real dy = GameLogicRandomValueReal(-d->m_maxShudder, d->m_maxShudder);
	Coord3D newPos;
	newPos.x = m_initialPosition.x + dx;
	newPos.y = m_initialPosition.y + dy;
	newPos.z = m_initialPosition.z + m_currentHeight;
	obj->setPosition(&newPos);

	if (now >= m_burstFrame)
	{
		if (GameLogicRandomValue(1, d->m_bigBurstFrequency) == 1)
			doPhaseStuff(CC3_SCPHASE_BURST, obj->getPosition());
		else
			doPhaseStuff(CC3_SCPHASE_DELAY, obj->getPosition());
		m_burstFrame += (UnsignedInt)GameLogicRandomValue((Int)d->m_minBurstDelay, (Int)d->m_maxBurstDelay);
	}

	const Real collapseHeight = getCollapseHeight();
	const Real groundZ = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(newPos.x, newPos.y) : m_initialPosition.z;
	const Real deltaZ = groundZ - m_initialPosition.z;
	if (deltaZ < m_currentHeight + collapseHeight)
	{
		if (d->m_crushingWeapon != nullptr && !m_crushingWeaponFired && deltaZ > m_currentHeight)
		{
			m_crushingWeaponFired = TRUE;
			if (TheWeaponStore != nullptr)
				TheWeaponStore->createAndFireTempWeapon(d->m_crushingWeapon, obj, obj->getPosition());
		}
		if (deltaZ >= collapseHeight * 0.7f + m_currentHeight)
		{
			doPhaseStuff(CC3_SCPHASE_ALMOST_FINAL, obj->getPosition());
			if (BodyModuleInterface *body = obj->getBodyModule())
				body->updateBodyParticleSystems();
		}
		return UPDATE_SLEEP_NONE;
	}

	m_collapseState = COLLAPSESTATE_DONE;
	doPhaseStuff(CC3_SCPHASE_FINAL, obj->getPosition());
	doCollapseDoneStuff();

	obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK4(
		MODELCONDITION_AWAITING_CONSTRUCTION,
		MODELCONDITION_PARTIALLY_CONSTRUCTED,
		MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED,
		MODELCONDITION_RUBBLE));
	obj->setModelConditionState(MODELCONDITION_POST_RUBBLE);
	obj->setOrientation(obj->getOrientation());

	if (BodyModuleInterface *body = obj->getBodyModule())
		body->updateBodyParticleSystems();

	if (Drawable *draw = obj->getDrawable())
	{
		Matrix3D newInstMatrix = *draw->getInstanceMatrix();
		newInstMatrix.Set_Translation(Vector3(0.0f, 0.0f, 0.0f));
		draw->setInstanceMatrix(&newInstMatrix);
	}

	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void CC3StructureCollapseUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
/// 5EB4EF (E2): version 2
void CC3StructureCollapseUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);

	xfer->xferUnsignedInt(&m_collapseFrame);
	xfer->xferUnsignedInt(&m_burstFrame);
	xfer->xferUser(&m_collapseState, sizeof(m_collapseState));
	xfer->xferReal(&m_collapseVelocity);
	xfer->xferReal(&m_currentHeight);
	xfer->xferCoord3D(&m_initialPosition);
	if (version >= 2)
		xfer->xferBool(&m_crushingWeaponFired);
}

//-------------------------------------------------------------------------------------------------
void CC3StructureCollapseUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
