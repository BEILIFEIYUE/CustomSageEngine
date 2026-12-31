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
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/PartitionManager.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Pathfinder.h"	// CustomSageEngine (E260 12-14, EVA_DETECTED) RA3Pathfinder::ra3Rules4Game
#include "Common/BuildAssistant.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/ThingFactory.h"
#include "Common/Upgrade.h"
#include "GameClient/Module/RA3SoundSelectorClientUpdate.h"
#include "GameClient/RA3AudioSettings4.h"
#include "GameClient/DrawableExtension.h"
#include "GameClient/RA3TacticalUIData.h"
#include "GameClient/RA3UIData.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3PlayerPowerManagerBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3GameDependency.h"
#include "GameLogic/RA3LogicCommand.h"
#include "GameLogic/RA3LogicCommandSet.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Visibility.h"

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
static void drawableSeen(Drawable *draw);

RA3Eva::RA3Eva()
{
	m_quietUntil = 0;
	DrawableExtension::setSeenHook(drawableSeen);

	// CustomSageEngine (Red Alert 3, R6.10 (3))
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
	for (std::map<AsciiString, RA3EvaCheckInfo *>::iterator e = m_ra3Events.begin(); e != m_ra3Events.end(); ++e)
		e->second->forget();
	m_ra3Later.clear();
	m_ra3EndLines.clear();
	m_ra3QuietAfterEnd = FALSE;
	m_ra3Asked = 0;
	m_ra3ClockFrame = 0;

	// CustomSageEngine (Red Alert 3, R6.10 (3))
	m_ra3Sighted.clear();
	m_ra3Detected.clear();
	m_ra3Available.clear();
	m_ra3AvailablePowers.clear();
	m_ra3PowersFor = nullptr;
	m_ra3BuildListNext = 0;
	m_ra3BuildListSkip = 0;
	m_ra3BuildListAnew = TRUE;
	m_ra3AvailableEva.clear();
	m_ra3AvailableEvaKnown = FALSE;
	m_ra3LastLook = 0;
	m_ra3LookedFor = nullptr;
	m_ra3FirstDamagePos.zero();
	m_ra3FirstDamageFrame = 0;
	m_ra3HasFirstDamage = FALSE;
	m_ra3HurtUntil.clear();
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (Red Alert 3, R6.8 (2)): the announcement Red Alert 3 makes for one of the engine's messages, if any
void RA3Eva::playMessage(EvaMessage messageToTest, UnsignedInt currentFrame)
{
	if (m_ra3ForMessage[messageToTest].isNotEmpty())
		playRA3(m_ra3ForMessage[messageToTest]);
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_EVA_QUEUE_OLD=1 (and Command & Conquer 3, Kane's Wrath): the announcements wait and are blocked as before
static Bool evaQueueOn()
{
	static const Bool s_old = getenv("CSE_RA3_EVA_QUEUE_OLD") != nullptr && getenv("CSE_RA3_EVA_QUEUE_OLD")[0] == '1';
	return !s_old && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

//-------------------------------------------------------------------------------------------------
/** 539760 (E1), each time the client is updated: one is said when nothing is being said, then every announcement's two clocks run (the
	* original's in client frames, 1000 / 30 ms; ours by the logic frames since the last time), then those whose TimeToWaitBeforePlaying is
	* over begin to wait. Nothing is said in the first half second (539510) */
void RA3Eva::processPlayingMessages(UnsignedInt currentFrame)
{
	if (!evaQueueOn())
	{
		processPlayingMessagesOld(currentFrame);
		return;
	}
	if (m_ra3QuietAfterEnd && !m_evaSpeech.isCurrentlyPlaying() && !endLineWaits())
	{
		m_ra3QuietAfterEnd = FALSE;
		setEvaEnabled(FALSE);
		dropWaiting();		// (529CF0)
		return;
	}
	if (!m_evaSpeech.isCurrentlyPlaying() && !RA3Scripts::speaking() && currentFrame > (UnsignedInt)LOGICFRAMES_PER_SECOND / 2)
		sayNext();

	const Real passed = currentFrame > m_ra3ClockFrame ? (currentFrame - m_ra3ClockFrame) * 1000.0f / LOGICFRAMES_PER_SECOND : 0.0f;
	m_ra3ClockFrame = currentFrame;
	for (std::map<AsciiString, RA3EvaCheckInfo *>::iterator e = m_ra3Events.begin(); e != m_ra3Events.end(); ++e)
	{
		e->second->m_untilAgain -= passed;
		e->second->m_waitsFor -= passed;
	}
	while (!m_ra3Later.empty() && m_ra3Later.begin()->first <= currentFrame)
	{
		const Later later = m_ra3Later.begin()->second;
		m_ra3Later.erase(m_ra3Later.begin());
		beginToWait(later.event, later.hasPlace ? &later.place : nullptr);
	}
}

//-------------------------------------------------------------------------------------------------
/** 5390C0 (E1): the one that waits with the highest Priority, of the same the one asked for first. One whose side has no sound, or whose
	* sound is not played, counts as said all the same and the next one is tried. (Its first part, the lines the scripts say: RA3Scripts) */
void RA3Eva::sayNext()
{
	const Player *listener = rts::getObservedOrLocalPlayer();
	if (listener == nullptr)
		return;
	for (;;)
	{
		RA3EvaCheckInfo *next = nullptr;
		for (std::map<AsciiString, RA3EvaCheckInfo *>::iterator e = m_ra3Events.begin(); e != m_ra3Events.end(); ++e)
		{
			RA3EvaCheckInfo *event = e->second;
			if (event->m_waitsFor >= 0.0f && (next == nullptr || event->m_priority > next->m_priority ||
				(event->m_priority == next->m_priority && event->m_askedAs < next->m_askedAs)))
				next = event;
		}
		if (next == nullptr)
			return;
		said(next);

		const AsciiString side = listener->getSide();
		const EvaSideSounds *sounds = next->soundsOf(side);
		if (sounds == nullptr && _strnicmp(side.str(), "RAU", 3) == 0)	// (Uprising's sides beside Red Alert 3's: its own of that name)
			sounds = next->soundsOf(AsciiString(side.str() + 3));
		if (sounds == nullptr)
			continue;
		if (TheRA3EvaObserver)
			TheRA3EvaObserver(next->m_ra3Name, TRUE);
		m_evaSpeech.setEventName(sounds->m_soundNames[0]);
		m_evaSpeech.setPlayerIndex(listener->getPlayerIndex());
		m_evaSpeech.setPlayingHandle(TheAudio->addAudioEvent(&m_evaSpeech));
		if (m_evaSpeech.getPlayingHandle() < AHSV_FirstHandle)
			continue;
		RA3AudioSettings4::notifyEvaEventPlayed(next->m_ra3Name.str(), next->m_hasPlace ? &next->m_place : nullptr);
		return;
	}
}

//-------------------------------------------------------------------------------------------------
/** 52F840 (E1): it waits no more, and is not to be asked for again before the longer of its QuietTime and TimeBetweenEvents; no more so
	* are the ones it blocks (OtherEvaEventsToBlock), each for its own */
void RA3Eva::said(RA3EvaCheckInfo *event)
{
	event->rest();
	for (size_t i = 0; i < event->m_ra3Blocks.size(); ++i)
		if (RA3EvaCheckInfo *blocked = findRA3Event(event->m_ra3Blocks[i]))
			blocked->rest();
}

//-------------------------------------------------------------------------------------------------
/** 529E40 with 520880 (E1): asked for, it waits for ExpirationTime from now, anew when it waits already. Before its time it is not to be:
	* its rest is then QuietTime long again if that is the longer (the original compares its seconds with the milliseconds left) */
void RA3Eva::beginToWait(RA3EvaCheckInfo *event, const Coord3D *place)
{
	if (event->m_untilAgain <= 0.0f)
	{
		event->m_waitsFor = event->m_expiration * 1000.0f;
		event->m_hasPlace = place != nullptr;
		if (place != nullptr)
			event->m_place = *place;
		event->m_askedAs = m_ra3Asked;
	}
	else if (event->m_quiet > event->m_untilAgain)
		event->m_untilAgain = event->m_quiet * 1000.0f;
	++m_ra3Asked;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (Red Alert 3, R6.8 (2)): a Red Alert 3 announcement defined from its data (RA3Game::importAudio) */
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
/// CSE_RA3_EVA_LOOKS_OLD=1 (and Command & Conquer 3, Kane's Wrath): twice a second a look at every object there is, every template and the
/// spell book's data
static Bool evaLooksOn()
{
	static const Bool s_old = getenv("CSE_RA3_EVA_LOOKS_OLD") != nullptr && getenv("CSE_RA3_EVA_LOOKS_OLD")[0] == '1';
	return !s_old && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_EVA_QUEUE_OLD=1: what waits is in m_checks
Bool RA3Eva::isTellingResult() const
{
	if (isSpeaking() || endLineWaits())
		return TRUE;
	for (const auto &c : m_checks)
		if (!c.m_alreadyPlayed && m_ra3EndLines.count(static_cast<const RA3EvaCheckInfo *>(c.m_evaInfo)->m_ra3Name) != 0)
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// 5361B0 (E1) puts the EvaEventArray into a map by type, from its last entry to its first, and 840D40 keeps what is there already: of two of one type
/// the last counts (a construction yard's own after BaseStructure's). Empty: it has none. CSE_RA3_EVA_LAST_ENTRY_OLD=1: the first, and playRA3Of says them all
static AsciiString templatesAnnouncement(const ThingTemplate *tt, const char *type)
{
	const std::vector<std::pair<AsciiString, AsciiString> > &events = RA3GameObjectTemplate::of(tt).getEva();
	const Bool last = RA3ObjectExtension::isNew(getenv("CSE_RA3_EVA_LAST_ENTRY_OLD"));
	for (size_t i = 0; i < events.size(); ++i)
	{
		const std::pair<AsciiString, AsciiString> &e = events[last ? events.size() - 1 - i : i];
		if (e.first.compareNoCase(type) == 0)
			return e.second;
	}
	return AsciiString::TheEmptyString;
}

//-------------------------------------------------------------------------------------------------
/// 533100 (E1): the announcement of a type an object has: one of its client modules', else its template's
static AsciiString announcementOf(const Object *obj, const char *type)
{
	AsciiString event;
	if (RA3SoundSelectorClientUpdate::findEva(obj, type, event))
		return event;
	return templatesAnnouncement(obj->getTemplate(), type);
}

//-------------------------------------------------------------------------------------------------
/** 538540 (E1), from 542DF0: a drawable the fog or the shroud hid till now comes in sight. An enemy's calls out what it is, unless the
	* player sees another object of the same owner already that would say the same (535D50). Not here, for want of data: the types
	* onFirstSightingEnemy, onFirstSightingNonEnemy and enemyObjectSightedAfterRespawn, UseSlaverAsControlForEvaObjectSightedEvents and
	* PlayEnemySightedEventsOnlyFromNearbyUnits, which no object and no setting of the game has */
void RA3Eva::comesInSight(const Drawable *draw)
{
	const Object *obj = draw->getObject();
	const Player *viewer = rts::getObservedOrLocalPlayer();
	if (obj == nullptr || viewer == nullptr || TheGameLogic->getFrame() <= 5 || obj->isEffectivelyDead() || !RA3Visibility::isSeenAsEnemy(obj, viewer))
		return;
	const AsciiString event = announcementOf(obj, "enemyObjectSighted");
	const Player *owner = obj->getControllingPlayer();
	if (event.isEmpty() || owner == nullptr || RA3GameObjectTemplate::isNamedKindOf(obj->getTemplate(), "IGNORED_IN_GUI"))
		return;

	struct Another
	{
		const Object *than;
		const Player *viewer;
		const AsciiString *event;
		Bool found;
		static void look(Object *other, void *data)
		{
			Another *a = static_cast<Another *>(data);
			const Drawable *shown = other->getDrawable();
			if (a->found || other == a->than || shown == nullptr || const_cast<Drawable *>(shown)->getFullyObscuredByShroud() || other->isEffectivelyDead())
				return;
			a->found = announcementOf(other, "enemyObjectSighted").compareNoCase(*a->event) == 0 && RA3Visibility::isSeenAsEnemy(other, a->viewer) &&
				!RA3GameObjectTemplate::isNamedKindOf(other->getTemplate(), "IGNORED_IN_GUI");
		}
	} another = { obj, viewer, &event, FALSE };
	owner->iterateObjects(Another::look, &another);
	// (538725; Uprising 53FCC6) his commander's word for it takes the place of the announcement
	if (!another.found && !RA3Commander::say(obj->getControllingPlayer(), RA3Commander::FIRST_SEEN))
		playRA3(event, obj->getPosition());
}

//-------------------------------------------------------------------------------------------------
/// Drawable::setFullyObscuredByShroud (0x538540, E1 + E2)
static void drawableSeen(Drawable *draw)
{
	if (RA3Player::pausePersonalityOn() && draw != nullptr && draw->getTemplate() != nullptr &&
	    TheGameLogic != nullptr && TheGameLogic->getFrame() > 5)
	{
		// (0x538595..0x5385F0, E1 + E2) before dead / enemy / IGNORED_IN_GUI checks, mark the object's owner as scouted for the viewer
		const Object *obj = draw->getObject();
		const Player *owner = obj != nullptr ? obj->getControllingPlayer() : nullptr;
		Player *viewer = rts::getObservedOrLocalPlayer();
		if (owner != nullptr && viewer != nullptr)
			if (RA3Player *vp = RA3Player::of(viewer))
				vp->setRA3ScoutedPlayer(owner->getPlayerIndex());
	}
	if (RA3Eva *eva = evaLooksOn() ? RA3Eva::get() : nullptr)
		eva->comesInSight(draw);
}

//-------------------------------------------------------------------------------------------------
/** 6C9880 (E1), LocalBuildListMonitor: what the player's objects can make, by their command sets and what each needs; what was not there the
	* time before is called out. Whether it has power is not asked (84A0E0 with 0: its +8): it is no news when the power is back.
	* CSE_RA3_BUILDLIST_POWER_OLD=1: it is. The first times of a game, and after he watches another player, it only takes note. 542DF0: every 8th client
	* frame (TimeBetweenUpdates less the fraction, then one more), 30 a second */
void RA3Eva::watchBuildList(UnsignedInt frame)
{
	const RA3TacticalUIData::LocalBuildListMonitorSpec &monitor = RA3TacticalUIData::localBuildListMonitor();
	const UnsignedInt CLIENT_FRAMES = 30 / LOGICFRAMES_PER_SECOND;
	if (frame < m_ra3BuildListNext)
		return;
	m_ra3BuildListNext = frame + ((UnsignedInt)(monitor.timeBetweenUpdatesSec * 30.0f) + CLIENT_FRAMES) / CLIENT_FRAMES;

	if (m_ra3BuildListAnew)
		m_ra3BuildListSkip = std::max((Int)monitor.updatesToSkipAfterStart, 2);
	else if (m_ra3LookedFor != m_localPlayer)
		m_ra3BuildListSkip = std::max(m_ra3BuildListSkip, std::max((Int)monitor.updatesToSkipAfterTargetPlayerChanges, 2));
	m_ra3BuildListAnew = FALSE;
	m_ra3LookedFor = m_localPlayer;

	// (84A270, 84A0E0: not of one that is being built, nor of one that works only once it has unpacked)
	struct Producers
	{
		static void look(Object *obj, void *data)
		{
			if (obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || (RA3WeaponStatuses::isOn(obj, "UNPACKING") &&
					RA3GameObjectTemplate::isNamedKindOf(obj->getTemplate(), "ACTIVATE_AFTER_UNPACK")))
				return;
			const RA3LogicCommandSet *set = TheRA3LogicCommandSetStore != nullptr ? TheRA3LogicCommandSetStore->findForObject(obj) : nullptr;
			if (set == nullptr)
				return;
			const Bool power = RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_BUILDLIST_POWER_OLD"));
			for (const RA3LogicCommand *command : set->getCommands())
			{
				const ThingTemplate *made = command != nullptr && command->isUnitOrStructureBuild() ? command->getThingTemplate() : nullptr;
				const RA3GameDependency *needs = made != nullptr ? RA3GameDependency::findForTemplate(made) : nullptr;
				if (made != nullptr && (needs == nullptr || needs->evaluate(obj, nullptr, power) == RA3GameDependency::DEP_OK))
					static_cast<std::set<const ThingTemplate *> *>(data)->insert(made);
			}
		}
	};
	std::set<const ThingTemplate *> now;
	m_localPlayer->iterateObjects(Producers::look, &now);
	if (m_ra3BuildListSkip > 0)
		--m_ra3BuildListSkip;
	else
		for (const ThingTemplate *made : now)
			if (m_ra3Available.find(made) == m_ra3Available.end())
				playRA3Of(made, "availableForProduction", nullptr);
	m_ra3Available.swap(now);
}

//-------------------------------------------------------------------------------------------------
/** 71CF70, 71CF00 (E1): a PlayerPowerManager of his spell book whose power he has got the technology for says so (its power's
	* RequiredPlayerTech and ForbiddenPlayerTech). The original looks when a technology comes or goes, ours every frame */
void RA3Eva::watchPowers()
{
	const RA3Player *player = RA3Player::of(m_localPlayer);
	Object *book = player->getRA3SpellBook() != INVALID_ID ? TheGameLogic->findObjectByID(player->getRA3SpellBook()) : nullptr;
	if (book == nullptr)
		return;
	static const NameKeyType s_key = NAMEKEY("RA3PlayerPowerManagerBehavior");
	const ModuleInfo &info = book->getTemplate()->getBehaviorModuleInfo();
	std::set<AsciiString> now;
	for (Int i = 0; i < info.getCount(); ++i)
	{
		if (info.getNthData(i) == nullptr || NAMEKEY(info.getNthName(i)) != s_key)
			continue;
		const RA3PlayerPowerManagerBehaviorModuleData *data = static_cast<const RA3PlayerPowerManagerBehaviorModuleData *>(info.getNthData(i));
		const RA3SpecialPowerTemplate *power = data->m_specialPowerTemplate;
		if (power == nullptr || (power->getRequiredPlayerTech() != nullptr && !player->hasRA3Tech(power->getRequiredPlayerTech())))
			continue;
		Bool forbidden = FALSE;
		for (const RA3PlayerTech *tech : power->getForbiddenPlayerTechs())
			forbidden = forbidden || (tech != nullptr && player->hasRA3Tech(tech));
		if (forbidden)
			continue;
		now.insert(power->getName());
		if (m_ra3PowersFor == m_localPlayer && m_ra3AvailablePowers.find(power->getName()) == m_ra3AvailablePowers.end())
			playRA3(data->m_onAvailableEvaEvent);
	}
	m_ra3PowersFor = m_localPlayer;
	m_ra3AvailablePowers.swap(now);
}

//-------------------------------------------------------------------------------------------------
void RA3Eva::updateLooks(UnsignedInt frame)
{
	if (!evaLooksOn())
	{
		updateLooksOld(frame);
		return;
	}
	if (!TheGlobalData->m_ra3Only || !m_localPlayer)
		return;
	watchBuildList(frame);
	watchPowers();
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (Red Alert 3, R6.9 (3)): an object's own announcements of a type (Eva.h) */
//-------------------------------------------------------------------------------------------------
void RA3Eva::playRA3Of(const ThingTemplate *tt, const char *type, const Player *owner, const Coord3D *place)
{
	if (!tt || !type || !TheGlobalData->m_ra3Only)
		return;
	if (owner && owner != rts::getObservedOrLocalPlayer())
		return;
	// (every one of that type, as before)
	if (!RA3ObjectExtension::isNew(getenv("CSE_RA3_EVA_LAST_ENTRY_OLD")))
	{
		for (const std::pair<AsciiString, AsciiString> &e : RA3GameObjectTemplate::of(tt).getEva())
			if (e.first.compareNoCase(type) == 0)
				playRA3(e.second, place);
		return;
	}
	const AsciiString event = templatesAnnouncement(tt, type);
	if (event.isNotEmpty())
		playRA3(event, place);
}

void RA3Eva::playRA3Upgrade(const RA3UpgradeTemplate *upgrade, const char *type, const Player *owner)
{
	if (!upgrade || !type || !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return;
	const char *oldEnv = getenv("CSE_RA3_UPGRADE_UI_EVA_BAR_OLD");
	if (oldEnv && oldEnv[0] == '1')
		return;
	if (owner && owner != rts::getObservedOrLocalPlayer())
		return;
	// (E2: the schema's three are empty unless given, and 1.12 has no name of its own for them) an empty one says nothing
	const char *defaultOld = getenv("CSE_RA3_UPGRADE_EVA_DEFAULT_OLD");
	const Bool named = Sage::tiberiumGame() || (defaultOld != nullptr && defaultOld[0] == '1');
	AsciiString ev;
	if (_stricmp(type, "productionStarted") == 0)
		ev = !upgrade->getLocalPlayerProductionStartedEvaEvent().isEmpty() ? upgrade->getLocalPlayerProductionStartedEvaEvent() : AsciiString(named ? "Upgrading" : "");
	else if (_stricmp(type, "buildOnHold") == 0)
		ev = !upgrade->getLocalPlayerBuildOnHoldEvaEvent().isEmpty() ? upgrade->getLocalPlayerBuildOnHoldEvaEvent() : AsciiString(named ? "BuildOnHold" : "");
	else if (_stricmp(type, "buildCancelled") == 0)
		ev = !upgrade->getLocalPlayerBuildCancelledEvaEvent().isEmpty() ? upgrade->getLocalPlayerBuildCancelledEvaEvent() : AsciiString(named ? "BuildCancelled" : "");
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
			playRA3(overrideEv, obj->getPosition());
	}
	else
	{
		playRA3Of(obj->getTemplate(), type, nullptr, obj->getPosition());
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
					playRA3Of(obj->getTemplate(), "secondDamageFarFromFirstOwner", nullptr, pos);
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
/// the name of its announcement of a type, its sound selector's before its template's; empty: it has none
static AsciiString evaNameOf(const Object *obj, const char *type)
{
	AsciiString name;
	if (RA3SoundSelectorClientUpdate::findEva(obj, type, name))
		return name;
	return templatesAnnouncement(obj->getTemplate(), type);
}

//-------------------------------------------------------------------------------------------------
/** (538C50's end, 51B120, E1) one that was not hurt of late, nor any of its kind near it, while its announcement waits for its turn or may not
	* come again yet: secondDamageFarFromFirstOwner in its place, not besides it (a weapon's own and the fire's are never replaced). Then it is no news for
	* its EvaEventSecondDamageFarFromFirstTimeoutMS, and with it those of its player's within its ScanRange that announce the same */
void RA3Eva::playRA3Hurt(const Object *obj, const char *ownerType, const AsciiString &weaponsOwn)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	AsciiString name = weaponsOwn.isNotEmpty() ? weaponsOwn : evaNameOf(obj, ownerType);
	if (name.isEmpty())
		return;
	const Bool kept = weaponsOwn.isNotEmpty() || strcmp(ownerType, "damagedByFireOwner") == 0;
	const std::map<ObjectID, UnsignedInt>::const_iterator marked = m_ra3HurtUntil.find(obj->getID());
	const RA3EvaCheckInfo *event = findRA3Event(name);
	const Bool busy = event != nullptr && (event->m_untilAgain > 0.0f || event->m_waitsFor >= 0.0f);
	if (!kept && busy && (marked == m_ra3HurtUntil.end() || marked->second <= now))
	{
		const AsciiString other = evaNameOf(obj, "secondDamageFarFromFirstOwner");
		if (other.isNotEmpty())
			name = other;
	}
	playRA3(name, obj->getPosition());

	const auto mark = [this, now](const Object *one)
	{
		const UnsignedInt until = now + (UnsignedInt)((Real)ra3SecondDamageAttrsOf(one->getTemplate()).timeoutMs * (Real)LOGICFRAMES_PER_SECOND / 1000.0f + 0.5f);
		UnsignedInt &frame = m_ra3HurtUntil[one->getID()];
		if (until > frame)
			frame = until;
	};
	const Real range = ra3SecondDamageAttrsOf(obj->getTemplate()).scanRange;
	const AsciiString same = evaNameOf(obj, "damagedOwner");
	if (range <= 0.0f || same.isEmpty())
	{
		mark(obj);
		return;
	}
	PartitionFilterSamePlayer his(obj->getControllingPlayer());
	PartitionFilter *filters[] = { &his, nullptr };
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj->getPosition(), range, FROM_BOUNDINGSPHERE_2D, filters);
	MemoryPoolObjectHolder hold(iter);
	for (const Object *one = iter->first(); one != nullptr; one = iter->next())
		if (evaNameOf(one, "damagedOwner").compareNoCase(same) == 0)
			mark(one);
}

//-------------------------------------------------------------------------------------------------
/** 536060 (E1): asked for, now or after its TimeToWaitBeforePlaying. place: where what it is about is */
void RA3Eva::playRA3(const AsciiString &name, const Coord3D *place)
{
	if (!evaQueueOn())
	{
		playRA3Old(name);
		return;
	}
	if (!m_enabled || name.isEmpty() || !TheGameLogic)
		return;
	if (TheRA3EvaObserver)
		TheRA3EvaObserver(name, FALSE);
	RA3EvaCheckInfo *event = findRA3Event(name);
	if (event == nullptr)
		return;
	if (event->m_wait <= 0.0001f)
	{
		beginToWait(event, place);
		return;
	}
	Later later;
	later.event = event;
	later.hasPlace = place != nullptr;
	if (place != nullptr)
		later.place = *place;
	else
		later.place.zero();
	m_ra3Later.insert(std::make_pair(TheGameLogic->getFrame() + (UnsignedInt)(event->m_wait * LOGICFRAMES_PER_SECOND), later));
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_EVA_AFTER_END_OLD=1: she goes on when the game is over
void RA3Eva::playRA3End(const char *event)
{
	const std::map<AsciiString, AsciiString>::const_iterator it = m_ra3Misc.find(AsciiString(event));
	if (it != m_ra3Misc.end())
		m_ra3EndLines.insert(it->second);
	playRA3Misc(event);
}

/// one of them has not had its turn yet
Bool RA3Eva::endLineWaits() const
{
	for (const std::pair<const UnsignedInt, Later> &later : m_ra3Later)
		if (m_ra3EndLines.count(later.second.event->m_ra3Name) != 0)
			return TRUE;
	for (const AsciiString &name : m_ra3EndLines)
	{
		const std::map<AsciiString, RA3EvaCheckInfo *>::const_iterator event = m_ra3Events.find(name);
		if (event != m_ra3Events.end() && event->second->m_waitsFor >= 0.0f)
			return TRUE;
	}
	return FALSE;
}

#include "RA3EvaOld.inl"

