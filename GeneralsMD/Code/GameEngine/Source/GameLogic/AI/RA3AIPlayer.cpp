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

// RA3AIPlayer.cpp -- CustomSageEngine (R8): Red Alert 3's skirmish AI. See RA3AIPlayer.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3AIBuild.h"
#include "GameLogic/RA3ConquerMetrics.h"
#include "GameLogic/RA3Visibility.h"
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "Common/PerfStats.h"

#include "Common/Energy.h"
#include "Common/GameState.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/RA3Game.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3CampaignData5.h"
#include "Common/RA3Tutorial.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/RA3Commander.h"
#include "GameClient/RA3Eva.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3LocomotorTemplate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/RA3Orders.h"	// (AI timing package) its waiting orders in its CRC
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3LureObjectsUpdate.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/RA3WallPiece.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameNetwork/GameInfo.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include "WWMath/DetMath.h"	// CustomSageEngine (M1): the logic's transcendental functions

namespace RA3AI
{

UnsignedInt reportFrames()
{
	static const UnsignedInt frames = []() -> UnsignedInt {
		const char *s = getenv("RA3_AI_REPORT");
		const Real seconds = s ? static_cast<Real>(atof(s)) : 0.0f;
		return seconds > 0.0f ? static_cast<UnsignedInt>(seconds * LOGICFRAMES_PER_SECOND + 0.5f) : 0u;
	}();
	return frames;
}

Real worthOf(const Object *o)
{
	Real cost = static_cast<Real>(RA3ObjectResourceInfo::of(o->getTemplate()).getBuildCost());
	const BodyModuleInterface *body = o->getBodyModule();
	if (body && body->getMaxHealth() > 0.0f)
		cost *= body->getHealth() / body->getMaxHealth();
	return cost;
}

void say(const char *fmt, ...)
{
	char buf[4096];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	fprintf(stderr, "[ra3ai] t=%u %s\n", TheGameLogic ? TheGameLogic->getFrame() : 0u, buf);
	DEBUG_LOG(("[ra3ai] %s", buf));
}

} // namespace RA3AI

using RA3AI::reportFrames;
using RA3AI::say;
using RA3AI::distance2;

namespace
{

#define STATE_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND / 2))	///< how often the states are scored
#define PLACE_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND / 3))	///< how often built buildings, nanocores are put down
#define PATH_FRAMES ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 30))	///< how long a path check holds
const Real FAR_AWAY = 1.0e9f;

/// (RA3_AI_PROFILE=1: the wall time the AIs take, by part, with the reports; not the game's logic)
struct Profile
{
	enum { LOOK, STATES, BUILDING, UNITS, STRATEGY, MICRO, PLACEMENT, POWERS, PARTS };
	double ms[PARTS] = {};
	// (2026-11-02) the worst frame of each part since the last print (all the AIs together in that frame), and which
	double frameMs[PARTS] = {}, worstMs[PARTS] = {};
	UnsignedInt frameOf = 0, worstFrame[PARTS] = {};
	UnsignedInt firstFrame = 0, lastPrinted = 0;
	std::chrono::steady_clock::time_point since;
	Bool started = FALSE;
};
Profile g_profile;
const bool g_profiling = getenv("RA3_AI_PROFILE") != nullptr;

/// times a part of the update
class ProfilePart
{
public:
	explicit ProfilePart(Int part) : m_part(part)
	{
		if (g_profiling)
			m_start = std::chrono::steady_clock::now();
	}
	~ProfilePart()
	{
		if (!g_profiling)
			return;
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m_start).count();
		g_profile.ms[m_part] += ms;
		const UnsignedInt now = TheGameLogic->getFrame();
		if (now != g_profile.frameOf)
		{
			for (Int i = 0; i < Profile::PARTS; ++i)
				g_profile.frameMs[i] = 0.0;
			g_profile.frameOf = now;
		}
		g_profile.frameMs[m_part] += ms;
		if (g_profile.frameMs[m_part] > g_profile.worstMs[m_part])
		{
			g_profile.worstMs[m_part] = g_profile.frameMs[m_part];
			g_profile.worstFrame[m_part] = now;
		}
	}
private:
	Int m_part;
	std::chrono::steady_clock::time_point m_start;
};

/// the profile so far (once per report period, by whichever AI reports first), then from zero again
void printProfile()
{
	if (!g_profiling)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const auto t = std::chrono::steady_clock::now();
	if (!g_profile.started)
	{
		g_profile.started = TRUE;
		g_profile.firstFrame = g_profile.lastPrinted = now;
		g_profile.since = t;
		return;
	}
	if (now == g_profile.lastPrinted || now <= g_profile.firstFrame)
		return;
	g_profile.lastPrinted = now;
	const double frames = static_cast<double>(now - g_profile.firstFrame);
	const double all = std::chrono::duration<double, std::milli>(t - g_profile.since).count();
	static const char *const NAMES[] = {"look", "states", "building", "units", "strategy", "micro", "placement", "powers"};
	char buf[512];
	Int n = snprintf(buf, sizeof(buf), "profile, ms a frame over %.0f frames: all %.2f, AIs", frames, all / frames);
	double ai = 0.0;
	for (Int i = 0; i < Profile::PARTS; ++i)
		ai += g_profile.ms[i];
	n += snprintf(buf + n, sizeof(buf) - n, " %.2f (", ai / frames);
	for (Int i = 0; i < Profile::PARTS && n > 0 && n < static_cast<Int>(sizeof(buf)); ++i)
		n += snprintf(buf + n, sizeof(buf) - n, "%s%s %.2f", i ? ", " : "", NAMES[i], g_profile.ms[i] / frames);
	if (n > 0 && n < static_cast<Int>(sizeof(buf)))
		snprintf(buf + n, sizeof(buf) - n, ")");
	say("%s", buf);
	// (the worst frames)
	n = snprintf(buf, sizeof(buf), "profile, worst frames:");
	for (Int i = 0; i < Profile::PARTS && n > 0 && n < static_cast<Int>(sizeof(buf)); ++i)
		n += snprintf(buf + n, sizeof(buf) - n, " %s %.2f (f%u)", NAMES[i], g_profile.worstMs[i], g_profile.worstFrame[i]);
	say("%s", buf);
	for (Int i = 0; i < Profile::PARTS; ++i)
		g_profile.ms[i] = g_profile.worstMs[i] = 0.0;
	g_profile.firstFrame = now;
	g_profile.since = t;
}

/// the slot a skirmish or network player plays (-1 none)
Int slotOf(const Player *p)
{
	return RA3Player::slotOf(p);
}

/// what an object is worth: its cost, as much of it as it has health
Real worth(const Object *o)
{
	return RA3AI::worthOf(o);
}

KindOfType kindNamed(const char *name)
{
	const Int bit = KindOfMaskType::getSingleBitFromName(name);
	return bit >= 0 ? static_cast<KindOfType>(bit) : KINDOF_INVALID;
}

Bool isTechBuilding(const Object *o)
{
	static const KindOfType ra3Tech = kindNamed("NEUTRAL_TECH");
	return o->isKindOf(KINDOF_TECH_BUILDING) || (ra3Tech != KINDOF_INVALID && o->isKindOf(ra3Tech));
}

/// a flag set of a heuristic's data, as the engine's KindOf
KindOfMaskType kindsOf(const Sage::XmlView &v, const char *field)
{
	KindOfMaskType out;
	const Sage::XmlField *f = v.field(field);
	if (!f)
		return out;
	const std::vector<uint32_t> words = v.flagWords(field);
	for (size_t w = 0; w < words.size(); ++w)
		for (Int b = 0; b < 32; ++b)
			if ((words[w] >> b) & 1)
				if (const char *name = RA3AI::layout().enumName(f->enumIndex, static_cast<Int>(w * 32 + b)))
				{
					const Int bit = KindOfMaskType::getSingleBitFromName(name);
					if (bit >= 0)
						out.set(bit);
				}
	return out;
}

/// whether the data's surface flags (AITargetLocationBitFlags: bit 0 Water, bit 1 Land) take a place
Bool onSurface(UnsignedInt flags, const Coord3D &pos)
{
	if ((flags & 3) == 3 || flags == 0)
		return TRUE;
	const Bool water = TheTerrainLogic->isUnderwater(pos.x, pos.y);
	return water ? (flags & 1) != 0 : (flags & 2) != 0;
}

/// a place near pos where a unit with that locomotor set can be (rings out to maxRadius); FALSE: none
Bool nearestValid(const PathfindLocoProps &set, const Coord3D &pos, Real maxRadius, Coord3D &out)
{
	RA3Pathfinder *pf = RA3Pathfinder::get();
	if (!pf)
		return FALSE;
	for (Real r = 0.0f; r <= maxRadius; r += 40.0f)
	{
		const Int steps = r <= 0.0f ? 1 : 16;
		for (Int i = 0; i < steps; ++i)
		{
			const Real a = (2.0f * PI * i) / steps;
			Coord3D p = pos;
			p.x += r * DETMATH_cosf(a);
			p.y += r * DETMATH_sinf(a);
			if (p.x < 0.0f || p.y < 0.0f)
				continue;
			p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
			if (pf->validMovementPosition(FALSE, LAYER_GROUND, set, &p))
			{
				out = p;
				return TRUE;
			}
		}
	}
	return FALSE;
}

} // namespace

//-------------------------------------------------------------------------------------------------
namespace
{
/// Strips "AIPersonalityDefinition:" prefix if present
const char *stripPersonalityPrefix(const char *raw)
{
	if (!raw)
		return "";
	static const char PREFIX[] = "AIPersonalityDefinition:";
	const size_t n = sizeof(PREFIX) - 1;
	return _strnicmp(raw, PREFIX, n) == 0 ? raw + n : raw;
}

/// Finds an AIPersonalityDefinition by name (also matching Core13 numbered skirmish names like "1SovietHeavyArmor")
const Sage::Asset *findPersonalityAsset(const char *raw)
{
	const char *stripped = stripPersonalityPrefix(raw);
	if (!stripped || !*stripped)
		return nullptr;
	if (const Sage::Asset *exact = RA3AI::find("AIPersonalityDefinition", stripped).asset())
		return exact;
	if (stripped[0] < '0' || stripped[0] > '9')
	{
		char numbered[128];
		for (char d = '1'; d <= '9'; ++d)
		{
			snprintf(numbered, sizeof(numbered), "%c%s", d, stripped);
			if (const Sage::Asset *numAsset = RA3AI::find("AIPersonalityDefinition", numbered).asset())
				return numAsset;
		}
	}
	return nullptr;
}

/// Maps campaign difficulty string or ScriptEngine global difficulty to RA3AI::Difficulty (0..3)
Int resolveCampaignDifficulty()
{
	if (RA3CampaignData5::isMissionActive())
	{
		const char *d = RA3CampaignData5::activeMission().difficulty.c_str();
		if (_stricmp(d, "easy") == 0)
			return RA3AI::DIFFICULTY_EASY;
		if (_stricmp(d, "normal") == 0 || _stricmp(d, "medium") == 0)
			return RA3AI::DIFFICULTY_MEDIUM;
		if (_stricmp(d, "hard") == 0)
			return RA3AI::DIFFICULTY_HARD;
		if (_stricmp(d, "brutal") == 0)
			return RA3AI::DIFFICULTY_BRUTAL;
	}
	if (TheScriptEngine)
	{
		const Int gd = static_cast<Int>(TheScriptEngine->getGlobalDifficulty());
		if (gd <= 0)
			return RA3AI::DIFFICULTY_EASY;
		if (gd == 1)
			return RA3AI::DIFFICULTY_MEDIUM;
		return RA3AI::DIFFICULTY_HARD;
	}
	return RA3AI::DIFFICULTY_MEDIUM;
}

/// Tracks per-player frame-0 script overrides before RA3AIPlayer::start() runs on frame 1
struct CampaignPreStartFlags
{
	UnsignedInt mgrOverriddenMask = 0;
	Bool buildStartedOverridden = FALSE;
	Bool repairsOverridden = FALSE;
};
std::map<const RA3AIPlayer *, CampaignPreStartFlags> g_preStartFlags;
} // namespace

//-------------------------------------------------------------------------------------------------
/// his own, of those there are (84D460, E1: the original's player holds it himself, at +144)
RA3AIPlayer *RA3AIPlayer::of( Player *p )
{
	const std::vector<RA3AIPlayer *> &all = livePlayers();
	const auto his = std::find_if(all.begin(), all.end(), [p](const RA3AIPlayer *ai) { return ai != nullptr && ai->m_player == p; });
	return p != nullptr && his != all.end() ? *his : nullptr;
}

