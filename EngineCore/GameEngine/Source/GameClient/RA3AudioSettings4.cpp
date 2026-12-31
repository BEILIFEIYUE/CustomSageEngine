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
// RA3AudioSettings4.cpp -- CustomSageEngine (Red Alert 3, Phase 4 Audio, EVA & PathMusic):
// Client-only loader and IDA-verified runtime implementation for all 17 Phase 4
// dynamic music, condition nugget, EVA settings, animation sound settings,
// audio LOD, and LargeGroupAudioMap assets + LargeGroupAudioClientUpdate 4-grid
// driver (strictly 0-CRC).
// ---------------------------------------------------------------------------

#include "PreRTS.h" // This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3AudioSettings4.h"

#include "Common/SageTextCase.h"
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/SageAssetManager.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3PlayerTemplate.h"
#include "Common/SageAudio.h"
#include "Common/SageGame.h"
#include "Common/SageXmlView.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/Module/RA3LargeGroupAudioClientUpdate.h"
#include "GameClient/Module/RA3ModelConditionAudioLoopClientBehavior.h"
#include "GameClient/RA3Music.h"
#include "GameClient/View.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3AIData.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <set>

namespace RA3AudioSettings4
{

namespace
{

// Client-only LCG for observer faction music choice (never touches GameLogic RNG).
unsigned clientRandomBelow(unsigned below)
{
	static unsigned s_seed = 0x5A39D1E7u;
	s_seed = s_seed * 1103515245u + 12345u;
	return below ? ((s_seed >> 16) % below) : 0u;
}

// 0x928F50 Music_Math: 0=LT, 1=LE(+0.001), 2=EQ(+-0.001), 3=GE(-0.001), 4=GT.
bool musicCompare(int op, float lhs, float rhs)
{
	switch (op)
	{
	case 0: // LESS_THAN
		return lhs < rhs;
	case 1: // LESS_THAN_OR_EQUAL
		return lhs <= (rhs + 0.001f);
	case 2: // EQUAL
		return lhs <= (rhs + 0.001f) && lhs >= (rhs - 0.001f);
	case 3: // GREATER_THAN_OR_EQUAL
		return lhs >= (rhs - 0.001f);
	case 4: // GREATER_THAN
		return lhs > rhs;
	default:
		return false;
	}
}

enum ConditionKind
{
	COND_NONE = 0,
	COND_AND,
	COND_OR,
	COND_NOT,
	COND_STATE_CURRENTLY_ACTIVE,
	COND_STATE_LAST_ACTIVE,
	COND_ENGAGEMENT_COUNT,
	COND_SCORED_KILL_COUNT,
	COND_LOCAL_PLAYER_KILL_RATIO,
	COND_HIT_BY_SUPERWEAPON,
	COND_ANY_TRACK_PLAYING,
	COND_EVA_PLAYED_RECENTLY,
	COND_LOCAL_PLAYER_IS_OBSERVER,
	COND_OBJECTS_NEAR_EVA,
	COND_OBJECTS_OF_TYPE_EXIST,
	COND_SPECIFIC_TRACK_PLAYING,
	COND_TIME_FROM_START,
	COND_TRACK_PLAYED_COUNT,
	COND_UNITS_FAR_FROM_BASE
};

struct ConditionNode
{
	ConditionKind kind = COND_NONE;
	uint32_t instanceId = 0;
	std::string name;
	float checkIntervalSec = 0.0f;

	// Logic / tree children
	std::vector<uint32_t> children;

	// State tracking
	uint32_t trackedStateId = 0;
	int trackedStateChange = 0; // 0 = ENTER, 1 = EXIT
	float timeSinceLastActiveSec = 0.0f;
	int comparisonOp = 3;

	// Engagement / kill / superweapon / object queries
	int requiredCount = 0;
	float windowSec = 0.0f;
	int requiredScreenStatus = 2; // 0 = ON_SCREEN, 1 = OFF_SCREEN, 2 = ON_OR_OFF_SCREEN
	bool againstLocalOnly = false;
	bool byLocalOnly = false;
	float targetRatio = 1.0f;
	uint32_t trackedWeaponId = 0;
	uint32_t trackedEvaId = 0;
	std::string trackedEvaName;
	float distance = 0.0f;
	int relationshipMask = 0;
	bool countDeadAsObserver = false;
	uint32_t trackTypeHash = 0;
	uint32_t trackId = 0;

	bool hasFilter = false;
	RA3AI::ObjectFilter filter;

	// Runtime throttle & HitBySuperWeapon window state
	bool hasCachedEval = false;
	bool cachedEval = false;
	UnsignedInt nextEvalFrame = 0;
	Int cachedObservedPlayer = -1;

	UnsignedInt firstHitFrame = 0;
	std::set<ObjectID> hitObjectIds;
};

struct DynamicTransitionDef
{
	uint32_t instanceId = 0;
	std::string name;
	uint32_t destStateId = 0;
	uint32_t conditionId = 0;
};

struct DynamicStateDef
{
	uint32_t instanceId = 0;
	std::string name;
	std::string enterEvent;
	std::string exitEvent;
	std::vector<uint32_t> transitionIds;

	bool everEntered = false;
	bool everExited = false;
	UnsignedInt lastEnterFrame = 0;
	UnsignedInt lastExitFrame = 0;
};

struct DynamicStateSetDef
{
	uint32_t instanceId = 0;
	std::string name;
	int category = 1; // 0 = STANDARD, 1 = SCRIPTED
	std::vector<uint32_t> stateIds;
};

struct EventSetDef
{
	uint32_t instanceId = 0;
	std::string name;
	int category = 0; // 0 = SHELL, 1 = SCRIPT
	std::vector<std::string> events;
};

struct CombatEngagementEvent
{
	UnsignedInt frame = 0;
	ObjectID attackerId = INVALID_ID;
	Int attackerPlayerIdx = -1;
	ObjectID victimId = INVALID_ID;
	Int victimPlayerIdx = -1;
};

struct ScoredKillEvent
{
	UnsignedInt frame = 0;
	ObjectID victimId = INVALID_ID;
	Int victimPlayerIdx = -1;
	Int killerPlayerIdx = -1;
	const ThingTemplate *victimTemplate = nullptr;
};

struct RecentEvaEvent
{
	UnsignedInt frame = 0;
	uint32_t evaInstanceId = 0;
	std::string name;
	bool hasPos = false;
	Coord3D pos = {0.0f, 0.0f, 0.0f};
};

struct RegisteredLargeGroupUnit
{
	DrawableID drawId = INVALID_DRAWABLE_ID;
	uint16_t weight = 1;
	std::vector<uint32_t> keys;
};

struct LargeGroupSoundRuntime
{
	bool playing = false;
	int activeGrid = 0;
	int activeCx = 0;
	int activeCy = 0;
	int currentWeight = 0;
	std::vector<AudioHandle> loops;
};

struct Cache
{
	bool loaded = false;
	bool loadedAudioP4 = false;
	bool loadedPathMusic = false;

	// Audio settings & LOD
	EvaSettingsSpec eva;
	AnimationSoundSettingsSpec animSound;
	bool hasAudioLODs = false;
	std::vector<AudioLODEntry> audioLODs;
	bool hasLargeGroupMaps = false;
	std::vector<LargeGroupAudioMapEntry> largeGroupMaps;
	std::vector<std::vector<LargeGroupSoundRuntime> > largeGroupRuntime;
	std::map<DrawableID, RegisteredLargeGroupUnit> largeGroupUnits;
	int largeGroupTotalStarts = 0;
	int largeGroupTotalStops = 0;
	int largeGroupPeakActiveWeight = 0;
	std::string largeGroupActiveSound;

	// PathMusic dynamic state assets
	std::map<uint32_t, EventSetDef> eventSets;
	std::map<uint32_t, DynamicStateSetDef> stateSets;
	std::map<uint32_t, DynamicStateDef> states;
	std::map<uint32_t, DynamicTransitionDef> transitions;
	std::map<uint32_t, ConditionNode> conditions;
	bool hasCondType[19] = {};

	// PathMusic runtime state
	bool musicInitialized = false;
	bool musicEnabled = false;
	UnsignedInt levelStartFrame = 0;
	UnsignedInt lastMusicStepFrame = 0;
	uint32_t activeStateSetId = 0;
	uint32_t currentStateId = 0;
	std::string factionEventName;
	std::string lastEventName;
	int transitionCount = 0;
	int eventCount = 0;
	std::map<std::string, int> triggeredEventCounts;

