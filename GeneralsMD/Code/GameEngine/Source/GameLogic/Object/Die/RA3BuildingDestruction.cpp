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

#include "GameLogic/Module/RA3BuildingDestruction.h"
#include "GameLogic/Module/RA3BuildingBehavior.h"
#include <algorithm>
#include "GameLogic/Module/RA3StructureSellUpdate.h"
#include "GameClient/InGameUI.h"
#include "Common/LogicSwitch.h"
#include "Common/AudioEventRTS.h"
#include "Common/BuildAssistant.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3OriginalReplay.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/SageEnums.h"	// (rules 4, E134: KindOf ACTIVATE_AFTER_UNPACK in the current game's table)
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameClient/RA3VisualSettings6.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/QueueProductionExitUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/Module/SpawnBehavior.h"	// (the miner package 2, MR-12 / MR-12b: ra3WakeOnUnpack)
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include <cmath>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include "WWMath/DetMath.h"	// CustomSageEngine (M1): the logic's transcendental functions
#include "GameClient/RA3DrawableExtension.h"

// --- RA3BuildingDestruction ----------------------------------------------------------------------

void RA3BuildingDestructionModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3DieModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Item", RA3BuildingDestructionModuleData::parseItem, nullptr, offsetof(RA3BuildingDestructionModuleData, m_items) },
		{ "RA3Debris", RA3BuildingDestructionModuleData::parseDebris, nullptr, offsetof(RA3BuildingDestructionModuleData, m_debris) },
		{ "RA3DebrisPerSecond", INI::parseReal, nullptr, offsetof(RA3BuildingDestructionModuleData, m_debrisPerSecond) },
		{ "RA3DebrisDraw", INI::parseInt, nullptr, offsetof(RA3BuildingDestructionModuleData, m_debrisDraw) },	// (rules 4, E154 12-05, A2)
		{ "RA3FillerMesh", INI::parseAsciiString, nullptr, offsetof(RA3BuildingDestructionModuleData, m_fillerMesh) },	// (Phase 6, 703200 / 6E1C40)
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

/// Item = <bone prefix> <FXList>
void RA3BuildingDestructionModuleData::parseItem(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<Item> *items = static_cast<std::vector<Item> *>(store);
	Item item;
	item.bonePrefix = ini->getNextToken();
	if (const char *fx = ini->getNextTokenOrNull())
		item.fx = TheSageFXListStore ? TheSageFXListStore->findFXList(fx) : nullptr;
	items->push_back(item);
}

/// (rules 4, E48 11-27, M-31) RA3Debris = <bone prefix> <the debris object, None: none> [<fling velocity>]
void RA3BuildingDestructionModuleData::parseDebris(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<Debris> *all = static_cast<std::vector<Debris> *>(store);
	Debris d;
	d.bonePrefix = ini->getNextToken();
	if (const char *o = ini->getNextTokenOrNull())
	{
		d.object = o;
		if (d.object.compareNoCase("None") == 0)
			d.object.clear();
	}
	if (const char *f = ini->getNextTokenOrNull())
		d.fling = (Real)atof(f);
	all->push_back(d);
}

