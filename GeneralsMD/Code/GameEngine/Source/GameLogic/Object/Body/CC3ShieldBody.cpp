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

// ---------------------------------------------------------------------------
// CC3ShieldBody.cpp -- Command & Conquer 3 1.9 ShieldBody & ShieldBodyUpdate
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/CC3ActiveBody.h"
#include "GameLogic/Module/CC3ShieldBody.h"
#include "Common/SageAssetManager.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
CC3ShieldBody::CC3ShieldBody(Thing *thing, const ModuleData *moduleData)
	: RA3ShieldBody(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
CC3ShieldBody::~CC3ShieldBody()
{
}

//-------------------------------------------------------------------------------------------------
CC3ShieldBody *CC3ShieldBody::of(const Object *obj)
{
	return dynamic_cast<CC3ShieldBody *>(RA3ShieldBody::of(obj));
}

//-------------------------------------------------------------------------------------------------
void CC3ShieldBody::doDamageFX(const DamageInfo *damageInfo)
{
	SageAssetManager *mgr = (TheSageAssetManager && getObject())
		? SageAssetManager::forEngineName(getObject()->getTemplate()->getName().str()) : TheSageAssetManager;
	if (!CC3ActiveBody::cc3DamageFXOn(mgr))
	{
		RA3ShieldBody::doDamageFX(damageInfo);
		return;
	}
	CC3ActiveBody::doCC3DamageFX(getObject(), damageInfo, getCurDamageFXId(), nextDamageFXFrame(), lastDamageFXType());
}

//-------------------------------------------------------------------------------------------------
CC3ShieldBodyUpdate::CC3ShieldBodyUpdate(Thing *thing, const ModuleData *moduleData)
	: RA3ShieldBodyUpdate(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
CC3ShieldBodyUpdate::~CC3ShieldBodyUpdate()
{
}