const RA3AIPlayer *RA3AIPlayer::of( const Player *p )
{
	return of(const_cast<Player *>(p));
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::wantedFor( const Player *p )
{
	const Int slot = p ? slotOf(p) : -1;
	const GameSlot *gs = TheGameInfo && slot >= 0 && slot < MAX_SLOTS ? TheGameInfo->getConstSlot(slot) : nullptr;
	if (gs && gs->isAI() && gs->getAILevel() >= 0 && gs->getAILevel() < RA3AI::DIFFICULTY_COUNT)
		return TRUE;
	// CustomSageEngine (rules 4, Phase 2: 0x00844850 / 0x008D5650) Single-player / campaign computer sides with an ArmyDefinition
	if (!RA3AI::mapAIOn() || !p || slot >= 0)
		return FALSE;
	if (!TheGameLogic || TheGameLogic->isInShellGame() || TheGameLogic->getGameMode() != GAME_SINGLE_PLAYER)
		return FALSE;
	if (p->getPlayerType() != PLAYER_COMPUTER || p->isPlayerObserver() || !p->isPlayableSide())
		return FALSE;
	if (ThePlayerList && p == ThePlayerList->getNeutralPlayer())
		return FALSE;
	return RA3AI::army(p->getSide().str()) != nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3AIPlayer::RA3AIPlayer( Player *p ) :
	m_player(p),
	m_level(-1),
	m_started(FALSE),
	m_startFrame(0),
	m_opening(-1),
	m_openingStep(0),
	m_openingDone(FALSE),
	m_lastExpansionFrame(0),
	m_budget(-1),
	m_nextStates(0),
	m_reserve(0.0f),
	m_teamReserve(0.0f),
	m_primaryEnemies(0),
	m_nextStrategy(0),
	m_nextEnemySort(0),
	m_nextMicro(0),
	m_nextDodge(0),
	m_nextUnits(0),
	m_openingWait(0),
	m_nextBuild(0),
	m_lastStructure(0),
	m_nextPowers(0),
	m_nextProtocols(0),
	m_nextEmergencies(0),
	m_nextRedAlert(0),
	m_redAlertFrame(0),
	m_emergency(0),
	m_packedFrame(0),
	m_nextDefend(0),
	m_protocolsFound(FALSE),
	m_personality(nullptr),
	m_army(nullptr),
	m_seenFrame(~0u),
	m_basesFrame(~0u),
	m_nextReport(0)
{
	for (Int a = 0; a < RA3AI::ACCOUNT_COUNT; ++a)
		m_account[a] = 0.0f;
	for (Int c = 0; c < 8; ++c)
		m_placeCodes[c] = 0;
	// (AIPlayer turns the player's unit production off, for Zero Hour's scripts to turn on; this one makes its units
	// itself, as AISkirmishPlayer)
	p->setCanBuildUnits(true);
	m_coopAllowed = RA3AI::coopPartnerOn();	// (8D5760, E2) until a script forbids it
	if (RA3AI::campaignSkirmishAINew() && p && slotOf(p) < 0 && TheGameLogic && TheGameLogic->getGameMode() == GAME_SINGLE_PLAYER)
	{
		m_campaignMode = TRUE;
		m_buildStarted = FALSE;
		m_useRepairs = FALSE;
	}
	forgetRates();		// (another game, or one loaded)
	// (R8.8) the ones there are (RA3AI::noticePower tells them of the powers used)
	livePlayers().push_back(this);
}

//-------------------------------------------------------------------------------------------------
RA3AIPlayer::~RA3AIPlayer()
{
	g_preStartFlags.erase(this);
	std::vector<RA3AIPlayer *> &live = livePlayers();
	live.erase(std::remove(live.begin(), live.end(), this), live.end());
}

//-------------------------------------------------------------------------------------------------
std::vector<RA3AIPlayer *> &RA3AIPlayer::livePlayers()
{
	static std::vector<RA3AIPlayer *> live;
	return live;
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::onUnitProduced( Object *factory, Object *unit )
{
	// (84D460 -> 890BF0 -> 88E8B0, E1) paused AI ignores production callbacks, and does not write AIUpdate::m_isRecruitable
	const char *prodOld = CSE_LOGIC_ENV("CSE_RA3_AI_UNIT_PRODUCED_OLD");
	const Bool prod112 = Sage::isRedAlert3Family() && !(prodOld != nullptr && prodOld[0] == '1');
	if (prod112 && m_paused)
		return;
	if (factory && unit && RA3AI::campaignSkirmishAINew() && m_campaignMode)
	{
		m_recruitableUnits.insert(unit->getID());
		if (!prod112)
			if (AIUpdateInterface *ai = unit->getAI())
				ai->setIsRecruitable(TRUE);
	}
	if (m_build && unit)
		m_build->noteBuilt(unit->getTemplate());
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::onProductionCancelled( Object *factory, const ThingTemplate *what, ProductionID id )
{
	if (m_build)
		m_build->queueCancelled(factory, what);
}

void RA3AIPlayer::onProductionFinished( Object *factory, const ThingTemplate *what, const RA3UpgradeTemplate *upgrade, ProductionID id )
{
	if (m_build)
		m_build->queueFinished(factory, what);
}

void RA3AIPlayer::onProductionLeft( Object *factory, const AsciiString &queueType )
{
	if (m_build)
		m_build->queueLeft(factory, RA3AIBuild::queueByName(queueType.str()));
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::yardPaysByAccount()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_YARD_PAID_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

void RA3AIPlayer::notePayment( Player *by, const ThingTemplate *what, Bool upgrade, UnsignedInt amount )
{
	if (RA3AIPlayer *ai = of(by))
		if (ai->m_build)
			ai->m_build->notePaid(what, upgrade, amount);
}

void RA3AIPlayer::notePowerPayment( Player *by, UnsignedInt amount )
{
	if (RA3AIPlayer *ai = of(by))
		if (ai->m_build)
			ai->m_build->notePowerPaid(amount);
}

void RA3AIPlayer::noteKill( const Object *killer, const Object *victim )
{
	RA3AIPlayer *his = of(victim->getControllingPlayer());
	if (his && his->m_build)
		his->m_build->noteLoss(victim);
	RA3AIPlayer *ai = killer ? of(killer->getControllingPlayer()) : nullptr;
	if (ai && ai->m_build)
		ai->m_build->noteKill(killer, victim);
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::onStructureProduced( Object *factory, Object *structure )
{
	const char *rebOld = CSE_LOGIC_ENV("CSE_RA3_AI_REBUILD_SCAN_OLD");
	const Bool reb112 = Sage::isRedAlert3Family() && !(rebOld != nullptr && rebOld[0] == '1');
	if ((!reb112 || !m_paused) && m_build && structure)	// (890C20, E1: m_paused gates BuildManager notice only)
		m_build->noteBuilt(structure->getTemplate());
	if (structure && m_useRebuildSystem && RA3AI::campaignSkirmishAINew())
	{
		// (8D8880 -> 88BBD0, E1: runs regardless of m_paused, strict < 0.5f across all matching empty slots)
		const Coord3D &pos = *structure->getPosition();
		for (RebuildSlot &slot : m_rebuildSlots)
			if (slot.liveId == INVALID_ID && RA3AI::same(slot.tmpl, structure->getTemplate()))
			{
				const Real d2 = reb112
					? (slot.pos.x - pos.x) * (slot.pos.x - pos.x) + (slot.pos.y - pos.y) * (slot.pos.y - pos.y) + (slot.pos.z - pos.z) * (slot.pos.z - pos.z)
					: distance2(slot.pos, pos);
				if (reb112 ? (d2 < 0.5f) : (d2 <= 80.0f * 80.0f))
				{
					slot.liveId = structure->getID();
					slot.lostFrame = 0;
					if (!reb112)
						break;
				}
			}
	}
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_AI_HEURISTIC_OLD=1, and the other games (not read): the conditions below as before, and the states looked at twice a second
static Bool heuristicsAsOriginal()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_HEURISTIC_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** (859D50, E1) all of 8CC130 first: the tactics, the emergencies, the powers; then his teams, one by one (852FD0), each one's micromanager (8D98D0).
	* That one asks for no manager's switch, but only the tactics make such teams. CSE_RA3_AI_MICRO_ORDER_OLD=1, and with the old micromanagers:
	* right after the tactics, as before */
static Bool microComesLast()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_MICRO_ORDER_OLD");
	return !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// CSE_RA3_AI_<name>_OLD=1, and the other games: as before
static Bool as112( const char *old )
{
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

void RA3AIPlayer::update()
{
	Sage::ScopedGame sg(m_player && Sage::isDualRauSide(m_player->getSide().str())
		? Sage::Game::Uprising
		: (TheSageAssetManager ? TheSageAssetManager->game() : Sage::currentGame()));
	if (!m_started)
	{
		start();
		if (!m_started)
			return;
	}
	if (!m_personality)
		return;
	const Bool campNew = m_campaignMode && RA3AI::campaignSkirmishAINew();
	// (Phase 2: 0x008CC130) +2228 m_paused (PLAYER_TOGGLE_SKIRMISH_AI) & player-dead check gate the entire SkirmishAI::update
	if (campNew && (m_paused || (m_player && m_player->isPlayerDead())))
	{
		// (859D50, E1) only what 8CC130 does stands still: the player goes on with his teams (852FD0), and they fight on
		if (!m_player->isPlayerDead() && teamMicroAsOriginal() && microComesLast())
		{
			look();
			updateMicro();
		}
		return;
	}
	// (8CC130, E1) its states come before the co-commander's two looks, its emergencies and whom to help before its powers.
	// CSE_RA3_AI_PART_ORDER_OLD=1: the other way round
	const Bool ordered = as112(CSE_LOGIC_ENV("CSE_RA3_AI_PART_ORDER_OLD"));
	if (campNew && !ordered)
	{
		updateCoopMonitor();
		updateMonitorStatus();
	}
	// (0x8CC1F9; Uprising 0x90AE39) his greeting
	if (TheGameLogic->getFrame() - m_startFrame == static_cast<UnsignedInt>(m_personality->view.real("SkirmishTimeTillGreeting", 1.5f) * LOGICFRAMES_PER_SECOND))
		RA3Commander::say(m_player, RA3Commander::START_GAME);
	const Bool hunts = !m_scriptHunts.empty();
	ra3EnemyTable(FALSE);	// CustomSageEngine (rules 4, E259 12-14, AI_PAIR_ORDER: 8BD910 from 8C9F80, each update) its target players' table kept
	if (hunts)
		updateScriptHunts();
	if (!m_build)
		updateBank();
	{
		// (what it sees: once a frame, whichever part asks first; here, to time it apart)
		ProfilePart pp(Profile::LOOK);
		look();
	}
	if (TheGameLogic->getFrame() >= m_nextStates)
	{
		ProfilePart pp(Profile::STATES);
		updateStates();
		// (8899F0, E1) every second; after the first look its index later, so that not all of them look in the same frame
		const UnsignedInt now = TheGameLogic->getFrame();
		if (!heuristicsAsOriginal())
			m_nextStates = nextTick(now, STATE_FRAMES);
		else
		{
			const Bool first = m_nextStates <= m_startFrame;
			m_nextStates = now + (first ? (UnsignedInt)std::max(m_player->getPlayerIndex(), 1) : (UnsignedInt)LOGICFRAMES_PER_SECOND);
		}
	}
	if (campNew && ordered)
	{
		updateCoopMonitor();
		updateMonitorStatus();
	}
	// (R8.3) the base: what to build, where it goes; (R8.4) the units
	// (Phase 2: 0x008D17F0) +2236 m_buildStarted gates AIBuildManager (OpeningMover, BaseBuilder, UnitBuilder, Upgraders)
	if (m_build)
	{
		ProfilePart pp(Profile::BUILDING);
		m_build->update(!campNew || m_buildStarted);
	}
	else if (!campNew || m_buildStarted)
	{
		{
			ProfilePart pp(Profile::BUILDING);
			updateBuilding();
		}
		if (!campNew || m_mgrEnabled[MGR_UNIT_BUILDER])
		{
			ProfilePart pp(Profile::UNITS);
			updateUnits();
		}
	}
	// (R8.5) the strategy: operations, teams, tactics
	// (Phase 2: 0x008CC130) In campaign mode, AIStrategyManager (+1784, gated by aiTactical), AIEmergencyManager (+1788),
	// and AISpecialPowerManager (+2152) run immediately even while m_buildStarted == 0 or before opening completes!
	// (8CC130, E1: from the first frame on, with the opening or without: its scouts and engineers are asked for then)
	// (859D50) whatever its managers may do
	const Bool microLast = teamMicroAsOriginal() && microComesLast();
	const Bool acts = campNew || m_build || m_openingDone || TheGameLogic->getFrame() >= m_startFrame + 60 * LOGICFRAMES_PER_SECOND;
	if (acts)
	{
		if (!campNew || m_mgrEnabled[MGR_TACTICAL])
		{
			{
				ProfilePart pp(Profile::STRATEGY);
				if (tacticsAsOriginal())
					updateTactics();
				else
					updateStrategy();
			}
			if (!teamMicroAsOriginal() || !microComesLast())
			{
				// (R8.6) the micromanagers: retreat, the hurt, the abilities
				ProfilePart pp(Profile::MICRO);
				updateMicro();
			}
		}
		// (R8.8) the protocols, the player's powers, the red alert; the emergencies
		ProfilePart pp(Profile::POWERS);
		if (ordered)
			updateEmergencies();
		else
		{
			updatePowers();
			updateEmergencies();
		}
	}
	if (tacticsAsOriginal())
		chooseWhomToHelp();
	if (ordered && acts)
	{
		ProfilePart pp(Profile::POWERS);
		updatePowers();
	}
	// (8CC130: where a unit unpacks is a tactic's, by the tactics' switch, let build or not)
	if (m_build ? m_mgrEnabled[MGR_TACTICAL] : (!campNew || m_buildStarted) && (TheGameLogic->getFrame() + m_player->getPlayerIndex()) % PLACE_FRAMES == 0)
	{
		ProfilePart pp(Profile::PLACEMENT);
		updatePlacement();
	}
	if (microLast)
	{
		ProfilePart pp(Profile::MICRO);
		updateMicro();
	}
	report();
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_AI_BANK_OLD=1, and the other games (not read): the shares are made up to the whole, the slush fund's like the others'
static Bool banksAsOriginal()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_BANK_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::start()
{
	Sage::ScopedGame sg(m_player && Sage::isDualRauSide(m_player->getSide().str())
		? Sage::Game::Uprising
		: (TheSageAssetManager ? TheSageAssetManager->game() : Sage::currentGame()));
	// (the players' starting buildings are there from the first frame)
	if (TheGameLogic->getFrame() < 1)
		return;
	m_started = TRUE;
	m_startFrame = TheGameLogic->getFrame();
	m_lastExpansionFrame = m_startFrame;
	const Int slot = slotOf(m_player);
	const GameSlot *gs = TheGameInfo && slot >= 0 && slot < MAX_SLOTS ? TheGameInfo->getConstSlot(slot) : nullptr;
	if (m_campaignMode && RA3AI::campaignSkirmishAINew())
	{
		if (m_level < 0 || m_level >= RA3AI::DIFFICULTY_COUNT)
			m_level = resolveCampaignDifficulty();
		const CampaignPreStartFlags pre = g_preStartFlags[this];
		if (!pre.buildStartedOverridden)
			m_buildStarted = FALSE;
		if (!pre.repairsOverridden)
			m_useRepairs = FALSE;
		// (0x008D5650 / 0x00CB096C..0x00CB09B4) Read all 9 SidesInfo per-manager difficulty bitmasks
		static const char *const MGR_KEYS[MGR_COUNT] = {
			"aiBaseBuilder", "aiEconomyBuilder", "aiOpeningMover", "aiUnitUpgrader",
			"aiScienceUpgrader", "aiTactical", "aiTeamBuilder", "aiUnitBuilder", "aiWallBuilder"
		};
		const AsciiString pName = TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey());
		SidesInfo *si = TheSidesList ? TheSidesList->findSideInfo(pName) : nullptr;
		Dict *dict = si ? si->getDict() : nullptr;
		for (Int m = 0; m < MGR_COUNT; ++m)
		{
			// (8D5650, E2: of the nine keys the program reads this one alone, 8D5868)
			if ((pre.mgrOverriddenMask & (1u << m)) || (RA3AIBuild::on() && m != MGR_TACTICAL))
				continue;
			Bool exists = FALSE;
			const Int mask = dict ? dict->getInt(NAMEKEY(MGR_KEYS[m]), &exists) : 0xFF;
			if (exists && (mask & (1 << m_level)) == 0)
				m_mgrEnabled[m] = FALSE;
		}
	}
	else
	{
		m_level = gs && gs->isAI() ? gs->getAILevel() : -1;
	}
	if (m_level < 0 || m_level >= RA3AI::DIFFICULTY_COUNT)
	{
		// (a test scenario's player, or a game from before R8: it does nothing)
		m_level = -1;
		if (reportFrames())
			say("%s: passive (no AI level in its slot)", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str());
		return;
	}
	choosePersonality();
	if (!m_personality)
	{
		m_level = -1;
		return;
	}
	if (m_campaignMode && RA3AI::campaignSkirmishAINew())
	{
		if (m_personality->coopPersonality && !RA3AI::coopPartnerOn())
			m_coopAllowed = TRUE;
		if (!m_mgrEnabled[MGR_OPENING_MOVER])
		{
			m_opening = -1;
			m_openingStep = 0;
			m_openingDone = TRUE;
		}
		if (m_useRebuildSystem)
			scanRebuildSystem();
	}
	if (RA3AIBuild::on())
		m_build.reset(new RA3AIBuild(*this));
	// (8C4690, E1) what he has goes by the shares of the first budget, whatever its conditions say
	if (banksAsOriginal() && !m_personality->budgetStates.empty())
	{
		m_budget = 0;
		payIn(static_cast<Real>(m_player->getMoney()->countMoney()), *m_personality->budgetStates[0]);
	}
	else
		m_account[RA3AI::ACCOUNT_SLUSH_FUND] = static_cast<Real>(m_player->getMoney()->countMoney());
	if (m_build)
		m_build->start();
	else if (!(m_campaignMode && RA3AI::campaignSkirmishAINew() && !m_mgrEnabled[MGR_OPENING_MOVER]))
		chooseOpening();
	ra3EnemyTable(TRUE);	// CustomSageEngine (rules 4, E259 12-14, AI_PAIR_ORDER: 8C9F10 makes it at once) its target players' table
	m_nextStates = m_startFrame;
	if (reportFrames())
	{
		const RA3AI::Personality &p = *m_personality;
		say("%s (%s): %s at %s, opening %s (of %d), resources x%.2f; states: %d budget, %d build, %d strategic",
		    TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(), m_player->getSide().str(), p.name,
		    RA3AI::difficultyName(m_level), m_opening >= 0 ? p.openings[m_opening].name : "none",
		    static_cast<Int>(p.openings.size()), p.resourceMultiplier, static_cast<Int>(p.budgetStates.size()),
		    static_cast<Int>(p.buildStates.size()), static_cast<Int>(p.strategicStates.size()));
		// (R8.9: whether there is a way on land to an enemy is no longer looked at here: the report must not change what the
		// game does, and the pathfinder's look at it did (the CRCs of a game with reports were not those of one without))
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::choosePersonality()
{
	const Int slot = slotOf(m_player);
	const GameSlot *gs = TheGameInfo && slot >= 0 ? TheGameInfo->getConstSlot(slot) : nullptr;
	const AsciiString side = m_player->getSide();
	const Sage::Asset *asset = nullptr;
	if (m_personalityName.isEmpty())
	{
		if (m_campaignMode && RA3AI::campaignSkirmishAINew())
		{
			// (0x00844850) Campaign / Single-player personality resolution:
			// 1) Explicit Co-Commander personality override on Player_2 when selected via RA3CampaignData5
			//    (otherwise Player_2 uses its bespoke map SidesInfo "aiPersonality", e.g. AIP_A01_Coop_AlliedSpecialForces!)
			// 2) SidesInfo "aiPersonality" (stripping "AIPersonalityDefinition:")
			// 3) Single-player fallback "HuntPersonality" (resolved per side via PersonalityMap)
			const AsciiString pName = TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey());
			if (_stricmp(pName.str(), "Player_2") == 0 && RA3CampaignData5::isMissionActive() &&
			    !RA3CampaignData5::activeMission().commanderOverridePersonality.empty())
			{
				asset = findPersonalityAsset(RA3CampaignData5::activeMission().commanderOverridePersonality.c_str());
			}
			if (!asset && TheSidesList)
			{
				if (SidesInfo *si = TheSidesList->findSideInfo(pName))
				{
					Bool exists = FALSE;
					const AsciiString raw = si->getDict()->getAsciiString(NAMEKEY("aiPersonality"), &exists);
					if (exists && !raw.isEmpty())
						asset = findPersonalityAsset(raw.str());
				}
			}
			if (asset)
				asset = RA3AI::personalityForSide(asset, side.str());
			if (!asset)
			{
				asset = RA3AI::find("AIPersonalityDefinition", "HuntPersonality").asset();
				if (asset)
					asset = RA3AI::personalityForSide(asset, side.str());
			}
			if (!asset)
			{
				const std::vector<const Sage::Asset *> mine = RA3AI::skirmishPersonalities(side.str());
				if (!mine.empty())
					asset = mine.front();
			}
		}
		else
		{
			const AsciiString wanted = gs ? gs->getAIPersonality() : AsciiString::TheEmptyString;
			if (!wanted.isEmpty())
				asset = RA3AI::find("AIPersonalityDefinition", wanted.str()).asset();
			if (asset)
				asset = RA3AI::personalityForSide(asset, side.str());
			if (!asset)
			{
				// one of the side's, at random (the logic's random numbers: the same on every machine)
				std::vector<const Sage::Asset *> mine = RA3AI::skirmishPersonalities(side.str());
				// (8CBDE0, 880C80, E1) one no computer has yet, and none is to have by its slot, when there is one. CSE_RA3_AI_PERSONALITY_FREE_OLD=1: any
				if (as112(CSE_LOGIC_ENV("CSE_RA3_AI_PERSONALITY_FREE_OLD")))
				{
					const auto taken = [this](const Sage::Asset *a) {
						for (const RA3AIPlayer *other : livePlayers())
							if (other != this && a->instanceName() != nullptr && _stricmp(other->m_personalityName.str(), a->instanceName()) == 0)
								return true;
						for (Int i = 0; TheGameInfo != nullptr && i < MAX_SLOTS; ++i)
							if (const GameSlot *s = TheGameInfo->getConstSlot(i))
								if (s->isAI() && a->instanceName() != nullptr && _stricmp(s->getAIPersonality().str(), a->instanceName()) == 0)
									return true;
						return false;
					};
					std::vector<const Sage::Asset *> free;
					for (const Sage::Asset *a : mine)
						if (!taken(a))
							free.push_back(a);
					if (!free.empty())
						mine = free;
				}
				if (!mine.empty())
					asset = mine[GameLogicRandomValue(0, static_cast<Int>(mine.size()) - 1)];
			}
		}
		if (asset)
		{
			m_personalityName = asset->instanceName();
			// (0x844850 -> 0x8417F0, E1 + E2) write randomly chosen personality back to the AI's GameSlot so Rec_orSpace (0x645900) displays it
			if (RA3Player::pausePersonalityOn() && !m_campaignMode && TheGameInfo != nullptr && slot >= 0 && slot < MAX_SLOTS)
			{
				GameSlot *mutableSlot = TheGameInfo->getSlot(slot);
				if (mutableSlot != nullptr && mutableSlot->isAI() && mutableSlot->getAIPersonality().isEmpty() && !m_personalityName.isEmpty())
					mutableSlot->setAIProfile(mutableSlot->getAILevel(), m_personalityName);
			}
		}
	}
	else
		asset = RA3AI::find("AIPersonalityDefinition", stripPersonalityPrefix(m_personalityName.str())).asset();
	m_personality = RA3AI::personality(asset, m_level);
	if (!m_personality)
	{
		say("%s (%s): no personality for it", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
		    side.str());
		return;
	}
	RA3Player::of(m_player)->setRA3IncomeMultiplier(m_personality->resourceMultiplier);
	m_army = RA3AI::army(side.str());
	m_buildOn.resize(m_personality->buildStates.size(), FALSE);
	m_strategicOn.resize(m_personality->strategicStates.size(), FALSE);
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::chooseOpening()
{
	// among those whose heuristics pass, by their weights
	const std::vector<RA3AI::Opening> &openings = m_personality->openings;
	std::vector<Real> weights(openings.size(), 0.0f);
	Real total = 0.0f;
	look();
	for (size_t i = 0; i < openings.size(); ++i)
	{
		const Real s = openings[i].heuristics.empty() ? 1.0f : score(openings[i].heuristics);
		weights[i] = s > 0.0f ? s * openings[i].weight : 0.0f;
		total += weights[i];
	}
	m_opening = -1;
	if (total > 0.0f)
	{
		Real r = GameLogicRandomValueReal(0.0f, total);
		for (size_t i = 0; i < openings.size() && m_opening < 0; ++i)
		{
			if (weights[i] <= 0.0f)
				continue;
			if (r <= weights[i])
				m_opening = static_cast<Int>(i);
			r -= weights[i];
		}
		for (size_t i = openings.size(); i-- > 0 && m_opening < 0;)
			if (weights[i] > 0.0f)
				m_opening = static_cast<Int>(i);
	}
	m_openingStep = 0;
	m_openingDone = m_opening < 0;
}

//-------------------------------------------------------------------------------------------------
/** (87F4E0, 892C20, E1) money that comes in: each account but the slush fund has its share of it, in their order, the slush fund what is left. Shares of
	* more than the whole are cut down to it, less than the whole is not made up. (Not here: before that what the slush fund's orders lack; and 88D9B0 deals the balances out anew when the budget
	* changes, but for what the accounts' orders wait for; ours keep no such list) */
void RA3AIPlayer::payIn( Real amount, const RA3AI::StateDef &budget )
{
	Real whole = 0.0f;
	for (Int a = 0; a < RA3AI::ACCOUNT_SLUSH_FUND; ++a)
		whole += std::max(budget.share[a], 0.0f);
	const Real cut = whole > 1.0f ? 1.0f / whole : 1.0f;
	Real left = amount;
	for (Int a = 0; a < RA3AI::ACCOUNT_SLUSH_FUND && left > 0.0f; ++a)
	{
		const Real part = std::min(std::max(budget.share[a], 0.0f) * cut * amount, left);
		m_account[a] += part;
		left -= part;
	}
	m_account[RA3AI::ACCOUNT_SLUSH_FUND] += left;
}

void RA3AIPlayer::updateBank()
{
	// the money as the accounts say; what came in goes to them by the budget's shares, what went out (not through the
	// bank) is taken from the slush fund first, then from all as much as they have
	const Real money = cash();
	Real sum = 0.0f;
	for (Int a = 0; a < RA3AI::ACCOUNT_COUNT; ++a)
		sum += m_account[a];
	const Real diff = money - sum;
	if (diff > 0.5f)
	{
		const RA3AI::StateDef *budget = m_budget >= 0 ? m_personality->budgetStates[m_budget] : nullptr;
		Real shares = 0.0f;
		for (Int a = 0; budget && a < RA3AI::ACCOUNT_COUNT; ++a)
			shares += budget->share[a];
		if (budget && banksAsOriginal())
			payIn(diff, *budget);
		else if (shares > 0.0f)
			for (Int a = 0; a < RA3AI::ACCOUNT_COUNT; ++a)
				m_account[a] += diff * budget->share[a] / shares;
		else
			m_account[RA3AI::ACCOUNT_SLUSH_FUND] += diff;
	}
	else if (diff < -0.5f)
	{
		Real owed = -diff;
		const Real fromSlush = owed < m_account[RA3AI::ACCOUNT_SLUSH_FUND] ? owed : m_account[RA3AI::ACCOUNT_SLUSH_FUND];
		m_account[RA3AI::ACCOUNT_SLUSH_FUND] -= fromSlush;
		owed -= fromSlush;
		if (owed > 0.0f && sum - fromSlush > 0.0f)
		{
			const Real rest = sum - fromSlush;
			for (Int a = 0; a < RA3AI::ACCOUNT_COUNT; ++a)
				if (a != RA3AI::ACCOUNT_SLUSH_FUND)
					m_account[a] -= owed * (m_account[a] / rest);
		}
		for (Int a = 0; a < RA3AI::ACCOUNT_COUNT; ++a)
			if (m_account[a] < 0.0f)
				m_account[a] = 0.0f;
	}
}

//-------------------------------------------------------------------------------------------------
/// (889960, E1) a state nothing speaks for has no score. CSE_RA3_AI_STATE_SCORE_OLD=1, and the other games: it has 1, and without any score there is
/// no budget
static Bool scoresAsOriginal()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_STATE_SCORE_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

Real RA3AIPlayer::stateScore( const RA3AI::StateDef &state )
{
	return state.heuristics.empty() && scoresAsOriginal() ? 0.0f : score(state.heuristics);
}

/** (892DA0, 8899F0, E1) the budget: the state with the best score, the first of those alike, and the first of all when none has any. Of the build and the
	* strategic states each one that has a score is on. Every second: update()) */
void RA3AIPlayer::updateStates()
{
	PerfStats::count(PerfStats::CNT_AI_STATES);	// (e12_ai) -perfReport (reads only)
	look();
	const RA3AI::Personality &p = *m_personality;
	Real most = scoresAsOriginal() ? -1.0f : 0.0f;
	m_budget = -1;
	for (size_t i = 0; i < p.budgetStates.size(); ++i)
	{
		const Real his = stateScore(*p.budgetStates[i]);
		if (his <= most)
			continue;
		most = his;
		m_budget = static_cast<Int>(i);
	}
	for (size_t i = 0; i < p.buildStates.size(); ++i)
	{
		const Real his = stateScore(*p.buildStates[i]);
		m_buildOn[i] = his > 0.0f;
		if (m_build)
			m_build->setStateScore(i, his);
	}
	if (m_build)
		m_build->statesScored();
	for (size_t i = 0; i < p.strategicStates.size(); ++i)
	{
		m_strategicScore.resize(p.strategicStates.size(), 0.0f);
		m_strategicScore[i] = stateScore(*p.strategicStates[i]);
		m_strategicOn[i] = m_strategicScore[i] > 0.0f;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::look()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_seenFrame == now)
		return;
	m_seenFrame = now;
	m_seen.clear();
	m_structures.clear();
	m_nodes.clear();
	m_refineries.clear();
	m_foes.clear();
	m_threats.clear();
	m_friends.clear();
	m_mine.clear();
	m_shots.clear();
	m_garrisons.clear();
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead())
			continue;
		const Player *owner = o->getControllingPlayer();
		Int relation = 4;
		if (owner == m_player)
			relation = 8;
		else if (o->getTeam())
		{
			const Relationship r = m_player->getRelationship(o->getTeam());
			relation = r == ALLIES ? 1 : r == ENEMIES ? 2 : 4;
		}
		m_seen.push_back({o, relation, FAR_AWAY});
		if (relation == 8 && o->isKindOf(KINDOF_STRUCTURE))
			m_structures.push_back(*o->getPosition());
		if (RA3AI::isOreNode(o))
			m_nodes.push_back(o);
		else if (o->isKindOf(KINDOF_CASH_GENERATOR) && o->isKindOf(KINDOF_STRUCTURE) && !o->isKindOf(KINDOF_TECH_BUILDING))
			m_refineries.push_back(o);
	}
	PerfStats::count(PerfStats::CNT_AI_LOOK, static_cast<Int>(m_seen.size()));	// (e12_ai) -perfReport (reads only)
	for (const Seen &s : m_seen)
	{
		const Object *o = s.obj;
		if (o->isKindOf(KINDOF_PROJECTILE))
		{
			if (s.relation == 2)
				m_shots.push_back(s.obj);
			continue;
		}
		if (s.relation != 2 && o->isKindOf(KINDOF_STRUCTURE) && o->getContain() && o->getContain()->isGarrisonable() &&
		    !o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			m_garrisons.push_back(s.obj);
		if (s.relation == 2)
		{
			m_foes.push_back(&s);
			if (o->isKindOf(KINDOF_CAN_ATTACK))
				m_threats.push_back(&s);
		}
		else if ((s.relation == 8 || s.relation == 1) && o->isKindOf(KINDOF_CAN_ATTACK) && !o->isKindOf(KINDOF_STRUCTURE))
			m_friends.push_back(&s);
		if (s.relation == 8 && !o->isKindOf(KINDOF_STRUCTURE) && o->getAI())
			m_mine.push_back(s.obj);
	}
	for (Seen &s : m_seen)
	{
		if (s.relation != 2)
			continue;
		const Coord3D *pos = s.obj->getPosition();
		Real best = FAR_AWAY;
		for (const Coord3D &c : m_structures)
		{
			const Real dx = pos->x - c.x, dy = pos->y - c.y;
			const Real d2 = dx * dx + dy * dy;
			if (d2 < best)
				best = d2;
		}
		if (best >= FAR_AWAY && RA3AI::campaignSkirmishAINew())
		{
			for (const Coord3D &c : m_scriptedBases)
			{
				const Real dx = pos->x - c.x, dy = pos->y - c.y;
				const Real d2 = dx * dx + dy * dy;
				if (d2 < best)
					best = d2;
			}
		}
		s.nearBase = best < FAR_AWAY ? sqrtf(best) : FAR_AWAY;
	}
}

//-------------------------------------------------------------------------------------------------
Real RA3AIPlayer::score( const std::vector<RA3AI::Heuristic> &heuristics )
{
	Real s = 1.0f;
	for (const RA3AI::Heuristic &h : heuristics)
	{
		s *= value(h);
		if (s <= 0.0f)
			return 0.0f;
	}
	return s;
}

//-------------------------------------------------------------------------------------------------
Real RA3AIPlayer::secondsSince( Int countFrom ) const
{
	// AITimerType: MAP_START (0), AI_START (1)
	const UnsignedInt from = countFrom == 1 ? m_startFrame : 0u;
	const UnsignedInt now = TheGameLogic->getFrame();
	return now > from ? static_cast<Real>(now - from) / LOGICFRAMES_PER_SECOND : 0.0f;
}

//-------------------------------------------------------------------------------------------------
Real RA3AIPlayer::power( Bool own, const RA3AI::Heuristic &h ) const
{
	// the worth of the units of the kinds it asks for (and of the defenses: structures that attack, when asked for);
	// the enemies': on average, of those still in the game
	const KindOfMaskType kinds = kindsOf(h.data, own ? "OwnKindOf" : "EnemyKindOf");
	// (rules 4, KO-1) by Red Alert 3's bits too (a template with RA3KindOf)
	const RA3AI::RA3Kinds kindsRA3 = RA3AI::aiKindOfNew() ? RA3AI::ra3KindsOf(h.data, own ? "OwnKindOf" : "EnemyKindOf") : RA3AI::RA3Kinds();
	const Bool defenses = h.data.boolean(own ? "IncludeOwnDefenses" : "IncludeEnemyDefenses", TRUE);
	Real total = 0.0f;
	std::vector<const Player *> players;
	for (const Seen &s : m_seen)
	{
		if (s.relation != (own ? 8 : 2))
			continue;
		const Object *o = s.obj;
		if (o->isKindOf(KINDOF_STRUCTURE))
		{
			if (!defenses || !o->isKindOf(KINDOF_CAN_ATTACK))
				continue;
		}
		else if (RA3AI::ra3KindsFor(o->getTemplate()) ? kindsRA3.any() && !kindsRA3.anyOf(o->getTemplate()) : kinds.any() && !o->isAnyKindOf(kinds))
			continue;
		total += worth(o);
		if (!own)
		{
			const Player *p = o->getControllingPlayer();
			Bool known = FALSE;
			for (const Player *q : players)
				known = known || q == p;
			if (!known)
				players.push_back(p);
		}
	}
	return own || players.empty() ? total : total / static_cast<Real>(players.size());
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, e12_ai; the coordinator 11-14; ours, not Red Alert 3's: only the switches' old ways ask it) the AIs' periodic parts staggered by their player's index, as
	updatePlacement's (frame + index) % PLACE_FRAMES: the states (every STATE_FRAMES), the strategy, the unit builder and
	the build manager (each every second). The AIs all start in one frame, so each of them did each of those in the same
	frame as the others, and where they met (every 105 frames) the players' update of the 12-player game took 15-19 ms
	(e12_ai: the strategy 7-11 ms, the states 3.3 ms; the path requests the strategy's orders make came to the pathfinding
	in one batch too). These cadences are our own (R8); how the original schedules its AI players is not known (a round
	32 question). The first look as before; then the first frame after now with (frame + index) % every == 0. Rules 4
	only (Red Alert 3's data, with the physics or the state machine; rules 3 as before); CSE_RA3_AI_STAGGER_OLD=1: now +
	every, all in the same frame, as before */
UnsignedInt RA3AIPlayer::nextTick( UnsignedInt now, UnsignedInt every ) const
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_STAGGER_OLD");
	const Bool old = v != nullptr && v[0] == '1';
	const Bool rules4 = CustomSageRules::has(CustomSageRules::FEATURE_NEW_PHYSICS) || CustomSageRules::has(CustomSageRules::FEATURE_RA3_STATE_MACHINE);
	if (old || !rules4 || every <= 1)
		return now + every;
	const UnsignedInt f = now + 1;
	const UnsignedInt r = (f + static_cast<UnsignedInt>(m_player->getPlayerIndex())) % every;
	return r == 0 ? f : f + (every - r);
}

//-------------------------------------------------------------------------------------------------
/// (844B20, E1) a player's base: his construction yard, else the dearest of his buildings
static const Object *baseToAskFrom( Int player )
{
	const Int yard = RA3GameObjectTemplate::kindOfBit("CONSTRUCTION_YARD");
	const char *offOld = CSE_LOGIC_ENV("CSE_RA3_AI_MAIN_BLDG_OFFMAP_OLD");
	const Bool skipOffMap = Sage::isRedAlert3Family() && !(offOld != nullptr && offOld[0] == '1');
	const Object *best = nullptr;
	for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(player, 10))		// (STRUCTURES)
	{
		const Object *o = TheGameLogic->findObjectByID(id);
		if (o == nullptr || o->isEffectivelyDead() || (skipOffMap && o->isOffMap()))
			continue;
		if (RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfBit(yard))
			return o;
		if (best == nullptr || o->getTemplate()->friend_getBuildCost() > best->getTemplate()->friend_getBuildCost())
			best = o;
	}
	return best;
}

const Object *RA3AIPlayer::mainBuildingOf( Int player ) { return baseToAskFrom(player); }

/// (8848F0, E1; CB2618 = pi / 4) the first open cell round a base, on rings 100 apart out to 900, each from an angle drawn anew: clear
/// ground, or deep water; not by deep water's edge, not closed to human players (nor its bit 0x20000, whose writer is not found)
static Bool openPlaceBy( const Object *base, Bool water, Coord3D &out )
{
	const Real eighth = 0.7853981852531433f, whole = 6.2831854820251465f;
	const RA3Pathfinder *grid = RA3Pathfinder::get();
	const Coord3D *at = base->getPosition();
	for (Real away = 100.0f; away < 1000.0f; away += 100.0f)
		for (Real angle = GameLogicRandomValueReal(0.0f, eighth); angle < whole; angle += eighth)
		{
			Coord3D p;
			p.x = DETMATH_cosf(angle) * away + at->x;
			p.y = DETMATH_sinf(angle) * away + at->y;
			p.z = at->z;
			const RA3Pathfinder::RA3Cell *cell = grid->ra3NearestCell(p);
			if (cell == nullptr || (cell->flags & (RA3Pathfinder::RA3_CELL_WATER_EDGE | RA3Pathfinder::RA3_CELL_HUMAN_CLOSED)) != 0 ||
			    cell->type != (water ? 7 : 0))
				continue;
			out = p;
			return TRUE;
		}
	return FALSE;
}

Bool RA3AIPlayer::wayToTarget( const ThingTemplate *tester, Bool water ) const
{
	// the enemies' table from its end, those with the first one's score; none with a base, or none of its own: yes
	const Object *there = nullptr;
	for (size_t i = m_ra3EnemyTable.size(); i-- > 0 && there == nullptr && m_ra3EnemyTable[i].score == m_ra3EnemyTable.back().score;)
		there = baseToAskFrom(m_ra3EnemyTable[i].player);
	const Object *here = there != nullptr ? baseToAskFrom(m_player->getPlayerIndex()) : nullptr;
	if (here == nullptr)
		return TRUE;
	const RA3AIUpdateModuleData *ai = tester != nullptr
		? dynamic_cast<const RA3AIUpdateModuleData *>(const_cast<ThingTemplate *>(tester)->friend_getAIModuleInfo()) : nullptr;
	const RA3LocomotorSetTemplateVector *set = ai != nullptr ? ai->findRA3LocomotorSetVector(LOCOMOTORSET_NORMAL) : nullptr;	// (all the data's)
	if (set == nullptr)
		return FALSE;
	UnsignedInt surfaces = 0;
	for (const RA3LocomotorSetTemplateEntry &e : *set)
		if (e.m_template != nullptr)
			surfaces |= e.m_template->getRA3Surfaces();
	Coord3D from, to;
	const Bool fromOpen = openPlaceBy(here, water, from), toOpen = openPlaceBy(there, water, to);
	return fromOpen && toOpen && RA3Pathfinder::get()->ra3SurfacesReach(surfaces, from, to, here->getID());
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::pathExists( const ThingTemplate *tester, Bool water )
{
	// (89BC10) asked anew each time. CSE_RA3_AI_WAY_OLD=1: ours below, held for a while, as before
	if (RA3Pathfinder::get() != nullptr && RA3Pathfinder::get()->ra3Spot20Cells() && RA3Pathfinder::ra3Search23(CSE_LOGIC_ENV("CSE_RA3_AI_WAY_OLD")))
		return wayToTarget(tester, water);
	// from near its base to near an enemy's (any of them); the pathfinder's zones (as for a unit of that kind: its
	// normal locomotors); held for a while
	const UnsignedInt now = TheGameLogic->getFrame();
	for (const PathCheck &c : m_paths)
		if (c.tester == tester && c.water == water && now < c.frame + PATH_FRAMES)
			return c.exists;
	const Bool exists = findPath(tester);
	(void)water;
	for (PathCheck &c : m_paths)
		if (c.tester == tester && c.water == water)
		{
			c.exists = exists;
			c.frame = now;
			return exists;
		}
	m_paths.push_back({tester, water, exists, now});
	return exists;
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::findPath( const ThingTemplate *tester ) const
{
	Bool exists = FALSE;
	AIUpdateModuleData *ai = tester ? const_cast<ThingTemplate *>(tester)->friend_getAIModuleInfo() : nullptr;
	const RA3AIUpdateModuleData *ra3Ai = dynamic_cast<const RA3AIUpdateModuleData *>(ai);
	const RA3LocomotorSetTemplateVector *ra3Locos = ra3Ai ? ra3Ai->findRA3LocomotorSetVector(LOCOMOTORSET_NORMAL) : nullptr;
	const LocomotorTemplateVector *locos = (!ra3Locos && ai) ? ai->findLocomotorTemplateVector(LOCOMOTORSET_NORMAL) : nullptr;
	RA3Pathfinder *pf = RA3Pathfinder::get();
	if ((ra3Locos || locos) && pf && !m_structures.empty())
	{
		LocomotorSurfaceTypeMask validSurfaces = NO_SURFACES;
		Bool downhillOnly = FALSE;
		if (ra3Locos)
		{
			for (const RA3LocomotorSetTemplateEntry &e : *ra3Locos)
				if (e.m_template)
				{
					validSurfaces |= e.m_template->getSurfaceMask();
					if (e.m_template->getIsDownhillOnly())
						downhillOnly = TRUE;
				}
		}
		else if (locos)
		{
			LocomotorSet zhSet;
			for (const LocomotorTemplate *lt : *locos)
				zhSet.addLocomotor(lt);
			validSurfaces = zhSet.getValidSurfaces();
			downhillOnly = zhSet.isDownhillOnly();
		}
		const PathfindLocoProps set(validSurfaces, downhillOnly);
		Coord3D from;
		if (nearestValid(set, m_structures.front(), 1500.0f, from))
		{
			std::vector<const Player *> tried;
			for (const Seen &s : m_seen)
			{
				if (exists || s.relation != 2 || !s.obj->isKindOf(KINDOF_STRUCTURE))
					continue;
				const Player *p = s.obj->getControllingPlayer();
				Bool known = FALSE;
				for (const Player *q : tried)
					known = known || q == p;
				if (known)
					continue;
				tried.push_back(p);
				Coord3D to;
				// (GZ5 A, rules 4) on Red Alert 3's zones: RA3Pathfinder::ra3AIReach (CSE_RA3_AI_REACH_OLD=1: Generals' zones)
				if (nearestValid(set, *s.obj->getPosition(), 1500.0f, to))
				{
					if (RA3Pathfinder::ra3AIReachNew())
						exists = pf->ra3AIReach(set, from, to);
					else
					{
						Pathfinder::GZTag gzTag(Pathfinder::GZT_AIPLAYER);	// (GZ5 gzreads)
						exists = pf->clientSafeQuickDoesPathExist(set, &from, &to);
					}
				}
			}
		}
	}
	return exists;
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::noteCaptured( const Object *building )
{
	if (building->isKindOf(KINDOF_STRUCTURE))		// (887BF0)
		m_captured.insert(building->getID());
	if (m_build)
		m_build->noteCaptured(building);
}

/// (88A7E0 on the strategy manager's table, E1) the one enemy it goes for first; nullptr: none
const Player *RA3AIPlayer::firstEnemy() const
{
	return m_ra3EnemyTable.empty() ? nullptr : ThePlayerList->getNthPlayer(m_ra3EnemyTable.back().player);
}

/// (7188A0, E1) one of a registered set of his was hit in the last whole seconds
static Bool anyHit( Int player, Int set, Int seconds )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(player, set))
	{
		const Object *obj = TheGameLogic->findObjectByID(id);
		const BodyModuleInterface *body = obj ? obj->getBodyModule() : nullptr;
		const UnsignedInt *hit = body ? body->getLastDamageTimestamp() : nullptr;
		if (hit == nullptr || *hit == 0xffffffff || *hit + (UnsignedInt)(seconds * LOGICFRAMES_PER_SECOND) < now)
			continue;
		// (8B2A40, 8B2BB0, E1) the first one hit in that time decides: whoever hit it must still be there. CSE_RA3_AI_HIT_BY_OLD=1: hit is enough
		const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_HIT_BY_OLD");
		if (Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
			return TRUE;
		const DamageInfo *last = body->getLastDamageInfo();
		return last != nullptr && TheGameLogic->findObjectByID(last->in.m_sourceID) != nullptr;
	}
	return FALSE;
}

/// (89AE70, E1) what a player fights with: those of his UNITS that are of one of the kinds asked for, and his BASE_DEFENSES when they count, of any kind
static void gatherArmy( const Player *player, const RA3AI::RA3Kinds &kinds, Bool withDefenses, RA3ConquerMetrics::Army &out )
{
	if (player == nullptr)
		return;
	const auto add = [&out, player]( Int set, const RA3AI::RA3Kinds *only )
	{
		for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(player->getPlayerIndex(), set))
		{
			const Object *obj = TheGameLogic->findObjectByID(id);
			if (obj != nullptr && !obj->isEffectivelyDead() && (only == nullptr || only->anyOf(obj->getTemplate())))
				out.add(obj->getTemplate());
		}
	};
	add(RA3GlobalSettings1C::SET_UNITS, &kinds);
	if (withDefenses)
		add(RA3GlobalSettings1C::SET_BASE_DEFENSES, nullptr);
}

/// (884730, 884670, E1) what he has of all there are, against an even share for each who still plays: as much, or less
static Bool sharePasses( Int his, Int all, const Sage::XmlView &d )
{
	Int players = 0;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)		// (83BFB0)
	{
		const Player *p = ThePlayerList->getNthPlayer(i);
		players += p != nullptr && p->isPlayableSide() && p->isPlayerActive() ? 1 : 0;
	}
	// (none on the map: 0 / 0 there, and its comparison takes that for less, E2)
	const Bool enough = all != 0 && (Real)his / (Real)all * (Real)players >= d.real("PercentOfFairShare", 1.0f);
	return enough == (d.boolean("Above", FALSE) != FALSE);
}

/** What a condition of a state is worth where ours was another; FALSE: it is in value(). A state's own conditions only cap the time to the next look at 1,
	* 3 or 5 seconds, and it begins with 1 (8899F0): it is always 1 second (E1) */
Bool RA3AIPlayer::originalValue( const RA3AI::Heuristic &h, Real &out ) const
{
	if (!heuristicsAsOriginal())
		return FALSE;
	const Sage::XmlView &d = h.data;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool fromStart = d.integer("CountFrom") == 1;		// AI_START
	switch (h.kind)
	{
		// (880070) EndTime is how long it holds, from StartTime on; below 0: for good. AI_START: not before it has started
		case RA3AI::H_TIMER:
		{
			const Real begin = d.real("StartTime") + (fromStart ? (Real)m_startFrame / LOGICFRAMES_PER_SECOND : 0.0f);
			const Real length = d.real("EndTime", -1.0f), t = (Real)now / LOGICFRAMES_PER_SECOND;
			out = (!fromStart || m_started) && t > begin && (length < 0.0f || t < begin + length) ? 1.0f : 0.0f;
			return TRUE;
		}
		// (880170) off for IntervalTime, that frame too, then on for ActiveTime
		case RA3AI::H_INTERVAL:
		{
			const UnsignedInt from = fromStart ? m_startFrame : 0;
			const Real off = d.real("IntervalTime", 60.0f), on = d.real("ActiveTime", 30.0f);
			const UnsignedInt round = (UnsignedInt)((off + on) * LOGICFRAMES_PER_SECOND);
			if (round == 0)
				return FALSE;
			out = (!fromStart || m_started) && now >= from && (now - from) % round > (UnsignedInt)((Int)off * LOGICFRAMES_PER_SECOND) ? 1.0f : 0.0f;
			return TRUE;
		}
		// (89B660) what the miners and the AUTO_DEPOSITs have brought in 90 seconds, against the first enemy's; nobody earns: yes, whatever is asked; only he does not: 9999 times
		case RA3AI::H_INCOME_ADVANTAGE:
		{
			out = 0.0f;
			const Player *enemy = firstEnemy();
			if (enemy == nullptr)
				return TRUE;
			const Real mine = RA3Player::of(m_player)->getIncomeOfLate(), his = RA3Player::of(enemy)->getIncomeOfLate();
			const Real ratio = his > 0.0f ? mine / his : 9999.0f;
			out = (mine == 0.0f && his == 0.0f) || (ratio > d.real("Value", 1.0f)) == (d.boolean("Above", TRUE) != FALSE) ? 1.0f : 0.0f;
			return TRUE;
		}
		// (8A6FC0, 8A0AC0) an enemy that lives, that it can see and that the data's filter takes within Distance of a base's middle, in space;
		// with MinEnemyValue enough of them round one base, by what they cost to build. Not round one it has taken (8B4430: the flag of CAPTURED)
		case RA3AI::H_ENEMY_NEARBY:
		{
			const Real distance = d.real("Distance", 1000.0f);
			const Int least = d.integer("MinEnemyValue");
			if (m_build)
			{
				out = m_build->enemyNearBase(distance, least, &h.filter) == (d.boolean("EnemyNearby", TRUE) != FALSE) ? 1.0f : 0.0f;
				return TRUE;
			}
			Bool found = FALSE;
			for (const Object *base : bases())
			{
				if (m_captured.count(base->getID()) != 0)
					continue;
				Int value = 0;
				for (const Seen *s : m_foes)
				{
					const Coord3D *a = s->obj->getPosition(), *b = base->getPosition();
					const Real x = a->x - b->x, y = a->y - b->y, z = a->z - b->z;
					if (x * x + y * y + z * z > distance * distance || RA3Visibility::hiddenInScan(s->obj, base)
						|| (h.filter.isSet() && !h.filter.matches(s->obj, m_player)))
						continue;
					value += RA3ObjectResourceInfo::of(s->obj->getTemplate()).getBuildCost();
					found = value >= least;
					if (found)
						break;
				}
				if (found)
					break;
			}
			out = found == (d.boolean("EnemyNearby", TRUE) != FALSE) ? 1.0f : 0.0f;
			return TRUE;
		}
		// (8803D0) there is an opening, and not all of its orders are out
		case RA3AI::H_OPENING_MOVE:
			if (!m_build)
				return FALSE;
			out = m_build->openingRunning() != (d.boolean("Complete", TRUE) != FALSE) ? 1.0f : 0.0f;
			return TRUE;
		// (8845C0) a producer has one of these at the head of its queue
		case RA3AI::H_IS_BUILDING:
			if (!m_build)
				return FALSE;
			out = m_build->isMaking(RA3AI::ra3KindsOf(d, "KindOf")) == (d.boolean("PassIfBuilding", TRUE) != FALSE) ? 1.0f : 0.0f;
			return TRUE;
		// (89AD10)
		case RA3AI::H_ALL_NEARBY_NODES_FULL:
			if (!m_build)
				return FALSE;
			out = m_build->nearbyNodesFull() ? 1.0f : 0.0f;
			return TRUE;
		// (889B50)
		case RA3AI::H_OPEN_NODE:
			if (!m_build)
				return FALSE;
			out = m_build->openNodeExists(d.real("MinDistanceFromEnemy", 400.0f)) == (d.boolean("Exists", TRUE) != FALSE) ? 1.0f : 0.0f;
			return TRUE;
		// (884670)
		case RA3AI::H_RESOURCE_NODE_SHARE:
			if (!m_build)
				return FALSE;
			out = sharePasses(m_build->nodesHeld(), m_build->nodeCount(), d) ? 1.0f : 0.0f;
			return TRUE;
		// (8BA070, 8B2A40, 8B2BB0) one of its FACTION_STRUCTURES or HARVESTERS
		case RA3AI::H_UNDER_ATTACK:
		{
			using namespace RA3GlobalSettings1C;
			if (!registeredObjSetOn() || !isSetLoaded(SET_FACTION_STRUCTURES) || !isSetLoaded(SET_HARVESTERS))
				return FALSE;
			const Int me = m_player->getPlayerIndex(), seconds = (Int)d.real("TimeSinceAttacked", 4.0f);
			const Bool hit = anyHit(me, SET_FACTION_STRUCTURES, seconds) || anyHit(me, SET_HARVESTERS, seconds);
			out = hit == (d.boolean("UnderAttack", TRUE) != FALSE) ? 1.0f : 0.0f;
			return TRUE;
		}
		// (884730) its PLAYER_NEUTRAL_TECH of all the NEUTRAL_TECH
		case RA3AI::H_TECH_BUILDING_SHARE:
		{
			using namespace RA3GlobalSettings1C;
			if (!registeredObjSetOn() || !isSetLoaded(SET_NEUTRAL_TECH) || !isSetLoaded(SET_PLAYER_NEUTRAL_TECH))
				return FALSE;
			out = sharePasses((Int)playerObjectSet(m_player->getPlayerIndex(), SET_PLAYER_NEUTRAL_TECH).size(),
				(Int)globalObjectSet(SET_NEUTRAL_TECH).size(), d) ? 1.0f : 0.0f;
			return TRUE;
		}
		// (884620) its HARVESTERS
		case RA3AI::H_HARVESTER_CAP:
		{
			using namespace RA3GlobalSettings1C;
			if (!registeredObjSetOn() || !isSetLoaded(SET_HARVESTERS))
				return FALSE;
			out = (Int)playerObjectSet(m_player->getPlayerIndex(), SET_HARVESTERS).size() < d.integer("MaxHarvesters", 5) ? 1.0f : 0.0f;
			return TRUE;
		}
		// (89AE70) how long the first enemy would take to destroy its army, against how long that would take to destroy his; no enemy: an empty army
		case RA3AI::H_POWER_ADVANTAGE:
		{
			using namespace RA3GlobalSettings1C;
			if (!registeredObjSetOn() || !isSetLoaded(SET_UNITS) || !isSetLoaded(SET_BASE_DEFENSES))
				return FALSE;
			RA3ConquerMetrics::Army mine, theirs;
			gatherArmy(m_player, RA3AI::ra3KindsOf(d, "OwnKindOf"), d.boolean("IncludeOwnDefenses", TRUE), mine);
			gatherArmy(firstEnemy(), RA3AI::ra3KindsOf(d, "EnemyKindOf"), d.boolean("IncludeEnemyDefenses", TRUE), theirs);
			out = RA3ConquerMetrics::advantage(mine, theirs, d.real("Value", 1.0f), d.boolean("Above", TRUE)) ? 1.0f : 0.0f;
			return TRUE;
		}
		// (89B9F0) one of the UNITS_AND_STRUCTURES the filter takes, on water or on land as asked for
		case RA3AI::H_OBJECT_EXISTS:
		{
			using namespace RA3GlobalSettings1C;
			if (!registeredObjSetOn() || !isSetLoaded(SET_UNITS_AND_STRUCTURES))
				return FALSE;
			const std::vector<uint32_t> where = d.flagWords("Location");
			const UnsignedInt flags = where.empty() ? 3u : where[0];		// (AITargetLocationBitFlags: water 1, land 2)
			const auto counts = [&]( ObjectID id )
			{
				const Object *obj = TheGameLogic->findObjectByID(id);
				if (obj == nullptr)
					return FALSE;
				const UnsignedInt on = TheTerrainLogic->isUnderwater(obj->getPosition()->x, obj->getPosition()->y) ? 1u : 2u;
				return (flags & on) != 0 && h.filter.matches(obj, m_player) ? TRUE : FALSE;
			};
			Bool found = FALSE;
			for (Int i = 0; i < ThePlayerList->getPlayerCount() && !found; ++i)
			{
				const std::set<ObjectID> &his = playerObjectSet(i, SET_UNITS_AND_STRUCTURES);
				found = std::any_of(his.begin(), his.end(), counts);
			}
			out = found == (d.boolean("PassIfExists", TRUE) != FALSE) ? 1.0f : 0.0f;
			return TRUE;
		}
		// (884820) the cells of the build areas where something could stand on such ground, at least so many and at most so many
		case RA3AI::H_CAN_BUILD_ON_SURFACE:
		{
			const std::vector<uint32_t> ground = d.flagWords("Surfaces");		// (LAND 1, WATER 2, DEEP_WATER 4: BUILD_ON_*)
			const Int least = d.integer("MinPlacementGridCells", 1);
			const Bool bounded = d.has("MaxPlacementGridCells");
			const Int most = bounded ? d.integer("MaxPlacementGridCells") : least - 1;
			const Int open = RA3BuildabilityGrid::countOpenCells(m_player, ground.empty() ? 1u : ground[0], most);
			out = open >= least && !(bounded && open > most) ? 1.0f : 0.0f;
			return TRUE;
		}
		// (89BE40) a human ally has set such a beacon (his +4724). Ours is kept by the computers he gave the order
		case RA3AI::H_BEACON_EXISTS:
		{
			if (!RA3AI::campaignSkirmishAINew())
				return FALSE;
			const Int type = d.has("Type") ? d.integer("Type", -1) : -1;
			Bool found = FALSE;
			for (const RA3AIPlayer *partner : livePlayers())
				found = found || (partner != nullptr && partner->hasBeacon(type) && (partner == this
					|| m_player->getRelationship(partner->m_player->getDefaultTeam()) == ALLIES));
			out = found == (d.boolean("Exists", TRUE) != FALSE) ? 1.0f : 0.0f;
			return TRUE;
		}
		// (89B740) the first enemy's money, 10000 and more: 1
		case RA3AI::H_OPPONENT_FUNDS:
		{
			const Player *enemy = firstEnemy();
			out = enemy ? std::min((Real)enemy->getMoney()->countMoney() * 0.0001f, 1.0f) : 0.0f;
			return TRUE;
		}
		// (880290, E1) more than that, or not: all he has (the account's +4 and +20), what his queues still owe not taken off it.
		// CSE_RA3_AI_MONEY_OWED_OLD=1: taken off
		case RA3AI::H_MONEY:
		{
			const char *old = CSE_LOGIC_ENV("CSE_RA3_AI_MONEY_OWED_OLD");
			const Real has = Sage::tiberiumGame() || (old != nullptr && old[0] == '1') ? cash() : (Real)m_player->getMoney()->countMoney();
			out = (has > (Real)d.integer("Money", 1000)) == (d.boolean("Above", TRUE) != FALSE) ? 1.0f : 0.0f;
			return TRUE;
		}
		// (880310) longer ago than that, or not
		case RA3AI::H_TIME_SINCE_EXPANSION:
			out = (now > m_lastExpansionFrame + (UnsignedInt)((Int)d.real("Time", 60.0f) * LOGICFRAMES_PER_SECOND)) == (d.boolean("Past", TRUE) != FALSE) ? 1.0f : 0.0f;
			return TRUE;
		default:
			return FALSE;
	}
}

Real RA3AIPlayer::value( const RA3AI::Heuristic &h )
{
	Real original = 0.0f;
	if (originalValue(h, original))
		return original;
	PerfStats::count(PerfStats::CNT_AI_VALUES);	// (e12_ai) -perfReport (reads only)
	const Sage::XmlView &d = h.data;
	switch (h.kind)
	{
		case RA3AI::H_CONSTANT:
			return d.real("Weight", 1.0f);
		case RA3AI::H_TIMER:
		{
			const Real t = secondsSince(d.integer("CountFrom"));
			const Real end = d.real("EndTime", -1.0f);
			return t >= d.real("StartTime") && (end < 0.0f || t <= end) ? 1.0f : 0.0f;
		}
		case RA3AI::H_INTERVAL:
		{
			// off for IntervalTime, then on for ActiveTime, over and over
			const Real interval = d.real("IntervalTime", 60.0f), active = d.real("ActiveTime", 30.0f);
			if (interval + active <= 0.0f)
				return 1.0f;
			const Real phase = fmodf(secondsSince(d.integer("CountFrom")), interval + active);
			return phase >= interval ? 1.0f : 0.0f;
		}
		case RA3AI::H_POWER_ADVANTAGE:
		{
			const Real mine = power(TRUE, h), theirs = power(FALSE, h);
			const Real ratio = theirs > 0.0f ? mine / theirs : (mine > 0.0f ? FAR_AWAY : 1.0f);
			const Bool above = d.boolean("Above", TRUE);
			return (above ? ratio >= d.real("Value", 1.0f) : ratio < d.real("Value", 1.0f)) ? 1.0f : 0.0f;
		}
		case RA3AI::H_INCOME_ADVANTAGE:
		case RA3AI::H_OPPONENT_FUNDS:
		{
			// its income (money a minute) against its enemies' (on average); OpponentFunds: their money against its
			Real theirs = 0.0f;
			Int n = 0;
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				Player *p = ThePlayerList->getNthPlayer(i);
				if (!p || p == m_player || !p->isPlayerActive() || m_player->getRelationship(p->getDefaultTeam()) != ENEMIES)
					continue;
				theirs += h.kind == RA3AI::H_OPPONENT_FUNDS ? static_cast<Real>(p->getMoney()->countMoney())
				                                             : static_cast<Real>(p->getMoney()->getCashPerMinute());
				++n;
			}
			if (n > 0)
				theirs /= static_cast<Real>(n);
			const Real mine = h.kind == RA3AI::H_OPPONENT_FUNDS ? static_cast<Real>(m_player->getMoney()->countMoney())
			                                                     : static_cast<Real>(m_player->getMoney()->getCashPerMinute());
			if (h.kind == RA3AI::H_OPPONENT_FUNDS)
				return mine > 0.0f ? theirs / mine : (theirs > 0.0f ? 2.0f : 1.0f);
			const Real ratio = theirs > 0.0f ? mine / theirs : (mine > 0.0f ? FAR_AWAY : 1.0f);
			const Bool above = d.boolean("Above", TRUE);
			return (above ? ratio >= d.real("Value", 1.0f) : ratio < d.real("Value", 1.0f)) ? 1.0f : 0.0f;
		}
		case RA3AI::H_ENEMY_NEARBY:
		{
			// enemies (of the filter's kinds; none given: those that can attack) near its structures, worth enough
			const Real distance = d.real("Distance", 1000.0f);
			const Real minValue = static_cast<Real>(d.integer("MinEnemyValue"));
			Real found = 0.0f;
			Bool any = FALSE;
			for (const Seen &s : m_seen)
			{
				if (s.relation != 2 || s.nearBase > distance)
					continue;
				if (h.filter.isSet() ? !h.filter.matches(s.obj, m_player) : !s.obj->isKindOf(KINDOF_CAN_ATTACK))
					continue;
				any = TRUE;
				found += worth(s.obj);
				if (found >= minValue)
					break;
			}
			const Bool nearby = any && found >= minValue;
			return nearby == d.boolean("EnemyNearby", TRUE) ? 1.0f : 0.0f;
		}
		case RA3AI::H_UNDER_ATTACK:
		{
			// one of its structures or harvesters hit lately
			const UnsignedInt since = static_cast<UnsignedInt>(d.real("TimeSinceAttacked", 4.0f) * LOGICFRAMES_PER_SECOND);
			const UnsignedInt now = TheGameLogic->getFrame();
			Bool attacked = FALSE;
			for (const Seen &s : m_seen)
			{
				if (s.relation != 8 || !(s.obj->isKindOf(KINDOF_STRUCTURE) || s.obj->isKindOf(KINDOF_HARVESTER)))
					continue;
				const BodyModuleInterface *body = s.obj->getBodyModule();
				const UnsignedInt *hit = body ? body->getLastDamageTimestamp() : nullptr;
				if (hit && *hit > 0 && now <= *hit + since)
				{
					attacked = TRUE;
					break;
				}
			}
			return attacked == d.boolean("UnderAttack", TRUE) ? 1.0f : 0.0f;
		}
		case RA3AI::H_PRODUCTION_ADVANTAGE:
		{
			// its factories against its enemies' (on average)
			Real mine = 0.0f, theirs = 0.0f;
			std::vector<const Player *> players;
			for (const Seen &s : m_seen)
			{
				if ((s.relation != 8 && s.relation != 2) || !s.obj->isKindOf(KINDOF_STRUCTURE) || !s.obj->getProductionUpdateInterface())
					continue;
				if (s.relation == 8)
				{
					mine += 1.0f;
					continue;
				}
				theirs += 1.0f;
				Bool known = FALSE;
				for (const Player *q : players)
					known = known || q == s.obj->getControllingPlayer();
				if (!known)
					players.push_back(s.obj->getControllingPlayer());
			}
			if (!players.empty())
				theirs /= static_cast<Real>(players.size());
			return theirs > 0.0f ? mine / theirs : (mine > 0.0f ? 2.0f : 1.0f);
		}
		case RA3AI::H_OPENING_MOVE:
			return m_openingDone == d.boolean("Complete", TRUE) ? 1.0f : 0.0f;
		case RA3AI::H_HARVESTER_CAP:
		{
			Int harvesters = 0;
			for (const Seen &s : m_seen)
				if (s.relation == 8 && s.obj->isKindOf(KINDOF_HARVESTER))
					++harvesters;
			return harvesters < d.integer("MaxHarvesters", 5) ? 1.0f : 0.0f;
		}
		case RA3AI::H_RESOURCE_NODE_SHARE:
		case RA3AI::H_TECH_BUILDING_SHARE:
		{
			// its share of the map's ore mines (one is its when a refinery of its is near it) or tech buildings,
			// against a fair share (all of them / the players in the game)
			const Bool nodes = h.kind == RA3AI::H_RESOURCE_NODE_SHARE;
			const Real radius = m_personality->view.real("ResourceNodeSearchRadius", 500.0f);
			Int total = 0, mine = 0;
			for (const Seen &s : m_seen)
			{
				const Object *o = s.obj;
				if (nodes ? !RA3AI::isOreNode(o) : !isTechBuilding(o))
					continue;
				++total;
				if (!nodes)
				{
					mine += s.relation == 8 ? 1 : 0;
					continue;
				}
				for (const Object *r : m_refineries)
				{
					if (r->getControllingPlayer() != m_player)
						continue;
					const Real dx = r->getPosition()->x - o->getPosition()->x;
					const Real dy = r->getPosition()->y - o->getPosition()->y;
					if (dx * dx + dy * dy <= radius * radius)
					{
						++mine;
						break;
					}
				}
			}
			Int players = 0;
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				const Player *p = ThePlayerList->getNthPlayer(i);
				if (p && p->isPlayerActive() && p->isPlayableSide())
					++players;
			}
			const Real fair = players > 0 ? static_cast<Real>(total) / players : 0.0f;
			const Real share = fair > 0.0f ? static_cast<Real>(mine) / fair : 1.0f;
			const Bool above = d.boolean("Above", FALSE);
			const Real want = d.real("PercentOfFairShare", 1.0f);
			return (above ? share >= want : share < want) ? 1.0f : 0.0f;
		}
		case RA3AI::H_MONEY:
		{
			const Real money = cash();
			const Bool above = d.boolean("Above", TRUE);
			const Real want = static_cast<Real>(d.integer("Money", 1000));
			return (above ? money >= want : money < want) ? 1.0f : 0.0f;
		}
		case RA3AI::H_TIME_SINCE_EXPANSION:
		{
			const UnsignedInt now = TheGameLogic->getFrame();
			const Real t = now > m_lastExpansionFrame ? static_cast<Real>(now - m_lastExpansionFrame) / LOGICFRAMES_PER_SECOND : 0.0f;
			return (t >= d.real("Time", 60.0f)) == d.boolean("Past", TRUE) ? 1.0f : 0.0f;
		}
		case RA3AI::H_IS_BUILDING:
		{
			// one of its construction yards builds (or has built, to put down) something of those kinds (none given: anything)
			const KindOfMaskType kinds = kindsOf(d, "KindOf");
			// (rules 4, KO-1) by Red Alert 3's bits too (a template with RA3KindOf: SUPER_WEAPON among them)
			const RA3AI::RA3Kinds kindsRA3 = RA3AI::aiKindOfNew() ? RA3AI::ra3KindsOf(d, "KindOf") : RA3AI::RA3Kinds();
			Bool building = FALSE;
			for (const Seen &s : m_seen)
			{
				if (s.relation != 8)
					continue;
				const RA3ConstructionQueue *cq = RA3ConstructionQueue::of(s.obj);
				for (Int q = 0; cq && q < cq->queueCount() && !building; ++q)
				{
					const ThingTemplate *t = cq->queueWhat(q);
					building = t && (RA3AI::ra3KindsFor(t) ? !kindsRA3.any() || kindsRA3.anyOf(t) : !kinds.any() || t->isAnyKindOf(kinds));
				}
				for (Int k = 0; cq && !building; ++k)	// (S-C2) waiting in the list
				{
					const ThingTemplate *t = RA3Orders::aiPendingThingAt(s.obj, k, TRUE);
					if (t == nullptr)
						break;
					building = RA3AI::ra3KindsFor(t) ? !kindsRA3.any() || kindsRA3.anyOf(t) : !kinds.any() || t->isAnyKindOf(kinds);
				}
				if (building)
					break;
			}
			return building == d.boolean("PassIfBuilding", TRUE) ? 1.0f : 0.0f;
		}
		case RA3AI::H_ALL_NEARBY_NODES_FULL:
		case RA3AI::H_OPEN_NODE:
		{
			// ore mines near its structures (ResourceNodeSearchRadius), each taken when anyone's refinery is near it;
			// OpenNode: one not taken, far enough from the enemies' structures
			const Real radius = m_personality->view.real("ResourceNodeSearchRadius", 500.0f);
			const Real fromEnemy = h.kind == RA3AI::H_OPEN_NODE ? d.real("MinDistanceFromEnemy", 400.0f) : 0.0f;
			Bool anyNear = FALSE, anyOpen = FALSE;
			for (const Seen &s : m_seen)
			{
				const Object *o = s.obj;
				if (!RA3AI::isOreNode(o))
					continue;
				Bool close = h.kind == RA3AI::H_OPEN_NODE;
				for (const Coord3D &c : m_structures)
				{
					const Real dx = c.x - o->getPosition()->x, dy = c.y - o->getPosition()->y;
					close = close || dx * dx + dy * dy <= radius * radius;
				}
				if (!close)
					continue;
				anyNear = TRUE;
				Bool taken = FALSE, enemyClose = FALSE;
				for (size_t k = 0; k < m_refineries.size() && !taken; ++k)
					taken = distance2(*m_refineries[k]->getPosition(), *o->getPosition()) <= radius * radius;
				for (size_t k = 0; k < m_foes.size() && fromEnemy > 0.0f && !enemyClose; ++k)
					enemyClose = m_foes[k]->obj->isKindOf(KINDOF_STRUCTURE) &&
					             distance2(*m_foes[k]->obj->getPosition(), *o->getPosition()) < fromEnemy * fromEnemy;
				if (!taken && !enemyClose)
					anyOpen = TRUE;
			}
			if (h.kind == RA3AI::H_ALL_NEARBY_NODES_FULL)
				return anyNear && !anyOpen ? 1.0f : 0.0f;
			return anyOpen == d.boolean("Exists", TRUE) ? 1.0f : 0.0f;
		}
		case RA3AI::H_GARRISON:
		{
			// buildings with someone inside, the occupants' owner of that relationship to it (ObjectFilterRelationship:
			// ALLIES, ENEMIES, NEUTRAL, SAME_PLAYER)
			static const Int BITS[] = {1, 2, 4, 8};
			const Int rel = d.integer("Relationship", 3);
			const Int want = rel >= 0 && rel < 4 ? BITS[rel] : 8;
			Int count = 0;
			for (const Seen &s : m_seen)
			{
				if (s.relation != want || !s.obj->isKindOf(KINDOF_STRUCTURE))
					continue;
				const ContainModuleInterface *c = s.obj->getContain();
				if (c && c->isGarrisonable() && c->getContainCount() > 0)
					++count;
			}
			const Int num = d.integer("NumGarrisons");
			return (d.boolean("Above", TRUE) ? count > num : count <= num) ? 1.0f : 0.0f;
		}
		case RA3AI::H_PATH_TO_TARGET:
		{
			// (AITargetLocationType: Water 0, Land 1)
			const Bool water = d.integer("Surface", 1) == 0;
			const Bool exists = pathExists(RA3AI::thingOf(d.id("ObjectTypeToUseForTest")), water);
			return exists == d.boolean("PathExists", TRUE) ? 1.0f : 0.0f;
		}
		case RA3AI::H_BRIDGE_EXISTS:
		{
			const Real lo = d.real("BridgeHealthMinimumPercentage", 0.5f), hi = d.real("BridgeHealthMaximumPercentage", 1.0f);
			for (const Seen &s : m_seen)
			{
				if (!s.obj->isKindOf(KINDOF_BRIDGE))
					continue;
				const BodyModuleInterface *body = s.obj->getBodyModule();
				const Real f = body && body->getMaxHealth() > 0.0f ? body->getHealth() / body->getMaxHealth() : 1.0f;
				if (f >= lo && f <= hi)
					return 1.0f;
			}
			return 0.0f;
		}
		case RA3AI::H_OBJECT_EXISTS:
		{
			// an object the filter takes (its relationships to this player), on the surfaces asked for
			const std::vector<uint32_t> loc = d.flagWords("Location");
			const UnsignedInt flags = loc.empty() ? 3u : loc[0];
			Bool found = FALSE;
			for (const Seen &s : m_seen)
			{
				if (!h.filter.matches(s.obj, m_player) || !onSurface(flags, *s.obj->getPosition()))
					continue;
				found = TRUE;
				break;
			}
			return found == d.boolean("PassIfExists", TRUE) ? 1.0f : 0.0f;
		}
		case RA3AI::H_CAN_BUILD_ON_SURFACE:
		{
			// places of those surfaces near its structures (BuildingPlacementSurfaceBitFlags: LAND 0, WATER 1,
			// DEEP_WATER 2), a grid of cells around each, as many as asked for
			const std::vector<uint32_t> sf = d.flagWords("Surfaces");
			const UnsignedInt surfaces = sf.empty() ? 1u : sf[0];
			const Int lo = d.integer("MinPlacementGridCells", 1);
			const Int hi = d.has("MaxPlacementGridCells") ? d.integer("MaxPlacementGridCells") : 0x7FFFFFFF;
			Int cells = 0;
			if (!m_structures.empty())
			{
				const Coord3D &c = m_structures.front();
				for (Int y = -10; y <= 10; ++y)
					for (Int x = -10; x <= 10; ++x)
					{
						const Real px = c.x + x * 60.0f, py = c.y + y * 60.0f;
						if (px < 0.0f || py < 0.0f)
							continue;
						Real waterZ = 0.0f, groundZ = 0.0f;
						const Bool water = TheTerrainLogic->isUnderwater(px, py, &waterZ, &groundZ);
						const Bool deep = water && waterZ - groundZ > 20.0f;
						if ((!water && (surfaces & 1)) || (water && !deep && (surfaces & 2)) || (deep && (surfaces & 4)))
							++cells;
					}
			}
			return cells >= lo && cells <= hi ? 1.0f : 0.0f;
		}
		case RA3AI::H_SCRIPTED_FLAG:
		{
			if (!RA3AI::campaignSkirmishAINew())
				return 0.0f;
			const std::string flagName = d.string("FlagName");
			return !flagName.empty() && RA3Scripts::isScriptFlagSet(flagName.c_str()) ? 1.0f : 0.0f;
		}
		case RA3AI::H_BEACON_EXISTS:
		{
			if (!RA3AI::campaignSkirmishAINew())
				return d.boolean("Exists", TRUE) ? 0.0f : 1.0f;
			const Int wantType = d.has("Type") ? d.integer("Type", -1) : -1;
			return hasBeacon(wantType) == d.boolean("Exists", TRUE) ? 1.0f : 0.0f;
		}
		case RA3AI::H_STRATEGIC_DIRECTIVE:
		{
			if (!RA3AI::campaignSkirmishAINew())
				return d.boolean("On", TRUE) ? 0.0f : 1.0f;
			const Int wantDir = d.integer("Directive", DIR_NORMAL);
			return (m_strategicDirective == wantDir) == d.boolean("On", TRUE) ? 1.0f : 0.0f;
		}
		case RA3AI::H_RED_ALERT:
			return RA3Player::of(m_player)->isRA3RedAlert() == d.boolean("On", TRUE) ? 1.0f : 0.0f;
		case RA3AI::H_LINEAR_COMBINATION:
		{
			Real sum = 0.0f;
			for (size_t i = 0; i < h.parts.size(); ++i)
				sum += h.weights[i] * value(h.parts[i]);
			return sum;
		}
		default:
			return 0.0f;
	}
}

//-------------------------------------------------------------------------------------------------
AsciiString RA3AIPlayer::describe() const
{
	AsciiString out;
	if (!m_personality)
	{
		out = "passive";
		return out;
	}
	const RA3AI::Personality &p = *m_personality;
	char buf[4096];
	Int n = snprintf(buf, sizeof(buf), "%s/%s money %u = INV %.0f SPEC %.0f PROD %.0f DEF %.0f TECH %.0f SLUSH %.0f | opening %s%s | budget %s",
	                 p.name, RA3AI::difficultyName(m_level), m_player->getMoney()->countMoney(),
	                 m_account[0], m_account[1], m_account[2], m_account[3], m_account[4], m_account[5],
	                 m_opening >= 0 ? p.openings[m_opening].name : "none", m_openingDone ? " (done)" : "",
	                 m_budget >= 0 ? p.budgetStates[m_budget]->name : "none");
	auto list = [&](const char *what, const std::vector<const RA3AI::StateDef *> &states, const std::vector<Bool> &on)
	{
		Int count = 0;
		for (Bool b : on)
			count += b ? 1 : 0;
		if (n > 0 && n < static_cast<Int>(sizeof(buf)))
			n += snprintf(buf + n, sizeof(buf) - n, " | %s %d/%d:", what, count, static_cast<Int>(states.size()));
		for (size_t i = 0; i < states.size(); ++i)
			if (on[i] && n > 0 && n < static_cast<Int>(sizeof(buf)))
				n += snprintf(buf + n, sizeof(buf) - n, " %s", states[i]->name);
	};
	list("build", p.buildStates, m_buildOn);
	list("strategic", p.strategicStates, m_strategicOn);
	// what it has: its power, its buildings (by kind), its units
	const Energy *en = m_player->getEnergy();
	std::map<std::string, Int> buildings, army;
	Int units = 0;
	for (const Seen &s : m_seen)
	{
		if (s.relation != 8)
			continue;
		if (s.obj->isKindOf(KINDOF_STRUCTURE))
			++buildings[s.obj->getTemplate()->getName().str()];
		else if (s.obj->isKindOf(KINDOF_SELECTABLE) && !s.obj->isKindOf(KINDOF_PROJECTILE))
		{
			++units;
			++army[s.obj->getTemplate()->getName().str()];
		}
	}
	// (enemies that can attack within 700 of its buildings: their worth; the closest one)
	Real threat = 0.0f;
	const Object *closest = nullptr;
	Real closestAt = 0.0f;
	for (const Seen &s : m_seen)
		if (s.relation == 2 && s.obj->isKindOf(KINDOF_CAN_ATTACK) && s.nearBase <= 700.0f)
		{
			threat += worth(s.obj);
			if (!closest || s.nearBase < closestAt)
			{
				closest = s.obj;
				closestAt = s.nearBase;
			}
		}
	if (n > 0 && n < static_cast<Int>(sizeof(buf)))
		n += snprintf(buf + n, sizeof(buf) - n, " | power %d/%d | income %d/min | threat %.0f%s%s | units %d | base",
		              en->getProduction(), en->getConsumption(), static_cast<Int>(m_player->getMoney()->getCashPerMinute()), threat,
		              closest ? " " : "", closest ? closest->getTemplate()->getName().str() : "", units);
	for (const auto &b : buildings)
		if (n > 0 && n < static_cast<Int>(sizeof(buf)))
			n += snprintf(buf + n, sizeof(buf) - n, " %s%s", b.second > 1 ? (std::to_string(b.second) + "x").c_str() : "", b.first.c_str());
	// (R8.5) the operations that have units: state>target units[started]
	if (n > 0 && n < static_cast<Int>(sizeof(buf)))
		n += snprintf(buf + n, sizeof(buf) - n, " | ops");
	for (const Operation &op : m_ops)
	{
		Int members = 0;
		for (const Team &t : op.teams)
			members += static_cast<Int>(t.members.size());
		if (!members)
			continue;
		const Object *t = op.target != INVALID_ID ? TheGameLogic->findObjectByID(op.target) : nullptr;
		if (n > 0 && n < static_cast<Int>(sizeof(buf)))
			n += snprintf(buf + n, sizeof(buf) - n, " %s>%s %d%s", m_personality->strategicStates[op.state]->name,
			              t ? t->getTemplate()->getName().str() : "-", members, op.started ? "!" : "");
	}
	if (n > 0 && n < static_cast<Int>(sizeof(buf)))
		n += snprintf(buf + n, sizeof(buf) - n, " | army");
	for (const auto &a : army)
		if (n > 0 && n < static_cast<Int>(sizeof(buf)))
			n += snprintf(buf + n, sizeof(buf) - n, " %s%s", a.second > 1 ? (std::to_string(a.second) + "x").c_str() : "", a.first.c_str());
	out = buf;
	return out;
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::report()
{
	const UnsignedInt every = reportFrames();
	if (!every)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_nextReport)
		return;
	m_nextReport = now + every;
	printProfile();
	say("%s: %s", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(), describe().str());
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::crc( Xfer *xfer )
{
	// (in Red Alert 3 mode a player's CRC has its AI's: a difference shows where it began; a passive one adds nothing,
	// so the games recorded before R8 keep their CRCs)
	if (m_level < 0)
		return;
	xfer->xferInt(&m_level);
	xfer->xferBool(&m_started);
	xfer->xferInt(&m_opening);
	xfer->xferInt(&m_openingStep);
	xfer->xferBool(&m_openingDone);
	for (Int a = 0; a < RA3AI::ACCOUNT_COUNT; ++a)
		xfer->xferReal(&m_account[a]);
	xfer->xferInt(&m_budget);
	xfer->xferUnsignedInt(&m_lastStructure);
	xfer->xferReal(&m_reserve);
	xfer->xferReal(&m_teamReserve);
	if (m_build)
		m_build->crc(xfer);
	xfer->xferUnsignedInt(&m_lastExpansionFrame);
	// (R8.8) its emergencies, its red alert
	xfer->xferInt(&m_emergency);
	xfer->xferUnsignedInt(&m_redAlertFrame);
	// (R8.5) its operations and their teams' sizes
	UnsignedInt ops = static_cast<UnsignedInt>(m_ops.size());
	xfer->xferUnsignedInt(&ops);
	for (Operation &op : m_ops)
	{
		xfer->xferInt(&op.state);
		xfer->xferObjectID(&op.target);
		xfer->xferBool(&op.started);
		xfer->xferBool(&op.retreating);
		xfer->xferInt(&op.lift);
		for (Team &t : op.teams)
		{
			UnsignedInt n = static_cast<UnsignedInt>(t.members.size());
			xfer->xferUnsignedInt(&n);
		}
	}
	for (size_t i = 0; i < m_buildOn.size(); ++i)
	{
		Bool b = m_buildOn[i];
		xfer->xferBool(&b);
	}
	for (size_t i = 0; i < m_strategicOn.size(); ++i)
	{
		Bool b = m_strategicOn[i];
		xfer->xferBool(&b);
	}
	// (rules 4, the AI timing package) its orders waiting for the next frame's command segment (nothing when none)
	RA3Orders::crcAIPlayerOrders(xfer, m_player->getPlayerIndex());
	// (rules 4, Phase 2: campaign / scripted AI state; untouched in regular skirmish so existing replays/scenarios keep 0-CRC)
	if ((m_campaignMode || m_ra3ScriptedEnemyOverride) && RA3AI::campaignSkirmishAINew())
	{
		xfer->xferBool(&m_campaignMode);
		xfer->xferBool(&m_paused);
		xfer->xferBool(&m_buildStarted);
		xfer->xferBool(&m_useRepairs);
		xfer->xferBool(&m_useRebuildSystem);
		xfer->xferBool(&m_coopAllowed);
		xfer->xferInt(&m_strategicDirective);
		xfer->xferBool(&m_hasBeacon);
		xfer->xferInt(&m_beaconType);
		UnsignedInt recCount = static_cast<UnsignedInt>(m_recruitableUnits.size());
		xfer->xferUnsignedInt(&recCount);
		xfer->xferUnsignedInt(&m_buildEnemyMask);
	}
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version (R8.2)
	* 2: the base (R8.3)
	* 3: the units (R8.4)
	* 4: the strategy (R8.5)
	* 5: the micromanagers (R8.6)
	* 6: the expansions, the money kept for the teams (R8.7)
	* 7: the powers, the emergencies, the red alert (R8.8)
	* 8: (rules 4 games only, E259 12-14, AI_PAIR_ORDER) AIEnemyManager's table (m_ra3EnemyTable, its mode, when it may be made again)
	* 9: (rules 4 games only, Phase 2) Campaign & Co-Op SkirmishAI state (only written when campaign/scripted state is active)
	* 10: the teams that hunt for the scripts (only written when there are any)
	* 11: what the scripts' bases were before (only written when there are any)
	* 12: the buildings it has taken (only written when there are any)
	* 13: its builder, RA3AIBuild (only written when it has one)
	* 17: whom it helps, and till when
	* 16: its miners' refineries
	* 15: its teams' transports
	* 14: the target slots and the tactics as in 1.12 (RA3AITactics.cpp; only written with them)
	* 18: the beams of its magnetic satellites
*/
void RA3AIPlayer::xfer( Xfer *xfer )
{
	const Bool wantV9 = xfer->getXferMode() == XFER_LOAD ||
		(RA3AI::campaignSkirmishAINew() && (m_campaignMode || m_ra3ScriptedEnemyOverride || !m_scriptedBases.empty() ||
		                                    m_useRebuildSystem || m_strategicDirective != DIR_NORMAL || m_hasBeacon));
	const XferVersion currentVersion = (XferVersion)(xfer->getXferMode() == XFER_LOAD || tacticsAsOriginal() ? 18 : m_build ? 13 : !m_captured.empty() ? 12 : !m_scriptedBaseOf.empty() ? 11 : !m_scriptHunts.empty() ? 10 : wantV9 ? 9 : (RA3Pathfinder::ra3Rules4Game() ? 8 : 7));
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	xfer->xferInt(&m_level);
	xfer->xferAsciiString(&m_personalityName);
	xfer->xferBool(&m_started);
	xfer->xferUnsignedInt(&m_startFrame);
	xfer->xferInt(&m_opening);
	xfer->xferInt(&m_openingStep);
	xfer->xferBool(&m_openingDone);
	xfer->xferUnsignedInt(&m_lastExpansionFrame);
	for (Int a = 0; a < RA3AI::ACCOUNT_COUNT; ++a)
		xfer->xferReal(&m_account[a]);
	xfer->xferInt(&m_budget);
	auto bools = [xfer](std::vector<Bool> &v)
	{
		UnsignedShort n = static_cast<UnsignedShort>(v.size());
		xfer->xferUnsignedShort(&n);
		if (xfer->getXferMode() == XFER_LOAD)
			v.assign(n, FALSE);
		for (UnsignedShort i = 0; i < n; ++i)
		{
			Bool b = v[i];
			xfer->xferBool(&b);
			v[i] = b;
		}
	};
	bools(m_buildOn);
	bools(m_strategicOn);
	xfer->xferUnsignedInt(&m_nextStates);
	if (version >= 2)
	{
		xfer->xferUnsignedInt(&m_openingWait);
		xfer->xferUnsignedInt(&m_nextBuild);
		xfer->xferUnsignedInt(&m_lastStructure);
		UnsignedShort n = static_cast<UnsignedShort>(m_eggs.size());
		xfer->xferUnsignedShort(&n);
		if (xfer->getXferMode() == XFER_LOAD)
			m_eggs.assign(n, EggOrder{INVALID_ID, {0, 0, 0}, 0});
		for (UnsignedShort i = 0; i < n; ++i)
		{
			xfer->xferObjectID(&m_eggs[i].egg);
			xfer->xferCoord3D(&m_eggs[i].at);
			xfer->xferUnsignedInt(&m_eggs[i].frame);
		}
	}
	if (version >= 3)
	{
		xfer->xferReal(&m_reserve);
		xfer->xferUnsignedInt(&m_nextUnits);
		for (Plan &plan : m_plans)
		{
			AsciiString what = plan.what ? plan.what->getName() : AsciiString::TheEmptyString;
			xfer->xferAsciiString(&what);
			if (xfer->getXferMode() == XFER_LOAD)
				plan.what = what.isEmpty() || !TheThingFactory ? nullptr : TheThingFactory->findTemplate(what, FALSE);
			xfer->xferObjectID(&plan.factory);
			xfer->xferUnsignedInt(&plan.since);
		}
	}
	if (version >= 4)
	{
		UnsignedShort n = static_cast<UnsignedShort>(m_ops.size());
		xfer->xferUnsignedShort(&n);
		if (xfer->getXferMode() == XFER_LOAD)
			m_ops.assign(n, Operation());
		for (Operation &op : m_ops)
		{
			xfer->xferInt(&op.state);
			xfer->xferInt(&op.tactic);
			xfer->xferObjectID(&op.target);
			xfer->xferCoord3D(&op.at);
			xfer->xferBool(&op.started);
			xfer->xferUnsignedInt(&op.since);
			xfer->xferUnsignedInt(&op.next);
			UnsignedShort teams = static_cast<UnsignedShort>(op.teams.size());
			xfer->xferUnsignedShort(&teams);
			if (xfer->getXferMode() == XFER_LOAD)
				op.teams.assign(teams, Team());
			for (Team &t : op.teams)
			{
				xfer->xferInt(&t.def);
				UnsignedShort members = static_cast<UnsignedShort>(t.members.size());
				xfer->xferUnsignedShort(&members);
				if (xfer->getXferMode() == XFER_LOAD)
					t.members.assign(members, INVALID_ID);
				for (ObjectID &id : t.members)
					xfer->xferObjectID(&id);
			}
		}
		UnsignedShort enemies = static_cast<UnsignedShort>(m_enemies.size());
		xfer->xferUnsignedShort(&enemies);
		if (xfer->getXferMode() == XFER_LOAD)
			m_enemies.assign(enemies, 0);
		for (Int &e : m_enemies)
			xfer->xferInt(&e);
		xfer->xferInt(&m_primaryEnemies);
		xfer->xferUnsignedInt(&m_nextStrategy);
		xfer->xferUnsignedInt(&m_nextEnemySort);
	}
	if (version >= 5)
	{
		for (Operation &op : m_ops)
		{
			xfer->xferBool(&op.retreating);
			xfer->xferInt(&op.lift);
			xfer->xferUnsignedInt(&op.liftSince);
			UnsignedShort lifted = static_cast<UnsignedShort>(op.lifted.size());
			xfer->xferUnsignedShort(&lifted);
			if (xfer->getXferMode() == XFER_LOAD)
				op.lifted.assign(lifted, INVALID_ID);
			for (ObjectID &id : op.lifted)
				xfer->xferObjectID(&id);
		}
		xfer->xferUnsignedInt(&m_nextMicro);
	}
	if (version >= 6)
		xfer->xferReal(&m_teamReserve);
	if (version >= 7)
	{
		xfer->xferUnsignedInt(&m_nextPowers);
		xfer->xferUnsignedInt(&m_nextProtocols);
		xfer->xferUnsignedInt(&m_nextEmergencies);
		xfer->xferUnsignedInt(&m_nextRedAlert);
		xfer->xferUnsignedInt(&m_redAlertFrame);
		xfer->xferInt(&m_emergency);
		xfer->xferUnsignedInt(&m_packedFrame);
		xfer->xferUnsignedInt(&m_nextDefend);
		UnsignedShort n = static_cast<UnsignedShort>(m_mcvSeen.size());
		xfer->xferUnsignedShort(&n);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			m_mcvSeen.clear();
			for (UnsignedShort i = 0; i < n; ++i)
			{
				ObjectID id = INVALID_ID;
				UnsignedInt since = 0;
				xfer->xferObjectID(&id);
				xfer->xferUnsignedInt(&since);
				m_mcvSeen[id] = since;
			}
		}
		else
			for (auto &m : m_mcvSeen)
			{
				ObjectID id = m.first;
				xfer->xferObjectID(&id);
				xfer->xferUnsignedInt(&m.second);
			}
	}
	// (rules 4, E259 12-14, AI_PAIR_ORDER) its target players' table
	if (version >= 8)
	{
		xfer->xferInt(&m_ra3EnemyMode);
		xfer->xferUnsignedInt(&m_ra3EnemyRemake);
		UnsignedShort n = static_cast<UnsignedShort>(m_ra3EnemyTable.size());
		xfer->xferUnsignedShort(&n);
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3EnemyTable.assign(n, RA3EnemyRank{0, 0});
		for (RA3EnemyRank &e : m_ra3EnemyTable)
		{
			xfer->xferUnsignedInt(&e.score);
			xfer->xferInt(&e.player);
		}
	}
	if (version >= 9)
	{
		xfer->xferBool(&m_campaignMode);
		xfer->xferBool(&m_paused);
		xfer->xferBool(&m_buildStarted);
		xfer->xferBool(&m_useRepairs);
		for (Int m = 0; m < MGR_COUNT; ++m)
			xfer->xferBool(&m_mgrEnabled[m]);
		UnsignedShort recN = static_cast<UnsignedShort>(m_recruitableUnits.size());
		xfer->xferUnsignedShort(&recN);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			m_recruitableUnits.clear();
			for (UnsignedShort i = 0; i < recN; ++i)
			{
				ObjectID id = INVALID_ID;
				xfer->xferObjectID(&id);
				if (id != INVALID_ID)
					m_recruitableUnits.insert(id);
			}
		}
		else
		{
			for (ObjectID id : m_recruitableUnits)
			{
				ObjectID copy = id;
				xfer->xferObjectID(&copy);
			}
		}
		xfer->xferBool(&m_ra3ScriptedEnemyOverride);
		UnsignedShort prioN = static_cast<UnsignedShort>(m_scriptedEnemyPriorities.size());
		xfer->xferUnsignedShort(&prioN);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			m_scriptedEnemyPriorities.clear();
			for (UnsignedShort i = 0; i < prioN; ++i)
			{
				Int pIdx = 0, prio = 0;
				xfer->xferInt(&pIdx);
				xfer->xferInt(&prio);
				m_scriptedEnemyPriorities[pIdx] = prio;
			}
		}
		else
		{
			for (const auto &kv : m_scriptedEnemyPriorities)
			{
				Int pIdx = kv.first, prio = kv.second;
				xfer->xferInt(&pIdx);
				xfer->xferInt(&prio);
			}
		}
		xfer->xferUnsignedInt(&m_buildEnemyMask);
		UnsignedShort baseN = static_cast<UnsignedShort>(m_scriptedBases.size());
		xfer->xferUnsignedShort(&baseN);
		if (xfer->getXferMode() == XFER_LOAD)
			m_scriptedBases.assign(baseN, Coord3D{0.0f, 0.0f, 0.0f});
		for (Coord3D &c : m_scriptedBases)
			xfer->xferCoord3D(&c);
		xfer->xferBool(&m_useRebuildSystem);
		UnsignedShort rebN = static_cast<UnsignedShort>(m_rebuildSlots.size());
		xfer->xferUnsignedShort(&rebN);
		if (xfer->getXferMode() == XFER_LOAD)
			m_rebuildSlots.assign(rebN, RebuildSlot());
		for (RebuildSlot &s : m_rebuildSlots)
		{
			AsciiString tName = s.tmpl ? s.tmpl->getName() : AsciiString::TheEmptyString;
			xfer->xferAsciiString(&tName);
			if (xfer->getXferMode() == XFER_LOAD)
				s.tmpl = tName.isEmpty() || !TheThingFactory ? nullptr : TheThingFactory->findTemplate(tName, FALSE);
			xfer->xferCoord3D(&s.pos);
			xfer->xferReal(&s.angle);
			xfer->xferObjectID(&s.liveId);
			xfer->xferUnsignedInt(&s.lostFrame);
		}
		xfer->xferBool(&m_coopAllowed);
		xfer->xferInt(&m_strategicDirective);
		xfer->xferBool(&m_hasBeacon);
		xfer->xferInt(&m_beaconType);
		xfer->xferCoord3D(&m_beaconPos);
		xfer->xferObjectID(&m_beaconTarget);
		xfer->xferUnsignedInt(&m_nextCoopMonitor);
		xfer->xferUnsignedInt(&m_coopClearSince);
		for (Operation &op : m_ops)
		{
			xfer->xferInt(&op.targetKind);
			xfer->xferInt(&op.beaconKind);
		}
	}
	if (version >= 10)
	{
		UnsignedShort hunts = static_cast<UnsignedShort>(m_scriptHunts.size());
		xfer->xferUnsignedShort(&hunts);
		if (xfer->getXferMode() == XFER_LOAD)
			m_scriptHunts.assign(hunts, TEAM_ID_INVALID);
		for (UnsignedInt &id : m_scriptHunts)
			xfer->xferUnsignedInt(&id);
	}
	if (version >= 11)
	{
		m_scriptedBaseOf.resize(m_scriptedBases.size(), INVALID_ID);
		for (ObjectID &id : m_scriptedBaseOf)
			xfer->xferObjectID(&id);
	}
	if (xfer->getXferMode() == XFER_LOAD)
		m_captured.clear();
	if (version >= 12)
	{
		std::vector<ObjectID> taken(m_captured.begin(), m_captured.end());
		UnsignedShort count = static_cast<UnsignedShort>(taken.size());
		xfer->xferUnsignedShort(&count);
		taken.resize(count, INVALID_ID);
		for (ObjectID &id : taken)
			xfer->xferObjectID(&id);
		m_captured.insert(taken.begin(), taken.end());
	}
	if (version >= 14)
		xferTactics(xfer, version);
	else if (tacticsAsOriginal())
		m_ops.clear();		// (an older save's operations hold no slots: its units are free, new ones begin)
	Bool builds = version >= 14 ? m_build != nullptr : version >= 13;
	if (version >= 14)
		xfer->xferBool(&builds);
	if (xfer->getXferMode() == XFER_LOAD)
		m_build.reset(builds ? new RA3AIBuild(*this) : nullptr);
	if (builds)
	{
		m_build->xfer(xfer);
		for (Operation &op : m_ops)
			for (Team &t : op.teams)
				xfer->xferBool(&t.asked);
	}
	if (xfer->getXferMode() == XFER_LOAD)
		m_updatables.clear();
	if (version >= 18)
		xferUpdatables(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::loadPostProcess()
{
	m_personality = nullptr;
	if (m_level >= 0 && !m_personalityName.isEmpty())
	{
		const Sage::Asset *asset = RA3AI::find("AIPersonalityDefinition", m_personalityName.str()).asset();
		m_personality = RA3AI::personality(asset, m_level);
		if (m_personality)
		{
			RA3Player::of(m_player)->setRA3IncomeMultiplier(m_personality->resourceMultiplier);
			m_army = RA3AI::army(m_player->getSide().str());
			m_buildOn.resize(m_personality->buildStates.size(), FALSE);
			m_strategicOn.resize(m_personality->strategicStates.size(), FALSE);
			if (m_opening >= static_cast<Int>(m_personality->openings.size()))
				m_opening = -1;
			if (m_budget >= static_cast<Int>(m_personality->budgetStates.size()))
				m_budget = -1;
		}
	}
	m_seenFrame = ~0u;
	m_paths.clear();
	m_waiting.clear();
	m_strikes.clear();
	m_protocols.clear();
	m_protocolsFound = FALSE;
}

// =================================================================================================
// CustomSageEngine (rules 4, Phase 2: IDA-backed Campaign & Co-Commander SkirmishAI Methods)
// =================================================================================================

void RA3AIPlayer::setCampaignModeForTest( Bool enable, Int level, const char *personality )
{
	if (!RA3AI::campaignSkirmishAINew())
		return;
	m_campaignMode = enable;
	if (enable)
	{
		m_buildStarted = FALSE;
		m_useRepairs = FALSE;
		g_preStartFlags[this].buildStartedOverridden = TRUE;
		g_preStartFlags[this].repairsOverridden = TRUE;
		if (level >= 0 && level < RA3AI::DIFFICULTY_COUNT)
			m_level = level;
		if (personality && *personality)
			setPersonalityOverride(personality);
	}
	else
	{
		m_buildStarted = TRUE;
		m_useRepairs = TRUE;
	}
}

void RA3AIPlayer::startSkirmishAI( Bool restart )
{
	if (!RA3AI::campaignSkirmishAINew())
		return;
	g_preStartFlags[this].buildStartedOverridden = TRUE;
	if (restart && m_buildStarted && TheGameLogic)
		m_startFrame = TheGameLogic->getFrame();
	if (!m_buildStarted)
	{
		m_buildStarted = TRUE;
		const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0u;
		m_startFrame = now;
		m_nextStates = now;
		m_nextBuild = now;
		m_nextUnits = now;
		m_nextStrategy = now;
	}
}

void RA3AIPlayer::setSkirmishAIPaused( Bool paused )
{
	if (!RA3AI::campaignSkirmishAINew())
		return;
	m_paused = paused;
}

void RA3AIPlayer::setManagerEnabled( Int mgr, Bool enabled )
{
	if (!RA3AI::campaignSkirmishAINew() || mgr < 0 || mgr >= MGR_COUNT)
		return;
	m_mgrEnabled[mgr] = enabled;
	g_preStartFlags[this].mgrOverriddenMask |= (1u << mgr);
	if (mgr == MGR_OPENING_MOVER && !enabled)
		m_openingDone = TRUE;
}

Bool RA3AIPlayer::isManagerEnabled( Int mgr ) const
{
	return mgr >= 0 && mgr < MGR_COUNT ? m_mgrEnabled[mgr] : TRUE;
}

void RA3AIPlayer::setUseRepairs( Bool enable )
{
	if (!RA3AI::campaignSkirmishAINew())
		return;
	m_useRepairs = enable;
	g_preStartFlags[this].repairsOverridden = TRUE;
}

void RA3AIPlayer::setPersonalityOverride( const char *personalityName )
{
	if (!RA3AI::campaignSkirmishAINew())
		return;
	const char *stripped = stripPersonalityPrefix(personalityName);
	if (!stripped || !*stripped)
		return;
	m_personalityName = stripped;
	if (m_started && m_level >= 0 && m_level < RA3AI::DIFFICULTY_COUNT)
	{
		const Sage::Asset *asset = findPersonalityAsset(stripped);
		if (asset)
			asset = RA3AI::personalityForSide(asset, m_player->getSide().str());
		const RA3AI::Personality *np = RA3AI::personality(asset, m_level);
		if (np)
		{
			m_personality = np;
			RA3Player::of(m_player)->setRA3IncomeMultiplier(m_personality->resourceMultiplier);
			m_buildOn.assign(m_personality->buildStates.size(), FALSE);
			m_strategicOn.assign(m_personality->strategicStates.size(), FALSE);
			m_ops.clear();
			m_slots.clear();
			m_strategicScore.clear();
			m_stateOutUntil.clear();
			m_protocols.clear();
			m_protocolsFound = FALSE;
			if (m_personality->coopPersonality && !RA3AI::coopPartnerOn())
				m_coopAllowed = TRUE;
			if (m_build)
				m_build->personalityChanged();
			else if (m_mgrEnabled[MGR_OPENING_MOVER])
				chooseOpening();
			else
				m_openingDone = TRUE;
			m_nextStates = TheGameLogic ? TheGameLogic->getFrame() : 0u;
		}
	}
}

Bool RA3AIPlayer::isUnitRecruitable( const Object *unit ) const
{
	if (!unit)
		return FALSE;
	// (8B0550, E1: no word of a mission in it) in a skirmish too only those of the AI's own team. CSE_RA3_AI_RECRUIT_TEAM_OLD=1: all
	if (!m_campaignMode && m_player && Sage::isRedAlert3Family() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_AI_RECRUIT_TEAM_OLD")))
		return unit->getTeam() == m_player->getDefaultTeam();
	if ((!m_campaignMode && !RA3Scripts::uprisingRules()) || !RA3AI::campaignSkirmishAINew())
		return TRUE;
	// (8B0550 with A81660: the unit's team has the mark at +36, E1; 84E7E4: a team is made without, 854FDC: the AI's own with, E2)
	if (RA3AI::skirmishTeamOn())
		return m_player && unit->getTeam() == m_player->getDefaultTeam();
	if (m_recruitableUnits.count(unit->getID()) > 0)
		return TRUE;
	// Also allow teams whose WorldBuilder TeamPrototype explicitly marked m_isAIRecruitable = true (provided unit wasn't excluded)
	::Team *team = const_cast<::Team *>(unit->getTeam());
	if (team && m_player && team != m_player->getDefaultTeam())
	{
		Bool teamRec = team->getPrototype() && team->getPrototype()->getTemplateInfo() &&
		               team->getPrototype()->getTemplateInfo()->m_isAIRecruitable;
		if (teamRec && (!unit->getAI() || unit->getAI()->isRecruitable()))
			return TRUE;
	}
	return FALSE;
}

Int RA3AIPlayer::recruitableUnitCount() const
{
	if (!RA3AI::skirmishTeamOn())
		return static_cast<Int>(m_recruitableUnits.size());
	Int count = 0;
	if (m_player && m_player->getDefaultTeam())
		for (DLINK_ITERATOR<Object> it = m_player->getDefaultTeam()->iterate_TeamMemberList(); !it.done(); it.advance())
			if (it.cur()->getAI() && !it.cur()->isKindOf(KINDOF_STRUCTURE))
				++count;
	return count;
}

/// (83E920, E1) a side whose ScriptedHuntTactic (its player template's) has no tactic does not hunt; which one it is drawn for
/// only counts for the logic's random numbers
void RA3AIPlayer::huntWith( ::Team *team )
{
	const Sage::XmlView side = RA3AI::findOther("PlayerTemplate", Sage::baseSideName(m_player->getSide().str()));
	const Sage::Asset *state = side.valid() ? side.ref("ScriptedHuntTactic") : nullptr;
	const Int tactics = state ? static_cast<Int>(RA3AI::find("AIStrategicStateDefinition", state->instanceId).list("Tactic").size()) : 0;
	if (tactics <= 0)
		return;
	GameLogicRandomValue(0, tactics - 1);
	if (std::find(m_scriptHunts.begin(), m_scriptHunts.end(), team->getID()) == m_scriptHunts.end())
		m_scriptHunts.push_back(team->getID());
}

/// (89BF30, E1) of the enemies it goes for first the nearest unit or building, else of the next ones
Object *RA3AIPlayer::nearestHunted( const Object *unit ) const
{
	static const Int s_sets[] = { 13, 10 };		// UNITS, STRUCTURES
	const Int ignored = RA3GameObjectTemplate::kindOfBit("IGNORE_IN_AI_HUNT_TACTIC");
	Object *best = nullptr;
	Real nearest = 0.0f;
	// (7FE650) what the unit's own record takes. CSE_RA3_CHOOSER_OLD=1: what it can attack, as before
	const RA3AIUpdateInterface *ai = RA3TargetRecord::on() ? RA3AIUpdateInterface::of( const_cast<Object *>( unit ) ) : nullptr;
	const RA3TargetRecord *record = ai != nullptr ? ai->ra3TargetRecord() : nullptr;
	if (RA3TargetRecord::on() && record == nullptr)
		return nullptr;
	for (size_t i = m_ra3EnemyTable.size(); i-- > 0;)
	{
		for (const Int set : s_sets)
			for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(m_ra3EnemyTable[i].player, set))
			{
				Object *o = TheGameLogic->findObjectByID(id);
				if (!o || o->isEffectivelyDead() || RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfBit(ignored) ||
				    (record != nullptr ? !record->takes(o) : unit->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, o, CMD_FROM_AI) == ATTACKRESULT_NOT_POSSIBLE))
					continue;
				const Coord3D *a = unit->getPosition(), *b = o->getPosition();
				const Real distance = (a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y) + (a->z - b->z) * (a->z - b->z);
				if (!best || nearest > distance)
				{
					best = o;
					nearest = distance;
				}
			}
		if (best && (i == 0 || m_ra3EnemyTable[i - 1].score != m_ra3EnemyTable[i].score))
			break;
	}
	return best;
}

/// (8C8E60, E1)
void RA3AIPlayer::updateScriptHunts()
{
	for (size_t i = 0; i < m_scriptHunts.size();)
	{
		::Team *team = TheTeamFactory->findTeamByID(m_scriptHunts[i]);
		if (!team || !team->hasAnyObjects())
		{
			m_scriptHunts.erase(m_scriptHunts.begin() + i);
			continue;
		}
		++i;
		std::vector<Object *> idle;
		for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
			if (it.cur()->getAI() && it.cur()->getAI()->isIdle() && !it.cur()->isEffectivelyDead() && (huntsAsOriginal() || it.cur()->isAbleToAttack()))
				idle.push_back(it.cur());
		for (Object *unit : idle)
			if (huntsAsOriginal())
				goHunting(unit);
			else if (Object *target = nearestHunted(unit))
				unit->getAI()->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	}
}

/// (8C8E60, E1; its command 69: 787716 -> 76EE90, E2) a hunter with nothing to do is told, at once, to attack-move to where its target is now: the
/// one it has, or the nearest of the enemies' things
const Object *RA3AIPlayer::goHunting( Object *unit )
{
	const Object *prey = unit->getAI()->getCurrentVictim();
	if (prey == nullptr)
		prey = nearestHunted(unit);
	if (prey == nullptr)
		return nullptr;
	const Coord3D to = *prey->getPosition();
	unit->getAI()->aiAttackMoveToPosition(&to, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER);		// (source 0)
	return prey;
}

void RA3AIPlayer::dropFromOperations( ObjectID unit )
{
	for (Operation &op : m_ops)
	{
		op.lifted.erase(std::remove(op.lifted.begin(), op.lifted.end(), unit), op.lifted.end());
		for (Team &t : op.teams)
			t.members.erase(std::remove(t.members.begin(), t.members.end(), unit), t.members.end());
	}
}

namespace
{
/// (84B72C-84B756, 854639-85464F, E2) a map team the scripts hold; without the key too
Bool isScriptsTeam(const TeamPrototype *proto)
{
	const TeamsInfo *info = TheSidesList ? TheSidesList->findTeamInfo(proto->getName()) : nullptr;
	Bool exists = FALSE;
	const Bool held = info ? const_cast<TeamsInfo *>(info)->getDict()->getBool(NAMEKEY("teamBuildFromOldBuildSystem"), &exists) : TRUE;
	return !exists || held;
}
}	// namespace

/** To the skirmish AI, or back to the scripts: a change of team and no order (838820, 850BD0, 850C10 with 84DBF0 and 8460C0, E1),
	* whatever the thing is */
void RA3AIPlayer::rebind( Object *thing, Bool toAI )
{
	::Team *to = toAI ? m_player->getDefaultTeam() : RA3Player::of(m_player)->getScriptTeam();
	if (!to)
		return;
	if (thing->getTeam() != to)
		thing->setTeam(to);
	if (!toAI)
		dropFromOperations(thing->getID());
	else if (TheGameLogic)
		m_nextStrategy = TheGameLogic->getFrame();
}

void RA3AIPlayer::transferUnit( Object *unit, Bool toAI )
{
	if (!RA3AI::campaignSkirmishAINew() || !unit || unit->getControllingPlayer() != m_player)
		return;
	if (RA3AI::skirmishTeamOn())
	{
		rebind(unit, toAI);
		return;
	}
	if (unit->isKindOf(KINDOF_STRUCTURE) || unit->isKindOf(KINDOF_PROJECTILE))
		return;
	if (AIUpdateInterface *ai = unit->getAI())
		ai->setIsRecruitable(toAI);
	if (toAI)
	{
		m_recruitableUnits.insert(unit->getID());
		if (TheGameLogic)
			m_nextStrategy = TheGameLogic->getFrame();
	}
	else
	{
		m_recruitableUnits.erase(unit->getID());
		dropFromOperations(unit->getID());
	}
}

void RA3AIPlayer::transferTeam( ::Team *team, Bool toAI )
{
	if (!RA3AI::campaignSkirmishAINew() || !team)
		return;
	if (RA3AI::skirmishTeamOn())
	{
		// (850BD0) all of them, whoever has them
		std::vector<Object *> members;
		for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
			members.push_back(it.cur());
		for (Object *m : members)
			rebind(m, toAI);
		return;
	}
	for (DLINK_ITERATOR<Object> it = team->iterate_TeamMemberList(); !it.done(); it.advance())
	{
		Object *obj = it.cur();
		if (obj && obj->getControllingPlayer() == m_player)
			transferUnit(obj, toAI);
	}
}

void RA3AIPlayer::transferAll( Bool toAI, Bool alsoStart )
{
	if (!RA3AI::campaignSkirmishAINew() || !TheGameLogic)
		return;
	if (RA3AI::skirmishTeamOn())
	{
		// (850C10: 84DBF0, 8460C0) all of the one side's own team, as they are; and of its map teams those that are no scenery, each one's first
		// queue given up, but one lured away goes back to its own team instead, last (7D0A00)
		const ::Team *from = toAI ? RA3Player::of(m_player)->getScriptTeam() : m_player->getDefaultTeam();
		const ::Team *to = toAI ? m_player->getDefaultTeam() : RA3Player::of(m_player)->getScriptTeam();
		std::vector<Object *> things;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			::Team *team = o->getTeam();
			const TeamPrototype *proto = team ? team->getPrototype() : nullptr;
			if (!proto || team == to || proto->getControllingPlayer() != m_player)
				continue;
			if (team == from || (isScriptsTeam(proto) == toAI && !o->isKindOf(KINDOF_INERT) && !o->isKindOf(KINDOF_IGNORED_IN_GUI)
				&& !RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfBit(RA3GameObjectTemplate::kindOfBit("MOVE_ONLY"))))
				things.push_back(o);
		}
		const char *queueOld = CSE_LOGIC_ENV("CSE_RA3_TRANSFER_QUEUE_OLD");
		const Bool queuesStop = Sage::isRedAlert3Family() && !(queueOld != nullptr && queueOld[0] == '1');
		std::vector<Object *> lured;
		for (const Bool ofTheMap : { FALSE, TRUE })
			for (Object *o : things)
				if ((o->getTeam() != from) == ofTheMap && o->getTeam() != to)
				{
					if (ofTheMap && RA3LureObjectsUpdate::isLured(o))
					{
						lured.push_back(o);
						continue;
					}
					if (ofTheMap && queuesStop)
						RA3ProductionUpdate::giveUpFirstQueue(o);
					rebind(o, toAI);
				}
		for (Object *o : lured)
			RA3LureObjectsUpdate::sendHome(o);
		// (583AB0 with 880E00, E1) with either value, and again when it runs already
		if (alsoStart)
			startSkirmishAI(TRUE);
		return;
	}
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (!o->isEffectivelyDead() && o->getControllingPlayer() == m_player && !o->isKindOf(KINDOF_STRUCTURE) &&
		    !o->isKindOf(KINDOF_PROJECTILE) && o->getAI())
			transferUnit(o, toAI);
	}
	// (0x008A9210 vs 0x00588DF0) UNIT_AI_TRANSFER_ALL (452) also starts AIBuildManager (+2236 = 1); SKIRMISH_AI_TRANSFER_ALL (529) does not!
	if (alsoStart && toAI)
		startSkirmishAI();
}

void RA3AIPlayer::onObjectReplaced( Object *oldObj, Object *newObj )
{
	if (!RA3AI::campaignSkirmishAINew() || !oldObj || !newObj)
		return;
	if (m_recruitableUnits.erase(oldObj->getID()) > 0 && newObj->getControllingPlayer() == m_player)
		m_recruitableUnits.insert(newObj->getID());
	if (m_beaconTarget == oldObj->getID())
		m_beaconTarget = newObj->getID();
}

static void syncScriptedEnemyLists( RA3AIPlayer *self, const Player *me, Bool &overrideOn,
                                    const std::map<Int, Int> &prios, std::vector<Int> &enemies,
                                    Int &primaryEnemies, std::vector<std::pair<UnsignedInt, Int>> &outRanks )
{
	(void)self;
	enemies.clear();
	primaryEnemies = 0;
	outRanks.clear();
	if (!overrideOn)
		return;
	struct Entry { Int player; Int prio; };
	std::vector<Entry> active;
	for (const auto &kv : prios)
	{
		if (kv.second <= 0)
			continue;
		Player *p = ThePlayerList ? ThePlayerList->getNthPlayer(kv.first) : nullptr;
		if (!p || p == me || !p->isPlayerActive() || p->isPlayerDead())
			continue;
		if (ThePlayerList && p == ThePlayerList->getNeutralPlayer())
			continue;
		active.push_back({kv.first, kv.second});
	}
	std::stable_sort(active.begin(), active.end(), [](const Entry &a, const Entry &b) {
		return a.prio != b.prio ? a.prio > b.prio : a.player < b.player;
	});
	for (const Entry &e : active)
		enemies.push_back(e.player);
	if (!active.empty())
	{
		const Int top = active.front().prio;
		while (primaryEnemies < static_cast<Int>(active.size()) && active[primaryEnemies].prio == top)
			++primaryEnemies;
		// m_ra3EnemyTable is walked from its end (highest score at back)
		for (size_t i = active.size(); i-- > 0;)
			outRanks.push_back({static_cast<UnsignedInt>(active[i].prio), active[i].player});
	}
}

/** (CSE_RA3_AI_ENEMY_PRIO_OLD) the scripts change the table of the target players and leave the rest of it alone (8BDB50), only a
	* player hostile at that moment comes in (88FDE0); a campaign's table starts with all the enemies alike (880720) */
Bool RA3AI::enemyPrioNew()
{
	static const char *s_old = getenv("CSE_RA3_AI_ENEMY_PRIO_OLD");
	return campaignSkirmishAINew() && !(s_old != nullptr && s_old[0] == '1');
}

void RA3AIPlayer::ra3SyncScriptedPriorities()
{
	m_scriptedEnemyPriorities.clear();
	m_enemies.clear();
	m_primaryEnemies = 0;
	for (size_t i = m_ra3EnemyTable.size(); i-- > 0;)	// (read from its end)
	{
		const RA3EnemyRank &e = m_ra3EnemyTable[i];
		m_scriptedEnemyPriorities[e.player] = static_cast<Int>(e.score);
		m_enemies.push_back(e.player);
		if (e.score == m_ra3EnemyTable.back().score)
			++m_primaryEnemies;
	}
}

void RA3AIPlayer::ra3ScriptEnemy( Int playerIndex, Int score )
{
	if (!m_ra3ScriptedEnemyOverride && (m_campaignMode || m_ra3EnemyTable.empty()))
	{
		// (the table as it starts in a campaign: every enemy with 1)
		m_ra3EnemyTable.clear();
		for (Int i = ThePlayerList->getPlayerCount(); i-- > 0;)
			if (ra3EnemyValid(ThePlayerList->getNthPlayer(i)))
				m_ra3EnemyTable.push_back(RA3EnemyRank{1, i});
	}
	m_ra3ScriptedEnemyOverride = TRUE;
	m_ra3EnemyTable.erase(std::remove_if(m_ra3EnemyTable.begin(), m_ra3EnemyTable.end(),
										 [playerIndex](const RA3EnemyRank &e) { return e.player == playerIndex; }),
						  m_ra3EnemyTable.end());
	if (score > 0 && ra3EnemyValid(ThePlayerList->getNthPlayer(playerIndex)))
	{
		size_t at = 0;
		while (at < m_ra3EnemyTable.size() && m_ra3EnemyTable[at].score < static_cast<UnsignedInt>(score))
			++at;
		m_ra3EnemyTable.insert(m_ra3EnemyTable.begin() + at, RA3EnemyRank{static_cast<UnsignedInt>(score), playerIndex});
	}
	ra3SyncScriptedPriorities();
}

Int RA3AIPlayer::ra3EnemyModeOf( const char *scheme )
{
	static const char *const NAMES[] = {"NearestFirst_AllowTies", "NearestFirst_BreakTies", "Flat", "StrongestFirst_AllowTies",
										"StrongestFirst_BreakTies"};
	for (Int i = 0; i < 5; ++i)
		if (_stricmp(scheme, NAMES[i]) == 0)
			return i;
	return -1;
}

void RA3AIPlayer::setEnemyPriority( Int playerIndex, Int priority )
{
	if (!RA3AI::campaignSkirmishAINew() || playerIndex < 0)
		return;
	if (RA3AI::enemyPrioNew())
	{
		ra3ScriptEnemy(playerIndex, priority);
		return;
	}
	m_ra3ScriptedEnemyOverride = TRUE;
	if (priority <= 0)
		m_scriptedEnemyPriorities.erase(playerIndex);
	else
		m_scriptedEnemyPriorities[playerIndex] = priority;
	std::vector<std::pair<UnsignedInt, Int>> ranks;
	syncScriptedEnemyLists(this, m_player, m_ra3ScriptedEnemyOverride, m_scriptedEnemyPriorities, m_enemies, m_primaryEnemies, ranks);
	m_ra3EnemyTable.clear();
	for (const auto &r : ranks)
		m_ra3EnemyTable.push_back({r.first, r.second});
}

void RA3AIPlayer::clearEnemyPriority( Int playerIndex )
{
	setEnemyPriority(playerIndex, 0);
}

void RA3AIPlayer::setAllEnemyPriorities( Int priority )
{
	if (!RA3AI::campaignSkirmishAINew() || !ThePlayerList)
		return;
	m_ra3ScriptedEnemyOverride = TRUE;
	m_scriptedEnemyPriorities.clear();
	if (priority > 0)
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			if (!p || p == m_player || p == ThePlayerList->getNeutralPlayer() || !p->isPlayerActive())
				continue;
			if (RA3Scripts::checkedOpsOn() ? ra3EnemyValid(p) : m_player->getRelationship(p->getDefaultTeam()) == ENEMIES)		// 0x583DF0
				m_scriptedEnemyPriorities[p->getPlayerIndex()] = priority;
		}
	}
	std::vector<std::pair<UnsignedInt, Int>> ranks;
	syncScriptedEnemyLists(this, m_player, m_ra3ScriptedEnemyOverride, m_scriptedEnemyPriorities, m_enemies, m_primaryEnemies, ranks);
	m_ra3EnemyTable.clear();
	for (const auto &r : ranks)
		m_ra3EnemyTable.push_back({r.first, r.second});
}

void RA3AIPlayer::clearAllEnemyPriorities()
{
	setAllEnemyPriorities(0);
}

void RA3AIPlayer::setFavoredEnemy( Int playerIndex )
{
	// (0x008568C0 / Action 459) Clears all other enemy priorities and sets favored enemy priority to 10
	if (!RA3AI::campaignSkirmishAINew())
		return;
	m_ra3ScriptedEnemyOverride = TRUE;
	m_scriptedEnemyPriorities.clear();
	if (playerIndex >= 0 && (!RA3Scripts::checkedOpsOn() || ra3EnemyValid(ThePlayerList->getNthPlayer(playerIndex))))		// 0x583C80
		m_scriptedEnemyPriorities[playerIndex] = 10;
	std::vector<std::pair<UnsignedInt, Int>> ranks;
	syncScriptedEnemyLists(this, m_player, m_ra3ScriptedEnemyOverride, m_scriptedEnemyPriorities, m_enemies, m_primaryEnemies, ranks);
	m_ra3EnemyTable.clear();
	for (const auto &r : ranks)
		m_ra3EnemyTable.push_back({r.first, r.second});
}

void RA3AIPlayer::useAutomaticEnemyPriorityScheme( Int mode )
{
	if (!RA3AI::campaignSkirmishAINew())
		return;
	m_ra3ScriptedEnemyOverride = FALSE;
	m_scriptedEnemyPriorities.clear();
	m_nextEnemySort = 0;
	if (RA3AI::enemyPrioNew() && mode >= 0 && m_personality)	// (8BDBC0)
	{
		m_ra3EnemyMode = mode;
		ra3MakeEnemyTable();
		return;
	}
	if (m_personality)
		ra3EnemyTable(TRUE);
}

void RA3AIPlayer::useDefaultEnemyPriorityScheme()
{
	useAutomaticEnemyPriorityScheme();
}

void RA3AIPlayer::setConsiderEnemyWhenBuilding( Int playerIndex, Bool consider )
{
	if (!RA3AI::campaignSkirmishAINew() || playerIndex < 0 || playerIndex >= 32)
		return;
	if (consider)
		m_buildEnemyMask |= (1u << playerIndex);
	else
		m_buildEnemyMask &= ~(1u << playerIndex);
}

void RA3AIPlayer::considerAllEnemiesWhenBuilding()
{
	if (!RA3AI::campaignSkirmishAINew())
		return;
	m_buildEnemyMask = 0xFFFFFFFFu;
	if (!RA3Scripts::checkedOpsOn())
		return;
	m_buildEnemyMask = RA3AI::enemyJoinOn() ? BUILD_ALL_ENEMIES : 0;		// (0x584050, 0x89D1B0) those who are enemies now, and later
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		if (ra3EnemyValid(ThePlayerList->getNthPlayer(i)))
			m_buildEnemyMask |= ThePlayerList->getNthPlayer(i)->getPlayerMask();
}

void RA3AIPlayer::considerNoEnemiesWhenBuilding()
{
	if (!RA3AI::campaignSkirmishAINew())
		return;
	m_buildEnemyMask = 0u;
}

Bool RA3AIPlayer::considersEnemyWhenBuilding( const Player *enemy ) const
{
	if (!RA3AI::campaignSkirmishAINew() || !enemy)
		return TRUE;
	const Int idx = enemy->getPlayerIndex();
	return idx < 0 || idx >= 32 || (m_buildEnemyMask & (1u << idx)) != 0;
}

namespace
{
/// (7DF7D0) the radius of the first area a building lets its player build in; 0: none
Real buildRadius(const Object *building)
{
	const RA3ProjectedBuildabilityInfo *info = RA3GameObjectTemplate::of(building->getTemplate()).getProjectedBuildability();
	return info && !info->m_areas.empty() ? info->m_areas.front().radiusX : 0.0f;
}

/// (882080, 8B5770, E1) how far a base's building reaches: what its data says (the first ProjectedBuildabilityInfo's radius,
/// template +708), at least 350, 600 for a construction yard
Real baseReach(const Object *building)
{
	const RA3GameObjectTemplate &data = RA3GameObjectTemplate::of(building->getTemplate());
	const Real least = data.hasKindOfBit(RA3GameObjectTemplate::kindOfBit("CONSTRUCTION_YARD")) ? 600.0f : 350.0f;
	return std::max(least, buildRadius(building));
}

Bool reaches(const Object *building, const Coord3D &to, Real size)
{
	const Coord3D *from = building->getPosition();
	const Real reach = baseReach(building) + size;
	return sqr(from->x - to.x) + sqr(from->y - to.y) + sqr(from->z - to.z) <= reach * reach;
}
}	// namespace

/** (8B5770, E1) the scripts' main base at pos: the base one of whose buildings reaches it is moved there and is a main one from
	* now on (those with a construction yard first, then the nearest); none: a new one. A base is the buildings that reach one another
	* (8B5200, 882080), defences alone are none; its middle is that of its building with a build area, the nearest to them all (8ABED0) */
void RA3AIPlayer::makeBaseAt( const Coord3D &pos )
{
	if (!RA3AI::campaignSkirmishAINew())
		return;
	if (RA3AI::skirmishTeamOn())
	{
		if (pos.x == 0.0f && pos.y == 0.0f && pos.z == 0.0f)	// (8B4620)
			return;
		std::vector<const Object *> left;
		for (const ObjectID id : RA3GlobalSettings1C::playerObjectSet(m_player->getPlayerIndex(), 10))
			if (const Object *o = TheGameLogic->findObjectByID(id))
				if (!o->isEffectivelyDead())
					left.push_back(o);
		ObjectID chosen = INVALID_ID;
		Bool chosenMain = FALSE;
		Real nearest = 0.0f;
		while (!left.empty())
		{
			std::vector<const Object *> base(1, left.back());
			left.pop_back();
			for (size_t i = 0; i < base.size(); ++i)
				for (size_t k = 0; k < left.size();)
				{
					const Object *a = base[i], *b = left[k];
					if (reaches(a, *b->getPosition(), b->getGeometryInfo().getBoundingCircleRadius())
						|| reaches(b, *a->getPosition(), a->getGeometryInfo().getBoundingCircleRadius()))
					{
						base.push_back(b);
						left.erase(left.begin() + k);
					}
					else
						++k;
				}
			const Int defence = RA3GameObjectTemplate::kindOfBit("FS_BASE_DEFENSE"), yardBit = RA3GameObjectTemplate::kindOfBit("CONSTRUCTION_YARD");
			Bool only = TRUE, main = FALSE, covers = FALSE;
			ObjectID oldest = base.front()->getID();
			Coord3D middle = {0.0f, 0.0f, 0.0f};
			for (const Object *o : base)
			{
				const RA3GameObjectTemplate &data = RA3GameObjectTemplate::of(o->getTemplate());
				only = only && data.hasKindOfBit(defence);
				main = main || data.hasKindOfBit(yardBit);
				covers = covers || reaches(o, pos, RA3Scripts::recheckedOn() ? o->getGeometryInfo().getBoundingCircleRadius()		// (Object +0x120)
					: o->getGeometryInfo().getBoundingSphereRadius());
				oldest = std::min(oldest, o->getID());
				middle.x += o->getPosition()->x / static_cast<Real>(base.size());
				middle.y += o->getPosition()->y / static_cast<Real>(base.size());
				middle.z += o->getPosition()->z / static_cast<Real>(base.size());
			}
			const Bool scripted = std::any_of(m_scriptedBaseOf.begin(), m_scriptedBaseOf.end(), [&base](ObjectID id) {
				return id != INVALID_ID && std::any_of(base.begin(), base.end(), [id](const Object *o) { return o->getID() == id; });
			});
			if (only || !covers || scripted)
				continue;
			const Object *seat = nullptr;
			Int seatRank = 3;
			Real seatDistance = 0.0f;
			for (const Object *o : base)
			{
				const RA3GameObjectTemplate &data = RA3GameObjectTemplate::of(o->getTemplate());
				const Int rank = data.hasKindOfBit(defence) ? 2 : buildRadius(o) > 0.0f ? 0 : 1;
				const Real d = distance2(*o->getPosition(), middle);
				if (!seat || rank < seatRank || (rank == seatRank && d < seatDistance))
				{
					seat = o;
					seatRank = rank;
					seatDistance = d;
				}
			}
			const Real d = distance2(*seat->getPosition(), pos);
			if (chosen == INVALID_ID || (main && !chosenMain) || (main == chosenMain && d < nearest))
			{
				chosen = oldest;
				chosenMain = main;
				nearest = d;
			}
		}
		m_scriptedBases.push_back(pos);
		m_scriptedBaseOf.push_back(chosen);
		m_basesFrame = ~0u;
		if (m_build)
			m_build->takeScriptedBases();
		return;
	}
	for (const Coord3D &c : m_scriptedBases)
		if (distance2(c, pos) <= 25.0f * 25.0f)
			return;
	m_scriptedBases.push_back(pos);
	m_basesFrame = ~0u;
}

/** (887A70, E1) its first main base, if that is one of the scripts': the one that was there before its oldest construction yard, or,
	* without a yard, the first */
const Coord3D *RA3AIPlayer::scriptedMainBase() const
{
	if (!RA3AI::skirmishTeamOn() || m_scriptedBases.empty() || m_scriptedBaseOf.size() != m_scriptedBases.size())
		return nullptr;
	const std::vector<Object *> &b = bases();
	const Object *yard = !b.empty() && RA3ConstructionQueue::of(b.front()) ? b.front() : nullptr;
	const Coord3D *first = nullptr;
	ObjectID oldest = INVALID_ID;
	for (size_t i = 0; i < m_scriptedBases.size(); ++i)
		if (m_scriptedBaseOf[i] != INVALID_ID && (!first || m_scriptedBaseOf[i] < oldest))
		{
			first = &m_scriptedBases[i];
			oldest = m_scriptedBaseOf[i];
		}
	if (first)
		return !yard || oldest <= yard->getID() ? first : nullptr;
	return yard ? nullptr : &m_scriptedBases.front();
}

void RA3AIPlayer::setUseRebuildSystem( Bool enable )
{
	if (!RA3AI::campaignSkirmishAINew())
		return;
	if (RA3AI::skirmishTeamOn() && m_useRebuildSystem == enable)	// (8C0CC0, E1) no second look at what stands
		return;
	m_useRebuildSystem = enable;
	if (enable)
		scanRebuildSystem();
	else
		m_rebuildSlots.clear();
}

void RA3AIPlayer::scanRebuildSystem()
{
	if (!RA3AI::campaignSkirmishAINew() || !TheGameLogic || !m_player)
		return;
	const char *rebOld = CSE_LOGIC_ENV("CSE_RA3_AI_REBUILD_SCAN_OLD");
	const Bool reb112 = Sage::isRedAlert3Family() && !(rebOld != nullptr && rebOld[0] == '1');
	if (reb112)
	{
		// (584130 -> 8C3590 -> 8B1D20, E1) only when rebuild system is on, preserving existing destroyed slots
		if (!m_useRebuildSystem)
			return;
	}
	else if (RA3Scripts::recheckedOn())
		m_rebuildSlots.clear();		// (0x8B17E0) what was lost before is forgotten
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || (reb112 && o->isOffMap()) || o->getControllingPlayer() != m_player || !o->isKindOf(KINDOF_STRUCTURE) ||
		    (!RA3AI::skirmishTeamOn() && (RA3WallPiece::of(o) || o->isKindOf(KINDOF_TECH_BUILDING))))	// (8B1D20, E1) every on-map structure
			continue;
		const Coord3D &pos = *o->getPosition();
		Bool exists = FALSE;
		for (RebuildSlot &s : m_rebuildSlots)
		{
			const Real d2 = reb112
				? (s.pos.x - pos.x) * (s.pos.x - pos.x) + (s.pos.y - pos.y) * (s.pos.y - pos.y) + (s.pos.z - pos.z) * (s.pos.z - pos.z)
				: distance2(s.pos, pos);
			if ((reb112 ? FALSE : (s.liveId == o->getID())) ||
			    (RA3AI::same(s.tmpl, o->getTemplate()) && (reb112 ? (d2 < 0.5f) : (d2 <= 40.0f * 40.0f))))
			{
				if (!reb112)
				{
					s.liveId = o->getID();
					s.lostFrame = 0;
				}
				exists = TRUE;
				break;
			}
		}
		if (!exists)
			m_rebuildSlots.push_back({o->getTemplate(), pos, o->getOrientation(), o->getID(), 0});
	}
}

