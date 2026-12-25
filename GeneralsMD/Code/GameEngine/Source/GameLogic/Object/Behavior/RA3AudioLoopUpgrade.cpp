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

#include "GameLogic/Module/RA3AudioLoopUpgrade.h"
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
// 14. RA3AudioLoopUpgrade (AudioLoopUpgrade, RAU 0x006EB1C0 / 0x006EB2C0)
// =================================================================================================
void RA3AudioLoopUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3UpgradeModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SoundToPlay", INI::parseAsciiString, nullptr, offsetof(RA3AudioLoopUpgradeModuleData, m_soundToPlay) },
		{ "KillAfterMS", INI::parseUnsignedInt, nullptr, offsetof(RA3AudioLoopUpgradeModuleData, m_killAfterMS) },
		{ "KillOnDeath", INI::parseBool, nullptr, offsetof(RA3AudioLoopUpgradeModuleData, m_killOnDeath) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3AudioLoopUpgrade::RA3AudioLoopUpgrade(Thing *thing, const ModuleData *moduleData)
	: RA3UpgradeModule(thing, moduleData)
{
}

RA3AudioLoopUpgrade::~RA3AudioLoopUpgrade()
{
	stopSound();
}

void RA3AudioLoopUpgrade::stopSound()
{
	if (m_playingHandle != 0 && TheAudio)
	{
		TheAudio->removeAudioEvent(m_playingHandle);
		m_playingHandle = 0;
	}
}

//-------------------------------------------------------------------------------------------------
/// (6DB720, E1) the one that still plays ends, its own begins. (KillAfterMS: nothing in Red Alert 3's data has it)
void RA3AudioLoopUpgrade::upgradeImplementation()
{
	stopSound();
	const AsciiString &sound = getRA3AudioLoopUpgradeModuleData()->m_soundToPlay;
	if (TheAudio == nullptr || sound.isEmpty())
		return;
	AudioEventRTS loop(sound, getObject()->getID());
	m_playingHandle = TheAudio->addAudioEvent(&loop);
}

void RA3AudioLoopUpgrade::undoUpgrade()
{
	stopSound();
}

void RA3AudioLoopUpgrade::onDelete()
{
	if (getRA3AudioLoopUpgradeModuleData()->m_killOnDeath)
		stopSound();
	RA3UpgradeModule::onDelete();
}

void RA3AudioLoopUpgrade::crc(Xfer *xfer) { RA3UpgradeModule::crc(xfer); }
void RA3AudioLoopUpgrade::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	RA3UpgradeModule::xfer(xfer);
}
void RA3AudioLoopUpgrade::loadPostProcess() { RA3UpgradeModule::loadPostProcess(); }