	// Rolling combat & EVA history
	std::deque<CombatEngagementEvent> engagements;
	std::deque<ScoredKillEvent> scoredKills;
	std::deque<RecentEvaEvent> recentEva;
};

Cache g_cache;

const Sage::Asset *newestAsset(Sage::AssetDatabase &db, const Sage::Asset *listed)
{
	if (!listed)
		return nullptr;
	const Sage::Asset *a = db.find(listed->typeId, listed->instanceId);
	if (!a || !db.ensureData(a))
		return nullptr;
	return a;
}

const Sage::Asset *singleOfType(Sage::AssetDatabase &db, const char *typeName, const char *preferredName = nullptr)
{
	if (preferredName && *preferredName)
	{
		if (const Sage::Asset *a = db.find(typeName, preferredName))
			if (db.ensureData(a))
				return a;
	}
	const std::vector<const Sage::Asset *> &all = db.all(Sage::hash(typeName));
	if (all.empty())
		return nullptr;
	return newestAsset(db, all.back());
}

std::string resolveRefName(Sage::AssetDatabase &db, const Sage::XmlView &v, const char *field, const char *weakTypeName = nullptr)
{
	if (const Sage::Asset *r = v.ref(field))
	{
		const char *in = r->instanceName();
		if (in && *in)
			return std::string(in);
		if (r->name && *r->name)
			return std::string(r->name);
	}
	const uint32_t iid = v.id(field);
	if (iid != 0)
	{
		if (v.asset())
		{
			for (uint32_t i = 0; i < v.asset()->refCount; ++i)
			{
				if (v.asset()->refs[i].instanceId == iid)
				{
					if (const Sage::Asset *found = db.find(v.asset()->refs[i].typeId, iid))
					{
						if (found->instanceName() && *found->instanceName())
							return std::string(found->instanceName());
						if (found->name && *found->name)
							return std::string(found->name);
					}
				}
			}
		}
		if (weakTypeName && *weakTypeName)
		{
			if (const Sage::Asset *found = db.find(Sage::hash(weakTypeName), iid))
			{
				if (found->instanceName() && *found->instanceName())
					return std::string(found->instanceName());
				if (found->name && *found->name)
					return std::string(found->name);
			}
		}
	}
	return std::string();
}

void compileFilterRef(Sage::AssetDatabase &db, const Sage::XmlLayout &layout, const Sage::XmlView &v, const char *field,
                      bool &outHas, RA3AI::ObjectFilter &outFilter)
{
	outHas = false;
	outFilter = RA3AI::ObjectFilter();
	const Sage::Asset *fa = v.ref(field);
	if (!fa)
	{
		const uint32_t fid = v.id(field);
		if (fid != 0)
			fa = db.find(Sage::hash("ObjectFilterAsset"), fid);
	}
	if (fa && db.ensureData(fa))
	{
		const Sage::XmlView fv = Sage::XmlView::of(fa, layout);
		const Sage::XmlView inner = fv.valid() ? fv.child("Filter") : Sage::XmlView();
		if (inner.valid())
		{
			outFilter.compile(inner);
			outHas = outFilter.isSet() != FALSE;
		}
	}
}

void compileInlineFilter(const Sage::XmlView &v, const char *field, bool &outHas, RA3AI::ObjectFilter &outFilter)
{
	outHas = false;
	outFilter = RA3AI::ObjectFilter();
	const Sage::XmlView inner = v.child(field);
	if (inner.valid())
	{
		outFilter.compile(inner);
		outHas = outFilter.isSet() != FALSE;
	}
}

void stopAllLargeGroupLoops()
{
	for (size_t mi = 0; mi < g_cache.largeGroupRuntime.size(); ++mi)
	{
		for (size_t si = 0; si < g_cache.largeGroupRuntime[mi].size(); ++si)
		{
			LargeGroupSoundRuntime &rt = g_cache.largeGroupRuntime[mi][si];
			for (size_t li = 0; li < rt.loops.size(); ++li)
			{
				if (TheAudio)
					TheAudio->removeAudioEvent(rt.loops[li]);
			}
			rt.loops.clear();
			rt.playing = false;
			rt.currentWeight = 0;
		}
	}
	g_cache.largeGroupPeakActiveWeight = 0;
	g_cache.largeGroupActiveSound.clear();
}

/// (92B700, 929350, 92B0D0, E1) the conditions of the battle music are about the local player, whoever that is.
/// CSE_RA3_MUSIC_PLAYER_OLD=1: of an observer, about the first one that plays
const Player *resolveObservedPlayer()
{
	if (!ThePlayerList)
		return nullptr;
	const Player *local = ThePlayerList->getLocalPlayer();
	static const bool s_old = getenv("CSE_RA3_MUSIC_PLAYER_OLD") != nullptr && getenv("CSE_RA3_MUSIC_PLAYER_OLD")[0] == '1';
	if (!s_old && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame())
		return local;
	if (local && !local->isPlayerObserver())
		return local;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player *p = ThePlayerList->getNthPlayer(i);
		if (!p || p == ThePlayerList->getNeutralPlayer() || p->isPlayerObserver() || p->isPlayerDead())
			continue;
		const AsciiString side = p->getSide();
		if (side.isEmpty() || side.compareNoCase("Civilian") == 0 || side.compareNoCase("Observer") == 0)
			continue;
		return p;
	}
	return local;
}

RA3AudioSettings4::OnScreenQuery s_onScreenQuery = nullptr;

/// CSE_RA3_ON_SCREEN_OLD=1: its place alone on the screen, and none that is dead
bool onScreenStepsOn()
{
	static const bool old = getenv("CSE_RA3_ON_SCREEN_OLD") && getenv("CSE_RA3_ON_SCREEN_OLD")[0] == '1';
	return !old && s_onScreenQuery != nullptr && TheGlobalData && !TheGlobalData->m_headless && TheGlobalData->m_ra3Only &&
		RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

bool isObjectOnScreen(const Object *obj)
{
	if (onScreenStepsOn())
		return obj != nullptr && const_cast<Object *>(obj)->getDrawable() != nullptr && s_onScreenQuery(const_cast<Object *>(obj)->getDrawable());
	if (!obj || obj->isEffectivelyDead())
		return false;
	if (!TheTacticalView)
		return true;
	if (TheGlobalData && TheGlobalData->m_headless)
	{
		// ViewDummy::worldToScreenTriReturn always returns WTS_INVALID in headless mode;
		// evaluate against the tactical camera's look-at ground footprint deterministically.
		const Coord3D &cam = TheTacticalView->getPosition();
		const Coord3D *pos = obj->getPosition();
		if (!pos)
			return true;
		const Real dx = pos->x - cam.x;
		const Real dy = pos->y - cam.y;
		return (dx * dx + dy * dy) <= (450.0f * 450.0f);
	}
	ICoord2D scr;
	return TheTacticalView->worldToScreenTriReturn(obj->getPosition(), &scr) == View::WTS_INSIDE_FRUSTUM;
}

void fireMusicEventInternal(const std::string &evName)
{
	if (evName.empty())
		return;
	g_cache.lastEventName = evName;
	++g_cache.eventCount;
	g_cache.triggeredEventCounts[Sage::lowerCase(evName)] += 1;
	if (Sage::musicOutput() != nullptr && !(TheGlobalData && TheGlobalData->m_headless))
		RA3Music::event(evName.c_str());
}

void extractWeaponCandidateHashes(const WeaponTemplate *weapon, std::vector<uint32_t> &outIds)
{
	outIds.clear();
	if (!weapon || weapon->getName().isEmpty())
		return;
	const std::string raw = Sage::stripDefinitionPrefix(weapon->getName().str());
	if (raw.empty())
		return;
	auto pushUnique = [&](uint32_t h)
	{
		if (h != 0 && std::find(outIds.begin(), outIds.end(), h) == outIds.end())
			outIds.push_back(h);
	};
	pushUnique(Sage::instanceHash(raw.c_str()));
	pushUnique(Sage::hash(raw.c_str()));
}

bool evalCondition(uint32_t condId, UnsignedInt nowFrame, const Player *observed, int depth = 0)
{
	if (condId == 0 || depth > 24)
		return false;
	std::map<uint32_t, ConditionNode>::iterator it = g_cache.conditions.find(condId);
	if (it == g_cache.conditions.end())
		return false;
	ConditionNode &c = it->second;
	const Int obsIdx = observed ? observed->getPlayerIndex() : -1;

	if (c.checkIntervalSec > 0.0f)
	{
		if (c.hasCachedEval && c.cachedObservedPlayer == obsIdx && nowFrame < c.nextEvalFrame)
			return c.cachedEval;
	}

	bool res = false;
	switch (c.kind)
	{
	case COND_AND: // 0x9290F0
	{
		res = true;
		for (size_t i = 0; i < c.children.size(); ++i)
		{
			if (!evalCondition(c.children[i], nowFrame, observed, depth + 1))
			{
				res = false;
				break;
			}
		}
		break;
	}
	case COND_OR: // 0x929220
	{
		res = false;
		for (size_t i = 0; i < c.children.size(); ++i)
		{
			if (evalCondition(c.children[i], nowFrame, observed, depth + 1))
			{
				res = true;
				break;
			}
		}
		break;
	}
	case COND_NOT: // 0x9291D0
	{
		res = !c.children.empty() && !evalCondition(c.children[0], nowFrame, observed, depth + 1);
		break;
	}
	case COND_STATE_CURRENTLY_ACTIVE: // 0x928CF0
	{
		res = g_cache.musicEnabled && g_cache.currentStateId != 0 && g_cache.currentStateId == c.trackedStateId;
		break;
	}
	case COND_STATE_LAST_ACTIVE: // 0x929250
	{
		if (!g_cache.musicEnabled)
		{
			res = false;
			break;
		}
		float elapsedSec = 3600.0f;
		std::map<uint32_t, DynamicStateDef>::const_iterator sit = g_cache.states.find(c.trackedStateId);
		if (sit != g_cache.states.end())
		{
			const DynamicStateDef &st = sit->second;
			const bool had = (c.trackedStateChange == 0) ? st.everEntered : st.everExited;
			const UnsignedInt evFrame = (c.trackedStateChange == 0) ? st.lastEnterFrame : st.lastExitFrame;
			if (had)
			{
				const UnsignedInt df = (nowFrame >= evFrame) ? (nowFrame - evFrame) : 0u;
				elapsedSec = std::min(3600.0f, (float)df / (float)LOGICFRAMES_PER_SECOND);
			}
		}
		res = musicCompare(c.comparisonOp, elapsedSec, c.timeSinceLastActiveSec);
		break;
	}
	case COND_ENGAGEMENT_COUNT: // 0x929350 + 0x8386A0 + 0x84C7E0 + 0x844120
	{
		if (!observed || !TheGameLogic)
		{
			res = false;
			break;
		}
		const UnsignedInt windowFrames = (UnsignedInt)std::max(1.0f, std::ceil(c.windowSec * (float)LOGICFRAMES_PER_SECOND));
		std::set<ObjectID> engagedAttackers;
		for (size_t i = 0; i < g_cache.engagements.size(); ++i)
		{
			const CombatEngagementEvent &ev = g_cache.engagements[i];
			if (nowFrame > ev.frame + windowFrames)
				continue;
			if (c.byLocalOnly && ev.attackerPlayerIdx != obsIdx)
				continue;
			if (c.againstLocalOnly && ev.victimPlayerIdx != obsIdx)
				continue;
			if (c.hasFilter)
			{
				const Object *victim = TheGameLogic->findObjectByID(ev.victimId);
				const Player *atkOwner = (ThePlayerList && ev.attackerPlayerIdx >= 0)
					? ThePlayerList->getNthPlayer(ev.attackerPlayerIdx) : nullptr;
				if (!victim || !c.filter.matches(victim, atkOwner))
					continue;
			}
			engagedAttackers.insert(ev.attackerId);
		}
		int count = 0;
		if (c.requiredScreenStatus == 2) // ON_OR_OFF_SCREEN
		{
			count = (int)engagedAttackers.size();
		}
		else
		{
			for (std::set<ObjectID>::const_iterator ait = engagedAttackers.begin(); ait != engagedAttackers.end(); ++ait)
			{
				const Object *atk = TheGameLogic->findObjectByID(*ait);
				if (!atk || (atk->isEffectivelyDead() && !onScreenStepsOn()))	// (844120: whoever is still there)
					continue;
				const bool onScr = isObjectOnScreen(atk);
				if ((c.requiredScreenStatus == 0 && onScr) || (c.requiredScreenStatus == 1 && !onScr))
					++count;
			}
		}
		res = (count >= c.requiredCount);
		break;
	}
	case COND_SCORED_KILL_COUNT: // 0x92B700 + 0x92B0D0
	{
		if (!observed)
		{
			res = false;
			break;
		}
		const UnsignedInt windowFrames = (UnsignedInt)std::max(1.0f, std::ceil(c.windowSec * (float)LOGICFRAMES_PER_SECOND));
		int count = 0;
		for (size_t i = 0; i < g_cache.scoredKills.size(); ++i)
		{
			const ScoredKillEvent &ev = g_cache.scoredKills[i];
			if (nowFrame > ev.frame + windowFrames)
				continue;
			if (c.byLocalOnly && ev.killerPlayerIdx != obsIdx)
				continue;
			if (c.againstLocalOnly && ev.victimPlayerIdx != obsIdx)
				continue;
			if (c.hasFilter && (!ev.victimTemplate || !c.filter.matchesTemplate(ev.victimTemplate)))
				continue;
			++count;
		}
		res = (count >= c.requiredCount);
		break;
	}
	case COND_LOCAL_PLAYER_KILL_RATIO: // 0x92B4D0
	{
		if (!observed)
		{
			res = false;
			break;
		}
		const UnsignedInt windowFrames = (UnsignedInt)std::max(1.0f, std::ceil(c.windowSec * (float)LOGICFRAMES_PER_SECOND));
		int killsByLocal = 0;
		int killsAgainstLocal = 0;
		for (size_t i = 0; i < g_cache.scoredKills.size(); ++i)
		{
			const ScoredKillEvent &ev = g_cache.scoredKills[i];
			if (nowFrame > ev.frame + windowFrames)
				continue;
			if (ev.killerPlayerIdx == obsIdx && ev.victimPlayerIdx != obsIdx)
				++killsByLocal;
			if (ev.victimPlayerIdx == obsIdx && ev.killerPlayerIdx != obsIdx)
				++killsAgainstLocal;
		}
		float ratio = 1.0f;
		if (killsAgainstLocal > 0)
			ratio = std::min(1000.0f, (float)killsByLocal / (float)killsAgainstLocal);
		else if (killsByLocal > 0)
			ratio = 1000.0f;
		res = musicCompare(c.comparisonOp, ratio, c.targetRatio);
		break;
	}
	case COND_HIT_BY_SUPERWEAPON: // 0x9291C0 + 0x929970 + 0x92A7E0
	{
		const UnsignedInt windowFrames = (UnsignedInt)std::max(1.0f, std::ceil(c.windowSec * (float)LOGICFRAMES_PER_SECOND));
		if (!c.hitObjectIds.empty() && nowFrame > c.firstHitFrame + windowFrames)
			c.hitObjectIds.clear();
		res = ((int)c.hitObjectIds.size() >= c.requiredCount);
		break;
	}
	case COND_ANY_TRACK_PLAYING:
	{
		res = !g_cache.lastEventName.empty();
		break;
	}
	case COND_EVA_PLAYED_RECENTLY:
	{
		const UnsignedInt windowFrames = (UnsignedInt)std::max(1.0f, std::ceil(c.windowSec * (float)LOGICFRAMES_PER_SECOND));
		for (size_t i = 0; i < g_cache.recentEva.size(); ++i)
		{
			const RecentEvaEvent &ev = g_cache.recentEva[i];
			if (nowFrame <= ev.frame + windowFrames &&
			    ((c.trackedEvaId != 0 && ev.evaInstanceId == c.trackedEvaId) ||
			     (!c.trackedEvaName.empty() && _stricmp(ev.name.c_str(), c.trackedEvaName.c_str()) == 0)))
			{
				res = true;
				break;
			}
		}
		break;
	}
	case COND_LOCAL_PLAYER_IS_OBSERVER:
	{
		const Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		res = local && (local->isPlayerObserver() || (c.countDeadAsObserver && local->isPlayerDead()));
		break;
	}
	case COND_OBJECTS_NEAR_EVA:
	{
		if (TheGameLogic && observed)
		{
			const float rSq = c.distance * c.distance;
			for (int i = (int)g_cache.recentEva.size() - 1; i >= 0; --i)
			{
				const RecentEvaEvent &ev = g_cache.recentEva[(size_t)i];
				if (!ev.hasPos)
					continue;
				if ((c.trackedEvaId != 0 && ev.evaInstanceId == c.trackedEvaId) ||
				    (!c.trackedEvaName.empty() && _stricmp(ev.name.c_str(), c.trackedEvaName.c_str()) == 0))
				{
					int found = 0;
					for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
					{
						if (o->isEffectivelyDead())
							continue;
						if (c.hasFilter && !c.filter.matches(o, observed))
							continue;
						const Real dx = o->getPosition()->x - ev.pos.x;
						const Real dy = o->getPosition()->y - ev.pos.y;
						if (dx * dx + dy * dy <= rSq && ++found >= c.requiredCount)
						{
							res = true;
							break;
						}
					}
					break;
				}
			}
		}
		break;
	}
	case COND_OBJECTS_OF_TYPE_EXIST:
	{
		if (TheGameLogic && observed)
		{
			int found = 0;
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			{
				if (o->isEffectivelyDead())
					continue;
				if (c.hasFilter && !c.filter.matches(o, observed))
					continue;
				if (++found >= c.requiredCount)
				{
					res = true;
					break;
				}
			}
		}
		break;
	}
	case COND_TIME_FROM_START:
	{
		const UnsignedInt df = (nowFrame >= g_cache.levelStartFrame) ? (nowFrame - g_cache.levelStartFrame) : 0u;
		res = ((float)df / (float)LOGICFRAMES_PER_SECOND) >= c.windowSec;
		break;
	}
	case COND_UNITS_FAR_FROM_BASE:
	{
		if (TheGameLogic && observed)
		{
			std::vector<Coord3D> bases;
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			{
				if (!o->isEffectivelyDead() && o->getControllingPlayer() == observed && o->isKindOf(KINDOF_STRUCTURE))
					bases.push_back(*o->getPosition());
			}
			if (!bases.empty())
			{
				const float minSq = c.distance * c.distance;
				int farCount = 0;
				for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
				{
					if (o->isEffectivelyDead() || o->isKindOf(KINDOF_STRUCTURE) || !o->getControllingPlayer())
						continue;
					const Player *ow = o->getControllingPlayer();
					Int relBit = 0;
					if (ow == observed)
						relBit = 8;
					else if (o->getTeam())
					{
						const Relationship rel = observed->getRelationship(o->getTeam());
						relBit = (rel == ALLIES) ? 1 : (rel == ENEMIES) ? 2 : 4;
					}
					if (c.relationshipMask != 0 && (c.relationshipMask & relBit) == 0)
						continue;
					bool allFar = true;
					for (size_t bi = 0; bi < bases.size(); ++bi)
					{
						const Real dx = o->getPosition()->x - bases[bi].x;
						const Real dy = o->getPosition()->y - bases[bi].y;
						if (dx * dx + dy * dy < minSq)
						{
							allFar = false;
							break;
						}
					}
					if (allFar && ++farCount >= c.requiredCount)
					{
						res = true;
						break;
					}
				}
			}
		}
		break;
	}
	default:
		res = false;
		break;
	}

	if (c.checkIntervalSec > 0.0f)
	{
		const UnsignedInt step = (UnsignedInt)std::max(1.0f, std::floor(c.checkIntervalSec * (float)LOGICFRAMES_PER_SECOND + 0.5f));
		c.hasCachedEval = true;
		c.cachedEval = res;
		c.cachedObservedPlayer = obsIdx;
		c.nextEvalFrame = nowFrame + step;
	}
	return res;
}

bool pathMusicDecodeOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return false;
	const char *env = std::getenv("CSE_RA3_PATHMUSIC_DECODE_OLD");
	return !(env && env[0] == '1');
}

std::string lookupPlayerFactionMusicEvent(const Player *p)
{
	if (!p)
		return std::string();
	SageAssetManager *mgr = TheSageAssetManager ? TheSageAssetManager : SageAssetManager::active();
	if (!mgr)
		return std::string();
	Sage::ScopedGame sg(Sage::Game::RedAlert3);
	const Sage::XmlLayout *layout = Sage::structLayout(Sage::Game::RedAlert3);
	if (!layout)
		return std::string();
	Sage::AssetDatabase &db = mgr->database();

	const RA3PlayerTemplate *ra3Pt = RA3Player::techManagerOf(p) ? RA3Player::techManagerOf(p)->getPlayerTemplate() : nullptr;
	AsciiString side = p->getSide();
	if (side.isEmpty() && ra3Pt)
		side = ra3Pt->getSide();
	if (side.isEmpty())
		return std::string();
	const char *sideStr = side.str();
	if (_strnicmp(sideStr, "RAU", 3) == 0 && sideStr[3] != '\0')
		sideStr += 3;

	const Sage::Asset *pt = nullptr;
	if (pathMusicDecodeOn())
	{
		// RA3 PlayerTemplate instance names are "FactionAllies", "FactionSoviet", "FactionJapan",
		// whereas Player::getSide() is "Allies", "Soviet", "Japan".
		if (ra3Pt)
		{
			std::string ptName = ra3Pt->getRawName().str();
			if (_strnicmp(ptName.c_str(), "RAU", 3) == 0 && ptName.size() > 3)
				ptName.erase(0, 3);
			if (!ptName.empty())
				pt = db.find("PlayerTemplate", ptName.c_str());
		}
		if (!pt)
		{
			const std::string prefixed = std::string("Faction") + sideStr;
			pt = db.find("PlayerTemplate", prefixed.c_str());
		}
		if (!pt)
			pt = db.find("PlayerTemplate", sideStr);
		if (!pt)
		{
			for (const Sage::Asset *listed : db.all(Sage::hash("PlayerTemplate")))
			{
				const Sage::Asset *cand = newestAsset(db, listed);
				if (!cand)
					continue;
				const Sage::XmlView cv = Sage::XmlView::of(cand, *layout);
				if (!cv.valid())
					continue;
				const std::string candSide = cv.string("Side");
				if (!candSide.empty() && _stricmp(candSide.c_str(), sideStr) == 0)
				{
					pt = cand;
					break;
				}
			}
		}
		if (pt && db.ensureData(pt))
		{
			const Sage::XmlView v = Sage::XmlView::of(pt, *layout);
			if (v.valid())
			{
				const std::string ev = resolveRefName(db, v, "FactionDataPathMusicEvent", "PathMusicEvent");
				if (!ev.empty())
					return ev;
			}
		}
		if (_stricmp(sideStr, "Allies") == 0)
			return "SetPlayerAllied";
		if (_stricmp(sideStr, "Soviet") == 0)
			return "SetPlayerSoviet";
		if (_stricmp(sideStr, "Japan") == 0)
			return "SetPlayerJapan";
		return std::string();
	}

	pt = db.find("PlayerTemplate", sideStr);
	if (!pt || !db.ensureData(pt))
		return std::string();
	const Sage::XmlView v = Sage::XmlView::of(pt, *layout);
	if (!v.valid())
		return std::string();
	return resolveRefName(db, v, "FactionDataPathMusicEvent", "PathMusicEvent");
}

void refreshMapDynamicStateOverrides()
{
	SageAssetManager *mgr = TheSageAssetManager ? TheSageAssetManager : SageAssetManager::active();
	if (!mgr)
		return;
	Sage::ScopedGame sg(Sage::Game::RedAlert3);
	const Sage::XmlLayout *layout = Sage::structLayout(Sage::Game::RedAlert3);
	if (!layout)
		return;
	Sage::AssetDatabase &db = mgr->database();
	for (const Sage::Asset *listed : db.all(Sage::hash("PathMusicGameDynamicState")))
	{
		const Sage::Asset *a = newestAsset(db, listed);
		if (!a)
			continue;
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (!v.valid())
			continue;
		DynamicStateDef &st = g_cache.states[a->instanceId];
		st.instanceId = a->instanceId;
		st.name = a->instanceName() ? a->instanceName() : "";
		st.enterEvent = resolveRefName(db, v, "EnterEvent", "PathMusicEvent");
		st.exitEvent = resolveRefName(db, v, "ExitEvent", "PathMusicEvent");
		st.transitionIds = v.ids("Transition");
	}
}

void initInGameDynamicMusic(UnsignedInt nowFrame)
{
	g_cache.musicInitialized = true;
	g_cache.levelStartFrame = nowFrame;
	refreshMapDynamicStateOverrides();

	// 0x9169A0 + 0x839690: fire local (or random playable observed) PlayerTemplate::FactionDataPathMusicEvent.
	const Player *musicPlayer = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!musicPlayer || musicPlayer->isPlayerObserver() ||
	    musicPlayer->getSide().compareNoCase("Observer") == 0 ||
	    musicPlayer->getSide().compareNoCase("Civilian") == 0)
	{
		std::vector<const Player *> playable;
		if (ThePlayerList)
		{
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				const Player *p = ThePlayerList->getNthPlayer(i);
				if (!p || p == ThePlayerList->getNeutralPlayer() || p->isPlayerObserver() || p->isPlayerDead())
					continue;
				if (p->getSide().compareNoCase("Civilian") == 0 || p->getSide().compareNoCase("Observer") == 0)
					continue;
				playable.push_back(p);
			}
		}
		if (!playable.empty())
			musicPlayer = playable[clientRandomBelow((unsigned)playable.size())];
	}
	const std::string facEv = lookupPlayerFactionMusicEvent(musicPlayer);
	if (!facEv.empty())
	{
		g_cache.factionEventName = facEv;
		fireMusicEventInternal(facEv);
	}

	// 0x9169A0: enable dynamic state system and select STANDARD (Category == 0) state set (Standard_Full).
	g_cache.musicEnabled = true;
	if (g_cache.activeStateSetId == 0)
	{
		for (std::map<uint32_t, DynamicStateSetDef>::const_iterator it = g_cache.stateSets.begin();
		     it != g_cache.stateSets.end(); ++it)
		{
			if (it->second.category == 0)
			{
				g_cache.activeStateSetId = it->first;
				break;
			}
		}
	}
}

