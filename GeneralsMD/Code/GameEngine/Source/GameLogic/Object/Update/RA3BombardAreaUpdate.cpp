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

#include "GameLogic/Module/RA3BombardAreaUpdate.h"
#include "GameLogic/Module/RA3StoreTemplateIDBehavior.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include <cmath>
#include <cstdio>	// OpenCNC (rules 4, E203 12-07, 8c BOMBARD_DRAW) its [drawenter] log
#include <set>
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/GlobalData.h"	// OpenCNC (rules 4, E146 12-04) the curve's switch
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3ShapeTest.h"	// OpenCNC (rules 4, E212 12-08, 9-5) the chooser's SPHERE
#include "Common/StateMachine.h"	// OpenCNC (rules 4, E224 12-11, L1 SQUEEZE_KILL) the victim's machine reset when it is let go
#include "Common/ThingFactory.h"	// (E224) the arm objects
#include "GameLogic/Locomotor.h"	// (E224) the pull's speed factor
#include <algorithm>	// (E224) the waiting list's sort
#include "Common/Player.h"	// OpenCNC (rules 4, E241 12-13, BOMBARD_PLAYER_STORE) the player's store
#include "Common/RA3Player.h"
#include "Common/GameState.h"	// OpenCNC (rules 4, E257 12-14, STORE_CONSUME) no store taken while a save is loaded
#include "GameLogic/Module/RA3AttachUpdate.h"

