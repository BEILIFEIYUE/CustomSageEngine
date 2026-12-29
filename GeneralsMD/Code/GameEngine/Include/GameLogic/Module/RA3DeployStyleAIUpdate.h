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

// RA3DeployStyleAIUpdate.h -- the AI of a unit that unpacks to fight (DeployStyleAIUpdate). In Red Alert 3 1.12 (C4AB58) it is an
// AI like any other: nothing there makes an AIDeployState, and none of its units has it. Command & Conquer 3's does: CC3DeployStyleAIUpdate.
// ResetTurretBeforePacking, TurretsFunctionOnlyWhenDeployed, TurretsMustCenterBeforePacking, MustDeployToAttack and
// DeployedAttributeModifierName are not here: neither game's code reads them (Command & Conquer 3 1.9: 58C272, 58C368, 59BBDE,
// 59D9E3 are all that ask for this module's data, for its two times alone)

#pragma once

#include "GameLogic/Module/RA3AIUpdateInterface.h"

//-------------------------------------------------------------------------------------------------
class RA3DeployStyleAIUpdateModuleData : public RA3AIUpdateModuleData
{
public:
	Real m_unpackTime = 0.0f;	///< UnpackTime, seconds
	Real m_packTime = 0.0f;	///< PackTime, seconds
	Bool m_cannotUndeploy = FALSE;	///< KW 1.02 CannotUndeploy (+0x6C, 0x0061E383)

	static void buildFieldParse( MultiIniFieldParse &p );
};

//-------------------------------------------------------------------------------------------------
class RA3DeployStyleAIUpdate : public RA3AIUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DeployStyleAIUpdate, "RA3DeployStyleAIUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3DeployStyleAIUpdate, RA3DeployStyleAIUpdateModuleData )

public:
	RA3DeployStyleAIUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// (5C4077, 5C408F) in whole frames
	UnsignedInt getUnpackFrames() const { return (UnsignedInt)( getRA3DeployStyleAIUpdateModuleData()->m_unpackTime * LOGICFRAMES_PER_SECOND ); }
	UnsignedInt getPackFrames() const { return (UnsignedInt)( getRA3DeployStyleAIUpdateModuleData()->m_packTime * LOGICFRAMES_PER_SECOND ); }
	Bool cannotUndeploy() const { return getRA3DeployStyleAIUpdateModuleData()->m_cannotUndeploy; }
};