void stepDynamicMusic(UnsignedInt nowFrame)
{
	if (!pathMusicDynamicOn())
		return;
	ensureLoaded();
	if (!g_cache.musicInitialized)
		initInGameDynamicMusic(nowFrame);
	if (!g_cache.musicEnabled || g_cache.activeStateSetId == 0)
		return;

	std::map<uint32_t, DynamicStateSetDef>::const_iterator ssIt = g_cache.stateSets.find(g_cache.activeStateSetId);
	if (ssIt == g_cache.stateSets.end() || ssIt->second.stateIds.empty())
		return;
	const DynamicStateSetDef &activeSet = ssIt->second;

	// Prune old rolling combat/kill/EVA events (> 180s) to bound memory O(1).
	const UnsignedInt maxKeepFrames = 180u * LOGICFRAMES_PER_SECOND;
	while (!g_cache.engagements.empty() && nowFrame > g_cache.engagements.front().frame + maxKeepFrames)
		g_cache.engagements.pop_front();
	while (!g_cache.scoredKills.empty() && nowFrame > g_cache.scoredKills.front().frame + maxKeepFrames)
		g_cache.scoredKills.pop_front();
	while (!g_cache.recentEva.empty() && nowFrame > g_cache.recentEva.front().frame + maxKeepFrames)
		g_cache.recentEva.pop_front();

	// 0x916830: initial state entry into states[0] of active state set.
	if (g_cache.currentStateId == 0)
	{
		const uint32_t initId = activeSet.stateIds[0];
		std::map<uint32_t, DynamicStateDef>::iterator sit = g_cache.states.find(initId);
		if (sit != g_cache.states.end())
		{
			g_cache.currentStateId = initId;
			sit->second.everEntered = true;
			sit->second.lastEnterFrame = nowFrame;
			if (!sit->second.enterEvent.empty())
				fireMusicEventInternal(sit->second.enterEvent);
		}
		return;
	}

	// 0x9166C0: multi-hop cycle-safe chained transition evaluator.
	const Player *observed = resolveObservedPlayer();
	uint32_t candId = g_cache.currentStateId;
	std::set<uint32_t> visited;
	for (;;)
	{
		visited.insert(candId);
		std::map<uint32_t, DynamicStateDef>::const_iterator curIt = g_cache.states.find(candId);
		if (curIt == g_cache.states.end())
			break;

		uint32_t matchedDestId = 0;
		bool matched = false;
		for (size_t ti = 0; ti < curIt->second.transitionIds.size(); ++ti)
		{
			std::map<uint32_t, DynamicTransitionDef>::const_iterator trIt =
				g_cache.transitions.find(curIt->second.transitionIds[ti]);
			if (trIt == g_cache.transitions.end())
				continue;
			if (evalCondition(trIt->second.conditionId, nowFrame, observed, 0))
			{
				matchedDestId = trIt->second.destStateId;
				matched = true;
				break;
			}
		}
		if (!matched)
			break;

		// 0x9164B0 + 0x9166C0 (phase4_micro.c:1170-1172): if DestinationState is NOT in the active
		// PathMusicGameDynamicStateSet, abort the entire transition immediately without changing currentState!
		const bool inActiveSet = std::find(activeSet.stateIds.begin(), activeSet.stateIds.end(), matchedDestId) != activeSet.stateIds.end();
		if (!inActiveSet || g_cache.states.find(matchedDestId) == g_cache.states.end())
			return;

		// Cycle prevention: stop at current candidate if destination was already visited in this tick.
		if (visited.count(matchedDestId) != 0)
			break;

		candId = matchedDestId;
	}

	if (candId != g_cache.currentStateId)
	{
		std::map<uint32_t, DynamicStateDef>::iterator oldIt = g_cache.states.find(g_cache.currentStateId);
		if (oldIt != g_cache.states.end())
		{
			oldIt->second.everExited = true;
			oldIt->second.lastExitFrame = nowFrame;
			if (!oldIt->second.exitEvent.empty())
				fireMusicEventInternal(oldIt->second.exitEvent);
		}
		g_cache.currentStateId = candId;
		++g_cache.transitionCount;
		std::map<uint32_t, DynamicStateDef>::iterator newIt = g_cache.states.find(candId);
		if (newIt != g_cache.states.end())
		{
			newIt->second.everEntered = true;
			newIt->second.lastEnterFrame = nowFrame;
			if (!newIt->second.enterEvent.empty())
				fireMusicEventInternal(newIt->second.enterEvent);
		}
	}
}