// CustomSageEngine (rules 4, E48 11-27, M-31 = base package 2b; claude_docs/base2b_1127.md; R39-01 / R39-02 (r39_result_A.md), E1 +
// t39b / t22g-2 E3) the original's BuildingDestructionBehavior is a damage module too (6E1BA0; C20ED0: 74B900 onDamage,
// 7C3860 onHealing): the building is cut into pieces, one at each bone <BonePrefix>01, 02 ... of each Item (at most 28 an
// Item), set up as it is made (703200), each with its initial health / (pieces + 1); damage goes to the nearest piece with
// health left (from the hit point), the rest of it to the next; a piece emptied breaks and makes its Item's CreationObject
// at its bone (a neutral logic object: an ObjectID), unless the building made one fewer than trunc(15 /
// MaxDebrisCloudsPerSecond) frames ago (7: the piece breaks, no debris, none made later); healing fills the pieces in
// their order and kills the debris of a piece full again, in the same call. CSE_RA3_BUILDING_DEBRIS_OLD=1 (or not rules
// 4): none of it, as before (the pieces are still set up: data only)
static Bool debrisNew()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_BUILDING_DEBRIS_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v && v[0] == '1');
}
/// CustomSageEngine (rules 4, E154 12-05, the package 10 A2: DRW-9; 703200 / 6E1E20, E1; claude_docs/pkg10_1205.md) the pieces' bones from the
/// draw module the AssociatedModule names (RA3DebrisDraw; none: the first) in its default states (all-zero conditions), in the logic's
/// pose; CSE_RA3_DEBRIS_BONES_OLD=1 (or not rules 4): the Drawable's first module with them in its state now, as before
static Bool debrisBonesNew()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DEBRIS_BONES_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v && v[0] == '1');
}
/// (71BFD0, E1) an Item's FX where and when one of its pieces breaks, none as the building dies: the original's module is no die module (6E1BA0:
/// it hears of damage and healing). CSE_RA3_PIECE_FX_OLD=1 (and Command & Conquer 3, Kane's Wrath): every Item's at all its bones as it dies
static Bool pieceFxOn()
{
	static const Bool s_old = getenv("CSE_RA3_PIECE_FX_OLD") != nullptr && getenv("CSE_RA3_PIECE_FX_OLD")[0] == '1';
	return !s_old && debrisNew() && !Sage::tiberiumGame();
}
/// CSE_RA3_DESTRUCTION=1: the pieces set up ([ra3pieces]), broken, healed and their debris ([ra3destruction])
static Bool logDestruction()
{
	const char *v = getenv("CSE_RA3_DESTRUCTION");
	return v && v[0] == '1';
}

/// the hit point of the damage a DamageEffect deals now (HitScope), and for which DamageInfo
static const DamageInfo *s_hitInfo = nullptr;
static Coord3D s_hitAt;

RA3BuildingDestruction::HitScope::HitScope( const DamageInfo *info, const Coord3D &at ) : m_prevInfo(s_hitInfo), m_prevAt(s_hitAt)
{
	s_hitInfo = info;
	s_hitAt = at;
}

RA3BuildingDestruction::HitScope::~HitScope()
{
	s_hitInfo = m_prevInfo;
	s_hitAt = m_prevAt;
}

Bool RA3BuildingDestruction::HitScope::hitPointFor( const DamageInfo *info, Coord3D &out )
{
	if (info != nullptr && info == s_hitInfo)
	{
		out = s_hitAt;
		return TRUE;
	}
	return FALSE;
}

/// the object a weapon centred on its shooter was fired at (AimScope), that weapon and shooter
static const WeaponTemplate *s_aimWeapon = nullptr;
static ObjectID s_aimSource = INVALID_ID;
static ObjectID s_aimed = INVALID_ID;

RA3BuildingDestruction::AimScope::AimScope( const WeaponTemplate *weapon, ObjectID source, ObjectID aimed ) :
	m_prevWeapon(s_aimWeapon), m_prevSource(s_aimSource), m_prevAimed(s_aimed)
{
	s_aimWeapon = weapon;
	s_aimSource = source;
	s_aimed = aimed;
}

RA3BuildingDestruction::AimScope::~AimScope()
{
	s_aimWeapon = m_prevWeapon;
	s_aimSource = m_prevSource;
	s_aimed = m_prevAimed;
}

ObjectID RA3BuildingDestruction::AimScope::aimedFor( const WeaponTemplate *weapon, ObjectID source )
{
	return weapon != nullptr && weapon == s_aimWeapon && source == s_aimSource ? s_aimed : INVALID_ID;
}

RA3BuildingDestruction::RA3BuildingDestruction( Thing *thing, const ModuleData *moduleData ) : RA3DieModule( thing, moduleData )
{
	m_pieceHealth = 0.0f;
	m_nextDebrisFrame = 0;
}

RA3BuildingDestruction::~RA3BuildingDestruction()
{
}

