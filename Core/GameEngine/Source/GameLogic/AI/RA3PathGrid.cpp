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

// FILE: RA3PathGrid.cpp ///////////////////////////////////////////////////////////////////////////
// Desc:   which units claim which of Red Alert 3's 20-unit cells (RA3PathGrid.h). The addresses are Red Alert 3 1.12's
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/InactiveBody.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3PathGrid.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/TerrainLogic.h"

static const Int CLAIMS_PER_BLOCK = 1024;	// (693360)
static const Int CELLS_PER_BLOCK = 256;		// (6A3E10)

//-------------------------------------------------------------------------------------------------
RA3PathGrid::~RA3PathGrid()
{
	claimsClear();
}

//-------------------------------------------------------------------------------------------------
// The claims' tables
//-------------------------------------------------------------------------------------------------
/// Ours: all claims away at once, for a new map
void RA3PathGrid::claimsClear()
{
	m_claims.clear();
	for (Claim *b : m_claimBlocks)
		delete [] b;
	m_claimBlocks.clear();
	for (CellClaims *b : m_cellBlocks)
		delete [] b;
	m_cellBlocks.clear();
	m_freeClaims = nullptr;
	m_freeCells = nullptr;
	m_claimsOn = FALSE;
	m_recsWithoutAI.clear();
	++m_claimsMap;	// (the units' records are of the map before from here on)
}

void RA3PathGrid::claimsReset( Bool on )
{
	// (6ADB10: the cells of a map of the same size stay, and the claims in them)
	size_t cells = m_ra3Cells.size();
	for (Int L = 2; L <= 15; ++L)
		if (m_ra3Layer[L].on)
			cells += m_ra3Layer[L].cells.size();
	if (on && m_claimsOn && m_claims.size() == cells)
		return;
	claimsClear();
	if (!on || m_ra3Cells.empty())
		return;
	m_claims.assign( m_ra3Cells.size(), nullptr );
	m_claimsOn = TRUE;
	for (Int L = 2; L <= 15; ++L)
		claimsAddLayer( L );
}

/// Ours: a bridge's cells (6ADB10 makes them) get their claims after those of the ground, in one table
void RA3PathGrid::claimsAddLayer( Int L )
{
	if (!m_claimsOn || L < 2 || L > 15 || !m_ra3Layer[L].on)
		return;
	m_ra3Layer[L].claimBase = (Int)m_claims.size();
	m_claims.resize( m_claims.size() + m_ra3Layer[L].cells.size(), nullptr );
}

RA3PathGrid::Claim *RA3PathGrid::newClaim()
{
	if (m_freeClaims == nullptr)
	{
		Claim *b = NEW Claim[CLAIMS_PER_BLOCK];
		m_claimBlocks.push_back( b );
		for (Int i = 0; i < CLAIMS_PER_BLOCK; ++i)
			b[i].next = i + 1 < CLAIMS_PER_BLOCK ? &b[i + 1] : nullptr;
		m_freeClaims = b;
	}
	Claim *c = m_freeClaims;
	m_freeClaims = c->next;
	return c;
}

void RA3PathGrid::freeClaim( Claim *c )
{
	c->obj = nullptr;
	c->nextOfUnit = nullptr;
	c->next = m_freeClaims;
	m_freeClaims = c;
}

/// Ours: a cell's heads of its chains, from a block of them (6A3E10 makes blocks of 256)
RA3PathGrid::CellClaims *RA3PathGrid::newCellClaims()
{
	if (m_freeCells == nullptr)
	{
		CellClaims *b = NEW CellClaims[CELLS_PER_BLOCK];
		m_cellBlocks.push_back( b );
		for (Int i = 0; i < CELLS_PER_BLOCK; ++i)
			b[i].nextFree = i + 1 < CELLS_PER_BLOCK ? &b[i + 1] : nullptr;
		m_freeCells = b;
	}
	CellClaims *c = m_freeCells;
	m_freeCells = c->nextFree;
	c->nextFree = nullptr;
	for (Int k = 0; k < CLAIM_KINDS; ++k)
		c->head[k] = nullptr;
	return c;
}