void RA3AIPlayer::noteStructureLost( const Object *structure )
{
	if (!RA3AI::campaignSkirmishAINew() || !m_useRebuildSystem || !structure || structure->getControllingPlayer() != m_player)
		return;
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 1u;
	for (RebuildSlot &s : m_rebuildSlots)
		if (s.liveId == structure->getID())
		{
			s.liveId = INVALID_ID;
			s.lostFrame = now ? now : 1u;
			break;
		}
}

void RA3AIPlayer::setCoopAllowed( Bool allowed )
{
	if (!RA3AI::campaignSkirmishAINew())
		return;
	m_coopAllowed = allowed;
	if (!allowed && m_strategicDirective != DIR_NORMAL)
		setStrategicDirective(DIR_NORMAL, BEACON_INVALID, nullptr, INVALID_ID);
}

/// 0x923A20, 0x923430: the FeedbackKey his personality has for the order and the event, then one of its entries for that key, for
/// who the local player is to him; only while he may be a co-commander (+2244)
void RA3AIPlayer::sayOfDirective( Int event )
{
	if (!RA3AI::mapAIOn() || !m_personality || !m_coopAllowed || !TheGameLogic || !ThePlayerList || !RA3Eva::get())
		return;
	UnsignedInt key = 0;
	for (const Sage::XmlView &f : m_personality->view.list("StrategicDirectiveFeedback"))
		if (f.integer("StrategicDirective") == m_strategicDirective && f.integer("Event") == event)
			key = f.id("FeedbackKey");
	sayFeedback(key);
}