void RA3BuildingDestruction::onDie( const DamageInfo *damageInfo )
{
	if (pieceFxOn() || !isDieApplicable(damageInfo))
		return;
	const Object *obj = getObject();
	const Drawable *draw = obj->getDrawable();
	if (!draw)
		return;
	enum { MAX_BONES = 32 };
	for (const RA3BuildingDestructionModuleData::Item &item : getRA3BuildingDestructionModuleData()->m_items)
	{
		if (!item.fx || item.bonePrefix.isEmpty())
			continue;
		Coord3D bones[MAX_BONES];
		const Int n = draw->getPristineBonePositions(item.bonePrefix.str(), 1, bones, nullptr, MAX_BONES);
		if (getenv("CSE_RA3_DESTRUCTION"))
			fprintf(stderr, "[ra3destruction] %s: %d bones %s\n", obj->getTemplate()->getName().str(), (int)n, item.bonePrefix.str());
		const Matrix3D *mtx = obj->getTransformMatrix();
		for (Int i = 0; i < n; ++i)
		{
			Vector3 local(bones[i].x, bones[i].y, bones[i].z), world;
			Matrix3D::Transform_Vector(*mtx, local, &world);
			Coord3D at;
			at.x = world.X;
			at.y = world.Y;
			at.z = world.Z;
			SageFXList::doFXPos(item.fx, &at);
		}
	}
}

/** (rules 4, E48, M-31; R39-02 (a), E1: 703200, called by Object_create 4D8420's second module loop (after Object_postCtor;
	* its return 4D84AB), t39b E3: 41 calls, one an object, at its making: the map's at frame 0, the start's construction yard,
	* a building in the frame it is put down; never again) each of the object's RA3BuildingDestruction sets up its pieces */
std::vector<AsciiString> RA3BuildingDestruction::debrisObjectsOf( const ThingTemplate *tt )
{
	std::vector<AsciiString> out;
	if (!tt)
		return out;
	const ModuleInfo &info = tt->getBehaviorModuleInfo();
	for (Int i = 0; i < info.getCount(); ++i)
		if (const RA3BuildingDestructionModuleData *d = dynamic_cast<const RA3BuildingDestructionModuleData *>(info.getNthData(i)))
			for (const RA3BuildingDestructionModuleData::Debris &x : d->m_debris)
				if (x.object.isNotEmpty())
					out.push_back(x.object);
	return out;
}

void RA3BuildingDestruction::setUpPieces( Object *obj )
{
	if (!obj || !TheGlobalData->m_ra3Only)
		return;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (RA3BuildingDestruction *d = dynamic_cast<RA3BuildingDestruction *>(*m))
			d->setUp();
}

/** 703200 (debris34, E1): nothing without a Drawable; each Item's bones <prefix>01, 02 ... (at most 28) of the Drawable's
	* model, a piece each (its place and transform in the object's frame); then each piece's health = the body's initial
	* health (InitialHealth, MaxHealth when it has none: body vt+0x50, R39-02 (b); not the max health an upgrade changes) /
	* (pieces + 1): the pieces hold less than the whole, all broken before it dies. (The bones from the model of the
	* Drawable's state now, our RA3ModelDraw's rest pose: the same without graphics) */