namespace
{
void parseFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

Real groundUnder(const Coord3D &p)
{
	return TheTerrainLogic->getGroundHeight(p.x, p.y);
}

Bool hasHeld(const std::vector<ObjectID> &v, ObjectID id)
{
	for (ObjectID h : v)
		if (h == id)
			return TRUE;
	return FALSE;
}

/// OpenCNC (rules 4, E236 12-12, the third cycle's L5 9-4 HEIGHT_DIE_AFTER_STEP: t50e G / BB = R50T-8 / R50T-9, E3) rules 4 and
/// GGC_RA3_HEIGHT_DIE_AFTER_STEP_OLD not 1 (asked only under HEIGHT_DIE's descent)
Bool ra3HdAfterStepOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_AFTER_STEP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E236 12-12, L5 9-4 HEIGHT_DIE_TOP: R50-20 (1) = R50D-45, 985C70 E1) rules 4 and GGC_RA3_HEIGHT_DIE_TOP_OLD not 1 (asked
/// only under HEIGHT_DIE)
Bool ra3HdTopOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_TOP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E236 12-12, L5 9-4 HEIGHT_DIE_CIRCLE: R50-20 (1) = R50D-45, E2) rules 4 and GGC_RA3_HEIGHT_DIE_CIRCLE_OLD not 1 (asked
/// only under HEIGHT_DIE)
Bool ra3HdCircleOn()
{
	if (!TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_HEIGHT_DIE_CIRCLE_OLD");
	return !(old != nullptr && old[0] == '1');
}
} // namespace

// ================================================================================================
// RA3BombardAreaUpdate
// ================================================================================================

//-------------------------------------------------------------------------------------------------
void RA3BombardAreaUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Weapon", INI::parseAsciiString, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_weaponName) },
		{ "MaxShots", INI::parseInt, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_maxShots) },
		{ "DelayMin", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_delayMin) },
		{ "DelayMax", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_delayMax) },
		{ "SpreadMin", INI::parseReal, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_spreadMin) },
		{ "SpreadMax", INI::parseReal, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_spreadMax) },
		{ "RA3DelayFramesMin", INI::parseInt, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_ra3DelayLo) },	// OpenCNC (E203 12-07, 8c BOMBARD_DRAW)
		{ "RA3DelayFramesMax", INI::parseInt, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_ra3DelayHi) },
		{ "RA3UsePlayerStore", INI::parseBool, nullptr, offsetof(RA3BombardAreaUpdateModuleData, m_ra3UsePlayerStore) },	// OpenCNC (E241 12-13)
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3BombardAreaUpdate::RA3BombardAreaUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData ),
	m_shots(0), m_nextFrame(0)
{
	// OpenCNC (rules 4, E228 12-11, the third cycle's L3 BOMBARD_OFFSETS: R49-25 (5), r49_result_C 2 (5); 76FAF0 76FB73 / 76FBA4, E1 + E2)
	// before its first wait, MaxShots offsets: x then y, each one logic draw in [-trunc(SpreadMax), trunc(SpreadMax)] (600A80: lo >= hi
	// gives lo, no draw: the Orbital Refuse's 0..0 draws none). The original's quirks kept: SpreadMin (RadiusSpreadRange Low) not used;
	// a square, its corners sqrt(2) x SpreadMax away. GGC_RA3_BOMBARD_OFFSETS_OLD=1: none (each shot draws its own, as before)
	if (ra3BombardOffsetsOn())
	{
		for (Int k = 0; k < getRA3BombardAreaUpdateModuleData()->m_maxShots; ++k)
			m_ra3Offsets.push_back(ra3DrawOffset());
		if (getenv("GGC_RA3_DRAW_ENTER_LOG") != nullptr && getenv("GGC_RA3_DRAW_ENTER_LOG")[0] == '1')
			for (size_t k = 0; k < m_ra3Offsets.size(); ++k)
				fprintf(stderr, "[drawenter] f%u %u %s: bombard offset %u: %d %d\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
					getObject()->getTemplate()->getName().str(), (unsigned)k, (int)m_ra3Offsets[k].x, (int)m_ra3Offsets[k].y);
	}
	// (76FAF0: 76FBF7, 76FC0D, E1 + E2) then the first wait, one draw, in the original's frames; it wakes when that is over.
	// GGC_RA3_BOMBARD_DRAW_OLD=1 (or no RA3DelayFramesMin): as before
	if (ra3BombardDrawOn() && getRA3BombardAreaUpdateModuleData()->m_ra3DelayLo >= 0)
		m_nextFrame = TheGameLogic->getFrame() + ra3NextDelay();
	else
	m_nextFrame = TheGameLogic->getFrame() + nextDelay();
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3BombardAreaUpdate::~RA3BombardAreaUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3BombardAreaUpdate::nextDelay() const
{
	const RA3BombardAreaUpdateModuleData *d = getRA3BombardAreaUpdateModuleData();
	if (d->m_delayMax <= d->m_delayMin)
		return d->m_delayMin;
	return (UnsignedInt)GameLogicRandomValue((Int)d->m_delayMin, (Int)d->m_delayMax);
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E203 12-07, 8c BOMBARD_DRAW: R48C-23 / MCB1-4; 722A60 -> 6F0C80 -> 600A80, E1 + E2) see RA3PlayerPowers.h */
//-------------------------------------------------------------------------------------------------
Bool RA3BombardAreaUpdate::ra3BombardDrawOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_BOMBARD_DRAW_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/** OpenCNC (rules 4, E228 12-11, the third cycle's L3 BOMBARD_OFFSETS: R49-25 (5); 76FAF0 / 7AA030, E1 + E2) see RA3PlayerPowers.h */
Bool RA3BombardAreaUpdate::ra3BombardOffsetsOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_BOMBARD_OFFSETS_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/** OpenCNC (rules 4, E241 12-13, the third cycle's group 2 no. 15 BOMBARD_PLAYER_STORE: R50-39 = R50B-28 .. R50B-30; 759260 the writer,
	722A60 the reader, E2) GGC_RA3_BOMBARD_PLAYER_STORE_OLD: the players' stores (Player::ra3StorePush): what the magnetic satellite lifts
	to DeathHeight is pushed, a BombardArea with RA3UsePlayerStore fires only while its player's store has any. =1: the HEAD's (no store
	written, UsePlayerStore not read) */
static Bool ra3PlayerStoreOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_BOMBARD_PLAYER_STORE_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (E241, BOMBARD_PLAYER_STORE: 6E48D0 / 6F7450, E2) the player whose store an object's module uses: its player (+0x418) when his spell
/// book object (845C50) is there and its template has a StoreTemplateIDBehavior (ThingTemplate::hasRA3StoreTemplateID, the importer's
/// RA3StoreTemplateID: Red Alert 3's PlayerSpellBook); else none (the original: no such interface)
static Player *ra3StoreOwner(const Object *obj)
{
	Player *p = obj->getControllingPlayer();
	const Object *book = p != nullptr && RA3Player::of(p)->getRA3SpellBook() != INVALID_ID ? TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook()) : nullptr;
	return book != nullptr && RA3StoreTemplateIDBehavior::of(book) != nullptr ? p : nullptr;
}

