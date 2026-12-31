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
// CC3SalvagerInfo.h -- Kane's Wrath 1.02 kill/unit-cost bounty recycling module
// for Eradicator Hexapod (SalvagerInfo.xsd, asset 0xB47C1AC1, TypeDescriptor
// 0x00B793FC, ModuleHandler 0x006A3987, ctor 0x005EB4D7, BehaviorModule+16
// slot [49] +0xC4 = 0x0062B80D, Object::findSalvagerInfo 0x005F6969,
// Object::scoreTheKill 0x00661DAD -> Player::doSalvage 0x004ACC63 ->
// Object::getSalvageOrRefundValue 0x0060AD15 -> GlobalBonusObserver 0x0074D932
// -> InGameUI floating cash text 0x007F1DB6).
// Gated behind CSE_LOGIC_ENV("CSE_KW_SALVAGER_INFO_OLD").
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/BehaviorModule.h"

class Object;
class Player;

//-------------------------------------------------------------------------------------------------
class CC3SalvagerInfoModuleData : public BehaviorModuleData
{
public:
	/// KW 1.02 SalvagerInfoModuleData (20 bytes):
	/// +8 SalvageRadius (default 200.0f), +12 PercentageOfBountyRecycled (default 1.0f = 100%),
	/// +16 UseBountyNotUnitCost (default false).
	Real m_salvageRadius = 200.0f;
	Real m_percentageOfBountyRecycled = 1.0f;
	Bool m_useBountyNotUnitCost = FALSE;

	static void buildFieldParse( MultiIniFieldParse &p );
	static void parsePercentage( INI *ini, void *instance, void *store, const void *userData );
};

//-------------------------------------------------------------------------------------------------
class CC3SalvagerInfo : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3SalvagerInfo, "CC3SalvagerInfo" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3SalvagerInfo, CC3SalvagerInfoModuleData )

public:
	CC3SalvagerInfo( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return 0; }

	/// Active in Tiberium SAGE 2.0 games unless CSE_KW_SALVAGER_INFO_OLD=1.
	static Bool kwSalvagerInfoOn();

	/// KW 1.02 0x005F6969 -> BehaviorModule+16 slot [49] (+0xC4 = 0x0062B80D):
	/// returns the object's CC3SalvagerInfo module if present, else nullptr.
	static CC3SalvagerInfo *of( const Object *obj );

	Real getSalvageRadius() const { return getCC3SalvagerInfoModuleData()->m_salvageRadius; }
	Real getPercentageOfBountyRecycled() const { return getCC3SalvagerInfoModuleData()->m_percentageOfBountyRecycled; }
	Bool useBountyNotUnitCost() const { return getCC3SalvagerInfoModuleData()->m_useBountyNotUnitCost; }

	/// KW 1.02 0x0060AD15: returns BountyValue (if useBountyNotUnitCost) or BuildCost
	/// (0 for KINDOF_HORDE), scaled by hero XP progress when KINDOF_HERO (1 + curXP / nextReqXP).
	static UnsignedInt calcSalvageBaseValue( const Object *victim, Bool useBountyNotUnitCost );

	/// KW 1.02 0x004ACC63 (Player::doSalvage): checks !UNDER_CONSTRUCTION, 2D center-to-center
	/// distance <= SalvageRadius, ceil(PercentageOfBountyRecycled * baseValue), deposits cash
	/// with audio (0x004AC5E6) and emits floating "+$%d" over salvager (0x0074D932 -> 0x007F1DB6).
	static void doSalvageForObject( Player *salvagerOwner, Object *salvager, const Object *victim );

	/// KW 1.02 0x00661DAD..0x00661FD7 (Object::scoreTheKill salvage pass):
	/// resolves killer->whoScores(), requires ENEMIES, distinct players, !CLONED, !IGNORED_IN_GUI,
	/// victim status SUICIDE_BOMBER_HAS_TARGET (bit 107, set by AttributeModifier_Recyclotron),
	/// then scans all non-CLONED SALVAGER objects within 450.0f 2D center-to-center (flt_A81A4C).
	static void onObjectScoredKill( const Object *killer, const Object *victim );
	static void onObjectDied( const Object *killer, const Object *victim ) { onObjectScoredKill( killer, victim ); }
};
