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

#pragma once

#include "GameLogic/Damage.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class SageFXList;
class WeaponTemplate;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3LineSegmentDamageUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_nodeLifetime = 300;     ///< frames
	UnsignedInt m_damageInterval = 3;     ///< frames
	Real m_distance = 25.0f;
	Real m_damage = 0.0f;
	DamageType m_damageType = DAMAGE_EXPLOSION;
	DeathType m_deathType = DEATH_NORMAL;
	Real m_tolerance = 10.0f;
	Real m_maxHeight = 0.0f;
	std::vector<AsciiString> m_forbiddenDamageStatus;
	std::vector<AsciiString> m_requiredStatus;
	WeaponObjectFilter m_filter;
	const SageFXList *m_nodeFX = nullptr;
	const WeaponTemplate *m_weapon = nullptr;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3LineSegmentDamageUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3LineSegmentDamageUpdate, "RA3LineSegmentDamageUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3LineSegmentDamageUpdate, RA3LineSegmentDamageUpdateModuleData )

public:
	RA3LineSegmentDamageUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// (its trail goes on while it dies slowly)
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;

private:
	struct Node
	{
		Coord3D pos;
		UnsignedInt until = 0;
	};
	void hurt();

	std::vector<Node> m_nodes;
	UnsignedInt m_nextDamage;
};
