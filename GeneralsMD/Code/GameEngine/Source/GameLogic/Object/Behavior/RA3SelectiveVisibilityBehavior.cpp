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

#include "PreRTS.h"

#include "Common/GameUtility.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/Module/RA3SelectiveVisibilityBehavior.h"
#include "Common/Energy.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include <algorithm>
#include <cmath>
#include "WWMath/DetMath.h"

// =================================================================================================
// 12. RA3SelectiveVisibilityBehavior (SelectiveVisibilityBehavior, RAU 0x00730750 / 0x00716E90)
// =================================================================================================
void RA3SelectiveVisibilityBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "AllowedMask", INI::parseUnsignedInt, nullptr, offsetof(RA3SelectiveVisibilityBehaviorModuleData, m_allowedMask) },
		{ "UpdateRate", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3SelectiveVisibilityBehaviorModuleData, m_updateRate) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3SelectiveVisibilityBehavior::RA3SelectiveVisibilityBehavior(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

RA3SelectiveVisibilityBehavior::~RA3SelectiveVisibilityBehavior() {}

#include "RA3SelectiveVisibilityBehaviorOld.inl"

/// (704F60, E1) drawn only for a viewer (the watched player, or the local one) whose relationship to it AllowedPlayers names, in the
/// XSD's order: enemies, neutrals, allies (its owner is one). No AllowedPlayers: its owner alone. When 1.12 looks again was not found:
/// every UpdateRate, as before
UpdateSleepTime RA3SelectiveVisibilityBehavior::update()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SELECTIVE_VIEW_OLD");
	if (!RA3ObjectExtension::isNew(old))
		return updateOld();

	const RA3SelectiveVisibilityBehaviorModuleData *d = getRA3SelectiveVisibilityBehaviorModuleData();
	const UnsignedInt ANYBODY = 0xFFFFFFFFu;	// the importer's for no AllowedPlayers
	const Object *obj = getObject();
	const Player *viewer = rts::getObservedOrLocalPlayer_Safe();
	Drawable *draw = obj->getDrawable();
	if (draw != nullptr && viewer != nullptr)
	{
		const Bool mine = obj->getControllingPlayer() == viewer;
		const Relationship relation = mine ? ALLIES : viewer->getRelationship(obj->getTeam());
		const Bool shown = d->m_allowedMask == ANYBODY ? mine : (d->m_allowedMask & (1u << relation)) != 0;
		draw->setDrawableHidden(!shown);
	}
	return UPDATE_SLEEP(std::max<UnsignedInt>(1, d->m_updateRate));
}

void RA3SelectiveVisibilityBehavior::crc(Xfer *xfer) { UpdateModule::crc(xfer); }
void RA3SelectiveVisibilityBehavior::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	UpdateModule::xfer(xfer);
}
void RA3SelectiveVisibilityBehavior::loadPostProcess() { UpdateModule::loadPostProcess(); }