void RA3BuildingDestruction::setUp()
{
	m_pieces.clear();
	m_pieceHealth = 0.0f;
	m_nextDebrisFrame = 0;
	const Object *obj = getObject();
	const Drawable *draw = obj->getDrawable();
	const BodyModuleInterface *body = obj->getBodyModule();
	if (!draw || !body)
		return;
	enum { MAX_BONES = 28 };
	const std::vector<RA3BuildingDestructionModuleData::Debris> &items = getRA3BuildingDestructionModuleData()->m_debris;
	for (Int k = 0; k < (Int)items.size(); ++k)
	{
		if (items[k].bonePrefix.isEmpty())
			continue;
		Coord3D pos[MAX_BONES];
		Matrix3D mtx[MAX_BONES];
		// CustomSageEngine (rules 4, E154 12-05, the package 10 A2: DRW-9) the AssociatedModule's draw module, its default states
		const Int n = debrisBonesNew()
			? RA3DrawableExtension::defaultBonePositions(draw, getRA3BuildingDestructionModuleData()->m_debrisDraw, items[k].bonePrefix.str(), pos, mtx, MAX_BONES)
			: draw->getPristineBonePositions(items[k].bonePrefix.str(), 1, pos, mtx, MAX_BONES);
		for (Int b = 0; b < n; ++b)
		{
			Piece p;
			p.item = k;
			p.bone = b + 1;
			p.local = pos[b];
			p.mtx = mtx[b];
			m_pieces.push_back(p);
		}
	}
	m_pieceHealth = body->getInitialHealth() / (Real)(m_pieces.size() + 1);
	for (Piece &p : m_pieces)
		p.health = m_pieceHealth;
	// CustomSageEngine (Phase 6, CSE_RA3_DRAW_PARITY_P6_OLD: 703200 -> 6E1C40, E1) on initial setup all pieces are intact:
	// reset piece bone visibility to shown and hide FillerMesh on the associated draw module (0-CRC client visual).
	if (!m_pieces.empty() && RA3VisualSettings6::drawParityOn() && RA3DrawableExtension::s_destructionVisual)
	{
		const RA3BuildingDestructionModuleData *md = getRA3BuildingDestructionModuleData();
		Drawable *mutDraw = const_cast<Drawable *>(draw);
		for (const Piece &p : m_pieces)
		{
			char boneBuf[128];
			snprintf(boneBuf, sizeof(boneBuf), "%s%02d", items[p.item].bonePrefix.str(), (int)p.bone);
			RA3DrawableExtension::s_destructionVisual(mutDraw, md->m_debrisDraw, boneBuf, TRUE, TRUE);
		}
		if (md->m_fillerMesh.isNotEmpty())
			RA3DrawableExtension::s_destructionVisual(mutDraw, md->m_debrisDraw, md->m_fillerMesh.str(), FALSE, FALSE);
	}
	if (logDestruction() && !m_pieces.empty())
	{
		fprintf(stderr, "[ra3pieces] f=%u %s id=%u: %d pieces of %.4f (initial health %.1f)\n", TheGameLogic->getFrame(),
		        obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (int)m_pieces.size(), m_pieceHealth, body->getInitialHealth());
		for (size_t i = 0; i < m_pieces.size(); ++i)
			fprintf(stderr, "[ra3pieces]   %d: %s%02d at %.2f %.2f %.2f (%.1f from the centre)\n", (int)i,
			        items[m_pieces[i].item].bonePrefix.str(), m_pieces[i].bone, m_pieces[i].local.x, m_pieces[i].local.y, m_pieces[i].local.z,
			        sqrtf(m_pieces[i].local.x * m_pieces[i].local.x + m_pieces[i].local.y * m_pieces[i].local.y + m_pieces[i].local.z * m_pieces[i].local.z));
		fflush(stderr);
	}
}

/** 74B900 -> 72BAC0 (deb39, E1; base2_plan six (1), E2): the hit point (DamageInfo +0x24: HitScope's, else the world's
	* origin) into the object's frame; the amount = the damage after the armour (+0x8C: m_actualDamageDealt, not clipped to the
	* health); 6E1D00 the nearest piece with health left (the squared distance in 3-D, a nearer one only when strictly
	* nearer: the first of equals, in the Items' order then the pieces'); its health less the amount: above 0, done; else 0,
	* it breaks (71BFD0), and what was left over goes on to the next nearest. Only when the health went down (ActiveBody),
	* before onDie: the debris of a killing blow is made before the rubble (R39-01 (b), E1); not while it is sold */
