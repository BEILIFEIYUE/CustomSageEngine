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
// RA3TiberiumCrystalBehavior.cpp -- Red Alert 3 1.12 & Command & Conquer 3 1.9
// TiberiumCrystalBehavior (0x6716A7, 0x5E3E84, 0x5F8336, 0x65C64C, 0x5F83C8).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3TiberiumCrystalBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"

namespace
{
UnsignedInt wholeFrames(Real seconds)
{
	return (UnsignedInt)(seconds * LOGICFRAMES_PER_SECOND);
}

Bool harvestAnimOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_HARVEST_ANIM_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool tiberiumThiefOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_TIBERIUM_THIEF_OLD");
	return !(old != nullptr && old[0] == '1');
}

void parseRadarColor(INI *ini, void *instance, void *store, const void *userData)
{
	INI::parseRGBAColorInt(ini, instance, store, userData);
	static_cast<RA3TiberiumCrystalBehaviorModuleData *>(instance)->m_hasRadarColor = TRUE;
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3TiberiumCrystalBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "NumBoxes", INI::parseUnsignedInt, nullptr, offsetof(RA3TiberiumCrystalBehaviorModuleData, m_numBoxes) },
		{ "ValuePerBox", INI::parseUnsignedInt, nullptr, offsetof(RA3TiberiumCrystalBehaviorModuleData, m_valuePerBox) },
		{ "GrowthStages", INI::parseUnsignedInt, nullptr, offsetof(RA3TiberiumCrystalBehaviorModuleData, m_growthStages) },
		{ "TimeBetweenGrowthStages", INI::parseReal, nullptr, offsetof(RA3TiberiumCrystalBehaviorModuleData, m_timeBetweenGrowthStages) },
		{ "GrowthTimePerStage", INI::parseReal, nullptr, offsetof(RA3TiberiumCrystalBehaviorModuleData, m_growthTimePerStage) },
		{ "RadarColor", parseRadarColor, nullptr, offsetof(RA3TiberiumCrystalBehaviorModuleData, m_radarColor) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3TiberiumCrystalBehavior::RA3TiberiumCrystalBehavior(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData),
	  m_heldBy(INVALID_ID),
	  m_stageFrame(0),
	  m_stage(0),
	  m_growing(FALSE),
	  m_stageDone(FALSE)
{
	m_boxes = m_maxBoxes = getRA3TiberiumCrystalBehaviorModuleData()->m_numBoxes;
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumCrystalBehavior::onObjectCreated()
{
	UpdateModule::onObjectCreated();
	showBoxes();
}

//-------------------------------------------------------------------------------------------------
RA3TiberiumCrystalBehavior::~RA3TiberiumCrystalBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3TiberiumCrystalBehavior *RA3TiberiumCrystalBehavior::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3TiberiumCrystalBehavior");
	return obj ? static_cast<RA3TiberiumCrystalBehavior *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumCrystalBehavior::showBoxes() const
{
	if (Drawable *draw = getObject()->getDrawable())
		draw->updateDrawableSupplyStatus((Int)m_maxBoxes, (Int)m_boxes);
	if (tiberiumThiefOn())
		RA3WeaponStatuses::set(const_cast<Object *>(getObject()), "DOES_CONTAIN_TIBERIUM", m_boxes > 0);
}

//-------------------------------------------------------------------------------------------------
Real RA3TiberiumCrystalBehavior::visualFullnessFraction(Real subFrameAlpha) const
{
	const RA3TiberiumCrystalBehaviorModuleData *d = getRA3TiberiumCrystalBehaviorModuleData();
	const UnsignedInt stages = d ? d->m_growthStages : 0;
	// CC3 1.9 IDA 0x005E3E84 LABEL_21: when harvested (m_heldBy != 0) or once full-grown (!m_growing),
	// fullness = (m_stage / GrowthStages) * (m_boxes / m_maxBoxes).
	if (!m_growing || isHeld())
	{
		if (m_maxBoxes == 0)
			return 1.0f;
		const double stageRatio = (stages > 0 && (m_growing || m_stage > 0)) ? (double)m_stage / (double)stages : 1.0;
		const double boxRatio = (double)m_boxes / (double)m_maxBoxes;
		const double full = stageRatio * boxRatio;
		return full <= 0.0 ? 0.0f : (full >= 1.0 ? 1.0f : (Real)full);
	}
	// CC3 1.9 IDA 0x005F8336 + 0x005E3E84 lines 107-160: smooth stage emergence over GrowthTimePerStage
	if (stages == 0)
		return 1.0f;
	if (!m_stageDone && m_stage < stages)
	{
		const UnsignedInt growFrames = wholeFrames(d->m_growthTimePerStage);
		const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : m_stageFrame;
		if (growFrames > 0 && m_stageFrame + growFrames > now)
		{
			const double elapsed = (double)(now >= m_stageFrame ? (now - m_stageFrame) : 0) + (double)subFrameAlpha;
			const double stageFrac = elapsed <= 0.0 ? 0.0 : (elapsed >= (double)growFrames ? 1.0 : elapsed / (double)growFrames);
			const double v11 = ((double)m_stage + stageFrac) / (double)stages;
			return v11 <= 0.0 ? 0.0f : (v11 >= 1.0 ? 1.0f : (Real)v11);
		}
		const double nextFull = (double)(m_stage + 1) / (double)stages;
		return nextFull >= 1.0 ? 1.0f : (Real)nextFull;
	}
	const double pausedFull = (double)m_stage / (double)stages;
	return pausedFull <= 0.0 ? 0.0f : (pausedFull >= 1.0 ? 1.0f : (Real)pausedFull);
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumCrystalBehavior::start(Bool fullGrown)
{
	const UnsignedInt stages = getRA3TiberiumCrystalBehaviorModuleData()->m_growthStages;
	if (!fullGrown && stages != 0)
	{
		m_growing = TRUE;
		m_stage = 0;
		m_stageFrame = TheGameLogic->getFrame();
		if (harvestAnimOn())
			getObject()->setModelConditionState(MODELCONDITION_TIBERIUM_GROWING);
	}
	else if (fullGrown)
	{
		m_stage = stages;
	}
	showBoxes();
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumCrystalBehavior::takeBoxes(UnsignedInt boxes)
{
	m_boxes = boxes <= m_boxes ? m_boxes - boxes : 0;
	showBoxes();
	if (m_boxes == 0)
		getObject()->kill();
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumCrystalBehavior::hold(ObjectID harvester)
{
	m_heldBy = TheGameLogic->findObjectByID(harvester) != nullptr ? harvester : INVALID_ID;
	if (harvestAnimOn())
		RA3WeaponStatuses::set(getObject(), "IS_BEING_HARVESTED", isHeld());
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumCrystalBehavior::letGo()
{
	m_heldBy = INVALID_ID;
	if (harvestAnimOn())
		RA3WeaponStatuses::set(getObject(), "IS_BEING_HARVESTED", FALSE);
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3TiberiumCrystalBehavior::update()
{
	if (!m_growing)
	{
		if (tiberiumThiefOn())
			RA3WeaponStatuses::set(getObject(), "DOES_CONTAIN_TIBERIUM", m_boxes > 0);
		return UPDATE_SLEEP_NONE;
	}
	const RA3TiberiumCrystalBehaviorModuleData *d = getRA3TiberiumCrystalBehaviorModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (!m_stageDone && m_stage != d->m_growthStages)
	{
		if (m_stageFrame + wholeFrames(d->m_growthTimePerStage) > now)
			return UPDATE_SLEEP_NONE;
		++m_stage;
		m_stageDone = TRUE;
		m_stageFrame = now;
		return UPDATE_SLEEP_NONE;
	}
	if (m_stage == d->m_growthStages)
	{
		m_growing = FALSE;
		m_boxes = m_maxBoxes;
		getObject()->clearModelConditionState(MODELCONDITION_TIBERIUM_GROWING);
	}
	else
	{
		m_boxes = (UnsignedInt)((double)m_stage / (double)d->m_growthStages * (double)m_maxBoxes);
	}
	showBoxes();
	if (wholeFrames(d->m_timeBetweenGrowthStages) + m_stageFrame < now)
	{
		m_stageDone = FALSE;
		m_stageFrame = now;
	}
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumCrystalBehavior::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
	xfer->xferUnsignedInt(&m_boxes);
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumCrystalBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
	xfer->xferUnsignedInt(&m_boxes);
	xfer->xferUnsignedInt(&m_maxBoxes);
	xfer->xferObjectID(&m_heldBy);
	xfer->xferUnsignedInt(&m_stageFrame);
	xfer->xferUnsignedInt(&m_stage);
	xfer->xferBool(&m_growing);
	xfer->xferBool(&m_stageDone);
}

//-------------------------------------------------------------------------------------------------
void RA3TiberiumCrystalBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
