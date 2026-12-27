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

#include "GameLogic/Module/RA3DieOnProducerDeath.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/RA3Pathfinder.h"	// (S-E2a: RA3Pathfinder::ra3Rules4Game)
#include "GameLogic/RA3Mover.h"	// (S-E1: RA3Mover::wingsOn)
#include "GameLogic/SageFsm.h"	// (F10 third: ra3NativeAircraft)
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "Common/RandomValue.h"
#include "GameLogic/Weapon.h"
#include <algorithm>
#include <set>
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here

namespace
{
const UnsignedInt CHECK_FRAMES = 3;
static UnsignedInt ra3DroneDieFrames()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_DRONE_DIE_INTERVAL_OLD");
	return (TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1')) ? 7u : CHECK_FRAMES;
}
/// (6F1710, 7AA5F0, E1) its constructor sets no time: it looks in the frame it is made in, then every SleepInterval. GGC_RA3_DRONE_CHECK_OLD=1: first after one
/// SleepInterval, and while it is disabled too
Bool checksAtOnce()
{
	return RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_DRONE_CHECK_OLD"));
}
// how often a slave looks at its master, a watcher at its slaves
}

//-------------------------------------------------------------------------------------------------
void RA3DieOnProducerDeathModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "DieOnProducerDisabled", INI::parseBool, nullptr, offsetof(RA3DieOnProducerDeathModuleData, m_dieOnProducerDisabled) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3DieOnProducerDeath::RA3DieOnProducerDeath( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	if (!checksAtOnce())
		setWakeFrame(getObject(), UPDATE_SLEEP(ra3DroneDieFrames()));
}

//-------------------------------------------------------------------------------------------------
/// (C29088's slot 8: 6EAA50, E2) not while it is disabled in any way
DisabledMaskType RA3DieOnProducerDeath::getDisabledTypesToProcess() const
{
	return checksAtOnce() ? DISABLEDMASK_NONE : DISABLEDMASK_ALL;
}

//-------------------------------------------------------------------------------------------------
RA3DieOnProducerDeath::~RA3DieOnProducerDeath()
{
}

//-------------------------------------------------------------------------------------------------
/** (7AA5F0, E1) every SleepInterval (0.5 s: 7 frames): without a live producer it dies, or, with DieOnProducerDisabled,
	* without one that works */
UpdateSleepTime RA3DieOnProducerDeath::update()
{
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	const ObjectID maker = obj->getProducerID();
	if (maker == INVALID_ID && !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_PRODUCERLESS_OLD")))
		return UPDATE_SLEEP_FOREVER;
	const Object *producer = TheGameLogic->findObjectByID(maker);
	const Bool stopped = producer && getRA3DieOnProducerDeathModuleData()->m_dieOnProducerDisabled && producer->isDisabled();
	if (producer && !producer->isEffectivelyDead() && !stopped)
		return UPDATE_SLEEP(ra3DroneDieFrames());
	obj->kill();
	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3DieOnProducerDeath::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3DieOnProducerDeath::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3DieOnProducerDeath::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
