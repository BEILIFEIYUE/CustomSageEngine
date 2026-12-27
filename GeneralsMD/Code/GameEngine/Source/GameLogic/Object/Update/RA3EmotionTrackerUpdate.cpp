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

#include "GameLogic/Module/RA3EmotionTrackerUpdate.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"

/** The original has more (756AA0 every four frames, 73C500, 4DB510, 4DE580, 4ED8E0, E1: an emotion begins only while its type is marked, 746890), and its
	* data use none of it (the compiled data of 1.12 and of Uprising, the maps' own too): the only two emotions are of the type CHEER, and nothing marks
	* CHEER. So none ever begins, nor does one here */
static RA3EmotionTrackerUpdate *findEmotionModule(const Object *obj)
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("RA3EmotionTrackerUpdate");
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
			return static_cast<RA3EmotionTrackerUpdate *>(*m);
	return nullptr;
}

void RA3EmotionTrackerUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RA3Emotions", INI::parseAsciiStringVector, nullptr, offsetof(RA3EmotionTrackerUpdateModuleData, m_emotions) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3EmotionTrackerUpdate::RA3EmotionTrackerUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3EmotionTrackerUpdate::~RA3EmotionTrackerUpdate() {}

void RA3EmotionTrackerUpdate::endEmotion()
{
	if (m_activeIdx < 0)
		return;
	Object *obj = getObject();
	const RA3EmotionTrackerUpdateModuleData *d = getRA3EmotionTrackerUpdateModuleData();
	const RA3GlobalSettings1C::EmotionTemplateData *tpl =
		(m_activeIdx < (Int)d->m_emotions.size())
			? RA3GlobalSettings1C::findEmotionTemplate(d->m_emotions[m_activeIdx].str())
			: nullptr;
	if (tpl && obj)
	{
		if (tpl->durationInactive > 0.0f && TheGameLogic)
		{
			if ((Int)m_cooldownUntil.size() <= m_activeIdx)
				m_cooldownUntil.resize(d->m_emotions.size(), 0u);
			const UnsignedInt cd = (UnsignedInt)(tpl->durationInactive * LOGICFRAMES_PER_SECONDS_REAL);
			if (cd > 0)
				m_cooldownUntil[m_activeIdx] = TheGameLogic->getFrame() + cd;
		}
		for (Int bit : tpl->clearOnEnd)
			obj->clearModelConditionState((ModelConditionFlagType)bit);
		for (Int bit : tpl->setOnEnd)
			obj->setModelConditionState((ModelConditionFlagType)bit);
	}
	if (obj && m_addedMod.isNotEmpty())
	{
		if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
			pool->remove(m_addedMod);
	}
	m_addedMod.clear();
	m_preventPlayerCmds = FALSE;
	m_activeIdx = -1;
	m_until = 0;
}

Bool RA3EmotionTrackerUpdate::ra3TriggerEmotion(Object *obj, Int emotionType)
{
	if (!obj || obj->isEffectivelyDead() || !RA3GlobalSettings1C::emotionTrackerOn() || !TheGameLogic)
		return FALSE;
	RA3EmotionTrackerUpdate *mod = findEmotionModule(obj);
	if (!mod)
		return FALSE;
	const RA3EmotionTrackerUpdateModuleData *d = mod->getRA3EmotionTrackerUpdateModuleData();
	if (d->m_emotions.empty())
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (mod->m_activeIdx >= 0)
	{
		if (mod->m_until != 0 && mod->m_until <= now)
			mod->endEmotion();
		else
			return FALSE;
	}
	const AIUpdateInterface *ai = obj->getAI();
	const Player *pl = obj->getControllingPlayer();
	const Bool isHuman = pl != nullptr && pl->getPlayerType() == PLAYER_HUMAN;
	for (size_t i = 0; i < d->m_emotions.size(); ++i)
	{
		const RA3GlobalSettings1C::EmotionTemplateData *tpl =
			RA3GlobalSettings1C::findEmotionTemplate(d->m_emotions[i].str());
		if (!tpl || tpl->type != emotionType)
			continue;
		if (i < mod->m_cooldownUntil.size() && now < mod->m_cooldownUntil[i])
			continue;
		if ((tpl->options & (RA3GlobalSettings1C::EMOTION_OPT_IGNORE_IF_IDLE | RA3GlobalSettings1C::EMOTION_OPT_IGNORE_IF_BUSY)) != 0)
		{
			if (!ai)
				continue;
			const Bool busy = !ai->isIdle() || ai->isMoving();
			if (busy && (tpl->options & RA3GlobalSettings1C::EMOTION_OPT_IGNORE_IF_BUSY) != 0)
				continue;
			if (!busy && (tpl->options & RA3GlobalSettings1C::EMOTION_OPT_IGNORE_IF_IDLE) != 0)
				continue;
		}
		if ((tpl->options & (RA3GlobalSettings1C::EMOTION_OPT_IGNORE_IF_AI | RA3GlobalSettings1C::EMOTION_OPT_IGNORE_IF_HUMAN)) != 0)
		{
			if (isHuman && (tpl->options & RA3GlobalSettings1C::EMOTION_OPT_IGNORE_IF_HUMAN) != 0)
				continue;
			if (!isHuman && (tpl->options & RA3GlobalSettings1C::EMOTION_OPT_IGNORE_IF_AI) != 0)
				continue;
		}
		if (tpl->enemyThreatComparison == RA3GlobalSettings1C::EMOTION_THREAT_VALID_IF_BELOW && 0 > tpl->enemyThreat)
			continue;
		if (tpl->enemyThreatComparison == RA3GlobalSettings1C::EMOTION_THREAT_VALID_IF_ABOVE && 0 < tpl->enemyThreat)
			continue;

		mod->m_activeIdx = (Int)i;
		const Int durFrames = (Int)(tpl->durationActive * LOGICFRAMES_PER_SECONDS_REAL);
		mod->m_until = durFrames > 0 ? (now + (UnsignedInt)durFrames) : (now + 1u);
		mod->m_preventPlayerCmds =
			(ai != nullptr &&
			 (tpl->aiState == 1 || (tpl->aiState >= 3 && tpl->aiState <= 5)) &&
			 (tpl->options & RA3GlobalSettings1C::EMOTION_OPT_PREVENT_PLAYER_COMMANDS) != 0) ? TRUE : FALSE;
		for (Int bit : tpl->clearOnStart)
			obj->clearModelConditionState((ModelConditionFlagType)bit);
		for (Int bit : tpl->setOnStart)
			obj->setModelConditionState((ModelConditionFlagType)bit);
		mod->m_addedMod.clear();
		if (tpl->attributeModifier.isNotEmpty())
		{
			if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
			{
				const Bool whileActive = (tpl->options & RA3GlobalSettings1C::EMOTION_OPT_ATTRMOD_WHILE_ACTIVE) != 0;
				const Int modFrames = whileActive ? 0 : (Int)(tpl->attributeModifierDuration * LOGICFRAMES_PER_SECONDS_REAL);
				if (pool->add(tpl->attributeModifier, modFrames) && whileActive)
					mod->m_addedMod = tpl->attributeModifier;
			}
		}
		const UnsignedInt due = mod->m_until > now ? mod->m_until : (now + 1u);
		TheGameLogic->friend_awakenUpdateModule(obj, mod, due);
		return TRUE;
	}
	return FALSE;
}

