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

// RA3AIPlayer.cpp -- OpenCNC (R8): Red Alert 3's skirmish AI. See RA3AIPlayer.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3AIPlayer.h"
#include "Common/LogicSwitch.h"
#include "Common/OpenCNCRules.h"
#include "Common/PerfStats.h"

#include "Common/Energy.h"
#include "Common/GameState.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/RA3Orders.h"	// (AI timing package) its waiting orders in its CRC
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3Construction.h"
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
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions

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
	Real cost = static_cast<Real>(o->getTemplate()->friend_getBuildCost());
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

/// the slot a skirmish or network player plays ("player<n>": the game's slot n; -1 none)
Int slotOf(const Player *p)
{
	const AsciiString name = TheNameKeyGenerator->keyToName(p->getPlayerNameKey());
	if (name.getLength() <= 6 || strncmp(name.str(), "player", 6) != 0)
		return -1;
	for (const char *c = name.str() + 6; *c; ++c)
		if (*c < '0' || *c > '9')
			return -1;
	return atoi(name.str() + 6);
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
Bool nearestValid(const LocomotorSet &set, const Coord3D &pos, Real maxRadius, Coord3D &out)
{
	Pathfinder *pf = TheAI ? TheAI->pathfinder() : nullptr;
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
Bool RA3AIPlayer::wantedFor( const Player *p )
{
	const Int slot = p ? slotOf(p) : -1;
	const GameSlot *gs = TheGameInfo && slot >= 0 && slot < MAX_SLOTS ? TheGameInfo->getConstSlot(slot) : nullptr;
	return gs && gs->isAI() && gs->getRA3AILevel() >= 0 && gs->getRA3AILevel() < RA3AI::DIFFICULTY_COUNT;
}

//-------------------------------------------------------------------------------------------------
RA3AIPlayer::RA3AIPlayer( Player *p ) :
	AIPlayer(p),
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
	// (R8.8) the ones there are (RA3AI::noticePower tells them of the powers used)
	livePlayers().push_back(this);
}

//-------------------------------------------------------------------------------------------------
RA3AIPlayer::~RA3AIPlayer()
{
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
void RA3AIPlayer::newMap()
{
	// (what it plays by is read from its slot at its first update: the game's objects are there then)
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::onUnitProduced( Object *factory, Object *unit )
{
}

//-------------------------------------------------------------------------------------------------
void RA3AIPlayer::onStructureProduced( Object *factory, Object *structure )
{
}

//-------------------------------------------------------------------------------------------------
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
	ra3EnemyTable(FALSE);	// OpenCNC (rules 4, E259 12-14, AI_PAIR_ORDER: 8BD910 from 8C9F80, each update) its target players' table kept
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
		m_nextStates = nextTick(TheGameLogic->getFrame(), STATE_FRAMES);
	}
	// (R8.3) the base: what to build, where it goes; (R8.4) the units
	{
		ProfilePart pp(Profile::BUILDING);
		updateBuilding();
	}
	{
		ProfilePart pp(Profile::UNITS);
		updateUnits();
	}
	// (R8.5) the strategy: operations, teams, tactics
	if (m_openingDone || TheGameLogic->getFrame() >= m_startFrame + 60 * LOGICFRAMES_PER_SECOND)
	{
		{
			ProfilePart pp(Profile::STRATEGY);
			updateStrategy();
		}
		{
			// (R8.6) the micromanagers: retreat, the hurt, the abilities
			ProfilePart pp(Profile::MICRO);
			updateMicro();
		}
		// (R8.8) the protocols, the player's powers, the red alert; the emergencies
		ProfilePart pp(Profile::POWERS);
		updatePowers();
		updateEmergencies();
	}
	if ((TheGameLogic->getFrame() + m_player->getPlayerIndex()) % PLACE_FRAMES == 0)
	{
		ProfilePart pp(Profile::PLACEMENT);
		updatePlacement();
	}
	report();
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
	m_level = gs && gs->isAI() ? gs->getRA3AILevel() : -1;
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
	m_account[RA3AI::ACCOUNT_SLUSH_FUND] = static_cast<Real>(m_player->getMoney()->countMoney());
	chooseOpening();
	ra3EnemyTable(TRUE);	// OpenCNC (rules 4, E259 12-14, AI_PAIR_ORDER: 8C9F10 makes it at once) its target players' table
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
		const AsciiString wanted = gs ? gs->getRA3AIPersonality() : AsciiString::TheEmptyString;
		if (!wanted.isEmpty())
			asset = RA3AI::find("AIPersonalityDefinition", wanted.str()).asset();
		if (asset)
			asset = RA3AI::personalityForSide(asset, side.str());
		else
		{
			// one of the side's, at random (the logic's random numbers: the same on every machine)
			const std::vector<const Sage::Asset *> mine = RA3AI::skirmishPersonalities(side.str());
			if (!mine.empty())
				asset = mine[GameLogicRandomValue(0, static_cast<Int>(mine.size()) - 1)];
		}
		if (asset)
			m_personalityName = asset->instanceName();
	}
	else
		asset = RA3AI::find("AIPersonalityDefinition", m_personalityName.str()).asset();
	m_personality = RA3AI::personality(asset, m_level);
	if (!m_personality)
	{
		say("%s (%s): no personality for it", TheNameKeyGenerator->keyToName(m_player->getPlayerNameKey()).str(),
		    side.str());
		return;
	}
	m_player->setRA3IncomeMultiplier(m_personality->resourceMultiplier);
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
		if (shares > 0.0f)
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
void RA3AIPlayer::updateStates()
{
	PerfStats::count(PerfStats::CNT_AI_STATES);	// (e12_ai) -perfReport (reads only)
	look();
	const RA3AI::Personality &p = *m_personality;
	// the budget: the best scoring one
	Int best = -1;
	Real bestScore = 0.0f;
	for (size_t i = 0; i < p.budgetStates.size(); ++i)
	{
		const Real s = score(p.budgetStates[i]->heuristics);
		if (s > bestScore)
		{
			best = static_cast<Int>(i);
			bestScore = s;
		}
	}
	m_budget = best;
	// build and strategic states: every one that scores
	for (size_t i = 0; i < p.buildStates.size(); ++i)
		m_buildOn[i] = score(p.buildStates[i]->heuristics) > 0.0f;
	for (size_t i = 0; i < p.strategicStates.size(); ++i)
		m_strategicOn[i] = score(p.strategicStates[i]->heuristics) > 0.0f;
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
/** OpenCNC (rules 4, e12_ai; the coordinator 11-14) STAND-IN: the AIs' periodic parts staggered by their player's index, as
	updatePlacement's (frame + index) % PLACE_FRAMES: the states (every STATE_FRAMES), the strategy, the unit builder and
	the build manager (each every second). The AIs all start in one frame, so each of them did each of those in the same
	frame as the others, and where they met (every 105 frames) the players' update of the 12-player game took 15-19 ms
	(e12_ai: the strategy 7-11 ms, the states 3.3 ms; the path requests the strategy's orders make came to the pathfinding
	in one batch too). These cadences are our own (R8); how the original schedules its AI players is not known (a round
	32 question). The first look as before; then the first frame after now with (frame + index) % every == 0. Rules 4
	only (Red Alert 3's data, with the physics or the state machine; rules 3 as before); GGC_RA3_AI_STAGGER_OLD=1: now +
	every, all in the same frame, as before */
UnsignedInt RA3AIPlayer::nextTick( UnsignedInt now, UnsignedInt every ) const
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_AI_STAGGER_OLD");
	const Bool old = v != nullptr && v[0] == '1';
	const Bool rules4 = OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS) || OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_STATE_MACHINE);
	if (old || !rules4 || every <= 1)
		return now + every;
	const UnsignedInt f = now + 1;
	const UnsignedInt r = (f + static_cast<UnsignedInt>(m_player->getPlayerIndex())) % every;
	return r == 0 ? f : f + (every - r);
}

