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

// RA3MinefieldBehavior.h -- mines (MinefieldBehavior; Red Alert 3 1.12: 7E0080, vtables C41600, C414AC; Command & Conquer 3
// 1.9: vtables A984C4, A983C4, the same code). Whoever DetonatedBy names sets one of its NumVirtualMines off where it stands:
// DetonationWeapon and DetonationFX there; the same one again only once it has moved RepeatDetonateMoveThresh. Its health is
// the mines that are left. (Zero Hour's has more: regeneration, its maker's death, scooting; these games' has none of it.)

#pragma once

#include <vector>

#include "Common/GameType.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/DamageModule.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/UpdateModule.h"

class SageFXList;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3MinefieldBehaviorModuleData : public UpdateModuleData
{
public:
	const WeaponTemplate *m_detonationWeapon = nullptr;	///< (+8)
	UnsignedInt m_detonatedBy = 0;						///< (+12) bits in the data's order: ALLIES ENEMIES NEUTRAL SAME_PLAYER
	const SageFXList *m_detonationFX = nullptr;			///< (+16)
	UnsignedInt m_numVirtualMines = 0;					///< (+20)
	Real m_repeatDetonateMoveThresh = 5.0f;				///< (+24)

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3MinefieldBehavior : public UpdateModule, public CollideModuleInterface, public DamageModuleInterface, public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MinefieldBehavior, "RA3MinefieldBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3MinefieldBehavior, RA3MinefieldBehaviorModuleData )

public:
	RA3MinefieldBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_COLLIDE) | (MODULEINTERFACE_DAMAGE) | (MODULEINTERFACE_DIE); }

	virtual CollideModuleInterface *getCollide() override { return this; }
	virtual DamageModuleInterface *getDamage() override { return this; }
	virtual DieModuleInterface *getDie() override { return this; }

	virtual void onDamage( DamageInfo *damageInfo ) override;
	virtual void onHealing( DamageInfo *damageInfo ) override { onDamage( damageInfo ); }
	virtual void onBodyDamageStateChange( const DamageInfo *, BodyDamageType, BodyDamageType ) override {}

	virtual void onDie( const DamageInfo *damageInfo ) override;

	virtual UpdateSleepTime update() override;

	virtual void onCollide( Object *other, const Coord3D *loc, const Coord3D *normal ) override;
	virtual Bool wouldLikeToCollideWith( const Object * ) const override { return FALSE; }
	virtual Bool isHijackedVehicleCrateCollide() const override { return FALSE; }
	virtual Bool isCarBombCrateCollide() const override { return FALSE; }
	virtual Bool isRailroad() const override { return FALSE; }
	virtual Bool isSalvageCrateCollide() const override { return FALSE; }
	virtual Bool isSabotageBuildingCrateCollide() const override { return FALSE; }

private:
	enum { MAX_IMMUNITY = 3 };
	struct Immune
	{
		ObjectID id;
		UnsignedInt collideTime;
	};
	struct Detonator
	{
		ObjectID id;
		Coord3D where;
	};

	UnsignedInt m_minesLeft;				///< (+44)
	Immune m_immunes[MAX_IMMUNITY];			///< (+48) those clearing mines, while they touch it
	std::vector<Detonator> m_detonators;	///< (+72)
	Bool m_ignoreDamage;					///< (+88) its own, to bring its health to the mines left

	void detonateOnce( const Coord3D &where );
	void showMinesLeft();
	UpdateSleepTime calcSleepTime() const;
};