//-------------------------------------------------------------------------------------------------
Int RA3PathGrid::claimCell( Int L, Int X, Int Y, Bool own ) const
{
	if (!ra3In( X, Y ))
		return -1;
	if (L >= 2 && L <= 15 && m_ra3Layer[L].on)
	{
		const RA3Layer &ly = m_ra3Layer[L];
		if (X >= ly.ox && X < ly.ox + ly.w && Y >= ly.oy && Y < ly.oy + ly.h)
		{
			const Int i = (X - ly.ox) * ly.h + (Y - ly.oy);
			const RA3Cell &c = ly.cells[(size_t)i];
			if (c.type != RA3_TYPE_NO_BRIDGE)
				return own && c.layer != L ? -1 : ly.claimBase + i;
		}
	}
	const Int i = ra3Index( X, Y );
	return own && m_ra3Cells[(size_t)i].layer != L ? -1 : i;
}

/// 6B0620 -> 6AE100 -> 6AA170 -> 6A77C0: the unit into the cells of its n x n box, first in each chain; on the ground's cells too when it
/// is over the end of its bridge (85FD30)
void RA3PathGrid::hang( RA3PathClaim &claim, Object *obj, Bool groundToo )
{
	const Int x0 = claim.x - claim.wide / 2, y0 = claim.y - claim.deep / 2;
	for (Int Y = y0; Y < y0 + claim.deep; ++Y)
		for (Int X = x0; X < x0 + claim.wide; ++X)
			for (Int pass = 0; pass < (groundToo ? 2 : 1); ++pass)
			{
				const Int cell = claimCell( pass == 0 ? claim.layer : 1, X, Y, TRUE );
				if (cell < 0)
					continue;
				CellClaims *&cc = m_claims[(size_t)cell];
				if (cc == nullptr)
					cc = newCellClaims();
				Claim *c = newClaim();
				c->obj = obj;
				c->cell = cell;
				c->nextOfUnit = (Claim *)claim.first;
				claim.first = c;
				c->next = cc->head[claim.kind];
				cc->head[claim.kind] = c;
			}
}

/// 6982C0: out of each cell's chain; a cell with no chain left gives its place back
void RA3PathGrid::unhang( RA3PathClaim &claim )
{
	for (Claim *c = (Claim *)claim.first; c != nullptr;)
	{
		Claim *const nextOfUnit = c->nextOfUnit;
		CellClaims *&cc = m_claims[(size_t)c->cell];
		if (cc != nullptr)
		{
			for (Claim **p = &cc->head[claim.kind]; *p != nullptr; p = &(*p)->next)
				if (*p == c)
				{
					*p = c->next;
					break;
				}
			Bool empty = TRUE;
			for (Int k = 0; k < CLAIM_KINDS && empty; ++k)
				empty = cc->head[k] == nullptr;
			if (empty)
			{
				cc->nextFree = m_freeCells;
				m_freeCells = cc;
				cc = nullptr;
			}
		}
		freeClaim( c );
		c = nextOfUnit;
	}
	claim.first = nullptr;
	claim.x = claim.y = RA3PathClaim::NO_CELL;
}

//-------------------------------------------------------------------------------------------------
// The claims, read
//-------------------------------------------------------------------------------------------------
/// Ours, these four: a cell's chains read (the original's callers go along the chain from the cell's own record themselves)
const RA3PathGrid::Claim *RA3PathGrid::firstClaim( Int L, Int X, Int Y, ClaimKind kind ) const
{
	if (!m_claimsOn)
		return nullptr;
	const Int cell = claimCell( L, X, Y, FALSE );
	if (cell < 0)
		return nullptr;
	const CellClaims *cc = m_claims[(size_t)cell];
	return cc != nullptr ? cc->head[kind] : nullptr;
}

