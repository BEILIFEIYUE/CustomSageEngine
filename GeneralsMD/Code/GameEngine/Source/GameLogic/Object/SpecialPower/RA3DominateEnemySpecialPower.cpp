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

#include "GameLogic/Module/RA3DominateEnemySpecialPower.h"
#include "Common/Xfer.h"
#include "Common/Player.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/Module/AIUpdate.h"

void RA3DominateEnemySpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialAbilityUpdateModuleData::buildFieldParse(p);
}

RA3DominateEnemySpecialPower::RA3DominateEnemySpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialAbilityUpdate( thing, moduleData )
{
}

RA3DominateEnemySpecialPower::~RA3DominateEnemySpecialPower() {}

//-------------------------------------------------------------------------------------------------
/** (7C7960) then its target is its owner's, or with none all those within DominateRadius are. (TriggerFX plays at its goal: with none that is the
	* map's corner, where nobody sees it. The original's, not played here) */
void RA3DominateEnemySpecialPower::trigger()
{
	RA3SpecialAbilityUpdate::trigger();
	Object *obj = getObject();
	if( Object *target = targetObject() )
	{
		dominate( target );
		return;
	}
	std::vector<Object *> around;
	{
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( obj, getRA3DominateEnemySpecialPowerModuleData()->m_dominateRadius, FROM_CENTER_2D );
		MemoryPoolObjectHolder hold( iter );
		for( Object *o = iter->first(); o != nullptr; o = iter->next() )
			if( !o->isEffectivelyDead() )
				around.push_back( o );
	}
	for( Object *o : around )
		dominate( o );
}

/// (7C77E0) not itself nor one of its own, what AttributeModifierAffects takes, done, and not in the air
void RA3DominateEnemySpecialPower::dominate( Object *target )
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3DominateEnemySpecialPowerModuleData();
	Object *obj = getObject();
	Player *owner = obj->getControllingPlayer();
	if( target == obj || owner == nullptr || target->getTeam() == obj->getTeam() || !d->m_dominateFilter.matches( target, obj ) ||
		target->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || target->isAirborneTarget() )
		return;
	target->setTeam( owner->getDefaultTeam() );
	if( AIUpdateInterface *ai = target->getAI() )
		RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI );
	if( d->m_dominatedFX != nullptr )
		SageFXList::doFXObj( d->m_dominatedFX, target );
}


void RA3DominateEnemySpecialPower::crc( Xfer *xfer ) { RA3SpecialAbilityUpdate::crc( xfer ); }
void RA3DominateEnemySpecialPower::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	RA3SpecialAbilityUpdate::xfer( xfer );
}
void RA3DominateEnemySpecialPower::loadPostProcess() { RA3SpecialAbilityUpdate::loadPostProcess(); }