void RA3BuildingDestruction::onDamage( DamageInfo *damageInfo )
{
	if (!damageInfo || m_pieces.empty() || !debrisNew())
		return;
	const Object *obj = getObject();
	// a sale breaks no piece: it is a death alone, without damage (7BC6E0 -> 7AC220 -> 79ECB0, RA3StructureSellUpdate::begin), and a dead
	// building takes none. The older sale (CSE_RA3_SELL_STEPS_OLD=1, Command & Conquer 3) ends in a blow: not of the pieces
	if (!RA3StructureSellUpdate::diesAtOrder() && obj->testStatus(OBJECT_STATUS_SOLD))
		return;
	Vector3 world(0.0f, 0.0f, 0.0f), local;
	if (damageInfo == s_hitInfo)
		world.Set(s_hitAt.x, s_hitAt.y, s_hitAt.z);
	Matrix3D::Inverse_Transform_Vector(*obj->getTransformMatrix(), world, &local);
	Real amount = damageInfo->out.m_actualDamageDealt;
	for (;;)
	{
		Int best = -1;
		Real bestD2 = 0.0f;
		for (Int i = 0; i < (Int)m_pieces.size(); ++i)
		{
			const Piece &p = m_pieces[i];
			if (!(p.health > 0.0f))
				continue;
			const Real dx = p.local.x - local.X, dy = p.local.y - local.Y, dz = p.local.z - local.Z;
			const Real d2 = dx * dx + dy * dy + dz * dz;
			if (best < 0 || bestD2 > d2)
			{
				best = i;
				bestD2 = d2;
			}
		}
		if (best < 0)
			return;
		Piece &p = m_pieces[best];
		const Real left = p.health - amount;
		p.health = left;
		if (left > 0.0f)
			return;
		p.health = 0.0f;
		if (logDestruction())
			fprintf(stderr, "[ra3destruction] f=%u %s id=%u piece %d/%d broken (hit %.1f %.1f %.1f, here %.1f %.1f %.1f)\n",
			        TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), best, (int)m_pieces.size(),
			        world.X, world.Y, world.Z, local.X, local.Y, local.Z);
		breakPiece(best);
		const Real rest = fabsf(left);
		if (!(rest > 0.0f))
			return;
		amount = rest;
	}
}

/** 71BFD0 (deb39, E1): a piece broken. Before the frame the last debris allowed (now < +0x28): no debris (the piece stays
	* broken, none made later); else 702F90 makes its Item's CreationObject (by its name; none without one) at the piece's
	* bone (the object's transform times the bone's), for no team (R39-02 (c), E1 + E3: the descriptor's team 0, which
	* 7C1C90 makes the neutral player's: ours by his default team), its ObjectID kept in the piece, and the next debris not before now +
	* trunc(1 / MaxDebrisCloudsPerSecond * 15) (fldcw 0xC00: 7 for 2). The Item's FX at the bone first, whatever the rate; a
	* WALL_PIECE's only with its debris. The debris' own pieces (DynamicsDraw) thrown along the bone's x axis, FlingVelocity
	* fast (0: 0.01, so that they still fly apart) */
void RA3BuildingDestruction::playPieceFx( const Piece &piece, const Matrix3D &at ) const
{
	const RA3BuildingDestructionModuleData *d = getRA3BuildingDestructionModuleData();
	const AsciiString &prefix = d->m_debris[piece.item].bonePrefix;
	for (const RA3BuildingDestructionModuleData::Item &item : d->m_items)
		if (item.fx && item.bonePrefix == prefix)
		{
			Coord3D where;
			where.x = at.Get_X_Translation();
			where.y = at.Get_Y_Translation();
			where.z = at.Get_Z_Translation();
			SageFXList::doFXPos(item.fx, &where, &at);
			return;
		}
}