Int RA3PathGrid::claimsInCell( Int L, Int X, Int Y, ClaimKind kind, Object **out, Int maxOut ) const
{
	Int n = 0;
	for (const Claim *c = firstClaim( L, X, Y, kind ); c != nullptr && n < maxOut; c = c->next)
		out[n++] = c->obj;
	return n;
}

Int RA3PathGrid::claimsInCell( Int L, Int X, Int Y, ClaimKind kind, ObjectID *out, Int maxOut ) const
{
	Int n = 0;
	for (const Claim *c = firstClaim( L, X, Y, kind ); c != nullptr && n < maxOut; c = c->next)
		out[n++] = c->obj->getID();
	return n;
}

Bool RA3PathGrid::claimedByOther( Int L, Int X, Int Y, ClaimKind kind, const Object *obj ) const
{
	for (const Claim *c = firstClaim( L, X, Y, kind ); c != nullptr; c = c->next)
		if (c->obj != obj)
			return TRUE;
	return FALSE;
}

const RA3PathUnitRec *RA3PathGrid::peekRec( const Object *obj ) const
{
	const RA3AIUpdateInterface *ai = m_claimsOn ? RA3AIUpdateInterface::of( obj ) : nullptr;
	if (ai == nullptr && m_claimsOn && obj != nullptr && !m_recsWithoutAI.empty())
	{
		const std::map<ObjectID, RA3PathUnitRec>::const_iterator own = m_recsWithoutAI.find( obj->getID() );
		return own != m_recsWithoutAI.end() ? &own->second : nullptr;
	}
	return ai != nullptr && ai->ra3PathRec().map == m_claimsMap ? &ai->ra3PathRec() : nullptr;
}

/*static*/ const RA3PathClaim *RA3PathGrid::goalClaimOf( const Object *obj )
{
	const RA3PathGrid *grid = RA3Pathfinder::get();
	const RA3PathUnitRec *rec = grid != nullptr ? grid->peekRec( obj ) : nullptr;
	return rec != nullptr && rec->goal.isSet() ? &rec->goal : nullptr;
}

/*static*/ const RA3PathClaim *RA3PathGrid::posClaimOf( const Object *obj )
{
	const RA3PathGrid *grid = RA3Pathfinder::get();
	const RA3PathUnitRec *rec = grid != nullptr ? grid->peekRec( obj ) : nullptr;
	return rec != nullptr && rec->pos.isSet() ? &rec->pos : nullptr;
}

/*static*/ Bool RA3PathGrid::standsOnGoalCell( const Object *obj )
{
	const RA3PathClaim *pos = posClaimOf( obj ), *goal = goalClaimOf( obj );
	return pos != nullptr && goal != nullptr && pos->x == goal->x && pos->y == goal->y;
}