/// (E241, BOMBARD_PLAYER_STORE: 759260, E2) the sucked object's template into the store of the satellite's player, before it dies there;
/// a player without a store: nothing
static void ra3StoreSucked(const Object *satellite, const Object *victim)
{
	Player *p = ra3PlayerStoreOn() ? ra3StoreOwner(satellite) : nullptr;
	if (p == nullptr)
		return;
	RA3Player::of(p)->ra3StorePush(victim->getTemplate()->getName());
	if (getenv("GGC_RA3_DRAW_ENTER_LOG") != nullptr && getenv("GGC_RA3_DRAW_ENTER_LOG")[0] == '1')
		fprintf(stderr, "[drawenter] f%u %u %s: store of player %d takes %s (%u now)\n", TheGameLogic->getFrame(), (unsigned)satellite->getID(),
			satellite->getTemplate()->getName().str(), (int)p->getPlayerIndex(), victim->getTemplate()->getName().str(), RA3Player::of(p)->ra3StoreCount());
}

/// OpenCNC (rules 4, E257 12-14, the fourth cycle's no. 7 SUCK_DESTROY: R51-83 = R51E-70, 759260 75931F..75934A call 4EE150, E2 + E1;
/// DEFERRED E241-D5) a Red Alert 3 game of rules 4 with GGC_RA3_SUCK_DESTROY_OLD not 1: what the magnetic satellite lifts to DeathHeight is
/// destroyed (ra3SuckDone), not killed. =1: kill(), as before
static Bool ra3SuckDestroyOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SUCK_DESTROY_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (E257, SUCK_DESTROY) 759260 after the store's push (ra3StoreSucked): each object of its +0x4B8 list destroyed (4EE150), then the object
/// itself (4EE150), never 79EA50: no damage, no death (its die modules: no husk, no death FX / OCL / weapon, no EVA; no score, no
/// experience to anyone), only its modules' deletion (our destroyObject: a container's riders go with it, OpenContain::onDelete; E274 12-18,
/// R52-20, 767AD0 across 9 container vtables, E2: riders ejected and destroyed via 4EE150 in the same frame, and +0x4B8 confirmed as the
/// single-level attached list -- E257-D3 promoted final). =1: o->kill(), as before
static void ra3SuckDone(Object *o)
{
	if (!ra3SuckDestroyOn())
	{
		o->kill();
		return;
	}
	std::vector<Object *> attached;
	for (Object *a = TheGameLogic->getFirstObject(); a != nullptr; a = a->getNextObject())
		if (const RA3AttachUpdate *at = RA3AttachUpdate::of(a))
			if (a != o && at->getParentID() == o->getID())
				attached.push_back(a);
	if (getenv("GGC_RA3_DRAW_ENTER_LOG") != nullptr && getenv("GGC_RA3_DRAW_ENTER_LOG")[0] == '1')
		fprintf(stderr, "[drawenter] f%u %u %s: lifted to its death height: destroyed (759260), %u attached with it\n", TheGameLogic->getFrame(),
			(unsigned)o->getID(), o->getTemplate()->getName().str(), (unsigned)attached.size());
	for (Object *a : attached)
		TheGameLogic->destroyObject(a);
	TheGameLogic->destroyObject(o);
}