/// 0x923AA0 (Uprising 0x937240): the first FeedbackKey his personality has for the event
Bool RA3AIPlayer::sayOfEvent( Int event )
{
	if (!m_personality)
		return FALSE;
	for (const Sage::XmlView &f : m_personality->view.list("SkirmishGameEventFeedback"))
		if (f.integer("Event") == event)
			return sayFeedback(f.id("FeedbackKey"));
	return FALSE;
}

/// 0x936280: another player still in the game has a commander with his portrait
Bool RA3AIPlayer::isCommanderElsewhere() const
{
	const UnsignedInt portrait = m_personality->view.id("CommanderPortrait");
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player *p = ThePlayerList->getNthPlayer(i);
		const RA3AIPlayer *other = p && p != m_player && !p->isPlayerDead() ? of(p) : nullptr;
		if (other && other->m_personality && other->m_personality->view.id("CommanderPortrait") == portrait)
			return TRUE;
	}
	return FALSE;
}

/// 0x923430 (Uprising 0x936B70): one of his FeedbackEntry of that key
Bool RA3AIPlayer::sayFeedback( UnsignedInt key )
{
	const Sage::XmlView &view = m_personality->view;
	const UnsignedInt now = TheGameLogic->getFrame();
	const auto again = m_feedbackAgain.find(key);
	const Player *local = ThePlayerList->getLocalPlayer();
	if (key == 0 || !local || !m_player->getDefaultTeam() || (again != m_feedbackAgain.end() && again->second > now))
		return FALSE;
	const Relationship r = local->getRelationship(m_player->getDefaultTeam());
	const Int bit = r == ALLIES ? 0 : r == ENEMIES ? 1 : 2;
	std::vector<Sage::XmlView> entries;
	for (const Sage::XmlView &e : view.list("FeedbackEntry"))
	{
		if (static_cast<UnsignedInt>(e.id("FeedbackKey")) != key)
			continue;
		// (a script's flag of that name, once one is set, decides in place of who he is)
		Bool to = e.flag("FeedbackTo", bit);
		if (e.has("ConditionOnFlag"))
			RA3Scripts::getFlag(e.string("ConditionOnFlag").c_str(), to);
		if (to && !(e.boolean("OnlyPlayIfNoOtherAliveInstancesOfCommander") && isCommanderElsewhere()))
			entries.push_back(e);
	}
	if (entries.empty())
		return FALSE;
	const Sage::XmlView &e = entries[entries.size() > 1 ? GameClientRandomValue(0, static_cast<Int>(entries.size()) - 1) : 0];
	Bool said = FALSE;
	if (const Sage::Asset *eva = e.ref("EvaEvent"))
		if (eva->instanceName())
		{
			RA3Eva::get()->playRA3(eva->instanceName());
			said = TRUE;
			if (reportFrames())
				say("%s: says %s%s", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(), eva->instanceName(),
				    RA3Eva::get()->hasRA3Event(eva->instanceName()) ? "" : " (no such announcement)");
		}
	// (one film at a time)
	const std::string film = e.string("Video");
	if (!film.empty() && !RA3Tutorial::state().radarMoviePlaying)
	{
		RA3Tutorial::playRadarMovie(film.c_str());
		said = TRUE;
		if (reportFrames())
			say("%s: his film %s%s", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(), film.c_str(),
			    RA3Tutorial::state().radarMoviePlaying ? "" : " (not in this installation)");
	}
	const Real timeout = e.real("Timeout", 0.0f);
	if (said && timeout > 0.0f)
		m_feedbackAgain[key] = timeout < 86400.0f ? now + static_cast<UnsignedInt>(std::ceil(timeout * LOGICFRAMES_PER_SECOND)) : ~0u;
	return said;
}

