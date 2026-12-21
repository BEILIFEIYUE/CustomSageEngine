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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: Upgrade.h ////////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, March 2002
// Desc:   Upgrade system for players
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "Common/AudioEventRTS.h"
#include "Common/INI.h"
#include "Common/Snapshot.h"
#include "Common/BitFlags.h"

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class Player;
class Object;
class UpgradeTemplate;
enum NameKeyType CPP_11(: Int);
class Image;
enum AcademyClassificationType CPP_11(: Int);

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
enum UpgradeStatusType CPP_11(: Int)
{
	UPGRADE_STATUS_INVALID = 0,
	UPGRADE_STATUS_IN_PRODUCTION,
	UPGRADE_STATUS_COMPLETE
};

//The maximum number of upgrades.
// TheSuperHackers @tweak Stubbjax 22/01/2026 Increases max upgrade count from Generals:64, Zero Hour:128 to allow for more upgrades.
// A value of 512 was chosen to allow room for plenty of upgrades while also conserving memory.
#define UPGRADE_MAX_COUNT 512

typedef BitFlags<UPGRADE_MAX_COUNT, struct UpgradeMaskTypeTag>	UpgradeMaskType;

#define MAKE_UPGRADE_MASK(k) UpgradeMaskType(UpgradeMaskType::kInit, (k))
#define MAKE_UPGRADE_MASK2(k,a) UpgradeMaskType(UpgradeMaskType::kInit, (k), (a))
#define MAKE_UPGRADE_MASK3(k,a,b) UpgradeMaskType(UpgradeMaskType::kInit, (k), (a), (b))
#define MAKE_UPGRADE_MASK4(k,a,b,c) UpgradeMaskType(UpgradeMaskType::kInit, (k), (a), (b), (c))
#define MAKE_UPGRADE_MASK5(k,a,b,c,d) UpgradeMaskType(UpgradeMaskType::kInit, (k), (a), (b), (c), (d))

inline Bool TEST_UPGRADE_MASK( const UpgradeMaskType& m, Int index )
{
	return m.test( index );
}

inline Bool TEST_UPGRADE_MASK_ANY( const UpgradeMaskType& m, const UpgradeMaskType& mask )
{
	return m.anyIntersectionWith( mask );
}

inline Bool TEST_UPGRADE_MASK_MULTI( const UpgradeMaskType& m, const UpgradeMaskType& mustBeSet, const UpgradeMaskType& mustBeClear )
{
	return m.testSetAndClear( mustBeSet, mustBeClear );
}

inline Bool UPGRADE_MASK_ANY_SET( const UpgradeMaskType& m)
{
	return m.any();
}

inline void CLEAR_UPGRADE_MASK( UpgradeMaskType& m )
{
	m.clear();
}

inline void SET_ALL_UPGRADE_MASK_BITS( UpgradeMaskType& m )
{
	m.clear();
	m.flip();
}

inline void FLIP_UPGRADE_MASK( UpgradeMaskType& m )
{
	m.flip();
}


//-------------------------------------------------------------------------------------------------
/** A single upgrade *INSTANCE* */
//-------------------------------------------------------------------------------------------------
class Upgrade : public MemoryPoolObject,
								public Snapshot
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( Upgrade, "Upgrade" )

public:

	Upgrade( const UpgradeTemplate *upgradeTemplate );
	// virtual destructor prototypes provided by memory pool object

	/// get the upgrade template for this instance
	const UpgradeTemplate *getTemplate() const { return m_template; }

	// status access
	UpgradeStatusType getStatus() const { return m_status; }						///< get status
	void setStatus( UpgradeStatusType status ) { m_status = status; }		///< set the status

	// friend access methods
	void friend_setNext( Upgrade *next ) { m_next = next; }
	void friend_setPrev( Upgrade *prev ) { m_prev = prev; }
	Upgrade *friend_getNext() { return m_next; }
	Upgrade *friend_getPrev() { return m_prev; }

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	const UpgradeTemplate *m_template;	///< template this upgrade instance is based on
	UpgradeStatusType m_status;							///< status of upgrade
	Upgrade *m_next;				///< next
	Upgrade *m_prev;				///< prev

};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
enum UpgradeType CPP_11(: Int)
{
	UPGRADE_TYPE_PLAYER = 0,						// upgrade applies to a player as a whole
	UPGRADE_TYPE_OBJECT,								// upgrade applies to an object instance only

	NUM_UPGRADE_TYPES
};
extern const char *const TheUpgradeTypeNames[]; //Change above, change this!

//-------------------------------------------------------------------------------------------------
/** A single upgrade template definition */
//-------------------------------------------------------------------------------------------------
class UpgradeTemplate : public MemoryPoolObject
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( UpgradeTemplate, "UpgradeTemplate" )