/// (6DD2D0, 68F110, 68D0F0) over a cell of water it is at the water's surface. GGC_RA3_GOAL_WATER_OLD=1: at the bottom
/*static*/ Bool RA3PathGrid::goalClaimPoint( const Object *obj, Coord3D &out )
{
	const RA3PathClaim *goal = goalClaimOf( obj );
	if (goal == nullptr)
		return FALSE;
	const Bool odd = (goal->n & 1) != 0;
	out.x = ra3PointOf( goal->x, odd );
	out.y = ra3PointOf( goal->y, odd );
	if (RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_GOAL_WATER_OLD") ))
		out.z = RA3Pathfinder::get()->ra3Spot20Point( obj, goal->x, goal->y, goal->layer ).z;
	else
		out.z = TheTerrainLogic->getLayerHeight( out.x, out.y, (PathfindLayerEnum)goal->layer );
	return TRUE;
}

/*static*/ void RA3PathGrid::cellsOfTen( const Object *obj, ICoord2D &pos, ICoord2D &goal )
{
	pos.x = pos.y = goal.x = goal.y = -1;
	const AIUpdateInterface *ai = obj->getAI();
	if (ai != nullptr)
	{
		pos = *ai->getCurPathfindCell();
		goal = *ai->getPathfindGoalCell();
	}
	if (RA3Pathfinder::get() == nullptr || RA3Pathfinder::get()->ra3KeepsCells10())
		return;
	const RA3PathClaim *at = pos.x < 0 ? posClaimOf( obj ) : nullptr, *to = goal.x < 0 ? goalClaimOf( obj ) : nullptr;
	if (at != nullptr)
	{
		pos.x = 2 * at->x;
		pos.y = 2 * at->y;
	}
	if (to != nullptr)
	{
		goal.x = 2 * to->x;
		goal.y = 2 * to->y;
	}
}

/*static*/ Int RA3PathGrid::goalClaimExtra( const Object *obj )
{
	const RA3PathGrid *grid = RA3Pathfinder::get();
	const RA3PathUnitRec *rec = grid != nullptr ? grid->peekRec( obj ) : nullptr;
	return rec != nullptr ? rec->goal.extra : 0;
}

//-------------------------------------------------------------------------------------------------
// The claims, written
//-------------------------------------------------------------------------------------------------
RA3PathUnitRec *RA3PathGrid::recOf( Object *obj ) const
{
	// (7C1C90: an IMMOBILE object has no record)
	RA3AIUpdateInterface *ai = m_claimsOn && obj != nullptr && !obj->isKindOf( KINDOF_IMMOBILE ) ? RA3AIUpdateInterface::of( obj ) : nullptr;
	if (ai == nullptr)
	{
		// (7C236B-7C23AD, E2) but any other has, unless it has no body or an InactiveBody (its vt+184); without an AI it claims where it is only as a
		// place to go to, when it is disabled (7AE860), and never where it stands (6B1C90). GGC_RA3_NOAI_CLAIM_OLD=1: none without an AI, as before
		if (!m_claimsOn || obj == nullptr || obj->isKindOf( KINDOF_IMMOBILE ) || obj->getAI() != nullptr || obj->getBodyModule() == nullptr
			|| !RA3Pathfinder::ra3Search23( GGC_LOGIC_ENV("GGC_RA3_NOAI_CLAIM_OLD") ) || dynamic_cast<const InactiveBody *>( obj->getBodyModule() ) != nullptr)
			return nullptr;
		RA3PathUnitRec &own = m_recsWithoutAI[obj->getID()];
		own.map = m_claimsMap;
		return &own;
	}
	RA3PathUnitRec &rec = ai->ra3PathRec();
	if (rec.map != m_claimsMap)
	{
		rec = RA3PathUnitRec();
		rec.map = m_claimsMap;
	}
	return &rec;
}

static Bool isHorde( const Object *obj )	// (the template's +204 bit 10: KindOf 106)
{
	return RA3GameObjectTemplate::of( obj->getTemplate() ).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE );
}

static Bool overBridgeEnd( const Object *obj, Int layer )	// (85FD30)
{
	return layer >= 2 && layer <= 15 && RA3Pathfinder::get()->ra3BridgeGate( obj, layer, TRUE );
}

/// (the template's +212 bit 16, KindOf 176) YOURSQUAD alone has it. GGC_RA3_RECT_CLAIM_OLD=1: as any other
static Bool isLargeRectangle( const Object *obj )
{
	if (!RA3Pathfinder::ra3Search23( GGC_LOGIC_ENV("GGC_RA3_RECT_CLAIM_OLD") ))
		return FALSE;
	static const Sage::EnumName *s_kinds = nullptr;
	static Int s_bit = -1;
	if (s_kinds != Sage::KindOfNames)
	{
		s_kinds = Sage::KindOfNames;
		s_bit = RA3GameObjectTemplate::kindOfBit( "LARGE_RECTANGLE_PATHFIND" );
	}
	return RA3GameObjectTemplate::of( obj->getTemplate() ).hasKindOfBit( s_bit );
}

