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
// RA3SecondaryObjectListenerModule.h -- Red Alert 3's SecondaryObjectListenerModule
// (1:1 unified listener module for both container occupancy upgrades like IFV/Multigunner
// and leech weapon kill upgrades like Hammer Tank, matching retail 0x006E4B80).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/ContainModule.h"

#include <vector>

class WeaponObjectFilter;

//-------------------------------------------------------------------------------------------------
class RA3SecondaryObjectListenerModuleData : public BehaviorModuleData
{
public:
	struct Entry
	{
		AsciiString upgrade;
		const WeaponObjectFilter *filter = nullptr;
	};
	std::vector<Entry> m_entries;
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;
	UnsignedInt m_flags = 0;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SecondaryObjectListenerModule : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SecondaryObjectListenerModule, "RA3SecondaryObjectListenerModule" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SecondaryObjectListenerModule, RA3SecondaryObjectListenerModuleData )

public:
	RA3SecondaryObjectListenerModule( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	Bool knows( const Object *victim ) const;		///< (6E4CA0) one of its filters takes that one
	/// Notified when shooter's weapon with NotifyOwnerOnVictimDeath kills victim (Hammer Tank leech beam)
	static void notifyKill( Object *shooter, const Object *victim );

	/// Notified when rider enters or leaves container (IFV / Multigunner Turret)
	static void notifyPassengerChanged( Object *container, Object *rider, Bool entered, const ContainedItemsList &containList );

private:
	Bool passesSelfValidation() const;
	Bool aimsAt( const Object *victim ) const;
	void onKill( const Object *victim );
	void onKillOld( const Object *victim );
	void onPassengerChanged( Object *rider, Bool entered, const ContainedItemsList &containList );
	void onPassengerChangedOld( Object *rider, Bool entered, const ContainedItemsList &containList );

	Bool m_hasTaken = FALSE;		///< (+20) a kill has given it something: no other will
};