const char *RA3AIPlayer::monitorStatus() const
{
	static const char *const NAMES[] = {"Normal", "BuildingForces", "SendingForces", "InCombat", "InDanger", "Attacking", "Defending",
		"Expanding", "Assault", "HoldPosition", "HoldObject", "LowOnCredits", "LowOnPower", "OnGuard"};	// (0xBE1FF0)
	return NAMES[m_monitor];
}

/// 0x8A04E0. Every CoopMonitorUpdateTime. Nothing of the game's logic reads it
void RA3AIPlayer::updateMonitorStatus()
{
	enum { BUILDING_FORCES = 1, SENDING_FORCES, IN_COMBAT, IN_DANGER, ATTACKING, DEFENDING, EXPANDING, LOW_ON_CREDITS = 11, LOW_ON_POWER, ON_GUARD };
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_nextMonitor)
		return;
	m_nextMonitor = now + std::max(1u, static_cast<UnsignedInt>(m_personality->coopMonitorUpdateTime * LOGICFRAMES_PER_SECOND));
	const Player *human = nullptr;
	for (Int i = 0; i < ThePlayerList->getPlayerCount() && !human; ++i)
		if (RA3Scripts::coopPartnerOf(ThePlayerList->getNthPlayer(i)) == this)
			human = ThePlayerList->getNthPlayer(i);
	if (!human)
		return;
	// a structure that counts for the victory hit in the last 3 seconds, under half its health
	for (ObjectID id : RA3GlobalSettings1C::playerObjectSet(m_player->getPlayerIndex(), 32 /* VICTORY_CONDITION_STRUCTURES */))
	{
		const Object *o = TheGameLogic->findObjectByID(id);
		const BodyModuleInterface *body = o ? o->getBodyModule() : nullptr;
		if (!body || body->getMaxHealth() <= 0.0f || body->getHealth() / body->getMaxHealth() >= 0.5f)
			continue;
		const UnsignedInt *hit = body->getLastDamageTimestamp();
		if (hit && *hit + 3 * LOGICFRAMES_PER_SECOND >= now)
		{
			m_monitor = IN_DANGER;
			return;
		}
	}
	// a team that fights; the one nearest the beacon of those sent there
	Real nearest = FLT_MAX;
	Bool there = FALSE;
	for (const Operation &op : m_ops)
	{
		if (!op.started)
			continue;
		const Team *team = nullptr;
		Coord3D center = {0.0f, 0.0f, 0.0f};
		for (const Team &t : op.teams)
		{
			Int n = 0;
			for (ObjectID id : t.members)
				if (const Object *o = TheGameLogic->findObjectByID(id))
				{
					center.x += o->getPosition()->x;
					center.y += o->getPosition()->y;
					++n;
				}
			if (n > 0)
			{
				center.x /= n;
				center.y /= n;
				team = &t;
				break;
			}
		}
		if (!team)
			continue;
		const Int s = team->micro.state;
		if (s == 0 || s == 2 || s == 3 || s == 4)
		{
			m_monitor = IN_COMBAT;
			return;
		}
		if (op.targetKind != RA3AI::T_BEACON || !m_hasBeacon)
			continue;
		const Real d = std::sqrt(distance2(center, m_beaconPos));
		if (d >= nearest)
			continue;
		nearest = d;
		// (+1184 and +1097: it is where it was sent, and sees its target; the beacon is no object here, so by the tactic's distance)
		const RA3AI::StateDef *state = m_personality->strategicStates[op.state];
		there = op.tactic >= 0 && op.tactic < static_cast<Int>(state->tactics.size()) && d <= state->tactics[op.tactic].distance;
	}
	const auto runs = [this](Int a, Int b)
	{
		for (const Operation &op : m_ops)
		{
			const RA3AI::StateDef *state = m_personality->strategicStates[op.state];
			if (op.started && op.tactic >= 0 && op.tactic < static_cast<Int>(state->tactics.size()) &&
				(state->tactics[op.tactic].kind == a || state->tactics[op.tactic].kind == b))
				return true;
		}
		return false;
	};
	if (m_emergency & EM_NO_INCOME)
		m_monitor = LOW_ON_CREDITS;
	else if (m_hasBeacon)
		m_monitor = nearest == FLT_MAX ? BUILDING_FORCES : there ? DEFENDING : SENDING_FORCES;
	else if (!m_player->getEnergy()->hasSufficientPower())
		m_monitor = LOW_ON_POWER;
	else if (runs(RA3AI::TK_SIMPLE_EXPANSION, RA3AI::TK_EXACT_EXPANSION))
		m_monitor = EXPANDING;
	else if (runs(RA3AI::TK_SIMPLE_ATTACK, RA3AI::TK_DEFENSE_AVOIDANCE_ATTACK))
		m_monitor = ATTACKING;
	else
		m_monitor = ON_GUARD;
}