/// 6B0620 (E1 + E2): n x n cells; a LARGE_RECTANGLE_PATHFIND's shapes as one (985EC0), 8 longer and wider, never turned (6AE100 is given 0). (A
/// HordeContain's grows with those in it: no object has one)
static void sizeClaim( RA3PathClaim &claim, const Object *obj, Int n )
{
	claim.n = claim.wide = claim.deep = n;
	if (!isLargeRectangle( obj ))
		return;
	const GeometryInfo &geom = obj->getGeometryInfo();
	GeometryType type = geom.getGeomType();
	Real major = geom.getMajorRadius(), minor = geom.getMinorRadius();
	RA3GeometryInfo::asOneShape( geom, type, major, minor );
	claim.wide = (Int)((major * 2.0f + 8.0f) * 0.05f);
	claim.deep = (Int)((minor * 2.0f + 8.0f) * 0.05f);
}

/*static*/ Int RA3PathGrid::ra3DirTo12( Real facing )
{
	Real a = facing;
	while (a > 3.1415927f)
		a -= 6.2831855f;
	while (a <= -3.1415927f)
		a += 6.2831855f;
	if (a < 0.0f)
		a += 6.2831855f;
	const Real t = a / 6.2831855f * 12.0f;
	return t <= 11.0f ? (Int)(t + 0.5f) : 0;
}

void RA3PathGrid::claimGoal( Object *obj, const Coord3D &pt, Int layer, Int extra )
{
	RA3PathUnitRec *rec = recOf( obj );
	if (rec == nullptr || obj->isEffectivelyDead())
		return;
	RA3PathClaim &goal = rec->goal;
	const Int n = RA3Pathfinder::ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const Int x = ra3CellOf( pt.x, odd ), y = ra3CellOf( pt.y, odd );
	if (layer < 1)
		layer = 1;
	// (6B1B40) a LARGE_RECTANGLE_PATHFIND's that is where it stands keeps its facing
	const Int dir = isLargeRectangle( obj ) && x == rec->pos.x && y == rec->pos.y ? ra3DirTo12( obj->getOrientation() ) : 0;
	if (x == goal.x && y == goal.y && dir == goal.dir && layer == goal.layer)
	{
		goal.extra = extra;
		return;
	}
	const Bool horde = isHorde( obj );	// (it keeps where it goes, and claims nothing)
	Int kind = CLAIM_GOAL;
	if (!horde)
	{
		const AIUpdateInterface *ai = obj->getAI();
		if (ai != nullptr && !ai->isDoingGroundMovement())
		{
			if (!ai->isAircraftThatAdjustsDestination())	// (6D9430: its claim of before stays)
				return;
			kind = CLAIM_AIR_GOAL;
		}
		unhang( goal );
	}
	goal.x = x;
	goal.y = y;
	goal.dir = dir;
	goal.layer = layer;
	goal.kind = kind;
	goal.extra = extra;
	sizeClaim( goal, obj, n );
	if (!horde)
		hang( goal, obj, overBridgeEnd( obj, layer ) );
}

void RA3PathGrid::setGoalExtra( Object *obj, Int extra )
{
	if (RA3PathUnitRec *rec = recOf( obj ))
		rec->goal.extra = extra;
}

/*static*/ Bool RA3PathGrid::layerKeepsClaim()
{
	const RA3Pathfinder *grid = RA3Pathfinder::get();
	return grid != nullptr && grid->claimsOn() && !grid->ra3KeepsCells10() && RA3Pathfinder::ra3Search23( GGC_LOGIC_ENV("GGC_RA3_LAYER_CLAIM_OLD") );
}

