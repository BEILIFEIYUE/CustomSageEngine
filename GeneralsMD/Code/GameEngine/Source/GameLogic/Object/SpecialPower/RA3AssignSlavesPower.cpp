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

#include "GameLogic/Module/RA3AssignSlavesPower.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3AssignSlavesPower.h"
#include "Common/BitFlagsIO.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/InGameUI.h"
#include "Common/PlayerList.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"

#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"
#include <cstdio>
#include <cstdlib>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/LogicSwitch.h"	// (M-36) the rules-4 switches
#include "GameLogic/RA3Pathfinder.h"	// (M-36: RA3Pathfinder::ra3Rules4Game)
#include "GameLogic/Locomotor.h"	// (M-36: the follow's height)
#include "GameLogic/TerrainLogic.h"	// (M-36: the follow's height)
#include "GameLogic/Module/SageAttributeModifierPool.h"	// (rules 4, E154 12-05, B1: AM-13)
#include "GameLogic/Module/RA3SecondaryDamageTracker.h"	// CustomSageEngine (rules 4, E238 12-12, L5b COLD_LEECH: the parent's +0x34)
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/RA3SpawnBehavior.h"	// CustomSageEngine (rules 4, E215 12-08, 9-2b ASSIGN_SLAVES: the slaves' list)
#include "Common/GlobalData.h"	// (rules 4, E214 12-08, 9-2a: m_ra3Only)
#include "Common/RandomValue.h"	// (E214: the bounce's draw)
#include "Common/Team.h"	// (E214: the defect)

namespace
{
bool ra3AttachLog()
{
	static const bool on = getenv("CSE_RA3_ATTACH_LOG") && getenv("CSE_RA3_ATTACH_LOG")[0] == '1';
	return on;
}

}

//-------------------------------------------------------------------------------------------------
// RA3AssignSlavesPower (CustomSageEngine, rules 4, E215 12-08, the 12-07 order's 9-2b ASSIGN_SLAVES: R48B-1 asl48; 7C6920, E1): see the header
//-------------------------------------------------------------------------------------------------
RA3AssignSlavesPower::RA3AssignSlavesPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3AssignSlavesPower::~RA3AssignSlavesPower()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3AssignSlavesPower::ra3On()
{
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(CSE_LOGIC_ENV("CSE_RA3_ASSIGN_SLAVES_OLD") && CSE_LOGIC_ENV("CSE_RA3_ASSIGN_SLAVES_OLD")[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** (7C6920, E1) the power as any first (7B5ED0: its recharge; whether it went off is not asked), then with a target each living slave
	(+0x471 bit 0 clear) with an attach module (6DDD60) told to take it (73B5E0: ra3AssignAtOnce, one without a parent picks at once), in
	the slave list's order (6DDDA0 -> vt+0x34: a copy).
	Not rules 4 (or =1): nothing at all, as the HEAD (no module there) */
//-------------------------------------------------------------------------------------------------
void RA3AssignSlavesPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if (!ra3On())
		return;
	RA3SpecialPowerModule::doSpecialPowerAtObject( obj, commandOptions );
	if (obj == nullptr)
		return;
	std::vector<ObjectID> slaves;
	RA3SpawnBehavior::slavesOf( getObject(), slaves );
	Int told = 0;
	for (ObjectID id : slaves)
	{
		Object *s = TheGameLogic->findObjectByID( id );
		RA3AttachUpdate *attach = s != nullptr && !s->isEffectivelyDead() ? RA3AttachUpdate::of( s ) : nullptr;
		if (attach == nullptr)
			continue;
		attach->ra3AssignAtOnce( obj );
		++told;
	}
	if (ra3AttachLog())
		fprintf(stderr, "[ra3asl] frame %u %u %s at %u %s: %d of %d slaves told to take it\n", TheGameLogic->getFrame(),
			(unsigned)getObject()->getID(), getObject()->getTemplate()->getName().str(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), (int)told, (int)slaves.size());
}

//-------------------------------------------------------------------------------------------------
void RA3AssignSlavesPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version (CustomSageEngine, rules 4, E215 12-08, 9-2b) */
//-------------------------------------------------------------------------------------------------
void RA3AssignSlavesPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3AssignSlavesPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