void RA3BuildingDestruction::breakPiece( Int index )
{
	const RA3BuildingDestructionModuleData *d = getRA3BuildingDestructionModuleData();
	Piece &p = m_pieces[index];
	const UnsignedInt now = TheGameLogic->getFrame();
	Object *obj = getObject();
	Matrix3D at;
	Matrix3D::Multiply(*obj->getTransformMatrix(), p.mtx, &at);
	const Bool wall = RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_WALL_PIECE);
	if (pieceFxOn() && !wall)
		playPieceFx(p, at);
	// CustomSageEngine (Phase 6, CSE_RA3_DRAW_PARITY_P6_OLD: 71BFD0 lines 514-515 before rate check, E1):
	// hide the broken piece bone (<BonePrefix><NN>, visibility=0) and show FillerMesh (6E1C40(..., 0), 0-CRC).
	if (RA3VisualSettings6::drawParityOn() && RA3DrawableExtension::s_destructionVisual)
	{
		if (Drawable *draw = obj->getDrawable())
		{
			char boneBuf[128];
			snprintf(boneBuf, sizeof(boneBuf), "%s%02d", d->m_debris[p.item].bonePrefix.str(), (int)p.bone);
			RA3DrawableExtension::s_destructionVisual(draw, d->m_debrisDraw, boneBuf, TRUE, FALSE);
			if (d->m_fillerMesh.isNotEmpty())
				RA3DrawableExtension::s_destructionVisual(draw, d->m_debrisDraw, d->m_fillerMesh.str(), FALSE, TRUE);
		}
	}
	RA3BuildingBehavior::setLightsOut(obj, TRUE);		// (6E1C40 -> 6E1700, E1)
	if (now < m_nextDebrisFrame)
	{
		if (logDestruction())
			fprintf(stderr, "[ra3destruction] f=%u %s id=%u piece %d: no debris (the rate: not before %u)\n", now,
			        obj->getTemplate()->getName().str(), (unsigned)obj->getID(), index, m_nextDebrisFrame);
		return;
	}
	if (pieceFxOn() && wall)
		playPieceFx(p, at);
	const Real rate = d->m_debrisPerSecond;
	m_nextDebrisFrame = now + (rate > 0.0f ? (UnsignedInt)(Int)(1.0 / (double)rate * 15.0) : 0x80000000u);
	const AsciiString &name = d->m_debris[p.item].object;
	const ThingTemplate *tt = name.isEmpty() ? nullptr : TheThingFactory->findTemplate(name, FALSE);
	Player *neutral = ThePlayerList ? ThePlayerList->getNeutralPlayer() : nullptr;
	if (!tt || !neutral)
		return;
	Object *debris = TheThingFactory->newObject(tt, neutral->getDefaultTeam());
	if (!debris)
		return;
	debris->setTransformMatrix(&at);
	p.debris = debris->getID();
	if (RA3DrawableExtension::s_dynamicsFling && debris->getDrawable())
	{
		Vector3 along = at.Get_X_Vector();
		const Real length = along.Length();
		const Real fling = d->m_debris[p.item].fling == 0.0f ? 0.01f : d->m_debris[p.item].fling;
		along *= length > 0.0f ? fling / length : 0.0f;
		Coord3D velocity;
		velocity.x = along.X;
		velocity.y = along.Y;
		velocity.z = along.Z;
		RA3DrawableExtension::s_dynamicsFling(debris->getDrawable(), velocity);
	}
	if (logDestruction())
	{
		fprintf(stderr, "[ra3destruction] f=%u %s id=%u piece %d -> debris %s %u at %.2f %.2f %.2f (next %u)\n", now,
		        obj->getTemplate()->getName().str(), (unsigned)obj->getID(), index, tt->getName().str(), (unsigned)p.debris,
		        debris->getPosition()->x, debris->getPosition()->y, debris->getPosition()->z, m_nextDebrisFrame);
		fflush(stderr);
	}
}

/** 7C3860 -> 7B10B0 (dset39, E1; t39b E3: f4058 an engineer's 2000 in one call, f4164 four pieces in one frame): the
	* amount asked (DamageInfo +0x38: m_amount, not the health it gave); 6D42B0 the first piece (the Items' order, then the
	* pieces') not full: the amount added; full or more: full, 7A0810 (its debris, when it has one still alive, killed:
	* 79EA50's kill; forgotten), and what was over goes on to the next one not full. Only when the health went up
	* (ActiveBody) */