void stepLargeGroupAudio()
{
	if (!audioSettingsOn())
	{
		if (!g_cache.largeGroupUnits.empty() || g_cache.largeGroupPeakActiveWeight > 0)
			stopAllLargeGroupLoops();
		return;
	}
	ensureLoaded();
	if (g_cache.largeGroupMaps.empty() || !TheGameClient)
		return;

	const Player *localPlayer = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;

	// Prune dead/destroyed drawables first.
	for (std::map<DrawableID, RegisteredLargeGroupUnit>::iterator it = g_cache.largeGroupUnits.begin();
	     it != g_cache.largeGroupUnits.end();)
	{
		const Drawable *d = TheGameClient->findDrawableByID(it->first);
		const Object *o = d ? d->getObject() : nullptr;
		if (!d || !o || o->isEffectivelyDead())
			it = g_cache.largeGroupUnits.erase(it);
		else
			++it;
	}

	g_cache.largeGroupPeakActiveWeight = 0;

	// 0x9283C0: 4 half-cell-staggered 2D spatial grids with >= StartThreshold / < StopThreshold hysteresis.
	for (size_t mi = 0; mi < g_cache.largeGroupMaps.size(); ++mi)
	{
		const LargeGroupAudioMapEntry &mapDef = g_cache.largeGroupMaps[mi];
		const float cellSize = (mapDef.size > 0) ? (float)mapDef.size : 250.0f;
		const float halfCell = cellSize * 0.5f;
		const float offX[4] = {0.0f, halfCell, 0.0f, halfCell};
		const float offY[4] = {0.0f, 0.0f, halfCell, halfCell};

		for (size_t si = 0; si < mapDef.sounds.size(); ++si)
		{
			const LargeGroupSoundKeyPair &pair = mapDef.sounds[si];
			LargeGroupSoundRuntime &rt = g_cache.largeGroupRuntime[mi][si];

			struct CellAccum
			{
				int weight = 0;
				float sumX = 0.0f;
				float sumY = 0.0f;
				float sumZ = 0.0f;
			};
			std::map<std::pair<int, int>, CellAccum> grids[4];

			for (std::map<DrawableID, RegisteredLargeGroupUnit>::const_iterator uit = g_cache.largeGroupUnits.begin();
			     uit != g_cache.largeGroupUnits.end(); ++uit)
			{
				const RegisteredLargeGroupUnit &u = uit->second;
				bool keyMatch = false;
				for (size_t uk = 0; uk < u.keys.size() && !keyMatch; ++uk)
				{
					for (size_t pk = 0; pk < pair.keys.size(); ++pk)
					{
						if (u.keys[uk] == pair.keys[pk])
						{
							keyMatch = true;
							break;
						}
					}
				}
				if (!keyMatch)
					continue;

				const Drawable *d = TheGameClient->findDrawableByID(u.drawId);
				const Object *o = d ? d->getObject() : nullptr;
				if (!d || !o || o->isEffectivelyDead())
					continue;

				// ExcludedModelConditionFlags="DYING" in LargeGroupAudio.xml
				if (mapDef.excludeDying &&
				    (d->getModelConditionFlags().test(MODELCONDITION_DYING) || o->isEffectivelyDead()))
					continue;

				// IgnoreStealthedUnits (default true): ignore enemy stealthed units that are not detected.
				if (mapDef.ignoreStealthedUnits &&
				    o->testStatus(OBJECT_STATUS_STEALTHED) && !o->testStatus(OBJECT_STATUS_DETECTED) &&
				    localPlayer && o->getTeam() && localPlayer->getRelationship(o->getTeam()) == ENEMIES)
					continue;

				const Coord3D *pos = d->getPosition();
				if (!pos)
					continue;
				const int w = (int)std::max<uint16_t>(1, u.weight);
				for (int g = 0; g < 4; ++g)
				{
					const int cx = (int)std::floor((pos->x + offX[g]) / cellSize);
					const int cy = (int)std::floor((pos->y + offY[g]) / cellSize);
					CellAccum &acc = grids[g][std::make_pair(cx, cy)];
					acc.weight += w;
					acc.sumX += pos->x * (float)w;
					acc.sumY += pos->y * (float)w;
					acc.sumZ += pos->z * (float)w;
				}
			}

			int maxWeight = 0;
			int bestGrid = 0, bestCx = 0, bestCy = 0;
			CellAccum bestAcc;
			for (int g = 0; g < 4; ++g)
			{
				for (std::map<std::pair<int, int>, CellAccum>::const_iterator cit = grids[g].begin();
				     cit != grids[g].end(); ++cit)
				{
					if (cit->second.weight > maxWeight)
					{
						maxWeight = cit->second.weight;
						bestGrid = g;
						bestCx = cit->first.first;
						bestCy = cit->first.second;
						bestAcc = cit->second;
					}
				}
			}

			if (!rt.playing)
			{
				// 0x9283C0 line 470: start iff peak cell weight >= StartThreshold (5).
				if (maxWeight >= (int)mapDef.startThreshold && !pair.soundName.empty())
				{
					rt.playing = true;
					rt.activeGrid = bestGrid;
					rt.activeCx = bestCx;
					rt.activeCy = bestCy;
					rt.currentWeight = maxWeight;
					++g_cache.largeGroupTotalStarts;
					g_cache.largeGroupActiveSound = pair.soundName;

					Coord3D centroid;
					centroid.x = bestAcc.sumX / (float)maxWeight;
					centroid.y = bestAcc.sumY / (float)maxWeight;
					centroid.z = bestAcc.sumZ / (float)maxWeight;
					AudioEventRTS sound(AsciiString(pair.soundName.c_str()), &centroid);
					RA3PlaySoundParts(sound, &rt.loops);
				}
			}
			else
			{
				int activeWeight = 0;
				std::map<std::pair<int, int>, CellAccum>::const_iterator actIt =
					grids[rt.activeGrid].find(std::make_pair(rt.activeCx, rt.activeCy));
				if (actIt != grids[rt.activeGrid].end())
					activeWeight = actIt->second.weight;

				// 0x9283C0 line 403: keep playing while active cell weight >= StopThreshold (4),
				// or hand off if another cell has >= StartThreshold (5); stop when < StopThreshold!
				if (activeWeight >= (int)mapDef.stopThreshold)
				{
					rt.currentWeight = activeWeight;
				}
				else if (maxWeight >= (int)mapDef.startThreshold)
				{
					rt.activeGrid = bestGrid;
					rt.activeCx = bestCx;
					rt.activeCy = bestCy;
					rt.currentWeight = maxWeight;
				}
				else
				{
					for (size_t li = 0; li < rt.loops.size(); ++li)
					{
						if (TheAudio)
							TheAudio->removeAudioEvent(rt.loops[li]);
					}
					rt.loops.clear();
					rt.playing = false;
					rt.currentWeight = 0;
					++g_cache.largeGroupTotalStops;
					if (g_cache.largeGroupActiveSound == pair.soundName)
						g_cache.largeGroupActiveSound.clear();
				}
			}

			if (rt.playing && rt.currentWeight > g_cache.largeGroupPeakActiveWeight)
			{
				g_cache.largeGroupPeakActiveWeight = rt.currentWeight;
				g_cache.largeGroupActiveSound = pair.soundName;
			}
		}
	}
}

} // namespace