public:

	UpgradeTemplate();
	// virtual destructor defined by memory pool object

	Int calcTimeToBuild( Player *player ) const;			///< time in logic frames it will take this player to "build" this UpgradeTemplate
	Int calcCostToBuild( Player *player ) const;			///< calc the cost to build this upgrade

	// field access
	void setUpgradeName( const AsciiString& name ) { m_name = name; }
	const AsciiString& getUpgradeName() const { return m_name; }
	void setUpgradeNameKey( NameKeyType key ) { m_nameKey = key; }
	NameKeyType getUpgradeNameKey() const { return m_nameKey; }
	const AsciiString& getDisplayNameLabel() const { return m_displayNameLabel; }
	const UpgradeMaskType& getUpgradeMask() const { return m_upgradeMask; }
	UpgradeType getUpgradeType() const { return m_type; }
	const AudioEventRTS* getResearchCompleteSound() const { return &m_researchSound; }
	const AudioEventRTS* getUnitSpecificSound() const { return &m_unitSpecificSound; }
	AcademyClassificationType getAcademyClassificationType() const { return m_academyClassificationType; }

	/** OpenCNC (Red Alert 3, 2026-10-30, the user's Advanced Clearance): whether `producer`'s player may research it now:
		every RA3RequiredObjects the player has (a building being put up counts, as for units), every RA3NeededUpgrades
		complete (an object upgrade: on `producer`). Without them (every Generals upgrade): yes. GGC_RA3_UPGRADE_PREREQ_OLD=1
		(at the import): none */
	Bool ra3Allows( const Object *producer ) const;
	Bool hasRA3Prerequisites() const { return !m_ra3RequiredObjects.empty() || !m_ra3NeededUpgrades.empty() || !m_ra3DepForbiddenUpgrades.empty() ||
	                                       !m_ra3DepForbiddenConditions.empty() || !m_ra3DepRequiredConditionsAny.empty() ||
	                                       !m_ra3DepRequiredStatusAny.empty() || m_ra3DepNeedsItself; }
	const std::vector<AsciiString>& getRA3RequiredObjects() const { return m_ra3RequiredObjects; }
	const std::vector<AsciiString>& getRA3NeededUpgrades() const { return m_ra3NeededUpgrades; }
	Bool getRA3DepNeedsItself() const { return m_ra3DepNeedsItself; }

	/// OpenCNC (E83 11-29, UG-6; 547140 / 4D7C00, E1 / E2) Red Alert 3's Options of it, one value (DO_NOT_TRANSFER 0,
	/// PERSISTS_IN_CAMPAIGN 1, NO_UPGRADE_DISCOUNT 2, OBJECT_UPGRADE_PROJECTED 3; not written: 0, as DO_NOT_TRANSFER); the
	/// original's readers test its bits (547140: & 2, no discount; 4D7C00: & 3). No reader here yet (GD-5)
	Int getRA3Options() const { return m_ra3Options; }

	/** OpenCNC (rules 4, MC-1 L1: GD-3 / GD-7 / GD-8; r41_result_A 2.2, E2: 4E2C10 -> 4DEA60 / 4D7E00 / 4D7E80;
	    claude_docs/gamedep_audit_1128.md) rules 4 and GGC_RA3_DEP_FORBIDMC_OLD not set: a GameDependency is read in full and
	    in the original's order, on the one object doing the thing (the building researching the upgrade, the unit using the
	    power, the factory making the unit): ForbiddenUpgrade, NeededUpgrade, RequiredObject, ForbiddenModelConditions /
	    RequiredModelConditionsAny, RequiredObjectStatusAny */
	static Bool ra3DepOn();
	/// (rules 4, MC-1; 4D7CC0, E2) none of `forbidden` had: a player upgrade by o's player (complete), an object upgrade by o
	static Bool ra3DepNoneOf( const Object *o, const std::vector<AsciiString> &forbidden );
	/// (rules 4, MC-1; 4D7E00 / 4D7E80, E2) o's model conditions and Red Alert 3 statuses: none of `forbiddenConditions` on,
	/// one of `requiredConditionsAny` on (when it names any), one of `requiredStatusAny` on (when it names any). Without a
	/// drawable a forbidden one counts as off, a required one as not met (STAND-IN: the original's bits are the object's)
	static Bool ra3DepConditionsAllow( const Object *o, const std::vector<AsciiString> &forbiddenConditions,
	                                   const std::vector<AsciiString> &requiredConditionsAny,
	                                   const std::vector<AsciiString> &requiredStatusAny );

	/// inventory pictures
	void cacheButtonImage();
	const Image* getButtonImage() const { return m_buttonImage; }

	/// INI parsing
	const FieldParse *getFieldParse() const { return m_upgradeFieldParseTable; }

	// friend access methods for the UpgradeCenter ONLY
	void friend_setNext( UpgradeTemplate *next ) { m_next = next; }
	void friend_setPrev( UpgradeTemplate *prev ) { m_prev = prev; }
	UpgradeTemplate *friend_getNext() { return m_next; }
	UpgradeTemplate *friend_getPrev() { return m_prev; }
	const UpgradeTemplate *friend_getNext() const { return m_next; }
	const UpgradeTemplate *friend_getPrev() const { return m_prev; }
	void friend_setUpgradeMask( UpgradeMaskType mask ) { m_upgradeMask = mask; }
	void friend_makeVeterancyUpgrade(VeterancyLevel v);
	friend class SageBinaryBinder;

