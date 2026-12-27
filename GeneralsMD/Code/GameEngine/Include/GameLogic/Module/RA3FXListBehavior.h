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
// RA3FXListBehavior.h -- Red Alert 3's FXListBehavior (1:1 module per XML
// <FXListBehavior>, handling onDeath (0), onDamaged (1), and onCreate (2)
// events in a single module instance, matching retail 0x007C1B20).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/DamageModule.h"
#include "GameLogic/Module/RA3DieModule.h"

#include <vector>

class SageFXList;
//-------------------------------------------------------------------------------------------------
class RA3FXListBehaviorModuleData : public RA3DieModuleData
{
public:
	enum EventIndex
	{
		EVENT_ON_DEATH = 0,
		EVENT_ON_DAMAGED = 1,
		EVENT_ON_CREATE = 2,
		EVENT_ON_TRANSITION_TO_DAMAGED = 3,		///< and 4, 5: to REALLYDAMAGED, to RUBBLE
		// (Command & Conquer 3, 5E349E..5E34F8: mind control)
		EVENT_ON_BECOMING_TEMPORARY_SLAVE = 6,
		EVENT_ON_BECOMING_TEMPORARY_OWNER = 7,
		EVENT_ON_ENDING_TEMPORARY_SLAVE = 8,
		EVENT_ON_ENDING_TEMPORARY_OWNER = 9,
		EVENT_ON_TERRAIN_COLLISION = 10,
		EVENT_ON_SHIELD_SPHERE_COLLISION = 11,
		EVENT_ON_SURFACING = 12,
		EVENT_ON_SUBMERGING = 13,
	};

	struct Event
	{
		Int index = EVENT_ON_DEATH;
		const SageFXList *fx = nullptr;
		Bool orientToObject = TRUE;
		Real minThreshold = 0.0f;
		Real maxThreshold = 0.0f;
		Bool forceObject = FALSE; ///< ForceUseDoFXObj
		Int direction = 4; ///< 0=Front, 1=Back, 2=Side, 3=Top, 4=Default
	};

	std::vector<Event> m_events;
	Bool m_hasDieMux = TRUE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3FXListBehavior : public RA3DieModule,
                          public DamageModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3FXListBehavior, "RA3FXListBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3FXListBehavior, RA3FXListBehaviorModuleData )

public:
	RA3FXListBehavior( Thing *thing, const ModuleData *moduleData );

	static Int getInterfaceMask() { return RA3DieModule::getInterfaceMask() | MODULEINTERFACE_DAMAGE; }

	virtual DamageModuleInterface *getDamage() override { return this; }

	// DieModuleInterface
	virtual void onDie( const DamageInfo *damageInfo ) override;

	// DamageModuleInterface
	virtual void onDamage( DamageInfo *damageInfo ) override;
	virtual void onHealing( DamageInfo * ) override {}
	virtual void onBodyDamageStateChange( const DamageInfo *damageInfo, BodyDamageType oldState, BodyDamageType newState ) override;

	/// Plays all onCreate (Index == 2) events across all RA3FXListBehavior modules on obj (called once after placement).
	/// Returns 2 if any FX played, 1 otherwise.
	static Int playCreateFX( const Object *obj );
	/// (Command & Conquer 3) the effects of that event on obj
	static void playEventFX( const Object *obj, Int index );
	/// (6E2F00, E1) a shot has gone off: its onTerrainCollision
	static void playImpactFX( const Object *shot );
	/// (6E2FB0, E1) a shield has caught it: its onShieldSphereCollision; without one its onDamaged, else its onDeath
	static void playShieldFX( const Object *shot );
	static Bool playFirst( const Object *obj, Int index );
	/// (744630 -> 6E30B0, 6E3130, E1) before its SURFACED or SUBMERGED goes on: its onSurfacing, its onSubmerging. GGC_RA3_SEA_FX_OLD=1: none
	static void playSeaFX( const Object *obj, Bool under );
};