Bool RA3EmotionTrackerUpdate::ra3IsEmotionPreventingPlayerCommands(const Object *obj)
{
	if (!obj || !RA3GlobalSettings1C::emotionTrackerOn())
		return FALSE;
	const RA3EmotionTrackerUpdate *mod = findEmotionModule(obj);
	return mod && mod->m_activeIdx >= 0 && mod->m_preventPlayerCmds;
}

/// GGC_RA3_TEMP_EMOTION_OLD=1: it goes on to its end, as before
void RA3EmotionTrackerUpdate::ra3TemporaryStateCut(const Object *obj)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TEMP_EMOTION_OLD");
	RA3EmotionTrackerUpdate *mod = !(old != nullptr && old[0] == '1') && RA3GlobalSettings1C::emotionTrackerOn() ? findEmotionModule(obj) : nullptr;
	if (mod == nullptr || mod->m_activeIdx < 0)
		return;
	const std::vector<AsciiString> &emotions = mod->getRA3EmotionTrackerUpdateModuleData()->m_emotions;
	const RA3GlobalSettings1C::EmotionTemplateData *tpl =
		mod->m_activeIdx < (Int)emotions.size() ? RA3GlobalSettings1C::findEmotionTemplate(emotions[mod->m_activeIdx].str()) : nullptr;
	if (tpl != nullptr && tpl->aiState != 0)
		mod->endEmotion();
}

Int RA3EmotionTrackerUpdate::ra3ActiveEmotionIndex(const Object *obj)
{
	const RA3EmotionTrackerUpdate *mod = findEmotionModule(obj);
	return mod ? mod->m_activeIdx : -1;
}

UpdateSleepTime RA3EmotionTrackerUpdate::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_activeIdx >= 0 && (getObject()->isEffectivelyDead() || (m_until != 0 && m_until <= now)))
		endEmotion();
	if (m_until == 0)
		return UPDATE_SLEEP_FOREVER;
	return m_until > now ? UPDATE_SLEEP(m_until - now) : UPDATE_SLEEP_NONE;
}

Int RA3EmotionTrackerUpdate::getUpdatePhaseSlot() const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_EMOTION_PHASE_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1') ? 0 : UpdateModule::getUpdatePhaseSlot();
}

DisabledMaskType RA3EmotionTrackerUpdate::getDisabledTypesToProcess() const
{
	return m_until != 0 ? DISABLEDMASK_ALL : UpdateModule::getDisabledTypesToProcess();
}

void RA3EmotionTrackerUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

void RA3EmotionTrackerUpdate::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	UpdateModule::xfer( xfer );
	xfer->xferInt( &m_activeIdx );
	xfer->xferUnsignedInt( &m_until );
	xfer->xferBool( &m_preventPlayerCmds );
	xfer->xferAsciiString( &m_addedMod );
	UnsignedShort cds = (UnsignedShort)m_cooldownUntil.size();
	xfer->xferUnsignedShort( &cds );
	if (xfer->getXferMode() == XFER_LOAD)
		m_cooldownUntil.assign(cds, 0u);
	for (UnsignedInt &cd : m_cooldownUntil)
		xfer->xferUnsignedInt( &cd );
}

void RA3EmotionTrackerUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