void RA3BuildingDestruction::onHealing( DamageInfo *damageInfo )
{
	if (!damageInfo || m_pieces.empty() || !debrisNew())
		return;
	const Object *obj = getObject();
	Real amount = damageInfo->in.m_amount;
	for (;;)
	{
		Int i = 0;
		while (i < (Int)m_pieces.size() && !(m_pieces[i].health < m_pieceHealth))
			++i;
		if (i >= (Int)m_pieces.size())
			return;
		Piece &p = m_pieces[i];
		const Real sum = p.health + amount;
		if (sum < m_pieceHealth)
		{
			p.health = sum;
			return;
		}
		p.health = m_pieceHealth;
		// CustomSageEngine (Phase 6, CSE_RA3_DRAW_PARITY_P6_OLD: 7A0810 -> 6D4250 -> 6E1C40, E1):
		// restore healed piece bone visibility (1.0f), and once all pieces are back at full health hide FillerMesh again (0-CRC).
		if (RA3VisualSettings6::drawParityOn() && RA3DrawableExtension::s_destructionVisual)
		{
			if (Drawable *mutDraw = const_cast<Drawable *>(obj->getDrawable()))
			{
				const RA3BuildingDestructionModuleData *d = getRA3BuildingDestructionModuleData();
				char boneBuf[128];
				snprintf(boneBuf, sizeof(boneBuf), "%s%02d", d->m_debris[p.item].bonePrefix.str(), (int)p.bone);
				RA3DrawableExtension::s_destructionVisual(mutDraw, d->m_debrisDraw, boneBuf, TRUE, TRUE);
				if (d->m_fillerMesh.isNotEmpty())
				{
					Bool allIntact = TRUE;
					for (const Piece &q : m_pieces)
					{
						if (q.health < m_pieceHealth)
						{
							allIntact = FALSE;
							break;
						}
					}
					if (allIntact)
						RA3DrawableExtension::s_destructionVisual(mutDraw, d->m_debrisDraw, d->m_fillerMesh.str(), FALSE, FALSE);
				}
			}
		}
		const ObjectID had = p.debris;
		Object *debris = had != INVALID_ID ? TheGameLogic->findObjectByID(had) : nullptr;
		if (debris && !debris->isEffectivelyDead())
			debris->kill();
		p.debris = INVALID_ID;
		if (std::none_of(m_pieces.begin(), m_pieces.end(), [this](const Piece &q) { return q.health < m_pieceHealth; }))
			RA3BuildingBehavior::setLightsOut(getObject(), FALSE);		// (7A0810 -> 6D4250 -> 6E1C40, E1)
		if (logDestruction())
			fprintf(stderr, "[ra3destruction] f=%u %s id=%u piece %d full again (debris %u%s)\n", TheGameLogic->getFrame(),
			        obj->getTemplate()->getName().str(), (unsigned)obj->getID(), i, (unsigned)had, debris ? " killed" : "");
		amount = sum - m_pieceHealth;
		if (!(amount > 0.0f))
			return;
	}
}

void RA3BuildingDestruction::crc( Xfer *xfer )
{
	RA3DieModule::crc( xfer );
	// (rules 4, E48) its pieces: their health and debris, the next debris' frame
	if (debrisNew())
	{
		for (Piece &p : m_pieces)
		{
			xfer->xferObjectID(&p.debris);
			xfer->xferReal(&p.health);
		}
		xfer->xferUnsignedInt(&m_nextDebrisFrame);
	}
}

/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: (rules 4, E48, M-31) the pieces' health and debris, the next debris' frame */
void RA3BuildingDestruction::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3DieModule::xfer( xfer );
	if (version >= 2)
	{
		// (the pieces' places come from the bones again as the object is made: only what changes)
		UnsignedInt count = (UnsignedInt)m_pieces.size();
		xfer->xferUnsignedInt(&count);
		for (UnsignedInt n = 0; n < count; ++n)
		{
			Piece spare;
			Piece &p = n < m_pieces.size() ? m_pieces[n] : spare;
			xfer->xferObjectID(&p.debris);
			xfer->xferReal(&p.health);
		}
		xfer->xferReal(&m_pieceHealth);
		xfer->xferUnsignedInt(&m_nextDebrisFrame);
	}
}

void RA3BuildingDestruction::loadPostProcess()
{
	RA3DieModule::loadPostProcess();
}
