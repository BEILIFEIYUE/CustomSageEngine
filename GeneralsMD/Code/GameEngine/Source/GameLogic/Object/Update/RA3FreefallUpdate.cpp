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
// RA3FreefallUpdate.cpp -- 1:1 module for FreefallUpdate.xsd
// (retail FreefallUpdate ctor 0x006F1C20, hash 0xFC222F04).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include <algorithm>

#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/ModelState.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3FreefallUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/TerrainLogic.h"

//-------------------------------------------------------------------------------------------------
void RA3FreefallUpdateModuleData::parseConditions(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<Int> *conds = static_cast<std::vector<Int> *>(store);
	conds->clear();
	for (const char *tok = ini->getNextTokenOrNull(); tok != nullptr; tok = ini->getNextTokenOrNull())
	{
		const Int bit = ModelConditionFlags::getSingleBitFromName(tok);
		if (bit >= 0)
			conds->push_back(bit);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3FreefallUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "InitialVelocity",      INI::parseReal,                            nullptr, offsetof(RA3FreefallUpdateModuleData, m_initialVelocity) },
		{ "Acceleration",         INI::parseReal,                            nullptr, offsetof(RA3FreefallUpdateModuleData, m_acceleration) },
		{ "TerminalVelocity",     INI::parseReal,                            nullptr, offsetof(RA3FreefallUpdateModuleData, m_terminalVelocity) },
		{ "ModelConditionsToSet", RA3FreefallUpdateModuleData::parseConditions, nullptr, offsetof(RA3FreefallUpdateModuleData, m_conditions) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3FreefallUpdate::RA3FreefallUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
RA3FreefallUpdate::~RA3FreefallUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3FreefallUpdate *RA3FreefallUpdate::of( const Object *obj )
{
	static const NameKeyType key = NAMEKEY("RA3FreefallUpdate");
	return obj ? static_cast<RA3FreefallUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3FreefallUpdateModuleData *RA3FreefallUpdate::dataOf( const ThingTemplate *t )
{
	if (!t)
		return nullptr;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (mi.getNthName(i).compareNoCase("RA3FreefallUpdate") == 0)
			return static_cast<const RA3FreefallUpdateModuleData *>(mi.getNthData(i));
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3FreefallUpdate::fallsItself()
{
	return RA3PhysicsBehavior::ra3Own( GGC_LOGIC_ENV("GGC_RA3_FREEFALL_MODULE_OLD") );
}

//-------------------------------------------------------------------------------------------------
/** 7CCCB0 (E1): its speed is the one it goes at (6FD340) and InitialVelocity up; it lands on the ground or the sea, whichever is higher (85B9D0). It gets
	* its ModelConditionsToSet, FREEFALL (nothing of its own moves it any more), and the mark of a dead one; it is killed only where it lands */
void RA3FreefallUpdate::startFall( UnsignedInt delay )
{
	const RA3FreefallUpdateModuleData *d = getRA3FreefallUpdateModuleData();
	Object *obj = getObject();
	const Coord3D at = *obj->getPosition();
	if (!RA3ObjectExtension::speedToNext( obj, m_speed ))
		RA3ObjectExtension::poseVelocity( obj, m_speed, FALSE );
	m_speed.z += d->m_initialVelocity;
	m_landZ = TheTerrainLogic->getGroundHeight( at.x, at.y );
	Real sea = 0.0f;
	if (TheTerrainLogic->isUnderwater( at.x, at.y, &sea ) && sea > m_landZ)
		m_landZ = sea;
	for (Int one : d->m_conditions)
		obj->setModelConditionState( (ModelConditionFlagType)one );
	if (at.z > m_landZ)
		obj->setLayer( LAYER_GROUND );		// (ours: the bridge's cells are gone)
	obj->setDisabled( DISABLED_FREEFALL );
	obj->setEffectivelyDead( TRUE );
	TheGameLogic->deselectObject( obj, PLAYERMASK_ALL, TRUE );
	m_falling = TRUE;
	setWakeFrame( obj, UPDATE_SLEEP( delay + 1 ) );
}

//-------------------------------------------------------------------------------------------------
/** 7AA980 (E2): Acceleration slower up, TerminalVelocity down at most, then on by that. No higher than where it lands: there; its ModelConditionsToSet go, it
	* is SPLATTED, no longer dead, and killed (79EA50: UNRESISTABLE, NORMAL, nobody's) */
UpdateSleepTime RA3FreefallUpdate::update()
{
	if (!m_falling)
		return UPDATE_SLEEP_FOREVER;
	const RA3FreefallUpdateModuleData *d = getRA3FreefallUpdateModuleData();
	Object *obj = getObject();
	m_speed.z = std::max( m_speed.z - d->m_acceleration, -d->m_terminalVelocity );
	Coord3D to = *obj->getPosition();
	to.add( m_speed );
	if (to.z > m_landZ)
	{
		obj->setPosition( &to );
		return UPDATE_SLEEP_NONE;
	}
	for (Int one : d->m_conditions)
		obj->clearModelConditionState( (ModelConditionFlagType)one );
	obj->setModelConditionState( MODELCONDITION_SPLATTED );
	to.z = m_landZ;
	obj->setPosition( &to );
	m_falling = FALSE;
	obj->setEffectivelyDead( FALSE );
	obj->kill( DAMAGE_UNRESISTABLE, DEATH_NORMAL );
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3FreefallUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3FreefallUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;	// 2: its fall
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	if (version < 2)
		return;
	xfer->xferBool( &m_falling );
	xfer->xferCoord3D( &m_speed );
	xfer->xferReal( &m_landZ );
}

//-------------------------------------------------------------------------------------------------
void RA3FreefallUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
