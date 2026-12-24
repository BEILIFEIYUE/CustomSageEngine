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

// RA3TemporaryOwnerSpecialPower.h -- Red Alert 3: mind control (TemporaryOwnerSpecialPower; 1.12: 7CB280, released 7B6410,
// told of another's taking it 6D7B50). Used at a unit (a squad's member: the squad), that unit defects to its user's
// player; the module keeps which one, and whose it was. One at a time: the one before goes back first. It goes back too
// when its user dies or is removed. Back: to the player it was taken from, if that one still plays; else it is killed.
// Once it defects to anyone else (a capture), it is nobody's to give back. SlaveStatus: on the unit from the taking to the
// giving back (727530); left on when another takes it (6D7B50 does not clear it).
// While it holds one, a connection line runs from its user to it (the ConnectionLineManager's: 7CB280 -> 5B7440, no bones;
// drawn by 5F3D40, RA3ModelDraw), selected or not.
// Switched on by an ActivateModuleSpecialAbilityUpdate (735320: TriggerType TARGET_OBJECT); Red Alert 3's
// ActivateModuleSpecialPower has no target to give (7C6670 -> 7098A0).
// Command & Conquer 3's is the same without SlaveStatus (CC3TemporaryOwnerSpecialPowerModule).
// (Not here: the id of a unit that replaces itself, 6D7AD0: who tells, not known.)

#pragma once

#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3TechUpgradeReceiver.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3TemporaryOwnerSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	std::vector<AsciiString> m_slaveStatus;	///< (+1C4)

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3TemporaryOwnerSpecialPower : public RA3SpecialPowerModule, public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TemporaryOwnerSpecialPower, "RA3TemporaryOwnerSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TemporaryOwnerSpecialPower, RA3TemporaryOwnerSpecialPowerModuleData )

public:
	RA3TemporaryOwnerSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return RA3SpecialPowerModule::getInterfaceMask() | (MODULEINTERFACE_DIE); }

	virtual DieModuleInterface *getDie() override { return this; }
	virtual void onDie( const DamageInfo *damageInfo ) override;
	virtual void onDelete() override;

	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;

	/// (7AEDB0, 650DC4) that object is about to defect: the one that holds it lets it go
	static void onDefecting( const Object *obj );

	/// the lines from each user to the one it holds, added to the tech upgrades' (both alive; drawing only reads)
	static void addConnectionLines( std::vector<RA3TechUpgradeReceiver::TechConnectionLine> &out );

protected:
	/// (5F3E2B..5F3E48) no line while its user is frozen or powered down by an EMP: Object+128's bits 206, 141
	virtual Bool hidesConnectionLine() const;

private:
	/// (7B6410, 660B84) the one it holds goes back
	void release();
	void setSlaveStatus( Object *obj, Bool on ) const;

	ObjectID m_controlled;	///< (+58; Command & Conquer 3: +54)
	Int m_ownerBefore;			///< (+5C) the index of the player it was taken from
};