//-------------------------------------------------------------------------------------------------
Bool RA3AIPlayer::pathExists( const ThingTemplate *tester, Bool water )
{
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
	const LocomotorTemplateVector *locos = ai ? ai->findLocomotorTemplateVector(LOCOMOTORSET_NORMAL) : nullptr;
	Pathfinder *pf = TheAI ? TheAI->pathfinder() : nullptr;
	if (locos && pf && !m_structures.empty())
	{
		LocomotorSet set;
		for (const LocomotorTemplate *lt : *locos)
			set.addLocomotor(lt);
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
				// (GZ5 A, rules 4) on Red Alert 3's zones: Pathfinder::ra3AIReach (GGC_RA3_AI_REACH_OLD=1: Generals' zones)
				if (nearestValid(set, *s.obj->getPosition(), 1500.0f, to))
				{
					if (Pathfinder::ra3AIReachNew())
						exists = pf->ra3AIReach(set, from, to);
					else
					{
						Pathfinder::GZTag gzTag(Pathfinder::GZT_RA3AIPLAYER);	// (GZ5 gzreads)
						exists = pf->clientSafeQuickDoesPathExist(set, &from, &to);
					}
				}
			}
		}
	}
	return exists;
}

//-------------------------------------------------------------------------------------------------
Real RA3AIPlayer::value( const RA3AI::Heuristic &h )
{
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
			return 0.0f;	// (no scripts set flags for the skirmish AI)
		case RA3AI::H_BEACON_EXISTS:
			return d.boolean("Exists", TRUE) ? 0.0f : 1.0f;	// (no beacons: no allied player asks it for anything)
		case RA3AI::H_STRATEGIC_DIRECTIVE:
			return d.boolean("On", TRUE) ? 0.0f : 1.0f;		// (no directives)
		case RA3AI::H_RED_ALERT:
			return m_player->isRA3RedAlert() == d.boolean("On", TRUE) ? 1.0f : 0.0f;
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
*/
void RA3AIPlayer::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = (XferVersion)((xfer->getXferMode() == XFER_LOAD || Pathfinder::ra3Rules4Game()) ? 8 : 7);	// (E259 12-14: 8)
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
			m_player->setRA3IncomeMultiplier(m_personality->resourceMultiplier);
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
