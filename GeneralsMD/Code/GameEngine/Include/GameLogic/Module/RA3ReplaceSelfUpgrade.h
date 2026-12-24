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

// RA3ReplaceSelfUpgrade.h -- an object becomes another one as an upgrade comes (ReplaceSelfUpgrade), and the ability that gives
// it that upgrade (GiveOrRestoreUpgradeSpecialPower): packing up and unpacking. Red Alert 3 1.12: 775BE0, 7CF420, 7BD650 and
// 76A8A0; none of its units has them. Command & Conquer 3's MCVs, rig and outpost trucks: CC3ReplaceSelfUpgrade.h.

#pragma once

#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3UpgradeModule.h"

class RA3UpgradeTemplate;

//-------------------------------------------------------------------------------------------------
class RA3ReplaceSelfUpgradeModuleData : public RA3UpgradeModuleData
{
public:
	std::vector<AsciiString> m_replaceWith;	///< ReplacementTemplate
	Real m_unpackTime = 0.0f;	///< NewObjectUnpackTime, seconds
	Bool m_ignoreTerrain = FALSE;	///< Options: IGNORE_TERRAIN_RESTRICTIONS
	Bool m_copyUpgrades = FALSE;	///< COPY_UPGRADES
	Bool m_busyDuringUnpack = FALSE;	///< DISABLE_DURING_UNPACK
	Bool m_checkRoom = FALSE;	///< CHECK_BUILD_ASSISTANT

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3ReplaceSelfUpgrade : public RA3UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ReplaceSelfUpgrade, "RA3ReplaceSelfUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ReplaceSelfUpgrade, RA3ReplaceSelfUpgradeModuleData )

public:
	RA3ReplaceSelfUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// (775BE0) not while there is no room for what it becomes
	virtual Bool wouldUpgrade( const RA3UpgradeMaskType &keyMask ) const override;
	/// (5DD15E) whether what it becomes may stand there
	Bool mayReplaceAt( const Coord3D &at ) const;

protected:
	virtual void upgradeImplementation() override;
	/// (7BD650, 636E4A) the new ones made, this one gone; skipIllegal: a building with no room is left out
	void replace( Bool skipIllegal );
	Bool hasRoom( const ThingTemplate *what, const Coord3D &at ) const;
};

//-------------------------------------------------------------------------------------------------
class RA3GiveOrRestoreUpgradeSpecialPowerModuleData : public RA3SpecialAbilityUpdateModuleData
{
public:
	AsciiString m_upgrade;	///< UpgradeToGive

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3GiveOrRestoreUpgradeSpecialPower : public RA3SpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3GiveOrRestoreUpgradeSpecialPower, "RA3GiveOrRestoreUpgradeSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3GiveOrRestoreUpgradeSpecialPower, RA3GiveOrRestoreUpgradeSpecialPowerModuleData )

public:
	RA3GiveOrRestoreUpgradeSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual Bool initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;

protected:
	virtual void onTriggered( Object *target, const Coord3D &at ) override;

private:
	const RA3UpgradeTemplate *upgrade() const;
	/// (5E6929) the upgrade would make another object of it, and there is no room for that
	Bool noRoom( const RA3UpgradeTemplate *what, const Coord3D &at ) const;
};
