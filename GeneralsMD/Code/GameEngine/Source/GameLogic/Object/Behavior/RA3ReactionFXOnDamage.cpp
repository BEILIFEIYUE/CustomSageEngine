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

#include "GameLogic/Module/RA3ReactionFXOnDamage.h"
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

namespace
{
void parseWeaponFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

/// Uprising's steps (its 1.0: 0x7AAF80, 0x7AB070, 0x6E6630, 0x6E65A0, E2). CSE_RAU_REACTION_FX_OLD=1: PercentDamagedThreshold taken as a share, not a percentage
/// (so none was ever crossed), whoever is unknown passes a SourceFilter, and that is not found in the data
Bool ownSteps()
{
	const char *old = CSE_LOGIC_ENV("CSE_RAU_REACTION_FX_OLD");
	return !(old != nullptr && old[0] == '1');
}
} // namespace

// =================================================================================================
// 5. RA3ReactionFXOnDamage (ReactionFXOnDamage, RAU 0x007AAF80 / 0x007AB070 / 0x006E6630)
// =================================================================================================
void RA3ReactionFXOnDamageModuleData::parseTrigger(INI *ini, void *, void *store, const void *userData)
{
	TriggerEntry e;
	e.isHealing = (userData != nullptr);
	const char *thrTok = ini->getNextToken();
	const char *cdTok = ini->getNextToken();
	const char *rstTok = ini->getNextToken();
	const char *voiceTok = ini->getNextToken();
	const char *sndTok = ini->getNextToken();
	if (!thrTok || !cdTok || !rstTok || !voiceTok || !sndTok)
		return;
	e.percentDamagedThreshold = (Real)atof(thrTok);
	e.cooldownFrames = (UnsignedInt)atoi(cdTok);
	e.resetTimerWhenBlocked = atoi(rstTok) != 0;
	if (strcmp(voiceTok, "-") != 0)
		e.voiceName = voiceTok;
	if (strcmp(sndTok, "-") != 0)
		e.soundName = sndTok;
	e.sourceFilter.parse(ini);
	static_cast<std::vector<TriggerEntry> *>(store)->push_back(e);
}

void RA3ReactionFXOnDamageModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	DamageModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "DamageTrigger", RA3ReactionFXOnDamageModuleData::parseTrigger, nullptr, offsetof(RA3ReactionFXOnDamageModuleData, m_triggers) },
		{ "HealingTrigger", RA3ReactionFXOnDamageModuleData::parseTrigger, reinterpret_cast<const void *>(1), offsetof(RA3ReactionFXOnDamageModuleData, m_triggers) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3ReactionFXOnDamage::RA3ReactionFXOnDamage(Thing *thing, const ModuleData *moduleData)
	: DamageModule(thing, moduleData)
{
	for (const RA3ReactionFXOnDamageModuleData::TriggerEntry &t : getRA3ReactionFXOnDamageModuleData()->m_triggers)
		m_readyFrames.push_back(ownSteps() ? t.cooldownFrames : 0);	// (0x6E65A0: the last time was frame 0)
}

RA3ReactionFXOnDamage::~RA3ReactionFXOnDamage() {}

void RA3ReactionFXOnDamage::evaluate(Bool healing, const DamageInfo *damageInfo)
{
	if (!damageInfo)
		return;
	Object *owner = getObject();
	const BodyModuleInterface *body = owner ? owner->getBodyModule() : nullptr;
	if (!body || body->getMaxHealth() <= 0.0f)
		return;

	const Real maxHp = body->getMaxHealth();
	const Real curHp = body->getHealth();
	const Real prevHp = body->getPreviousHealth();
	const Real curPct = curHp / maxHp;
	const Real prevPct = prevHp / maxHp;
	const Object *src = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
	const UnsignedInt now = TheGameLogic->getFrame();
	const RA3ReactionFXOnDamageModuleData *d = getRA3ReactionFXOnDamageModuleData();

	for (size_t i = 0; i < d->m_triggers.size(); ++i)
	{
		const RA3ReactionFXOnDamageModuleData::TriggerEntry &t = d->m_triggers[i];
		if (t.isHealing != healing)
			continue;
		const Bool own = ownSteps();
		if (own)
		{
			const Real line = t.percentDamagedThreshold * 0.01f;
			if (line != 0.0f && !(healing ? curPct > line && prevPct <= line : curPct < line && prevPct >= line))
				continue;
			if (t.sourceFilter.isSet() && (src == nullptr || !t.sourceFilter.matches(src, owner)))
				continue;
		}
		// RAU 0x006E6630: threshold 0 fires on any damage/heal; > 0 fires when health ratio crosses PercentDamagedThreshold
		else if (t.percentDamagedThreshold > 0.0f)
		{
			if (!healing)
			{
				if (!(prevPct > t.percentDamagedThreshold && curPct <= t.percentDamagedThreshold))
					continue;
			}
			else
			{
				if (!(prevPct < t.percentDamagedThreshold && curPct >= t.percentDamagedThreshold))
					continue;
			}
		}
		if (t.sourceFilter.isSet() && src && !t.sourceFilter.matches(src, owner))
			continue;
		if (own ? t.cooldownFrames != 0 && now <= m_readyFrames[i] : now < m_readyFrames[i])
		{
			if (t.resetTimerWhenBlocked)
				m_readyFrames[i] = now + t.cooldownFrames;
			continue;
		}
		m_readyFrames[i] = now + t.cooldownFrames;
		if (!t.soundName.isEmpty() && TheAudio)
		{
			AudioEventRTS ev(t.soundName, owner->getID());
			ev.setPosition(owner->getPosition());
			TheAudio->addAudioEvent(&ev);
		}
		if (!t.voiceName.isEmpty() && TheAudio)
		{
			const AudioEventRTS *perUnit = owner->getTemplate()->getPerUnitSound(t.voiceName);
			if (perUnit && !perUnit->getEventName().isEmpty())
			{
				AudioEventRTS ev = *perUnit;
				ev.setObjectID(owner->getID());
				ev.setPosition(owner->getPosition());
				TheAudio->addAudioEvent(&ev);
			}
		}
	}
}

void RA3ReactionFXOnDamage::onDamage(DamageInfo *damageInfo) { evaluate(FALSE, damageInfo); }
void RA3ReactionFXOnDamage::onHealing(DamageInfo *damageInfo) { evaluate(TRUE, damageInfo); }

void RA3ReactionFXOnDamage::crc(Xfer *xfer) { DamageModule::crc(xfer); }
void RA3ReactionFXOnDamage::xfer(Xfer *xfer)
{
	XferVersion v = 1;
	xfer->xferVersion(&v, 1);
	DamageModule::xfer(xfer);
	UnsignedShort count = (UnsignedShort)m_readyFrames.size();
	xfer->xferUnsignedShort(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		m_readyFrames.resize(count, 0);
	for (UnsignedShort i = 0; i < count; ++i)
		xfer->xferUnsignedInt(&m_readyFrames[i]);
}
void RA3ReactionFXOnDamage::loadPostProcess() { DamageModule::loadPostProcess(); }