protected:

	UpgradeType m_type;									///< upgrade type (PLAYER or OBJECT)
	AsciiString m_name;									///< upgrade name
	NameKeyType m_nameKey;							///< name key
	AsciiString m_displayNameLabel;			///< String manager label for UI display name
	Real m_buildTime;										///< database # for how long it takes to "build" this
	Int m_cost;													///< cost for production
	UpgradeMaskType m_upgradeMask;			///< Unique bitmask for this upgrade template
	AudioEventRTS	m_researchSound;			///< Sound played when upgrade researched.
	AudioEventRTS	m_unitSpecificSound;	///< Secondary sound played when upgrade researched.
	AcademyClassificationType m_academyClassificationType; ///< A value used by the academy to evaluate advice based on what players do.

	UpgradeTemplate *m_next;						///< next
	UpgradeTemplate *m_prev;						///< prev

	AsciiString m_buttonImageName;			///< "Queue" images to show in the build queue
	const Image *m_buttonImage;

	std::vector<AsciiString> m_ra3RequiredObjects;	///< OpenCNC (Red Alert 3): ra3Allows
	std::vector<AsciiString> m_ra3NeededUpgrades;
	std::vector<AsciiString> m_ra3DepForbiddenUpgrades;	///< OpenCNC (rules 4, MC-1 L1): read by ra3Allows under ra3DepOn
	std::vector<AsciiString> m_ra3DepForbiddenConditions;	///< (model conditions, the engine's names)
	std::vector<AsciiString> m_ra3DepRequiredConditionsAny;
	std::vector<AsciiString> m_ra3DepRequiredStatusAny;	///< (Red Alert 3's statuses)
	Bool m_ra3DepNeedsItself;	///< (its NeededUpgrade names itself: never researched)
	Int m_ra3Options;	///< OpenCNC (E83 11-29, UG-6): RA3UpgradeOptions (getRA3Options)

	/// INI field table
	static const FieldParse m_upgradeFieldParseTable[];		///< the parse table

};

//-------------------------------------------------------------------------------------------------
/** The upgrade center keeps some basic information about the possible upgrades */
//-------------------------------------------------------------------------------------------------
class UpgradeCenter : public SubsystemInterface
{
	friend class SageBinaryBinder;

public:

	UpgradeCenter();
	virtual ~UpgradeCenter() override;

	virtual void init() override;												///< subsystem interface
	virtual void reset() override;												///< subsystem interface
	virtual void update() override { }										///< subsystem interface

	UpgradeTemplate *firstUpgradeTemplate(); ///< return the first upgrade template
	const UpgradeTemplate *findUpgradeByKey( NameKeyType key ) const; ///< find upgrade by name key
	const UpgradeTemplate *findUpgrade( const AsciiString& name ) const; ///< find and return upgrade by name
	const UpgradeTemplate *findUpgrade( const char* name ) const; ///< find and return upgrade by name
	const UpgradeTemplate *findVeterancyUpgrade(VeterancyLevel level) const; ///< find and return upgrade by veterancy level

	UpgradeTemplate *newUpgrade( const AsciiString& name );				///< allocate, link, and return new upgrade

	/// does this player have all the necessary things to make this upgrade
	Bool canAffordUpgrade( Player *player, const UpgradeTemplate *upgradeTemplate, Bool displayReason = FALSE ) const;
	std::vector<AsciiString> getUpgradeNames() const;	// For WorldBuilder only!!!

	static void parseUpgradeDefinition( INI *ini );

protected:

	UpgradeTemplate *findNonConstUpgradeByKey( NameKeyType key );		///< find upgrade by name key

	void linkUpgrade( UpgradeTemplate *upgrade );			///< link upgrade to list
	void unlinkUpgrade( UpgradeTemplate *upgrade );		///< remove upgrade from list

	UpgradeTemplate *m_upgradeList;										///< list of all upgrades we can have
	Int m_nextTemplateMaskBit;												///< Each instantiated UpgradeTemplate will be given a Int64 bit as an identifier
	Bool buttonImagesCached;

};

// EXTERNALS //////////////////////////////////////////////////////////////////////////////////////
extern UpgradeCenter *TheUpgradeCenter;