Bool pathMusicDynamicOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = CSE_LOGIC_ENV("CSE_RA3_PATH_MUSIC_DYNAMIC_OLD");
	return !(v != nullptr && v[0] == '1');
}

Bool audioSettingsOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AUDIO_SETTINGS_P4_OLD");
	return !(v != nullptr && v[0] == '1');
}

void reset()
{
	stopAllLargeGroupLoops();
	g_cache = Cache();
	TheRA3LargeGroupAudioUpdate = &onLargeGroupUnitUpdate;
}

static float g_voiceAttackSeconds = 3.0f;
static float g_voiceEnemyRange = 500.0f;
static int g_mostCampAtStart = 0;
static int g_leastCampAtEnd = 5;
static float g_quietestSoundBegun = 0.0f;

float voiceAttackSeconds()
{
	ensureLoaded();
	return g_voiceAttackSeconds;
}

int mostCampAtStart()
{
	ensureLoaded();
	return g_mostCampAtStart;
}

int leastCampAtEnd()
{
	ensureLoaded();
	return g_leastCampAtEnd;
}

float voiceEnemyRange()
{
	ensureLoaded();
	return g_voiceEnemyRange;
}

float quietestSoundBegun()
{
	ensureLoaded();
	return g_quietestSoundBegun;
}

