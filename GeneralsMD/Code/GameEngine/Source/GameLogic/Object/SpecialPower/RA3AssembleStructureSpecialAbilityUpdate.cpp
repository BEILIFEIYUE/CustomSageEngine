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

#include "GameLogic/Module/RA3AssembleStructureSpecialAbilityUpdate.h"
#include "Common/Xfer.h"
#include "Common/BitFlagsIO.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"

void RA3AssembleStructureSpecialAbilityUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialAbilityUpdateModuleData::buildFieldParse(p);
}

RA3AssembleStructureSpecialAbilityUpdate::RA3AssembleStructureSpecialAbilityUpdate( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialAbilityUpdate( thing, moduleData )
{
}

RA3AssembleStructureSpecialAbilityUpdate::~RA3AssembleStructureSpecialAbilityUpdate() {}

//-------------------------------------------------------------------------------------------------
/** (7C6690) what it puts up is there, under construction, where the map lets it be (a building; anything else whatever it says); built or not, its unit
	* is TEMPORARILY_BUSY (BusyDuringAssembly) and shows ModelConditionsOnAssembly for NewObjectAssemblyTime. Then as any ability's */
void RA3AssembleStructureSpecialAbilityUpdate::trigger()
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3AssembleStructureSpecialAbilityUpdateModuleData();
	if( d->m_assemble.empty() )
		return;
	Object *obj = getObject();
	if( canAssembleThere() )
		assemble();
	else
		noteFailed( 0 );
	const UnsignedInt till = TheGameLogic->getFrame() + d->m_assemblyTime;
	if( d->m_busyDuringAssembly && d->m_assemblyTime > 0 )
		if( AIUpdateInterface *ai = obj->getAI() )
			RA3AIUpdateInterface::fromAI( ai )->ra3StartFreeze( till );
	const Int shown = d->m_assemblyCondition.isEmpty() ? -1 : ModelConditionFlags::getSingleBitFromName( d->m_assemblyCondition.str() );
	if( shown >= 0 && d->m_assemblyTime > 0 )
		RA3WeaponStatuses::setTimedCondition( obj, shown, till );
	RA3SpecialAbilityUpdate::trigger();
}


void RA3AssembleStructureSpecialAbilityUpdate::crc( Xfer *xfer ) { RA3SpecialAbilityUpdate::crc( xfer ); }
void RA3AssembleStructureSpecialAbilityUpdate::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	RA3SpecialAbilityUpdate::xfer( xfer );
}
void RA3AssembleStructureSpecialAbilityUpdate::loadPostProcess() { RA3SpecialAbilityUpdate::loadPostProcess(); }
