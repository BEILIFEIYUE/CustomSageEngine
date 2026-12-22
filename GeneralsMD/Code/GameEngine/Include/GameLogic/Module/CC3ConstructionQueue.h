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

class RA3ConstructionQueue;

//-------------------------------------------------------------------------------------------------
// CC3ConstructionQueue -- C&C3 / Kane's Wrath construction yard queue module (not used by RA3/EP1)
//-------------------------------------------------------------------------------------------------
class CC3ConstructionQueueModuleData : public UpdateModuleData
{
public:
	std::vector<AsciiString> m_queues;

	static void buildFieldParse( MultiIniFieldParse &p );
};

class CC3ConstructionQueue : public UpdateModule, public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3ConstructionQueue, "CC3ConstructionQueue" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3ConstructionQueue, CC3ConstructionQueueModuleData )

public:
	CC3ConstructionQueue( Thing *thing, const ModuleData *moduleData );

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_DIE); }
	virtual DieModuleInterface *getDie() override { return this; }
	virtual void onDie( const DamageInfo *damageInfo ) override;
	virtual UpdateSleepTime update() override;

	RA3ConstructionQueue *getQueue() const { return m_queue; }
	static RA3ConstructionQueue *queueOf( const Object *obj );

private:
	RA3ConstructionQueue *m_queue;
};