void ensureLoaded()
{
	TheRA3LargeGroupAudioUpdate = &onLargeGroupUnitUpdate;
	const bool wantAudio = audioSettingsOn() != FALSE;
	const bool wantMusic = pathMusicDynamicOn() != FALSE;
	if ((!wantAudio || g_cache.loadedAudioP4) && (!wantMusic || g_cache.loadedPathMusic))
		return;

	SageAssetManager *mgr = TheSageAssetManager ? TheSageAssetManager : SageAssetManager::active();
	if (!mgr)
		return;
	Sage::ScopedGame sg(Sage::Game::RedAlert3);
	const Sage::XmlLayout *layout = Sage::structLayout(Sage::Game::RedAlert3);
	if (!layout)
		return;
	Sage::AssetDatabase &db = mgr->database();
	g_cache.loaded = true;

	if (wantAudio && !g_cache.loadedAudioP4)
	{
		g_cache.loadedAudioP4 = true;

		// 1. EvaSettings (0x8CC42BF2, TheEvaSettings) + AudioSettings
		if (const Sage::Asset *a = singleOfType(db, "EvaSettings", "TheEvaSettings"))
		{
			const Sage::XmlView v = Sage::XmlView::of(a, *layout);
			if (v.valid())
			{
				g_cache.eva.valid = true;
				g_cache.eva.enemySightedMaxVoicePositionScanRange = v.integer("EnemySightedMaxVoicePositionScanRange", 1100);
				g_cache.eva.maxTimeToKeepJumpToEventsSec = v.real("MaxTimeToKeepJumpToEvents", 60.0f);
				g_cache.eva.maxTimeBeforeResettingLastJumpToSec = v.real("MaxTimeBeforeResettingLastJumpTo", 3.0f);
				g_cache.eva.minDistanceBetweenJumpToEvents = v.integer("MinDistanceBetweenJumpToEvents", 400);
			}
		}
		if (const Sage::Asset *as = singleOfType(db, "AudioSettings", "AudioSettings"))
		{
			const Sage::XmlView av = Sage::XmlView::of(as, *layout);
			if (av.valid())
			{
				g_cache.eva.playEnemySightedEventsOnlyFromNearbyUnits =
					av.boolean("PlayEnemySightedEventsOnlyFromNearbyUnits", false);
				g_voiceAttackSeconds = av.real("TimeSinceLastAttackForVoiceRetreatToCastle", 3.0f);
				g_quietestSoundBegun = av.real("MinVolumeBeforeFade", 0.0f);
				g_voiceEnemyRange = av.real("DistanceToLookForEnemiesForVoiceRetreatToCastle", 500.0f);
				g_mostCampAtStart = av.integer("VoiceMoveToCampMaxCampnessAtStartPoint", 0);
				g_leastCampAtEnd = av.integer("VoiceMoveToCampMinCampnessAtEndPoint", 5);
			}
		}

		// 2. AnimationSoundSettings (0x4D9B7C79, TheAnimationSound)
		if (const Sage::Asset *a = singleOfType(db, "AnimationSoundSettings", "TheAnimationSound"))
		{
			const Sage::XmlView v = Sage::XmlView::of(a, *layout);
			if (v.valid())
			{
				g_cache.animSound.valid = true;
				g_cache.animSound.minMicrophoneDistanceToDirty = v.integer("MinMicrophoneDistanceToDirty", 75);
				const float d = (float)g_cache.animSound.minMicrophoneDistanceToDirty;
				g_cache.animSound.dirtyDistanceSq = d * d;
			}
		}

		// 3. AudioLOD (0x11D8BAC7, Low & High)
		for (const Sage::Asset *listed : db.all(Sage::hash("AudioLOD")))
		{
			const Sage::Asset *a = newestAsset(db, listed);
			if (!a)
				continue;
			const Sage::XmlView v = Sage::XmlView::of(a, *layout);
			if (!v.valid())
				continue;
			AudioLODEntry lod;
			lod.name = a->instanceName() ? a->instanceName() : "";
			lod.level = v.integer("Level", 0);
			lod.maximumAmbientStreams = v.integer("MaximumAmbientStreams", 0);
			lod.cpuLimiterLevel = v.real("CPULimiterLevel", 0.0f);
			lod.cpuLimiterLevelDebug = v.real("CPULimiterLevelDebug", 0.0f);
			lod.maxVoices = v.integer("MaxVoices", 20);
			lod.outputBitRate = v.integer("OutputBitRate", 22050);
			lod.minimumLogicalProcessors = (uint32_t)v.integer("MinimumLogicalProcessors", 0);
			lod.allowReverb = v.boolean("AllowReverb", false);
			lod.allowCPULimiter = v.boolean("AllowCPULimiter", false);
			lod.allowVolumeCompressor = v.boolean("AllowVolumeCompressor", false);
			for (const Sage::XmlView &pv : v.list("Processor"))
			{
				AudioProcessorReq pr;
				pr.processorType = pv.integer("Type", 0);
				pr.minMHz = pv.integer("MinMHz", 0);
				lod.processors.push_back(pr);
			}
			g_cache.audioLODs.push_back(lod);
			g_cache.hasAudioLODs = true;
		}

		// 4. LargeGroupAudioMap (0x1FD451BF)
		for (const Sage::Asset *listed : db.all(Sage::hash("LargeGroupAudioMap")))
		{
			const Sage::Asset *a = newestAsset(db, listed);
			if (!a)
				continue;
			const Sage::XmlView v = Sage::XmlView::of(a, *layout);
			if (!v.valid())
				continue;
			LargeGroupAudioMapEntry lg;
			lg.name = a->instanceName() ? a->instanceName() : "";
			lg.size = (uint32_t)std::max(1, v.integer("Size", 250));
			lg.handOffModeTimeSec = v.real("HandOffModeTime", 1.0f);
			lg.maximumAudioSpeed = v.real("MaximumAudioSpeed", 100.0f);
			lg.startThreshold = (uint16_t)std::max(1, v.integer("StartThreshold", 5));
			lg.stopThreshold = (uint16_t)std::max(0, v.integer("StopThreshold", 4));
			lg.ignoreStealthedUnits = v.boolean("IgnoreStealthedUnits", true);
			lg.reqModelCondWords = v.flagWords("RequiredModelConditionFlags");
			lg.excModelCondWords = v.flagWords("ExcludedModelConditionFlags");
			lg.reqStatusWords = v.flagWords("RequiredObjectStatusBits");
			lg.excStatusWords = v.flagWords("ExcludedObjectStatusBits");
			// RA3 ModelConditionFlagType bit 4 is DYING; also check flagWords non-zero.
			if (!lg.excModelCondWords.empty())
				lg.excludeDying = true;
			for (const Sage::XmlView &sv : v.list("Sound"))
			{
				LargeGroupSoundKeyPair skp;
				skp.nameHash = sv.id("Name");
				skp.soundName = resolveRefName(db, sv, "Sound");
				skp.keys = sv.ids("Key");
				lg.sounds.push_back(skp);
			}
			g_cache.largeGroupRuntime.push_back(std::vector<LargeGroupSoundRuntime>(lg.sounds.size()));
			g_cache.largeGroupMaps.push_back(lg);
			g_cache.hasLargeGroupMaps = true;
		}
	}

	if (wantMusic && !g_cache.loadedPathMusic)
	{
		g_cache.loadedPathMusic = true;

		// 5. PathMusicEventSet (0xC70CAD55)
		for (const Sage::Asset *listed : db.all(Sage::hash("PathMusicEventSet")))
		{
			const Sage::Asset *a = newestAsset(db, listed);
			if (!a)
				continue;
			const Sage::XmlView v = Sage::XmlView::of(a, *layout);
			if (!v.valid())
				continue;
			EventSetDef es;
			es.instanceId = a->instanceId;
			es.name = a->instanceName() ? a->instanceName() : "";
			es.category = v.integer("Category", 0);
			for (uint32_t eid : v.ids("Event"))
			{
				if (const Sage::Asset *ev = db.find(Sage::hash("PathMusicEvent"), eid))
					if (ev->instanceName())
						es.events.push_back(ev->instanceName());
			}
			g_cache.eventSets[es.instanceId] = es;
		}

		// 6. PathMusicGameDynamicStateSet (0x147335B2)
		for (const Sage::Asset *listed : db.all(Sage::hash("PathMusicGameDynamicStateSet")))
		{
			const Sage::Asset *a = newestAsset(db, listed);
			if (!a)
				continue;
			const Sage::XmlView v = Sage::XmlView::of(a, *layout);
			if (!v.valid())
				continue;
			DynamicStateSetDef ss;
			ss.instanceId = a->instanceId;
			ss.name = a->instanceName() ? a->instanceName() : "";
			ss.category = v.integer("Category", 1);
			ss.stateIds = v.ids("State");
			g_cache.stateSets[ss.instanceId] = ss;
		}

		// 7. PathMusicGameDynamicState (0x05CE3E75)
		refreshMapDynamicStateOverrides();

		// 8. PathMusicGameDynamicTransition (0x8BACD634)
		for (const Sage::Asset *listed : db.all(Sage::hash("PathMusicGameDynamicTransition")))
		{
			const Sage::Asset *a = newestAsset(db, listed);
			if (!a)
				continue;
			const Sage::XmlView v = Sage::XmlView::of(a, *layout);
			if (!v.valid())
				continue;
			DynamicTransitionDef tr;
			tr.instanceId = a->instanceId;
			tr.name = a->instanceName() ? a->instanceName() : "";
			tr.destStateId = v.id("DestinationState");
			tr.conditionId = v.id("Condition");
			g_cache.transitions[tr.instanceId] = tr;
		}

		// 9..17 (+ schema types): MusicScriptConditionNugget_*
		struct CondTypeSpec
		{
			const char *typeName;
			ConditionKind kind;
		};
		static const CondTypeSpec COND_TYPES[] = {
			{"MusicScriptConditionNugget_And", COND_AND},
			{"MusicScriptConditionNugget_Or", COND_OR},
			{"MusicScriptConditionNugget_Not", COND_NOT},
			{"MusicScriptConditionNugget_PathMusicStateCurrentlyActive", COND_STATE_CURRENTLY_ACTIVE},
			{"MusicScriptConditionNugget_PathMusicStateLastActive", COND_STATE_LAST_ACTIVE},
			{"MusicScriptConditionNugget_EngagementCount", COND_ENGAGEMENT_COUNT},
			{"MusicScriptConditionNugget_ScoredKillCount", COND_SCORED_KILL_COUNT},
			{"MusicScriptConditionNugget_LocalPlayerKillRatio", COND_LOCAL_PLAYER_KILL_RATIO},
			{"MusicScriptConditionNugget_HitBySuperWeapon", COND_HIT_BY_SUPERWEAPON},
			{"MusicScriptConditionNugget_AnyTrackPlaying", COND_ANY_TRACK_PLAYING},
			{"MusicScriptConditionNugget_EvaEventPlayedRecently", COND_EVA_PLAYED_RECENTLY},
			{"MusicScriptConditionNugget_LocalPlayerIsObserver", COND_LOCAL_PLAYER_IS_OBSERVER},
			{"MusicScriptConditionNugget_ObjectsNearEvaEvent", COND_OBJECTS_NEAR_EVA},
			{"MusicScriptConditionNugget_ObjectsOfTypeExist", COND_OBJECTS_OF_TYPE_EXIST},
			{"MusicScriptConditionNugget_SpecificTrackTypePlaying", COND_SPECIFIC_TRACK_PLAYING},
			{"MusicScriptConditionNugget_TimeFromStartOfLevel", COND_TIME_FROM_START},
			{"MusicScriptConditionNugget_TrackPlayedCount", COND_TRACK_PLAYED_COUNT},
			{"MusicScriptConditionNugget_UnitsFarFromBase", COND_UNITS_FAR_FROM_BASE},
		};
		for (size_t ci = 0; ci < sizeof(COND_TYPES) / sizeof(COND_TYPES[0]); ++ci)
		{
			const CondTypeSpec &spec = COND_TYPES[ci];
			for (const Sage::Asset *listed : db.all(Sage::hash(spec.typeName)))
			{
				const Sage::Asset *a = newestAsset(db, listed);
				if (!a)
					continue;
				const Sage::XmlView v = Sage::XmlView::of(a, *layout);
				if (!v.valid())
					continue;

				ConditionNode node;
				node.kind = spec.kind;
				node.instanceId = a->instanceId;
				node.name = a->instanceName() ? a->instanceName() : "";
				node.checkIntervalSec = v.real("TimeBetweenConditionChecks", 0.0f);

				switch (spec.kind)
				{
				case COND_AND:
				case COND_OR:
					node.children = v.ids("Condition");
					break;
				case COND_NOT:
					if (const uint32_t cid = v.id("Condition"))
						node.children.push_back(cid);
					break;
				case COND_STATE_CURRENTLY_ACTIVE:
					node.trackedStateId = v.id("TrackedState");
					break;
				case COND_STATE_LAST_ACTIVE:
					node.trackedStateId = v.id("TrackedState");
					node.trackedStateChange = v.integer("TrackedStateChange", 0);
					node.timeSinceLastActiveSec = v.real("TimeSinceLastActive", 0.0f);
					node.comparisonOp = v.integer("TimeSicneLastActiveOp", 3);
					break;
				case COND_ENGAGEMENT_COUNT:
					node.requiredCount = v.integer("Count", 1);
					node.windowSec = v.real("Time", 20.0f);
					node.requiredScreenStatus = v.integer("RequiredScreenStatus", 2);
					node.againstLocalOnly = v.boolean("CountOnlyEngagementsAgainstTheLocalPlayer", false);
					node.byLocalOnly = v.boolean("CountOnlyEngagementsByTheLocalPlayer", false);
					compileFilterRef(db, *layout, v, "TargetFilter", node.hasFilter, node.filter);
					break;
				case COND_SCORED_KILL_COUNT:
					node.requiredCount = v.integer("Count", 1);
					node.windowSec = v.real("Time", 20.0f);
					node.againstLocalOnly = v.boolean("CountOnlyKillsAgainstTheLocalPlayer", false);
					node.byLocalOnly = v.boolean("CountOnlyKillsByTheLocalPlayer", false);
					compileFilterRef(db, *layout, v, "Filter", node.hasFilter, node.filter);
					break;
				case COND_LOCAL_PLAYER_KILL_RATIO:
					node.windowSec = v.real("Time", 20.0f);
					node.targetRatio = v.real("Ratio", 1.0f);
					node.comparisonOp = v.integer("RatioOp", 3);
					break;
				case COND_HIT_BY_SUPERWEAPON:
					node.trackedWeaponId = v.id("TrackedWeapon");
					node.windowSec = v.real("Time", 0.5f);
					node.requiredCount = v.integer("Count", 3);
					node.againstLocalOnly = v.boolean("CountOnlyHitsAgainstTheLocalPlayer", false);
					compileFilterRef(db, *layout, v, "TargetFilter", node.hasFilter, node.filter);
					break;
				case COND_EVA_PLAYED_RECENTLY:
					node.trackedEvaId = v.id("EvaEvent");
					node.trackedEvaName = resolveRefName(db, v, "EvaEvent", "EvaEvent");
					node.windowSec = v.real("Timeout", 5.0f);
					break;
				case COND_LOCAL_PLAYER_IS_OBSERVER:
					node.countDeadAsObserver = v.boolean("CountDeadPlayersAsObservers", false);
					break;
				case COND_OBJECTS_NEAR_EVA:
					node.trackedEvaId = v.id("EvaEvent");
					node.trackedEvaName = resolveRefName(db, v, "EvaEvent", "EvaEvent");
					node.requiredCount = v.integer("Count", 1);
					node.distance = v.real("Distance", 100.0f);
					compileInlineFilter(v, "Filter", node.hasFilter, node.filter);
					break;
				case COND_OBJECTS_OF_TYPE_EXIST:
					node.requiredCount = v.integer("Count", 1);
					compileInlineFilter(v, "Filter", node.hasFilter, node.filter);
					break;
				case COND_SPECIFIC_TRACK_PLAYING:
					node.trackTypeHash = v.id("TrackType");
					break;
				case COND_TIME_FROM_START:
					node.windowSec = v.real("Timeout", 0.0f);
					break;
				case COND_TRACK_PLAYED_COUNT:
					node.trackId = v.id("Track");
					node.requiredCount = v.integer("Count", 1);
					break;
				case COND_UNITS_FAR_FROM_BASE:
				{
					node.requiredCount = v.integer("MinUnitsToPass", 1);
					node.distance = v.real("MinDistanceFromBase", 100.0f);
					const std::vector<uint32_t> rel = v.flagWords("Relationship");
					node.relationshipMask = rel.empty() ? 0 : (int)(rel[0] & 0xF);
					break;
				}
				default:
					break;
				}

				g_cache.conditions[node.instanceId] = node;
				if ((int)spec.kind >= 0 && (int)spec.kind < 19)
					g_cache.hasCondType[(int)spec.kind] = true;
			}
		}
	}
}

