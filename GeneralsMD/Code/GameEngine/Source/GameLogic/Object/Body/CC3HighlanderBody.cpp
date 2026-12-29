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

// CC3HighlanderBody.cpp -- Command & Conquer 3: a body only unresistable damage takes to its end (HighlanderBody)

#include "PreRTS.h"

#include "GameLogic/Module/CC3ActiveBody.h"
#include "GameLogic/Module/CC3HighlanderBody.h"
#include "Common/SageAssetManager.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
CC3HighlanderBody::CC3HighlanderBody( Thing *thing, const ModuleData *moduleData )
	: RA3HighlanderBody( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3HighlanderBody::~CC3HighlanderBody()
{
}

//-------------------------------------------------------------------------------------------------
void CC3HighlanderBody::doDamageFX( const DamageInfo *damageInfo )
{
	SageAssetManager *mgr = (TheSageAssetManager && getObject())
		? SageAssetManager::forEngineName(getObject()->getTemplate()->getName().str()) : TheSageAssetManager;
	if (!CC3ActiveBody::cc3DamageFXOn(mgr))
	{
		RA3HighlanderBody::doDamageFX(damageInfo);
		return;
	}
	CC3ActiveBody::doCC3DamageFX(getObject(), damageInfo, getCurDamageFXId(), nextDamageFXFrame(), lastDamageFXType());
}
