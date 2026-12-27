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

#include "Common/ClientUpdateModule.h"

class Thing;

//-------------------------------------------------------------------------------------------------
// RA3EvaAnnounceClientCreate -- 1:1 module for EvaAnnounceClientCreate.xsd (retail 0x008785A0)
//-------------------------------------------------------------------------------------------------
class RA3EvaAnnounceClientCreateModuleData : public ClientUpdateModuleData
{
public:
	AsciiString m_owner;
	AsciiString m_ally;
	AsciiString m_enemy;
	UnsignedInt m_delay = 0;
	Bool m_onlyIfVisible = FALSE;
	Bool m_countAsFirstSighted = FALSE;
	Bool m_useObjectsPosition = FALSE;

	RA3EvaAnnounceClientCreateModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3EvaAnnounceClientCreate : public ClientUpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3EvaAnnounceClientCreate, "RA3EvaAnnounceClientCreate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3EvaAnnounceClientCreate, RA3EvaAnnounceClientCreateModuleData)

public:
	RA3EvaAnnounceClientCreate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	virtual void clientUpdate() override;

private:
	UnsignedInt m_firstFrame;
	Bool m_done;
};