void resetMatchMusicRuntime()
{
	g_cache.musicInitialized = false;
	g_cache.musicEnabled = false;
	g_cache.levelStartFrame = 0;
	g_cache.lastMusicStepFrame = 0;
	g_cache.activeStateSetId = 0;
	g_cache.currentStateId = 0;
	g_cache.factionEventName.clear();
	g_cache.lastEventName.clear();
	g_cache.engagements.clear();
	g_cache.scoredKills.clear();
	g_cache.recentEva.clear();
	for (std::map<uint32_t, DynamicStateDef>::iterator it = g_cache.states.begin(); it != g_cache.states.end(); ++it)
	{
		it->second.everEntered = false;
		it->second.everExited = false;
		it->second.lastEnterFrame = 0;
		it->second.lastExitFrame = 0;
	}
	for (std::map<uint32_t, ConditionNode>::iterator it = g_cache.conditions.begin(); it != g_cache.conditions.end(); ++it)
	{
		it->second.hasCachedEval = false;
		it->second.nextEvalFrame = 0;
		it->second.firstHitFrame = 0;
		it->second.hitObjectIds.clear();
	}
}

void update()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !TheGameLogic ||
	    !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
	{
		if (g_cache.musicInitialized && pathMusicDecodeOn())
			resetMatchMusicRuntime();
		return;
	}
	const UnsignedInt nowFrame = TheGameLogic->getFrame();
	if (g_cache.musicInitialized && nowFrame < g_cache.lastMusicStepFrame && pathMusicDecodeOn())
		resetMatchMusicRuntime();
	g_cache.lastMusicStepFrame = nowFrame;
	stepDynamicMusic(nowFrame);
	stepLargeGroupAudio();
}

SummaryStats summaryStats()
{
	ensureLoaded();
	SummaryStats s;
	if (audioSettingsOn())
	{
		if (g_cache.eva.valid)
			++s.loadedAssetTypes;
		if (g_cache.animSound.valid)
			++s.loadedAssetTypes;
		if (g_cache.hasAudioLODs)
			++s.loadedAssetTypes;
		if (g_cache.hasLargeGroupMaps)
			++s.loadedAssetTypes;
		s.audioLODs = (int)g_cache.audioLODs.size();
		s.largeGroupMaps = (int)g_cache.largeGroupMaps.size();
	}
	if (pathMusicDynamicOn())
	{
		if (!g_cache.eventSets.empty())
			++s.loadedAssetTypes;
		if (!g_cache.stateSets.empty())
			++s.loadedAssetTypes;
		if (!g_cache.states.empty())
			++s.loadedAssetTypes;
		if (!g_cache.transitions.empty())
			++s.loadedAssetTypes;
		static const ConditionKind RETAIL_9_CONDS[9] = {
			COND_AND, COND_OR, COND_NOT,
			COND_STATE_CURRENTLY_ACTIVE, COND_STATE_LAST_ACTIVE,
			COND_ENGAGEMENT_COUNT, COND_SCORED_KILL_COUNT,
			COND_LOCAL_PLAYER_KILL_RATIO, COND_HIT_BY_SUPERWEAPON
		};
		for (int i = 0; i < 9; ++i)
		{
			if (g_cache.hasCondType[(int)RETAIL_9_CONDS[i]])
				++s.loadedAssetTypes;
		}
		s.eventSets = (int)g_cache.eventSets.size();
		s.stateSets = (int)g_cache.stateSets.size();
		s.dynamicStates = (int)g_cache.states.size();
		s.dynamicTransitions = (int)g_cache.transitions.size();
		s.conditionNuggets = (int)g_cache.conditions.size();
	}
	return s;
}

const EvaSettingsSpec &evaSettings()
{
	ensureLoaded();
	return g_cache.eva;
}

const AnimationSoundSettingsSpec &animationSoundSettings()
{
	ensureLoaded();
	return g_cache.animSound;
}

const std::vector<AudioLODEntry> &audioLODs()
{
	ensureLoaded();
	return g_cache.audioLODs;
}

const AudioLODEntry *audioLODByLevel(int level)
{
	ensureLoaded();
	for (size_t i = 0; i < g_cache.audioLODs.size(); ++i)
		if (g_cache.audioLODs[i].level == level)
			return &g_cache.audioLODs[i];
	return nullptr;
}

const std::vector<LargeGroupAudioMapEntry> &largeGroupAudioMaps()
{
	ensureLoaded();
	return g_cache.largeGroupMaps;
}

LargeGroupRuntimeStatus largeGroupStatus()
{
	ensureLoaded();
	LargeGroupRuntimeStatus st;
	for (size_t mi = 0; mi < g_cache.largeGroupRuntime.size(); ++mi)
	{
		for (size_t si = 0; si < g_cache.largeGroupRuntime[mi].size(); ++si)
		{
			if (g_cache.largeGroupRuntime[mi][si].playing)
				st.anyPlaying = true;
		}
	}
	st.activeMaxWeight = g_cache.largeGroupPeakActiveWeight;
	st.totalStarts = g_cache.largeGroupTotalStarts;
	st.totalStops = g_cache.largeGroupTotalStops;
	st.registeredUnits = (int)g_cache.largeGroupUnits.size();
	st.activeSoundName = g_cache.largeGroupActiveSound;
	return st;
}

PathMusicDynamicStatus pathMusicStatus()
{
	ensureLoaded();
	PathMusicDynamicStatus st;
	st.enabled = g_cache.musicEnabled;
	st.initialized = g_cache.musicInitialized;
	std::map<uint32_t, DynamicStateSetDef>::const_iterator ssIt = g_cache.stateSets.find(g_cache.activeStateSetId);
	if (ssIt != g_cache.stateSets.end())
		st.stateSetName = ssIt->second.name;
	std::map<uint32_t, DynamicStateDef>::const_iterator curIt = g_cache.states.find(g_cache.currentStateId);
	if (curIt != g_cache.states.end())
		st.currentStateName = curIt->second.name;
	st.factionEventName = g_cache.factionEventName;
	st.lastEventName = g_cache.lastEventName;
	st.transitionCount = g_cache.transitionCount;
	st.eventCount = g_cache.eventCount;
	return st;
}

Bool shouldAllowEnemySightedEva(const Object *sightedEnemy, const Player *localPlayer)
{
	if (!audioSettingsOn() || !sightedEnemy || !localPlayer || !TheGameLogic)
		return TRUE;
	ensureLoaded();
	// AudioSettings.xml: PlayEnemySightedEventsOnlyFromNearbyUnits="false" in retail 1.12;
	// only filter by EnemySightedMaxVoicePositionScanRange (1100) when enabled.
	if (!g_cache.eva.valid || !g_cache.eva.playEnemySightedEventsOnlyFromNearbyUnits)
		return TRUE;
	const float maxRange = (float)g_cache.eva.enemySightedMaxVoicePositionScanRange;
	const float maxRangeSq = maxRange * maxRange;
	const Coord3D *ep = sightedEnemy->getPosition();
	if (!ep)
		return TRUE;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || !o->getControllingPlayer())
			continue;
		if (o->getControllingPlayer() != localPlayer &&
		    (!o->getTeam() || localPlayer->getRelationship(o->getTeam()) != ALLIES))
			continue;
		const Real dx = o->getPosition()->x - ep->x;
		const Real dy = o->getPosition()->y - ep->y;
		if (dx * dx + dy * dy <= maxRangeSq)
			return TRUE;
	}
	return FALSE;
}

