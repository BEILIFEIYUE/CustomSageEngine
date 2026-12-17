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

// FILE: RA3EvaAnnounceClientUpdate.h /////////////////////////////////////////////////////////////
// OpenCNC (Red Alert 3, R6.8 (2)): what the announcer says about an object, to the local player by what he is to its
// owner (Owner: he is; Ally; Enemy).
//
// With a SpecialPowerTemplate (Red Alert 3's EvaAnnounceSpecialPowerReadyClientUpdate: "Iron Curtain ready"): when that
// power of the object becomes ready (JustMonitorPercentReady: when it is fully charged again; else: when it can be used
// again, not when it was ready to begin with).
// Without (Red Alert 3's EvaAnnounceClientCreate: "Warning: Iron Curtain detected"): once, Delay logic frames after the
// object is there (OnlyIfVisible: if the local player sees it then).
//
//   ClientUpdate = RA3EvaAnnounceClientUpdate ModuleTag_x
//     Owner = IronCurtainReady            (EvaEvent names; none: nothing said)
//     Ally = ...
//     Enemy = ...
//     SpecialPowerTemplate = RA3_SpecialPowerIronCurtain
//     JustMonitorPercentReady = Yes
//     Delay = 0
//     OnlyIfVisible = No
//   End
//
// Client only: nothing here touches the logic.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/ClientUpdateModule.h"

class SpecialPowerTemplate;
class Thing;

//-------------------------------------------------------------------------------------------------
class RA3EvaAnnounceClientUpdateModuleData : public ClientUpdateModuleData
{
public:
	AsciiString m_owner;
	AsciiString m_ally;
	AsciiString m_enemy;
	const SpecialPowerTemplate *m_specialPower;
	Bool m_justMonitorPercentReady;
	Bool m_checkPlayerPowerVisibility;
	UnsignedInt m_delay;            ///< logic frames
	Bool m_onlyIfVisible;
	Bool m_countAsFirstSighted;

	RA3EvaAnnounceClientUpdateModuleData() :
		m_specialPower(nullptr),
		m_justMonitorPercentReady(FALSE),
		m_checkPlayerPowerVisibility(FALSE),
		m_delay(0),
		m_onlyIfVisible(FALSE),
		m_countAsFirstSighted(FALSE)
	{}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3EvaAnnounceClientUpdate : public ClientUpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3EvaAnnounceClientUpdate, "RA3EvaAnnounceClientUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3EvaAnnounceClientUpdate, RA3EvaAnnounceClientUpdateModuleData)

public:
	RA3EvaAnnounceClientUpdate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	virtual void clientUpdate() override;

private:
	Int m_wasReady;             ///< -1: not looked yet
	UnsignedInt m_firstFrame;   ///< the logic frame it was first updated on (0: not yet)
	Bool m_done;
};
