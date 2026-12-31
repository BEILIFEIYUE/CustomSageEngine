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
#include "GameLogic/Module/RA3UpgradeModule.h"

#include "GameLogic/PartitionManager.h"	// IterOrderType

#include <vector>

class Player;
class RA3TechUpgradeReceiver;
class RA3UpgradeTemplate;

//-------------------------------------------------------------------------------------------------
class RA3TechUpgradeModuleData : public RA3UpgradeModuleData
{
public:
	Real m_radius;
	Bool m_rectangular;
	std::vector<AsciiString> m_objects;
	AsciiString m_fxLineBoneName;

	RA3TechUpgradeModuleData() : m_radius(0), m_rectangular(FALSE) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3TechUpgrade : public RA3UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TechUpgrade, "RA3TechUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TechUpgrade, RA3TechUpgradeModuleData );

public:
	RA3TechUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	/// whether a place is within its reach of that object (a circle, or a square)
	static Bool within(const Object *from, const Coord3D &pos, Real radius, Bool rectangular);
	static Bool ownSteps();
	static std::vector<Object *> reach(const Object *from, const Player *of, const std::vector<AsciiString> &things, Real radius, Bool rectangular, IterOrderType order);
	const AsciiString &fxLineBoneName() const { return getRA3TechUpgradeModuleData()->m_fxLineBoneName; }
	static const AsciiString &sourceBoneNameFor( const Object *sourceObj, const RA3UpgradeTemplate *u );

	/// CustomSageEngine (rules 4, E91 11-29, GD-5 / R42C-11; 7ACFD0 / 7AD0D0, E1) `obj`'s disable of that type came on or went off
	/// (Object::setDisabledUntil / clearDisabled): a tech source (one with this module) EMP'd or paralysed: the receivers whose
	/// source it is look again (none found: the upgrade kept, the source broken); well again: those within its reach without the
	/// upgrade or with a broken source look again. Only under RA3TechUpgradeReceiver::ra3TechSourceOn
	static void ra3NoteDisabled( Object *obj, DisabledType type, Bool on );
	/// (776430, E1) a receiver on the list of `source`'s module for that upgrade, or off it
	static Bool listsAllItServes();
	static Bool statusAfterNotice();
	static void noteServed( ObjectID source, const RA3UpgradeTemplate *upgrade, ObjectID receiver, Bool on );
	/// (7ACF20 -> 79B360; the slot +36 of a module's first table, which 7451D0 calls of all as the object goes, E1) gone (destroyed, sold): every
	/// receiver of its player within its reach loses what it hands on, and with it looks for another source (7AD1B0)
	virtual void onDelete() override;
	/// (7ACF50; the slot +40, which 779710 calls with the old player and the new, E1) taken: as gone for the old player's receivers, as handed on (79B240)
	/// for the new player's
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;

private:
	const RA3UpgradeTemplate *handsOn() const;
	template <class F> void eachInReach(const Player *of, F f) const;
	void sourceOut();
	std::vector<ObjectID> m_handedTo;		///< (+32) those it is the source of, in the order they came (78B520); not saved (6F8130)

	// RA3TechUpgradeOld.inl
	void upgradeImplementationOld();
	void ra3HandOnOld( const Player *player );
	void ra3TakeBackOld( const Player *player );
	void ra3SourceWellOld();
	static void ra3NoteDisabledOld( Object *obj, DisabledType type, Bool on );
	/// (GD-5) the objects of `player` within its reach that it hands on to
	std::vector<Object *> ra3InReach( const Player *player ) const;
	/// (GD-5) what it hands on that its object has (the object upgrades of its activation mask)
	std::vector<const RA3UpgradeTemplate *> ra3Gives() const;
	/// (GD-5; 79B240, E1) to the receivers of `player` within its reach: one without it, or whose source is broken and not this,
	/// takes it and this as its source
	void ra3HandOn( const Player *player );
	/// (GD-5; 79B360, E1) every receiver of `player` within its reach loses them; those whose source this was none
	void ra3TakeBack( const Player *player );
	/// (GD-5; 7AD0D0, E1) well again: the receivers within its reach without the upgrade or with a broken source look again
	void ra3SourceWell();

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return false; }
};