void notifyCombatDamage(const Object *attacker, const Object *victim, const WeaponTemplate *weapon, Real damageDealt)
{
	if (!pathMusicDynamicOn() || !attacker || !victim || attacker == victim || damageDealt <= 0.0f || !TheGameLogic)
		return;
	ensureLoaded();
	const UnsignedInt nowFrame = TheGameLogic->getFrame();
	const Player *atkOwner = attacker->getControllingPlayer();
	const Player *vicOwner = victim->getControllingPlayer();

	CombatEngagementEvent ev;
	ev.frame = nowFrame;
	ev.attackerId = attacker->getID();
	ev.attackerPlayerIdx = atkOwner ? atkOwner->getPlayerIndex() : -1;
	ev.victimId = victim->getID();
	ev.victimPlayerIdx = vicOwner ? vicOwner->getPlayerIndex() : -1;
	g_cache.engagements.push_back(ev);

	// 0x929970 + 0x92A7E0: HitBySuperWeapon tracker
	if (weapon)
	{
		std::vector<uint32_t> wpnHashes;
		extractWeaponCandidateHashes(weapon, wpnHashes);
		if (!wpnHashes.empty())
		{
			const Player *observed = resolveObservedPlayer();
			for (std::map<uint32_t, ConditionNode>::iterator it = g_cache.conditions.begin();
			     it != g_cache.conditions.end(); ++it)
			{
				ConditionNode &c = it->second;
				if (c.kind != COND_HIT_BY_SUPERWEAPON || c.trackedWeaponId == 0)
					continue;
				if (std::find(wpnHashes.begin(), wpnHashes.end(), c.trackedWeaponId) == wpnHashes.end())
					continue;
				if (c.againstLocalOnly && (!observed || vicOwner != observed))
					continue;
				if (c.hasFilter && !c.filter.matches(victim, atkOwner))
					continue;
				const UnsignedInt windowFrames = (UnsignedInt)std::max(1.0f, std::ceil(c.windowSec * (float)LOGICFRAMES_PER_SECOND));
				if (!c.hitObjectIds.empty() && nowFrame > c.firstHitFrame + windowFrames)
					c.hitObjectIds.clear();
				const bool wasEmpty = c.hitObjectIds.empty();
				c.hitObjectIds.insert(victim->getID());
				if (wasEmpty)
					c.firstHitFrame = nowFrame;
			}
		}
	}
}

void notifyObjectKilled(const Object *victim, const Object *killer)
{
	if (!pathMusicDynamicOn() || !victim || !TheGameLogic)
		return;
	if (!killer || killer == victim)
		return;
	if (victim->getRelationship(killer) != ENEMIES)
		return;
	static const Int s_doNotScoreBit = RA3GameObjectTemplate::kindOfBit("DO_NOT_SCORE");
	const ThingTemplate *vtt = victim->getTemplate();
	const bool doNotScore = vtt && RA3GameObjectTemplate::of(vtt).hasKindOf() && s_doNotScoreBit >= 0 && RA3GameObjectTemplate::of(vtt).hasKindOfBit(s_doNotScoreBit);
	if (!victim->isKindOf(KINDOF_SCORE) || doNotScore ||
	    RA3WeaponStatuses::isOn(victim, "CLONED"))
		return;

	ensureLoaded();
	ScoredKillEvent ev;
	ev.frame = TheGameLogic->getFrame();
	ev.victimId = victim->getID();
	ev.victimPlayerIdx = victim->getControllingPlayer() ? victim->getControllingPlayer()->getPlayerIndex() : -1;
	ev.killerPlayerIdx = killer->getControllingPlayer() ? killer->getControllingPlayer()->getPlayerIndex() : -1;
	ev.victimTemplate = victim->getTemplate();
	g_cache.scoredKills.push_back(ev);
}

void notifyEvaEventPlayed(const char *evaEventName, const Coord3D *pos)
{
	if (!pathMusicDynamicOn() || !evaEventName || !*evaEventName || !TheGameLogic)
		return;
	ensureLoaded();
	RecentEvaEvent ev;
	ev.frame = TheGameLogic->getFrame();
	ev.evaInstanceId = Sage::instanceHash(evaEventName);
	ev.name = evaEventName;
	if (pos)
	{
		ev.hasPos = true;
		ev.pos = *pos;
	}
	g_cache.recentEva.push_back(ev);
}

Bool setDynamicStateSet(const char *stateSetName)
{
	if (!pathMusicDynamicOn() || !stateSetName || !*stateSetName)
		return FALSE;
	ensureLoaded();
	const uint32_t wantId = Sage::instanceHash(stateSetName);
	std::map<uint32_t, DynamicStateSetDef>::const_iterator it = g_cache.stateSets.find(wantId);
	if (it == g_cache.stateSets.end())
	{
		for (std::map<uint32_t, DynamicStateSetDef>::const_iterator sit = g_cache.stateSets.begin();
		     sit != g_cache.stateSets.end(); ++sit)
		{
			if (_stricmp(sit->second.name.c_str(), stateSetName) == 0)
			{
				it = sit;
				break;
			}
		}
	}
	if (it == g_cache.stateSets.end())
		return FALSE;

	g_cache.activeStateSetId = it->first;
	if (RA3Scripts::checkedOpsOn())
	{
		// (0x916860, E1) from the start again, in the same set too
		g_cache.currentStateId = 0;
		for (auto &state : g_cache.states)
		{
			state.second.everEntered = state.second.everExited = false;
			state.second.lastEnterFrame = state.second.lastExitFrame = 0;
		}
		g_cache.musicEnabled = true;
		return TRUE;
	}
	// If the current state is not in the newly bound state set, reset currentStateId to 0 so
	// stepDynamicMusic enters states[0] of the new state set (0x9167A0 / 0x916830).
	if (g_cache.currentStateId != 0 &&
	    std::find(it->second.stateIds.begin(), it->second.stateIds.end(), g_cache.currentStateId) == it->second.stateIds.end())
	{
		const UnsignedInt nowFrame = TheGameLogic ? TheGameLogic->getFrame() : 0u;
		std::map<uint32_t, DynamicStateDef>::iterator oldIt = g_cache.states.find(g_cache.currentStateId);
		if (oldIt != g_cache.states.end())
		{
			oldIt->second.everExited = true;
			oldIt->second.lastExitFrame = nowFrame;
			if (!oldIt->second.exitEvent.empty())
				fireMusicEventInternal(oldIt->second.exitEvent);
		}
		g_cache.currentStateId = 0;
	}
	return TRUE;
}

void setDynamicSystemEnabled(Bool enable)
{
	if (!pathMusicDynamicOn())
		return;
	ensureLoaded();
	g_cache.musicEnabled = (enable != FALSE);
}

Bool enableDefaultDynamicSystem()
{
	if (!pathMusicDynamicOn())
		return FALSE;
	ensureLoaded();
	if (g_cache.activeStateSetId == 0 || RA3Scripts::checkedOpsOn())		// (0x56EA10: the standard one, whatever was on)
		setDynamicStateSet("Standard_Full");
	g_cache.musicEnabled = (g_cache.activeStateSetId != 0);
	return g_cache.musicEnabled ? TRUE : FALSE;
}

Bool resumeDynamicSystem()
{
	if (!pathMusicDynamicOn())
		return FALSE;
	ensureLoaded();
	if (g_cache.activeStateSetId == 0)
		setDynamicStateSet("Standard_Full");
	if (g_cache.activeStateSetId == 0)
		return FALSE;
	g_cache.musicEnabled = true;
	if (g_cache.currentStateId != 0)
	{
		std::map<uint32_t, DynamicStateDef>::const_iterator it = g_cache.states.find(g_cache.currentStateId);
		if (it != g_cache.states.end() && !it->second.enterEvent.empty() && RA3Music::status().event.empty())
			fireMusicEventInternal(it->second.enterEvent);
	}
	return TRUE;
}

void suspendDynamicMusic()
{
	if (g_cache.activeStateSetId == 0 || !g_cache.musicEnabled)
		return;
	g_cache.musicEnabled = false;
	g_cache.currentStateId = 0;
}

void letDynamicMusicGoOn()
{
	if (g_cache.activeStateSetId != 0)
		g_cache.musicEnabled = true;
}

void stopDynamicMusic(unsigned fadeMs)
{
	if (pathMusicDynamicOn())
	{
		ensureLoaded();
		g_cache.musicEnabled = false;
	}
	RA3Music::stop(fadeMs);
}

void fadeDynamicMusic(Bool fadeIn, Real durationSec)
{
	const unsigned fadeMs = durationSec > 0.0f ? static_cast<unsigned>(durationSec * 1000.0f + 0.5f) : 0u;
	if (fadeIn)
	{
		resumeDynamicSystem();
	}
	else
	{
		stopDynamicMusic(fadeMs);
	}
}

Bool triggerPathMusicEvent(const char *eventName)
{
	if (!pathMusicDynamicOn() || !eventName || !*eventName)
		return FALSE;
	ensureLoaded();
	SageAssetManager *mgr = TheSageAssetManager ? TheSageAssetManager : SageAssetManager::active();
	if (mgr && !mgr->find("PathMusicEvent", eventName))
		return FALSE;
	fireMusicEventInternal(eventName);
	return TRUE;
}

Bool hasTriggeredPathMusicEvent(const char *eventName)
{
	if (!eventName || !*eventName)
		return FALSE;
	std::map<std::string, int>::const_iterator it =
		g_cache.triggeredEventCounts.find(Sage::lowerCase(eventName));
	return (it != g_cache.triggeredEventCounts.end() && it->second > 0) ? TRUE : FALSE;
}

void onLargeGroupUnitUpdate(const Drawable *draw, const UnsignedInt *keys, size_t keyCount, UnsignedShort unitWeight, Bool active)
{
	if (!draw)
		return;
	const DrawableID did = draw->getID();
	if (did == INVALID_DRAWABLE_ID)
		return;
	if (!active || !audioSettingsOn() || !keys || keyCount == 0)
	{
		g_cache.largeGroupUnits.erase(did);
		return;
	}
	RegisteredLargeGroupUnit &u = g_cache.largeGroupUnits[did];
	u.drawId = did;
	u.weight = (unitWeight > 0) ? (uint16_t)unitWeight : (uint16_t)1;
	u.keys.assign(keys, keys + keyCount);
}

void setOnScreenQuery(OnScreenQuery query) { s_onScreenQuery = query; }

} // namespace RA3AudioSettings4
