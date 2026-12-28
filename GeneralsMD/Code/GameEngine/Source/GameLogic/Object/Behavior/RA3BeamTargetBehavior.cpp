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

// RA3BeamTargetBehavior.cpp -- Red Alert 3 1.12 (0x7A6CB0, 0x760F20) / CC3 1.9
// (0x6716FE, 0x5E2D29, 0x62A936, 0x612968) BeamTargetModule.

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3BeamTargetBehavior.h"
#include "GameLogic/Object.h"

#include <algorithm>

//-------------------------------------------------------------------------------------------------
void RA3BeamTargetBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse(p);
}

//-------------------------------------------------------------------------------------------------
RA3BeamTargetBehavior::RA3BeamTargetBehavior(Thing *thing, const ModuleData *moduleData)
	: BehaviorModule(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3BeamTargetBehavior::~RA3BeamTargetBehavior()
{
}

//-------------------------------------------------------------------------------------------------
RA3BeamTargetBehavior *RA3BeamTargetBehavior::of(const Object *obj)
{
	if (obj == nullptr)
		return nullptr;
	for (BehaviorModule **m = obj->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
	{
		if (RA3BeamTargetBehavior *bt = dynamic_cast<RA3BeamTargetBehavior *>(*m))
			return bt;
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x5E2D29: return beam convergence point (target object position when tracked, else own position).
Coord3D RA3BeamTargetBehavior::getBeamTargetPosition() const
{
	const Object *self = getObject();
	Coord3D pos = self != nullptr ? *self->getPosition() : Coord3D{ 0.0f, 0.0f, 0.0f };
	if (m_usingTargetObject && m_targetObjectID != INVALID_ID && TheGameLogic != nullptr)
	{
		if (const Object *target = TheGameLogic->findObjectByID(m_targetObjectID))
			pos = *target->getPosition();
	}
	return pos;
}

//-------------------------------------------------------------------------------------------------
void RA3BeamTargetBehavior::addBeamCaster(ObjectID casterID)
{
	if (casterID == INVALID_ID)
		return;
	if (std::find(m_beamCasters.begin(), m_beamCasters.end(), casterID) == m_beamCasters.end())
		m_beamCasters.push_back(casterID);
}

//-------------------------------------------------------------------------------------------------
void RA3BeamTargetBehavior::removeBeamCaster(ObjectID casterID)
{
	auto it = std::find(m_beamCasters.begin(), m_beamCasters.end(), casterID);
	if (it != m_beamCasters.end())
		m_beamCasters.erase(it);
}

//-------------------------------------------------------------------------------------------------
void RA3BeamTargetBehavior::crc(Xfer *xfer)
{
	BehaviorModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x612968 / RA3 1.12 0x760F20: serialize beam caster list and target IDs.
void RA3BeamTargetBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	BehaviorModule::xfer(xfer);

	UnsignedShort count = (UnsignedShort)m_beamCasters.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_beamCasters.resize(count, INVALID_ID);
	for (UnsignedShort i = 0; i < count; ++i)
		xfer->xferObjectID(&m_beamCasters[i]);

	xfer->xferObjectID(&m_targetObjectID);
	xfer->xferBool(&m_usingTargetObject);
	xfer->xferObjectID(&m_reflectorObjectID);
	xfer->xferObjectID(&m_primaryCasterID);
}

//-------------------------------------------------------------------------------------------------
void RA3BeamTargetBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
