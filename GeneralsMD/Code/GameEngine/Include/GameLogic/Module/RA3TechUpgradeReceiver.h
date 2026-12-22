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

#include "Common/DisabledTypes.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/UpgradeModule.h"

#include <vector>

class Player;
class UpgradeTemplate;

//-------------------------------------------------------------------------------------------------
class RA3TechUpgradeReceiverModuleData : public BehaviorModuleData
{
public:
	AsciiString m_upgrade;
	Real m_radius;
	Bool m_rectangular;
	std::vector<AsciiString> m_sources;
	AsciiString m_fxLineBoneName;
	AsciiString m_radarDrawModule;
	Real m_radarRotateSpeed;
	Real m_radarRotateOffset;

	RA3TechUpgradeReceiverModuleData() : m_radius(0), m_rectangular(FALSE), m_radarRotateSpeed(0.1f), m_radarRotateOffset(0.0f) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3TechUpgradeReceiver : public CreateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TechUpgradeReceiver, "RA3TechUpgradeReceiver" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TechUpgradeReceiver, RA3TechUpgradeReceiverModuleData );

public:
	RA3TechUpgradeReceiver( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	virtual void onCreate() override {}
	virtual void onBuildComplete() override;
	/// OpenCNC (rules 4, E91 11-29, GD-5; 79B7D0, E1) taken: its source let go, the upgrade taken off, a source looked for again
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;

	/// OpenCNC (rules 4, E91 11-29, GD-5 / R42C-11) rules 4 and GGC_RA3_DEP_TECH_SOURCE_OLD not set: a receiver notes the source it
	/// took its upgrade from (79B450 / 79B240), looks again when it is EMP'd or paralysed (7ACFD0) or well again (7AD0D0), loses it
	/// when it is gone (79B360), and NeededUpgrade's code 6 (4D7C00) passes over what needs it while the source is broken
	static Bool ra3TechSourceOn();
	/// (GD-5; 6F8620) the receiver of `obj` that takes `u` (its Upgrade); none: null
	static RA3TechUpgradeReceiver *ra3ReceiverFor( const Object *obj, const UpgradeTemplate *u );
	/// (GD-5; 4D7C00's 6, E1) `obj` has `u`, u's Options & 3 (OBJECT_UPGRADE_PROJECTED: the Allied clearances), and its receiver of
	/// `u` has a broken source (741E70); FALSE unless ra3TechSourceOn
	static Bool ra3SourceBrokenFor( const Object *obj, const UpgradeTemplate *u );
	/// (GD-5) its Upgrade (an object upgrade), none: null
	const UpgradeTemplate *ra3Upgrade() const;
	/// (GD-5; 741E70, E1) its source none (0), gone, or disabled USER_PARALYZED / EMP (+0x26C & 6; ours: PARALYZED, EMP)
	Bool ra3SourceBroken() const;
	/// (GD-5; 79B450, E1) a source looked for: its own player's object within its reach (Radius; Rectangular: a square, STAND-IN:
	/// not turned with it), one of its Sources (STAND-IN: BE8FCC's filter as those names), not EMP'd (EMP, status 141
	/// POWERED_DOWN_EMP) nor frozen (206 UNDER_FROZEN), that has the upgrade: the first (its player's objects' order: STAND-IN
	/// for the area scan's) gives it the upgrade (if it has not got it) and is noted; none: as it was
	Bool ra3FindSource();
	ObjectID ra3SourceID() const { return m_ra3SourceID; }
	void ra3SetSource( ObjectID id ) { m_ra3SourceID = id; }
	const AsciiString &fxLineBoneName() const { return getRA3TechUpgradeReceiverModuleData()->m_fxLineBoneName; }
	struct TechConnectionLine
	{
		ObjectID sourceID;
		ObjectID receiverID;
		AsciiString sourceBone;
		AsciiString receiverBone;
	};
	static void collectActiveConnectionLines( std::vector<TechConnectionLine> &out );
	static Bool stepRadarForDrawModule( const Object *obj, const char *drawModuleTag, AsciiString &outBone, Real &outAngle );

private:
	ObjectID m_ra3SourceID;	///< (GD-5; the module's +0x34) where it took its upgrade from; INVALID_ID: none
	mutable Real m_radarAngle = 0.0f;
	mutable Real m_radarPrevSign = 0.0f;
	mutable ObjectID m_radarTrackID = INVALID_ID;
	mutable UnsignedInt m_radarStepFrame = 0;
};
