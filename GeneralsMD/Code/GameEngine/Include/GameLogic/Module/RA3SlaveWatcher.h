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

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/RA3UpgradeTemplate.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3SlaveWatcherModuleData : public UpdateModuleData
{
public:
	std::vector<AsciiString> m_removeUpgrades;
	Bool m_letSlaveLive = TRUE;
	Bool m_forceSameTeam = FALSE;
	Bool m_watchingSpawnedSlave = FALSE;
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;
	Bool m_ra3LetSlaveLive = TRUE;		///< (Route 1 R1-1 SLAVE_WATCHER_RA3: 0x7A29D0 +17) RA3 1.12 LetSlaveLive (Hammer Tank false)
	Bool m_ra3ShareUpgrades = FALSE;	///< (Route 1 R1-1 SLAVE_WATCHER_RA3: 0x77C980/0x77CA90 +16) RA3 1.12 ShareUpgrades
	std::vector<AsciiString> m_ra3GrantUpgrades; ///< (Route 1 R1-1 SLAVE_WATCHER_RA3: 0x77C980 +8) RA3 1.12 GrantUpgrade

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SlaveWatcher : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SlaveWatcher, "RA3SlaveWatcher" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SlaveWatcher, RA3SlaveWatcherModuleData )

public:
	RA3SlaveWatcher( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's slave watcher, if it has one
	static RA3SlaveWatcher *of(const Object *obj);

	/// a slave of its object (its RA3SlavedUpdate tells it)
	void addSlave(ObjectID slave);
	const std::vector<ObjectID> &slaves() const { return m_slaves; }
	Bool isWatchingSpawnedSlave() const { return getRA3SlaveWatcherModuleData()->m_watchingSpawnedSlave; }

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;
	virtual void onDelete( void ) override;

private:
	Bool ownSteps() const;
	UpdateSleepTime watchOne();
	std::vector<ObjectID> m_slaves;
	RA3UpgradeMaskType m_shared;	///< (+40) its object's upgrades as its slave has them (not saved: given once more after a load)
};