void RA3PathGrid::claimPos( Object *obj, const Coord3D &pt, Real facing )
{
	RA3PathUnitRec *rec = recOf( obj );
	if (rec == nullptr)
		return;
	RA3PathClaim &pos = rec->pos;
	const Int layer = (Int)obj->getLayer() >= 2 ? (Int)obj->getLayer() : 1;
	if (obj->isEffectivelyDead())
	{
		// (6B1CB7, E2) over a cell of the ground it is on the ground from now on (6DD870) and keeps its claim, even one of its bridge's cells;
		// over a bridge's it gives it back. GGC_RA3_LAYER_CLAIM_OLD=1: its layer stays
		const RA3Cell *c = ra3CellL( layer, (Int)(pt.x * 0.05f), (Int)(pt.y * 0.05f) );
		if (c != nullptr && c->layer != 1)
			unhang( pos );
		else if (c != nullptr && layerKeepsClaim())
			obj->setLayer( LAYER_GROUND );
		return;
	}
	if (obj->getAI() == nullptr || !obj->getAI()->isDoingGroundMovement())	// (AI vt+628: its claim of before stays)
		return;
	if (RA3Push::onSpecialNode( obj ))	// (AI vt+632, 6EFAC0)
	{
		unhang( pos );
		return;
	}
	const Int n = RA3Pathfinder::ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const Int x = ra3CellOf( pt.x, odd ), y = ra3CellOf( pt.y, odd ), dir = ra3DirTo12( facing );
	if (x == pos.x && y == pos.y && dir == pos.dir && layer == pos.layer)
		return;
	unhang( pos );
	if (ra3CellL( layer, x, y ) == nullptr)
		return;
	pos.x = x;
	pos.y = y;
	pos.dir = dir;
	pos.layer = layer;
	pos.kind = isHorde( obj ) ? CLAIM_HORDE_POS : CLAIM_POS;
	sizeClaim( pos, obj, n );
	hang( pos, obj, overBridgeEnd( obj, layer ) );
}

Bool RA3PathGrid::ra3ReclaimOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_GOAL_RECLAIM_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

/// (688470, E1) where it goes, noted: a group's order gives it back next (837C30), a disable moves it to its feet (7AE860). Not saved, as
/// the whole record
void RA3PathGrid::noteGoal( Object *obj )
{
	RA3PathUnitRec *rec = ra3ReclaimOn() ? recOf( obj ) : nullptr;
	if (rec == nullptr)
		return;
	const RA3PathClaim &goal = rec->goal;
	rec->last = RA3PathClaim();
	rec->last.x = goal.x;
	rec->last.y = goal.y;
	rec->last.dir = goal.dir;
	rec->last.layer = goal.layer;
	rec->last.extra = goal.extra;
}

/// (6B1E60, E1) the noted one claimed again, once
void RA3PathGrid::claimNotedGoal( Object *obj )
{
	RA3PathUnitRec *rec = ra3ReclaimOn() ? recOf( obj ) : nullptr;
	if (rec == nullptr || !rec->last.isSet())
		return;
	const RA3PathClaim noted = rec->last;
	rec->last.x = rec->last.y = RA3PathClaim::NO_CELL;
	const Bool odd = (RA3Pathfinder::ra3FootprintN( obj ) & 1) != 0;
	Coord3D at;
	at.x = ra3PointOf( noted.x, odd );
	at.y = ra3PointOf( noted.y, odd );
	at.z = TheTerrainLogic->getLayerHeight( at.x, at.y, (PathfindLayerEnum)noted.layer );
	claimGoal( obj, at, noted.layer, noted.extra );
}

void RA3PathGrid::giveBackGoal( Object *obj )
{
	if (RA3PathUnitRec *rec = recOf( obj ))
		unhang( rec->goal );
}

void RA3PathGrid::giveBackPos( Object *obj )
{
	if (RA3PathUnitRec *rec = recOf( obj ))
		unhang( rec->pos );
}

void RA3PathGrid::giveBackWithoutAI( ObjectID id )
{
	const std::map<ObjectID, RA3PathUnitRec>::iterator own = m_recsWithoutAI.find( id );
	if (own == m_recsWithoutAI.end())
		return;
	giveBackAll( own->second );
	m_recsWithoutAI.erase( own );
}

void RA3PathGrid::giveBackAll( RA3PathUnitRec &rec )
{
	if (m_claimsOn && rec.map == m_claimsMap)
	{
		unhang( rec.goal );
		unhang( rec.pos );
	}
	rec = RA3PathUnitRec();
}
