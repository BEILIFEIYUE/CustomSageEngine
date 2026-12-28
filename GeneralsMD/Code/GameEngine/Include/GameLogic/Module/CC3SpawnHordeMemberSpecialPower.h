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
// CC3SpawnHordeMemberSpecialPower.h -- Kane's Wrath 1.02 dynamic horde segment
// growth special power (SpawnHordeMemberSpecialPower.xsd, asset 0xA9778E00,
// TypeDescriptor 0x00B7D4F4, ModuleHandler 0x006A470D, ctor 0x0061DE77,
// dtor 0x0061DED0, canUse 0x00655CF6, doSpecialPower 0x0066964D,
// HordeContain::spawnNewMember 0x0069B849, RECHARGE_ALL_OBJECT_POWERS_ON_USE
// bit 26 at 0x00655F01 -> 0x005F652D -> 0x00600CB5 -> 0x0060024A).
// Gated behind GGC_LOGIC_ENV("GGC_KW_SPAWN_HORDE_MEMBER_OLD").
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3SpecialPowerModule.h"

#include <vector>

class RA3HordeContain;
class Object;

//-------------------------------------------------------------------------------------------------
class CC3SpawnHordeMemberSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	/// KW 1.02 SpawnEntryType (24 bytes per element at ModuleData +1060):
	/// +0 Object, +4 Count, +8 GrantUpgradeOnSpawn, +12 SpawnFX,
	/// +16 SpawnOffset (optional Coord2D*), +20 SpawnAtNextAvailableSpot.
	struct SpawnMemberEntry
	{
		AsciiString m_objectName;
		UnsignedInt m_count = 0;
		AsciiString m_grantUpgradeOnSpawn;
		AsciiString m_spawnFX;
		Coord2D m_spawnOffset = { 0.0f, 0.0f };
		Bool m_hasSpawnOffset = FALSE;
		Bool m_spawnAtNextAvailableSpot = FALSE;
	};

	std::vector<SpawnMemberEntry> m_spawnEntries;
	Bool m_allowBackwardsReformMovement = TRUE;	///< (+1068, XSD default true)

	static void buildFieldParse( MultiIniFieldParse &p );
	static void parseSpawnMemberEntry( INI *ini, void *instance, void *store, const void *userData );
};

//-------------------------------------------------------------------------------------------------
class CC3SpawnHordeMemberSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3SpawnHordeMemberSpecialPower, "CC3SpawnHordeMemberSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3SpawnHordeMemberSpecialPower, CC3SpawnHordeMemberSpecialPowerModuleData )

public:
	CC3SpawnHordeMemberSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// Active in Tiberium SAGE 2.0 games unless GGC_KW_SPAWN_HORDE_MEMBER_OLD=1.
	static Bool kwSpawnHordeMemberOn();

	/// KW 1.02 vt20[19] (+0x4C) = 0x00655CF6: checks KINDOF_HORDE, HordeContain capacity
	/// (curBodyCount + sum(entry.Count) <= maxSlots), then base SpecialPowerModule::canUse (0x0064130B).
	virtual Bool ra3CanUse( const Coord3D *at ) const override;

	/// KW 1.02 vt20[11] (+0x2C) = 0x0066964D: spawns segment(s) into HordeContain, grants
	/// GrantUpgradeOnSpawn (0x0063811F), plays SpawnFX (0x004B5F0D), then calls base
	/// SpecialPowerModule::doSpecialPower (0x006562C6 -> deducts Money and triggers bit 26 recharge).
	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;

	/// KW 1.02 SpecialPowerTemplateBitFlag bit 26 (RECHARGE_ALL_OBJECT_POWERS_ON_USE, 0x04000000):
	/// checks template flag (or raw binary SpecialPowerTemplate Flags bit 26 in Kane's Wrath).
	static Bool templateRechargesAllObjectPowers( const RA3SpecialPowerTemplate *sp );

	/// KW 1.02 0x00655F01 -> 0x005F652D -> 0x00600CB5 -> 0x0060024A:
	/// puts every non-player-power SpecialPowerModule on `obj` onto full recharge cooldown (1.0f).
	static void rechargeAllObjectPowers( Object *obj );

	/// Clean static hooks for RA3HordeContain (BannerCarrierPosition 0x0069BAF2,
	/// FollowTheLeader 0x00651F31, DestroyHordeOnBannerDeath 0x0068C1FB).
	static void makeBannerCarrier( RA3HordeContain *horde );
	static Bool placeFollowTheLeader( RA3HordeContain *horde );
	static void onBannerOrMemberDeath( RA3HordeContain *horde, ObjectID deadMember );

protected:
	virtual void onTriggerSpecialPower( const Coord3D *location ) override;

private:
	UnsignedInt totalMembersToSpawn() const;
	Bool hasRoomInHorde( const RA3HordeContain *horde ) const;

	template <typename H>
	static Int queryMaxBodySlots( const H *horde );

	template <typename H>
	static Int queryBodyMemberCount( const H *horde );

	template <typename H>
	static void applyBackwardsReformSetting( H *horde, Bool allowBackwards );

	template <typename H>
	static Object *spawnMemberInHorde( H *horde, Object *squad, const ThingTemplate *memberTmpl,
	                                   const Coord3D &basePos, Real baseAngle, Bool spawnAtNextSpot );

	template <typename H>
	static void makeBannerCarrierImpl( H *horde );

	template <typename H>
	static Bool placeFollowTheLeaderImpl( H *horde );

	template <typename H>
	static void onBannerOrMemberDeathImpl( H *horde, ObjectID deadMember );
};