/** 8A0940 (E1): the beacon of the order before (DIR_HELP has none) is taken from each human whose partner he is; he says what belongs to the
	* new order's beginning, whichever it is (923A20 looks it up); what he is doing is looked at at once (+2300), and nothing else is hurried.
	* CSE_RA3_COOP_BEACON_GONE_OLD=1: the scripts go on counting that beacon. CSE_RA3_COOP_NORMAL_SAID_OLD=1: nothing said for DIR_NORMAL.
	* CSE_RA3_COOP_NO_HURRY_OLD=1: his states and his strategy are looked at at once instead */
void RA3AIPlayer::setStrategicDirective( Int directive, Int beaconType, const Coord3D *pos, ObjectID targetId )
{
	if (!RA3AI::campaignSkirmishAINew())
		return;
	if (m_strategicDirective != DIR_NORMAL && m_strategicDirective != DIR_HELP && ThePlayerList &&
	    RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_COOP_BEACON_GONE_OLD")))
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			if (RA3Scripts::coopPartnerOf(ThePlayerList->getNthPlayer(i)) == this)
				RA3Scripts::forgetBeacon(ThePlayerList->getNthPlayer(i));
	// (8A0940) the beacon is an object there and the target of who was sent to it. CSE_RA3_COOP_BEACON_SLOT_OLD=1: they stay where it was for good
	if (m_strategicDirective != DIR_NORMAL && m_strategicDirective != DIR_HELP &&
	    RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_COOP_BEACON_SLOT_OLD")))
		loseBeaconSlots();
	if (directive <= DIR_NORMAL || directive > DIR_HELP)
	{
		m_strategicDirective = DIR_NORMAL;
		m_hasBeacon = FALSE;
		m_beaconType = BEACON_INVALID;
		m_beaconTarget = INVALID_ID;
		m_coopClearSince = 0;
		if (RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_COOP_NORMAL_SAID_OLD")))
			sayOfDirective(DIRECTIVE_BEGIN);
	}
	else
	{
		m_strategicDirective = directive;
		m_hasBeacon = (beaconType >= BEACON_ASSAULT && beaconType <= BEACON_HOLD_OBJECT);
		m_beaconType = m_hasBeacon ? beaconType : BEACON_INVALID;
		m_beaconTarget = targetId;
		if (pos)
			m_beaconPos = *pos;
		else if (targetId != INVALID_ID && TheGameLogic)
			if (const Object *t = TheGameLogic->findObjectByID(targetId))
				m_beaconPos = *t->getPosition();
		m_coopClearSince = 0;
		sayOfDirective(DIRECTIVE_BEGIN);
	}
	if (TheGameLogic)
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		if (RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_COOP_NO_HURRY_OLD")))
		{
			m_nextMonitor = now;
			return;
		}
		m_nextStates = now;
		m_nextStrategy = now;
	}
}

Bool RA3AIPlayer::hasBeacon( Int beaconType ) const
{
	if (!RA3AI::campaignSkirmishAINew() || !m_hasBeacon)
		return FALSE;
	return beaconType < 0 || m_beaconType == beaconType;
}

Bool RA3AIPlayer::getBeaconTarget( Int beaconType, ObjectID &outTarget, Coord3D &outPos ) const
{
	if (!hasBeacon(beaconType))
		return FALSE;
	outTarget = m_beaconTarget;
	outPos = m_beaconPos;
	if (m_beaconTarget != INVALID_ID && TheGameLogic)
	{
		if (const Object *t = TheGameLogic->findObjectByID(m_beaconTarget))
		{
			if (!t->isEffectivelyDead())
			{
				outPos = *t->getPosition();
				return TRUE;
			}
		}
		return FALSE;
	}
	return TRUE;
}

/// 6DE610 over 8498C0 (E2): what its owner is to the player, and nothing else; the player's own things are his allies
class HisEnemiesFilter : public PartitionFilter
{
public:
	explicit HisEnemiesFilter( const Player *player ) : m_player(player) { }
protected:
	Bool allow( Object *other ) override
	{
		const Player *owner = other->getControllingPlayer();
		return owner != nullptr && owner != m_player && m_player->getRelationship(owner->getDefaultTeam()) == ENEMIES;
	}
#if defined(RTS_DEBUG)
	const char *debugGetName() override { return "HisEnemiesFilter"; }
#endif
private:
	const Player *m_player;
};

/** 8A9A00 (E1), each update: the order ends, and he says so, when its beacon is gone (cancelled, the thing it follows dead: DIE_WHEN_DETACH_ALWAYS;
	* or an order without one, DIR_HELP), when the thing it follows is no enemy of his (any beacon's: so a neutral one ends it at once), and an
	* ASSAULT's or a HOLD_POSITION's when no enemy has been within its radius of it (996960 with 1: on the flat, to its bounding circle) for 30
	* seconds. CSE_RA3_COOP_DONE_OLD=1: updateCoopMonitorOld.
	* 6FB960 (E2): the thing's own side is asked what he is to it, not he what it is to him (a map's scripts may set the two apart).
	* CSE_RA3_COOP_DONE_SIDES_OLD=1: he is asked, and his own units within the radius keep the order going */
void RA3AIPlayer::updateCoopMonitor()
{
	if (!RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_COOP_DONE_OLD")))
	{
		updateCoopMonitorOld();
		return;
	}
	if (m_strategicDirective == DIR_NORMAL || !m_personality)
		return;
	const Bool sidesNew = RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_COOP_DONE_SIDES_OLD"));
	const Object *followed = m_beaconTarget != INVALID_ID ? TheGameLogic->findObjectByID(m_beaconTarget) : nullptr;
	Bool done = !m_hasBeacon || (m_beaconTarget != INVALID_ID && (followed == nullptr || followed->isEffectivelyDead()));
	if (!done && followed != nullptr)
	{
		m_beaconPos = *followed->getPosition();
		if (sidesNew)
			done = followed->getTeam() == nullptr || followed->getTeam()->getRelationship(m_player->getDefaultTeam()) != ENEMIES;
		else
			done = m_player->getRelationship(followed->getTeam()) != ENEMIES;
	}
	if (!done && (m_beaconType == BEACON_ASSAULT || m_beaconType == BEACON_HOLD_POSITION))
	{
		const Real radius = m_beaconType == BEACON_ASSAULT ? m_personality->assaultBeaconRadius : m_personality->holdPositionBeaconRadius;
		const UnsignedInt now = TheGameLogic->getFrame();
		PartitionFilterPlayerAffiliation enemiesOld(m_player, ALLOW_ENEMIES, TRUE);		// (takes the player's own things as well)
		HisEnemiesFilter enemiesNew(m_player);
		PartitionFilter &enemies = sidesNew ? static_cast<PartitionFilter &>(enemiesNew) : enemiesOld;
		PartitionFilterAlive alive;		// (the original's dead are not in the partition)
		PartitionFilter *filters[] = { &enemies, &alive, nullptr };
		if (ThePartitionManager->getClosestObject(&m_beaconPos, radius, FROM_BOUNDINGSPHERE_2D, filters) != nullptr)
			m_coopClearSince = 0;
		else if (m_coopClearSince == 0)
			m_coopClearSince = now;
		else
			done = now >= m_coopClearSince + 30 * LOGICFRAMES_PER_SECOND;
	}
	if (done)
	{
		sayOfDirective(DIRECTIVE_COMPLETE);
		setStrategicDirective(DIR_NORMAL, BEACON_INVALID, nullptr, INVALID_ID);
	}
}

void RA3AIPlayer::updateCoopMonitorOld()
{
	// (0x008A9A00) Auto-completes Co-Commander strategic directive back to DIR_NORMAL (0) when:
	//  - Attached target object dies, or (for DIR_HOLD_OBJECT) becomes owned/garrisoned by us or an ally;
	//  - For DIR_ASSAULT (AssaultBeaconRadius +192) or DIR_HOLD_POSITION (HoldPositionBeaconRadius +200),
	//    no living enemies remain within radius for 30 seconds (+2292 timer).
	if (m_strategicDirective == DIR_NORMAL || !m_personality || !TheGameLogic)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_nextCoopMonitor)
		return;
	// (8A9A00, E1) each frame; what the beacon is on becomes his or a friend's: done, whatever the order; an area: any enemy thing whose edge is in it.
	// CSE_RA3_AI_COOP_LOOK_OLD=1: every CoopMonitorUpdateTime; to hold an object only; what can be selected or fights, its middle in it
	const Bool look = as112(CSE_LOGIC_ENV("CSE_RA3_AI_COOP_LOOK_OLD"));
	const UnsignedInt step = std::max(1u, static_cast<UnsignedInt>(m_personality->coopMonitorUpdateTime * LOGICFRAMES_PER_SECOND));
	m_nextCoopMonitor = look ? now : now + step;

	Coord3D center = m_beaconPos;
	if (m_beaconTarget != INVALID_ID)
	{
		const Object *t = TheGameLogic->findObjectByID(m_beaconTarget);
		if (!t || t->isEffectivelyDead())
		{
			sayOfDirective(DIRECTIVE_COMPLETE);
			setStrategicDirective(DIR_NORMAL, BEACON_INVALID, nullptr, INVALID_ID);
			return;
		}
		center = *t->getPosition();
		m_beaconPos = center;
		if (m_strategicDirective == DIR_HOLD_OBJECT || look)
		{
			const Player *owner = t->getControllingPlayer();
			Bool heldByUsOrAlly = (owner == m_player) ||
				(t->getTeam() && m_player->getRelationship(t->getTeam()) == ALLIES);
			if (!heldByUsOrAlly)
			{
				if (const ContainModuleInterface *c = t->getContain())
				{
					if (c->isGarrisonable() && c->getContainCount() > 0)
					{
						const Player *gOwner = c->getApparentControllingPlayer(m_player);
						if (gOwner == m_player || (gOwner && gOwner->getDefaultTeam() &&
						                           m_player->getRelationship(gOwner->getDefaultTeam()) == ALLIES))
							heldByUsOrAlly = TRUE;
					}
				}
			}
			if (heldByUsOrAlly)
			{
				sayOfDirective(DIRECTIVE_COMPLETE);
				setStrategicDirective(DIR_NORMAL, BEACON_INVALID, nullptr, INVALID_ID);
				return;
			}
			if (m_strategicDirective == DIR_HOLD_OBJECT)
				return;
		}
	}
	if (m_strategicDirective == DIR_ASSAULT || m_strategicDirective == DIR_HOLD_POSITION)
	{
		const Real radius = m_strategicDirective == DIR_ASSAULT ? m_personality->assaultBeaconRadius
		                                                        : m_personality->holdPositionBeaconRadius;
		const Real r2 = radius * radius;
		Bool enemyInArea = FALSE;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (look)
			{
				const Real reach = radius + o->getGeometryInfo().getBoundingCircleRadius();
				if (o->getTeam() != nullptr && m_player->getRelationship(o->getTeam()) == ENEMIES && distance2(*o->getPosition(), center) <= reach * reach)
				{
					enemyInArea = TRUE;
					break;
				}
				continue;
			}
			if (o->isEffectivelyDead() || o->isKindOf(KINDOF_PROJECTILE) || !o->getTeam())
				continue;
			if (!o->isKindOf(KINDOF_SELECTABLE) && !o->isKindOf(KINDOF_STRUCTURE) && !o->isKindOf(KINDOF_CAN_ATTACK))
				continue;
			if (m_player->getRelationship(o->getTeam()) != ENEMIES)
				continue;
			if (distance2(*o->getPosition(), center) <= r2)
			{
				enemyInArea = TRUE;
				break;
			}
		}
		if (enemyInArea)
		{
			m_coopClearSince = 0;
		}
		else if (m_coopClearSince == 0)
		{
			m_coopClearSince = now;
		}
		else if (now >= m_coopClearSince + 30 * LOGICFRAMES_PER_SECOND)
		{
			sayOfDirective(DIRECTIVE_COMPLETE);
			setStrategicDirective(DIR_NORMAL, BEACON_INVALID, nullptr, INVALID_ID);
		}
	}
}

Bool RA3AIPlayer::collectOwnAITeamMembers( const char *teamName, std::vector<Object *> &out ) const
{
	// (0x008B1580 / 0x00C602D0) "%s_%s_%u_%u" -> <StateName>_<TacticName>_<tacticIdx>_<teamIdx>
	// (0-team tactic fallback: "<TacticName>_default")
	if (!RA3AI::campaignSkirmishAINew() || !teamName || !*teamName || !m_personality || !TheGameLogic)
		return FALSE;
	Bool matchedName = FALSE;
	for (size_t s = 0; s < m_personality->strategicStates.size(); ++s)
	{
		const RA3AI::StateDef *st = m_personality->strategicStates[s];
		if (!st)
			continue;
		for (size_t tc = 0; tc < st->tactics.size(); ++tc)
		{
			const RA3AI::TacticDef &tac = st->tactics[tc];
			if (tac.teams.empty())
			{
				char defName[256];
				snprintf(defName, sizeof(defName), "%s_default", tac.name);
				if (_stricmp(defName, teamName) == 0)
					matchedName = TRUE;
				continue;
			}
			for (size_t tm = 0; tm < tac.teams.size(); ++tm)
			{
				char candidate[384];
				snprintf(candidate, sizeof(candidate), "%s_%s_%u_%u", st->name, tac.name,
				         static_cast<unsigned>(tc), static_cast<unsigned>(tm));
				if (_stricmp(candidate, teamName) != 0)
					continue;
				matchedName = TRUE;
				for (const Operation &op : m_ops)
				{
					if (op.state != static_cast<Int>(s) || op.tactic != static_cast<Int>(tc))
						continue;
					for (const Team &t : op.teams)
					{
						if (t.def != static_cast<Int>(tm))
							continue;
						for (ObjectID id : t.members)
							if (Object *o = TheGameLogic->findObjectByID(id))
								if (!o->isEffectivelyDead())
									out.push_back(o);
					}
				}
			}
		}
	}
	return matchedName;
}

Bool RA3AIPlayer::collectAITeamMembers( const char *teamName, std::vector<Object *> &out )
{
	out.clear();
	if (!RA3AI::campaignSkirmishAINew() || !teamName || !*teamName)
		return FALSE;
	Bool matched = FALSE;
	for (RA3AIPlayer *ai : livePlayers())
		if (ai && ai->collectOwnAITeamMembers(teamName, out))
			matched = TRUE;
	return matched;
}
