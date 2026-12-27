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

#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include <vector>

//-------------------------------------------------------------------------------------------------
// RA3OCLMonitorUpdate -- 1:1 module for OCLMonitorUpdate.xsd (0x007AB730 / 0x00771310)
//-------------------------------------------------------------------------------------------------
class RA3OCLMonitorUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_options = 0; ///< bit 0 MASTER, bit 1 KILL_WHEN_RELEASED, bit 2 RELEASE_WHEN_MASTER_CHANGES_TARGET
	std::vector<AsciiString> m_requiredMasterStatus;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3OCLMonitorUpdate : public UpdateModule, public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3OCLMonitorUpdate, "RA3OCLMonitorUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3OCLMonitorUpdate, RA3OCLMonitorUpdateModuleData )

public:
	RA3OCLMonitorUpdate( Thing *thing, const ModuleData *moduleData );
	/// let go: OCLMONITOR_MONITOR_RELEASED; dead at once if its own monitor has KILL_WHEN_RELEASED
	static void ra3Release( Object *o );

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_DIE); }

	virtual DieModuleInterface *getDie() override { return this; }
	virtual void onDie( const DamageInfo *damageInfo ) override;		///< (7576B0)
	virtual void onDisabledEdge( Bool nowDisabled ) override;			///< (771250)
	virtual void onDelete() override;									///< (7576D0)

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override;

	static Bool ra3MonitorTake(Object *owner, Object *made);
	static void ra3MonitorFiringOff(Object *master);
	/// (771250) obj begins to be TEMPORARILY_BUSY, which is none of the engine's types
	static void ra3NoteBusy( Object *obj );
	static Bool ra3MonitorOn();

private:
	UnsignedInt monitorStep();
	void ra3ReleaseAll();
	Bool ra3DisabledNow() const;

	std::vector<ObjectID> m_watched;
	ObjectID m_watchedTarget = INVALID_ID;
	UnsignedInt m_monitorDue = 0;
};
