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

// FILE: RA3Eva.cpp
// Desc: Red Alert 3's announcer (RA3Eva.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/ControlBar.h"
#include "GameClient/Eva.h"
#include "GameClient/RA3Commander.h"
#include "GameClient/RA3Eva.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Science.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Object.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Pathfinder.h"	// OpenCNC (E260 12-14, EVA_DETECTED) RA3Pathfinder::ra3Rules4Game
#include "Common/BuildAssistant.h"
#include "Common/SageAssetManager.h"
#include "Common/SageTokenized.h"
#include "Common/ThingFactory.h"
#include "Common/Upgrade.h"
#include "GameClient/Module/RA3SoundSelectorClientUpdate.h"
#include "GameClient/RA3AudioSettings4.h"
#include "GameClient/RA3UIData.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

void (*TheRA3EvaObserver)(const AsciiString &name, Bool played) = nullptr;

//-------------------------------------------------------------------------------------------------
Eva *Eva::create()
{
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return MSGNEW("GameClientSubsystem") RA3Eva;
	return MSGNEW("GameClientSubsystem") Eva;
}

//-------------------------------------------------------------------------------------------------
RA3Eva *RA3Eva::get()
{
	return TheEva != nullptr && TheGlobalData->m_ra3Only ? static_cast<RA3Eva *>(TheEva) : nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3Eva::RA3Eva()
{
	m_quietUntil = 0;

	// OpenCNC (Red Alert 3, R6.10 (3))
	m_ra3AvailableEvaKnown = FALSE;
	m_ra3LastLook = 0;
	m_ra3LookedFor = nullptr;
	m_ra3FirstDamagePos.zero();
	m_ra3FirstDamageFrame = 0;
	m_ra3HasFirstDamage = FALSE;
}

//-------------------------------------------------------------------------------------------------
RA3Eva::~RA3Eva()
{
	for (std::map<AsciiString, RA3EvaCheckInfo *>::iterator r = m_ra3Events.begin(); r != m_ra3Events.end(); ++r) {
		deleteInstance(r->second);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3Eva::reset()
{
	Eva::reset();
	m_quietUntil = 0;

	// OpenCNC (Red Alert 3, R6.10 (3))
	m_ra3Sighted.clear();
	m_ra3Detected.clear();
	m_ra3Available.clear();
	m_ra3AvailablePowers.clear();
	m_ra3AvailableEva.clear();
	m_ra3AvailableEvaKnown = FALSE;
	m_ra3LastLook = 0;
	m_ra3LookedFor = nullptr;
	m_ra3FirstDamagePos.zero();
	m_ra3FirstDamageFrame = 0;
	m_ra3HasFirstDamage = FALSE;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (Red Alert 3, R6.8 (2)): the announcement Red Alert 3 makes for one of the engine's messages, if any
void RA3Eva::playMessage(EvaMessage messageToTest, UnsignedInt currentFrame)
{
	if (m_ra3ForMessage[messageToTest].isNotEmpty())
		playRA3(m_ra3ForMessage[messageToTest]);
}

//-------------------------------------------------------------------------------------------------
void RA3Eva::processPlayingMessages(UnsignedInt currentFrame)
{
	// First pass, remove all the objects that can check after this frame.
	EvaCheckVecIt it;
	const char *evaFixOld = GGC_LOGIC_ENV("GGC_RA3_EVA_BUILD_COMPLETE_OPTIONS_OLD");
	const Bool ra3EvaFix = RA3Pathfinder::ra3Rules4Game() &&
		!(evaFixOld != nullptr && evaFixOld[0] == '1');
	for (it = m_checks.begin(); it != m_checks.end(); /* empty */) {
		// These are requests that will be available next frame because they've played.
		if (it->m_timeForNextCheck <= currentFrame + 1 && it->m_alreadyPlayed) {
			it = m_checks.erase(it);
			continue;
		}

		// These are requests that never got a chance to play and have since expired.
		// (IDA 0x00539760: play-before-expire so ExpirationTime=0 events queued on GameLogic frame F survive Eva::update on F+1)
		const UnsignedInt expireAt = it->m_triggeredOnFrame + it->m_evaInfo->m_framesToExpire;
		const Bool expired = ra3EvaFix ? (expireAt < currentFrame) : (expireAt <= currentFrame);
		if (expired && !it->m_alreadyPlayed) {
			it = m_checks.erase(it);
			continue;
		}

		++it;
	}

	// It's possible, although unlikely, that we removed everything in the list.
	if (m_checks.begin() == m_checks.end()) {
		return;
	}

	// If we're currently playing some audio, we're done.
	if (m_evaSpeech.isCurrentlyPlaying()) {
		return;
	}

	// OpenCNC (Red Alert 3): nor while a line of the map scripts' is
	if (RA3Scripts::speaking()) {
		return;
	}

	// OpenCNC (Red Alert 3, R6.8 (2)): nor while it is quiet after one (QuietTime)
	if (m_quietUntil > currentFrame) {
		return;
	}

	// Okay. No one is currently playing anything, so lets find an event and trigger it.
	EvaCheckVecIt storedIt = m_checks.end();

	UnsignedInt highestPriority = 0;
	for (it = m_checks.begin(); it != m_checks.end(); ++it) {
		// (OpenCNC: not before its time, TimeToWaitBeforePlaying)
		if (it->m_evaInfo->m_priority > highestPriority && !it->m_alreadyPlayed && it->m_triggeredOnFrame <= currentFrame) {
			storedIt = it;
			highestPriority = it->m_evaInfo->m_priority;
		}
	}

	// There wasn't anything waiting to play.
	if (storedIt == m_checks.end()) {
		return;
	}

	// We've got a winner!
	AsciiString side = rts::getObservedOrLocalPlayer()->getSide();
	Int numSides = storedIt->m_evaInfo->m_evaSideSounds.size();

  // clear it. If we can't find the side we want, don't play anything
  m_evaSpeech.setEventName(AsciiString::TheEmptyString);

	for (Int i = 0; i < numSides; ++i) {
		if (side.compareNoCase(storedIt->m_evaInfo->m_evaSideSounds[i].m_side) == 0) {
			// Its this one.
			if (!storedIt->m_evaInfo->m_evaSideSounds[i].m_soundNames.empty()) {
				Int soundToPlay = GameClientRandomValue(0, storedIt->m_evaInfo->m_evaSideSounds[i].m_soundNames.size() - 1);
				m_evaSpeech.setEventName(storedIt->m_evaInfo->m_evaSideSounds[i].m_soundNames[soundToPlay]);
			}
      break;
		}
	}
	if (ra3EvaFix && m_evaSpeech.getEventName().isEmpty() && _strnicmp(side.str(), "RAU", 3) == 0) {
		const AsciiString baseSide(side.str() + 3);
		for (Int i = 0; i < numSides; ++i) {
			if (baseSide.compareNoCase(storedIt->m_evaInfo->m_evaSideSounds[i].m_side) == 0) {
				if (!storedIt->m_evaInfo->m_evaSideSounds[i].m_soundNames.empty()) {
					Int soundToPlay = GameClientRandomValue(0, storedIt->m_evaInfo->m_evaSideSounds[i].m_soundNames.size() - 1);
					m_evaSpeech.setEventName(storedIt->m_evaInfo->m_evaSideSounds[i].m_soundNames[soundToPlay]);
				}
				break;
			}
		}
	}

	// Update the entry
	storedIt->m_alreadyPlayed = true;
	storedIt->m_timeForNextCheck = currentFrame + storedIt->m_evaInfo->m_framesBetweenChecks;

	// Now that we correctly filter messages, we need to set the player index for who should hear the
	// sound to the local player.
	m_evaSpeech.setPlayerIndex(m_localPlayer->getPlayerIndex());

	m_evaSpeech.setPlayingHandle(TheAudio->addAudioEvent(&m_evaSpeech));

	// OpenCNC (Red Alert 3, R6.8 (2)): quiet for a while after it; the ones it blocks are no longer waiting
	const RA3EvaCheckInfo *played = static_cast<const RA3EvaCheckInfo *>(storedIt->m_evaInfo);	// (all of m_checks are playRA3's)
	const AsciiString playedName = played->m_ra3Name;
	if (TheRA3EvaObserver)
		TheRA3EvaObserver(playedName, TRUE);
	if (playedName.isNotEmpty())
		RA3AudioSettings4::notifyEvaEventPlayed(playedName.str(), nullptr);
	if (played->m_framesQuiet > 0)
		m_quietUntil = currentFrame + played->m_framesQuiet;
	if (!played->m_ra3Blocks.empty()) {
		for (it = m_checks.begin(); it != m_checks.end(); /* empty */) {
			Bool blocked = FALSE;
			if (!it->m_alreadyPlayed)
				for (size_t b = 0; b < played->m_ra3Blocks.size(); ++b)
					if (played->m_ra3Blocks[b] == static_cast<const RA3EvaCheckInfo *>(it->m_evaInfo)->m_ra3Name)
						blocked = TRUE;
			if (blocked)
				it = m_checks.erase(it);
			else
				++it;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R6.8 (2)): a Red Alert 3 announcement defined from its data (RA3Game::importAudio) */
//-------------------------------------------------------------------------------------------------
RA3EvaCheckInfo *RA3Eva::newRA3Event(const AsciiString &name)
{
	if (name.isEmpty() || m_ra3Events.find(name) != m_ra3Events.end())
		return nullptr;
	RA3EvaCheckInfo *info = newInstance(RA3EvaCheckInfo);
	info->m_message = EVA_Invalid;
	info->m_ra3Name = name;
	m_ra3Events[name] = info;
	return info;
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (rules 4, E260 12-14, EVA_DETECTED) a game of rules 4 with GGC_RA3_EVA_DETECTED_OLD unset (the client's)
static Bool ra3EvaDetectedOn()
{
	static const Bool old = getenv("GGC_RA3_EVA_DETECTED_OLD") && getenv("GGC_RA3_EVA_DETECTED_OLD")[0] == '1';
	return !old && RA3Pathfinder::ra3Rules4Game();
}

//-------------------------------------------------------------------------------------------------
Bool RA3Eva::isTellingResult() const
{
	if (isSpeaking())
		return TRUE;
	for (const char *event : {"EnemyDefeated", "AllyDefeated", "LocalPlayerDefeated", "LocalPlayerVictorious"})
	{
		const auto misc = m_ra3Misc.find(AsciiString(event));
		if (misc == m_ra3Misc.end())
			continue;
		for (const auto &c : m_checks)
			if (!c.m_alreadyPlayed && static_cast<const RA3EvaCheckInfo *>(c.m_evaInfo)->m_ra3Name == misc->second)
				return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R6.10 (3)): what the local player sees and can build (Eva.h) */
//-------------------------------------------------------------------------------------------------
void RA3Eva::updateLooks(UnsignedInt frame)
{
	const UnsignedInt LOOK_FRAMES = LOGICFRAMES_PER_SECOND / 2;
	if (!TheGlobalData->m_ra3Only || !m_localPlayer || !TheThingFactory || frame < m_ra3LastLook + LOOK_FRAMES)
		return;
	m_ra3LastLook = frame;
	// the first look (for this player: one can observe another): nothing about what he sees and can build already
	const Bool first = m_ra3LookedFor != m_localPlayer;
	if (first)
	{
		m_ra3LookedFor = m_localPlayer;
		m_ra3Sighted.clear();
		m_ra3Detected.clear();
		m_ra3Available.clear();
		m_ra3AvailablePowers.clear();
	}
	// the enemy objects he sees: not in the shroud or the fog, not stealthed without being detected, not disguised (as
	// one of his own); a stealth unit he sees detected, once each time it is
	const Int me = m_localPlayer->getPlayerIndex();
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || !o->getControllingPlayer() || m_localPlayer->getRelationship(o->getTeam()) != ENEMIES)
			continue;
		const Bool stealthed = o->testStatus(OBJECT_STATUS_STEALTHED);
		const Bool detected = stealthed && o->testStatus(OBJECT_STATUS_DETECTED);
		if (!detected)
			m_ra3Detected.erase(o->getID());
		if (o->getShroudedStatus(me) != OBJECTSHROUD_CLEAR || (stealthed && !detected) || o->testStatus(OBJECT_STATUS_DISGUISED))
			continue;
		if (m_ra3Sighted.insert(o->getID()).second && !first)
		{
			// (0x538725; Uprising 0x53FCC6) his commander's word for it takes the place of the announcement
			if (RA3AudioSettings4::shouldAllowEnemySightedEva(o, m_localPlayer) && !RA3Commander::say(o->getControllingPlayer(), RA3Commander::FIRST_SEEN))
			{
				AsciiString overrideEv;
				if (RA3SoundSelectorClientUpdate::findEva(o, "enemyObjectSighted", overrideEv))
				{
					if (overrideEv.isNotEmpty())
						playRA3(overrideEv);
				}
				else
				{
					playRA3Of(o->getTemplate(), "enemyObjectSighted", nullptr);
				}
			}
		}
		// OpenCNC (rules 4, E260 12-14, the fourth cycle's no. 10 EVA_DETECTED: R51-09 = R51B-30, E2: the three readers of an object's
		// EvaEventArray (533100, 52FD40 / 531A50) are never asked for 17 detectedEnemy, 18 detectedAlly, 19 detectedOwner; a StealthDetectorUpdate
		// (774B20 -> 4F9A00 -> 4DC260) plays its ping, its FX and soundStealthOff only) the original never announces a detected stealth unit:
		// not played (EnemyStealthUnitDiscovered). The client's only. GGC_RA3_EVA_DETECTED_OLD=1 (and rules 2 / 3): as before
		if (ra3EvaDetectedOn())
			continue;
		if (detected && m_ra3Detected.insert(o->getID()).second && !first)
			playRA3Of(o->getTemplate(), "detectedEnemy", nullptr);
	}
	// what he can build now: what one of his finished buildings that make things (a factory, a construction yard) has a
	// command for, its prerequisites there (BuildAssistant::isPossibleToMakeUnit; not counting money or how many of it he
	// may have)
	const char *evaFixOld = GGC_LOGIC_ENV("GGC_RA3_EVA_BUILD_COMPLETE_OPTIONS_OLD");
	const Bool ra3EvaFix = RA3Pathfinder::ra3Rules4Game() && !(evaFixOld != nullptr && evaFixOld[0] == '1');
	std::vector<Object *> producers;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o->getControllingPlayer() == m_localPlayer && !o->isEffectivelyDead() && !o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
		    (o->getProductionUpdateInterface() || RA3ConstructionQueue::of(o)))
			producers.push_back(o);
	if (ra3EvaFix)
	{
		m_ra3AvailableEva.clear();
		for (const ThingTemplate *tt = TheThingFactory->firstTemplate(); tt; tt = tt->friend_getNextTemplate())
			if (RA3GameObjectTemplate::of(tt).hasEva("availableForProduction"))
				m_ra3AvailableEva.push_back(tt);
		m_ra3AvailableEvaKnown = TRUE;
	}
	else if (!m_ra3AvailableEvaKnown)
	{
		m_ra3AvailableEvaKnown = TRUE;
		for (const ThingTemplate *tt = TheThingFactory->firstTemplate(); tt; tt = tt->friend_getNextTemplate())
			if (RA3GameObjectTemplate::of(tt).hasEva("availableForProduction"))
				m_ra3AvailableEva.push_back(tt);
	}
	std::set<const ThingTemplate *> now;
	for (const ThingTemplate *tt : m_ra3AvailableEva)
		for (Object *o : producers)
			if (TheBuildAssistant->isPossibleToMakeUnit(o, tt))
			{
				now.insert(tt);
				break;
			}
	static const Bool log = getenv("RA3_LOG_LOOKS") != nullptr;
	if (log && first)
		fprintf(stderr, "[ra3looks] frame %u: %d of %d buildable\n", frame, (int)now.size(), (int)m_ra3AvailableEva.size());
	if (!first)
		for (const ThingTemplate *tt : now)
			if (m_ra3Available.find(tt) == m_ra3Available.end())
			{
				if (log)
					fprintf(stderr, "[ra3looks] frame %u: can build %s now\n", frame, tt->getName().str());
				playRA3Of(tt, "availableForProduction", nullptr);
			}
	m_ra3Available.swap(now);

	// OpenCNC (rules 4, Phase 1B-2: PlayerPowerManagerBehavior::OnAvailableEvaEvent 0x71CF70, client-only 0-CRC)
	const char *visOld = GGC_LOGIC_ENV("GGC_RA3_CLIENT_VISUAL_1B2_OLD");
	if (RA3Pathfinder::ra3Rules4Game() && !(visOld && visOld[0] == '1') && TheRA3PlayerTechStore)
	{
		const Object *book = RA3Player::of(m_localPlayer)->getRA3SpellBook() != INVALID_ID
			? TheGameLogic->findObjectByID(RA3Player::of(m_localPlayer)->getRA3SpellBook()) : nullptr;
		if (book && book->getTemplate())
		{
			struct PowerEvaPair
			{
				AsciiString powerName;
				AsciiString evaEvent;
				Bool hasReqTech;
				const RA3PlayerTech *reqTech;
				std::vector<const RA3PlayerTech *> forbiddenTechs;
			};
			static std::map<AsciiString, std::vector<PowerEvaPair> > s_bookCache;
			const AsciiString bookName = book->getTemplate()->getName();
			auto cit = s_bookCache.find(bookName);
			if (cit == s_bookCache.end())
			{
				std::vector<PowerEvaPair> pairs;
				if (SageAssetManager *mgr = SageAssetManager::forEngineName(bookName.str()))
				{
					Sage::ScopedGame sg(mgr->game());
					Sage::AssetDatabase &db = mgr->database();
					auto resolveRefAt = [&](const Sage::Asset *owner, uint32_t slot, const char *type) -> const Sage::Asset *
					{
						if (!owner || !owner->data || !slot || slot + 4 > owner->size)
							return nullptr;
						const uint32_t v = owner->u32(slot);
						const uint32_t tid = Sage::hash(type);
						if (v >= 1 && v <= owner->refCount && owner->refs && owner->refs[v - 1].typeId == tid)
							return db.find(tid, owner->refs[v - 1].instanceId);
						return v ? db.find(tid, v) : nullptr;
					};
					auto resolveRef = [&](const Sage::TokenObject &obj, const char *field, const char *type) -> const Sage::Asset *
					{
						if (const Sage::Asset *a = obj.getRef(field))
							return a;
						return resolveRefAt(obj.asset(), obj.offset(field), type);
					};
					auto findTech = [&](const Sage::Asset *pt) -> const RA3PlayerTech *
					{
						if (!pt)
							return nullptr;
						return TheRA3PlayerTechStore->findPlayerTech(pt->instanceName(), mgr->game());
					};
					const Sage::Asset *listed = mgr->find("GameObject", Sage::dataObjectName(bookName.str()).c_str());
					const Sage::Asset *go = listed ? db.find(listed->typeId, listed->instanceId) : nullptr;
					if (go && db.ensureData(go))
					{
						for (const Sage::TokenObject &b : Sage::TokenObject::root(*go).list("Behaviors"))
						{
							if (!b.isType("PlayerPowerManagerBehavior") && !b.isType("PlayerPowerManager"))
								continue;
							std::string evaStr;
							if (b.isStructure())
							{
								const Sage::XmlField *xf = b.view().field("OnAvailableEvaEvent");
								if (xf && xf->value == Sage::XV_STRING)
									evaStr = b.getString("OnAvailableEvaEvent");
							}
							if (evaStr.empty())
							{
								if (const Sage::Asset *ea = resolveRef(b, "OnAvailableEvaEvent", "EvaEvent"))
									evaStr = ea->instanceName();
							}
							if (evaStr.empty())
								continue;
							const Sage::Asset *spa = resolveRef(b, "SpecialPowerTemplate", "SpecialPowerTemplate");
							if (!spa || !db.ensureData(spa))
								continue;
							const Sage::TokenObject spt = Sage::TokenObject::root(*spa);
							if (!spt.valid())
								continue;
							PowerEvaPair pep;
							pep.powerName.set(spa->instanceName());
							pep.evaEvent.set(evaStr.c_str());
							pep.hasReqTech = spt.has("RequiredPlayerTech") ? TRUE : FALSE;
							pep.reqTech = pep.hasReqTech ? findTech(resolveRef(spt, "RequiredPlayerTech", "PlayerTech")) : nullptr;
							for (uint32_t off : spt.valueList("ForbiddenPlayerTech"))
							{
								if (const RA3PlayerTech *ft = findTech(resolveRefAt(spt.asset(), off, "PlayerTech")))
									pep.forbiddenTechs.push_back(ft);
							}
							pairs.push_back(pep);
						}
					}
				}
				cit = s_bookCache.emplace(bookName, std::move(pairs)).first;
			}
			std::set<AsciiString> availNow;
			for (const PowerEvaPair &pep : cit->second)
			{
				if (pep.hasReqTech && (pep.reqTech == nullptr || !RA3Player::of(m_localPlayer)->hasRA3Tech(pep.reqTech)))
					continue;
				Bool forbidden = FALSE;
				for (const RA3PlayerTech *ft : pep.forbiddenTechs)
				{
					if (ft != nullptr && RA3Player::of(m_localPlayer)->hasRA3Tech(ft))
					{
						forbidden = TRUE;
						break;
					}
				}
				if (forbidden)
					continue;
				availNow.insert(pep.powerName);
				if (!first && m_ra3AvailablePowers.find(pep.powerName) == m_ra3AvailablePowers.end())
					playRA3(pep.evaEvent);
			}
			m_ra3AvailablePowers.swap(availNow);
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R6.9 (3)): an object's own announcements of a type (Eva.h) */
//-------------------------------------------------------------------------------------------------
void RA3Eva::playRA3Of(const ThingTemplate *tt, const char *type, const Player *owner)
{
	if (!tt || !type || !TheGlobalData->m_ra3Only)
		return;
	if (owner && owner != rts::getObservedOrLocalPlayer())
		return;
	const std::vector<std::pair<AsciiString, AsciiString> > &eva = RA3GameObjectTemplate::of(tt).getEva();
	for (size_t i = 0; i < eva.size(); ++i)
		if (eva[i].first.compareNoCase(type) == 0)
			playRA3(eva[i].second);
}

void RA3Eva::playRA3Upgrade(const RA3UpgradeTemplate *upgrade, const char *type, const Player *owner)
{
	if (!upgrade || !type || !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return;
	const char *oldEnv = getenv("GGC_RA3_UPGRADE_UI_EVA_BAR_OLD");
	if (oldEnv && oldEnv[0] == '1')
		return;
	if (owner && owner != rts::getObservedOrLocalPlayer())
		return;
	AsciiString ev;
	if (_stricmp(type, "productionStarted") == 0)
		ev = !upgrade->getLocalPlayerProductionStartedEvaEvent().isEmpty() ? upgrade->getLocalPlayerProductionStartedEvaEvent() : AsciiString("Upgrading");
	else if (_stricmp(type, "buildOnHold") == 0)
		ev = !upgrade->getLocalPlayerBuildOnHoldEvaEvent().isEmpty() ? upgrade->getLocalPlayerBuildOnHoldEvaEvent() : AsciiString("BuildOnHold");
	else if (_stricmp(type, "buildCancelled") == 0)
		ev = !upgrade->getLocalPlayerBuildCancelledEvaEvent().isEmpty() ? upgrade->getLocalPlayerBuildCancelledEvaEvent() : AsciiString("BuildCancelled");
	if (!ev.isEmpty())
		playRA3(ev);
}

namespace
{
struct RA3SecondDamageAttrs
{
	AsciiString name;
	Real scanRange = 200.0f;
	UnsignedInt timeoutMs = 31000;
};

const RA3SecondDamageAttrs &ra3SecondDamageAttrsOf(const ThingTemplate *t)
{
	static std::map<const ThingTemplate *, RA3SecondDamageAttrs> s_cache;
	static const RA3SecondDamageAttrs s_default;
	if (!t || !TheSageAssetManager)
		return s_default;
	std::map<const ThingTemplate *, RA3SecondDamageAttrs>::const_iterator it = s_cache.find(t);
	if (it != s_cache.end() && it->second.name == t->getName())
		return it->second;
	RA3SecondDamageAttrs a;
	a.name = t->getName();
	if (SageAssetManager *mgr = SageAssetManager::forEngineName(t->getName().str()))
	{
		Sage::ScopedGame sg(mgr->game());
		Sage::AssetDatabase &db = mgr->database();
		const Sage::Asset *listed = mgr->find("GameObject", Sage::dataObjectName(t->getName().str()).c_str());
		const Sage::Asset *go = listed ? db.find(listed->typeId, listed->instanceId) : nullptr;
		if (go && db.ensureData(go))
		{
			const Sage::TokenObject root = Sage::TokenObject::root(*go);
			a.scanRange = root.getFloat("EvaEventSecondDamageFarFromFirstScanRange", 200.0f);
			const uint32_t rawTimeout = root.getU32("EvaEventSecondDamageFarFromFirstTimeoutMS", 31000u);
			a.timeoutMs = (rawTimeout > 0 && rawTimeout < 2000u) ? (rawTimeout * 1000u / 15u) : rawTimeout;
		}
	}
	RA3SecondDamageAttrs &slot = s_cache[t];
	slot = a;
	return slot;
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3Eva::playRA3About(const Object *obj, const char *ownerType, const char *allyType, const char *enemyType)
{
	Player *local = rts::getObservedOrLocalPlayer();
	const Player *owner = obj ? obj->getControllingPlayer() : nullptr;
	if (!local || !owner || !TheGlobalData->m_ra3Only)
		return;
	const Relationship r = local->getRelationship(obj->getTeam());
	const char *type = local == owner ? ownerType : r == ALLIES ? allyType : r == ENEMIES ? enemyType : nullptr;
	if (!type)
		return;
	AsciiString overrideEv;
	if (RA3SoundSelectorClientUpdate::findEva(obj, type, overrideEv))
	{
		if (overrideEv.isNotEmpty())
			playRA3(overrideEv);
	}
	else
	{
		playRA3Of(obj->getTemplate(), type, nullptr);
	}
	if (local == owner && TheGameLogic && strncmp(type, "damaged", 7) == 0)
	{
		const RA3SecondDamageAttrs &da = ra3SecondDamageAttrsOf(obj->getTemplate());
		const UnsignedInt now = TheGameLogic->getFrame();
		const UnsignedInt timeoutFrames = (UnsignedInt)((Real)da.timeoutMs * ((Real)LOGICFRAMES_PER_SECOND / 1000.0f) + 0.5f);
		const Coord3D *pos = obj->getPosition();
		if (pos)
		{
			if (m_ra3HasFirstDamage && now >= m_ra3FirstDamageFrame && now - m_ra3FirstDamageFrame <= timeoutFrames)
			{
				const Real dx = pos->x - m_ra3FirstDamagePos.x;
				const Real dy = pos->y - m_ra3FirstDamagePos.y;
				if (dx * dx + dy * dy > da.scanRange * da.scanRange)
				{
					playRA3Of(obj->getTemplate(), "secondDamageFarFromFirstOwner", nullptr);
					m_ra3FirstDamagePos = *pos;
					m_ra3FirstDamageFrame = now;
				}
			}
			else
			{
				m_ra3HasFirstDamage = TRUE;
				m_ra3FirstDamagePos = *pos;
				m_ra3FirstDamageFrame = now;
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R6.8 (2)): a Red Alert 3 announcement asked for (Eva.h) */
//-------------------------------------------------------------------------------------------------
void RA3Eva::playRA3(const AsciiString &name)
{
	if (!m_enabled || name.isEmpty() || !TheGameLogic)
		return;
	std::map<AsciiString, RA3EvaCheckInfo *>::const_iterator found = m_ra3Events.find(name);
	if (found == m_ra3Events.end())
	{
		if (TheRA3EvaObserver)
			TheRA3EvaObserver(name, FALSE);
		return;
	}
	// waiting already, or played and not to be again yet
	for (EvaCheckVecIt it = m_checks.begin(); it != m_checks.end(); ++it)
		if (it->m_evaInfo == found->second)
			return;
	if (TheRA3EvaObserver)
		TheRA3EvaObserver(name, FALSE);
	const UnsignedInt frame = TheGameLogic->getFrame();
	EvaCheck check;
	check.m_evaInfo = found->second;
	check.m_triggeredOnFrame = frame + found->second->m_framesToWait;
	check.m_timeForNextCheck = check.m_triggeredOnFrame + found->second->m_framesBetweenChecks;
	check.m_alreadyPlayed = FALSE;
	m_checks.push_back(check);
}