/// (E228, BOMBARD_OFFSETS) 76FB73 / 76FBA4 -> 600A80(-trunc(High), trunc(High)): x first, then y; lo >= hi: lo, no draw
ICoord2D RA3BombardAreaUpdate::ra3DrawOffset() const
{
	const Int hi = (Int)getRA3BombardAreaUpdateModuleData()->m_spreadMax, lo = -hi;
	ICoord2D o;
	o.x = hi <= lo ? lo : GameLogicRandomValue(lo, hi);
	o.y = hi <= lo ? lo : GameLogicRandomValue(lo, hi);
	return o;
}

UnsignedInt RA3BombardAreaUpdate::ra3NextDelay() const
{
	const RA3BombardAreaUpdateModuleData *d = getRA3BombardAreaUpdateModuleData();
	const Int r = d->m_ra3DelayHi <= d->m_ra3DelayLo ? d->m_ra3DelayLo : GameLogicRandomValue(d->m_ra3DelayLo, d->m_ra3DelayHi);
	const Int step = LOGICFRAMES_PER_SECOND >= 30 ? LOGICFRAMES_PER_SECOND / 15 : 1;
	if (getenv("GGC_RA3_DRAW_ENTER_LOG") != nullptr && getenv("GGC_RA3_DRAW_ENTER_LOG")[0] == '1')
		fprintf(stderr, "[drawenter] f%u %u %s: bombard wait %d (of %d..%d)\n", TheGameLogic->getFrame(), (unsigned)getObject()->getID(),
			getObject()->getTemplate()->getName().str(), (int)r, (int)d->m_ra3DelayLo, (int)d->m_ra3DelayHi);
	return r > 0 ? (UnsignedInt)(r * step) : 0;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3BombardAreaUpdate::update()
{
	const RA3BombardAreaUpdateModuleData *d = getRA3BombardAreaUpdateModuleData();
	Object *obj = getObject();
	// (722A60, E1) only its shots are counted: while a dead one is still there it goes on. GGC_RA3_BOMBARD_DEAD_OLD=1: a dead one stops, as before
	const char *deadOld = GGC_LOGIC_ENV("GGC_RA3_BOMBARD_DEAD_OLD");
	const Bool deadStops = !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (deadOld != nullptr && deadOld[0] == '1');
	if ((deadStops && obj->isEffectivelyDead()) || m_shots >= d->m_maxShots)
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_nextFrame)
		return UPDATE_SLEEP(m_nextFrame - now);
	// OpenCNC (rules 4, E241 12-13, group 2 no. 15 BOMBARD_PLAYER_STORE: R50-39; 722A7B-722AB1, E2) UsePlayerStore: before each shot its
	// player's store is looked at (peeked, nothing taken); empty: asleep for good (0x3FFFFFFF), no shot, no draw; a player without a store
	// (no spell book with a StoreTemplateIDBehavior: 722A81's 0) fires as before. GGC_RA3_BOMBARD_PLAYER_STORE_OLD=1: not read
	if (d->m_ra3UsePlayerStore && ra3PlayerStoreOn())
		if (const Player *p = ra3StoreOwner(obj))
			if (RA3Player::of(p)->ra3StoreCount() == 0)
			{
				if (getenv("GGC_RA3_DRAW_ENTER_LOG") != nullptr && getenv("GGC_RA3_DRAW_ENTER_LOG")[0] == '1')
					fprintf(stderr, "[drawenter] f%u %u %s: bombard shot %d: player %d's store empty, asleep\n", now, (unsigned)obj->getID(),
						obj->getTemplate()->getName().str(), (int)m_shots, (int)p->getPlayerIndex());
				return UPDATE_SLEEP_FOREVER;
			}
	const WeaponTemplate *w = TheWeaponStore ? TheWeaponStore->findWeaponTemplate(d->m_weaponName) : nullptr;
	// OpenCNC (rules 4, E228 12-11, L3 BOMBARD_OFFSETS: 7AA030, E2) the shot at its position plus the offset of this shot drawn as it was
	// made (the table used up -- a save of version 1 -- two draws now, as 7AA030), its own z, nothing drawn. GGC_RA3_BOMBARD_OFFSETS_OLD=1:
	// below, as before
	if (w && ra3BombardOffsetsOn())
	{
		const ICoord2D off = m_shots < (Int)m_ra3Offsets.size() ? m_ra3Offsets[m_shots] : ra3DrawOffset();
		Coord3D at = *obj->getPosition();
		at.x += (Real)off.x;
		at.y += (Real)off.y;
		if (getenv("GGC_RA3_DRAW_ENTER_LOG") != nullptr && getenv("GGC_RA3_DRAW_ENTER_LOG")[0] == '1')
			fprintf(stderr, "[drawenter] f%u %u %s: bombard shot %d at %.2f %.2f %.2f (offset %d %d)\n", now, (unsigned)obj->getID(),
				obj->getTemplate()->getName().str(), (int)m_shots, at.x, at.y, at.z, (int)off.x, (int)off.y);
		TheWeaponStore->createAndFireTempWeapon(w, obj, &at);
	}
	else
	if (w)
	{
		const Real angle = GameLogicRandomValueReal(0.0f, 2.0f * PI);
		const Real dist = d->m_spreadMax > d->m_spreadMin ? GameLogicRandomValueReal(d->m_spreadMin, d->m_spreadMax) : d->m_spreadMin;
		Coord3D at = *obj->getPosition();
		at.x += DETMATH_cosf(angle) * dist;
		at.y += DETMATH_sinf(angle) * dist;
		at.z = groundUnder(at);
		TheWeaponStore->createAndFireTempWeapon(w, obj, &at);
	}
	++m_shots;
	// OpenCNC (rules 4, E203 12-07, 8c BOMBARD_DRAW: R48C-23 / MCB1-4, 722A60 -> 6F0C80 -> 600A80, E1 + E2) the next shot: one logic draw
	// in [trunc(15 x Low), trunc(15 x High)] (lo >= hi: lo, no draw); 0: the next frame. GGC_RA3_BOMBARD_DRAW_OLD=1 (or no
	// RA3DelayFramesMin): two draws, the second's, in ceil'd milliseconds, as before. (UsePlayerStore implemented above under E241.)
	if (ra3BombardDrawOn() && d->m_ra3DelayLo >= 0)
	{
		const UnsignedInt ra3Wait = ra3NextDelay();
		m_nextFrame = now + (ra3Wait ? ra3Wait : 1);
	}
	else
	m_nextFrame = now + (nextDelay() ? nextDelay() : 1);
	return m_shots >= d->m_maxShots ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP(m_nextFrame - now);
}

//-------------------------------------------------------------------------------------------------
void RA3BombardAreaUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3BombardAreaUpdate::xfer( Xfer *xfer )
{
	// OpenCNC (rules 4, E228 12-11, L3 BOMBARD_OFFSETS) 2: the offsets drawn as it was made (below)
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferInt( &m_shots );
	xfer->xferUnsignedInt( &m_nextFrame );
	// OpenCNC (rules 4, E228 12-11, L3 BOMBARD_OFFSETS) version 2: the offsets drawn as it was made (empty under =1 and rules 3)
	if (version >= 2)
	{
		UnsignedShort n = (UnsignedShort)m_ra3Offsets.size();
		xfer->xferUnsignedShort( &n );
		if (xfer->getXferMode() == XFER_LOAD)
			m_ra3Offsets.resize(n);
		for (ICoord2D &o : m_ra3Offsets)
		{
			xfer->xferInt( &o.x );
			xfer->xferInt( &o.y );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3BombardAreaUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

