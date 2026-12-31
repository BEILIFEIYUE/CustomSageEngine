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

// RA3GameLogicRules.cpp -- RA3GameLogic's part of the scripts, the AI and the making of objects.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <cstdlib>
#include <cstring>

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "Common/PlayerList.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/RA3Game.h"
#include "Common/RA3Player.h"
#include "Common/RandomValue.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/ThingTemplate.h"
#include "GameClient/RA3VisualSettings6.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3EmotionTrackerUpdate.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3QueueDockBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectIter.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Module/RA3BuildingDestruction.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3GameLogic.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3TurretAI.h"
#include "GameLogic/RA3WeaponSounds.h"
#include "GameLogic/ScriptEngine.h"
#include "GameClient/TerrainVisual.h"
#include "Common/MapObject.h"
#include "Common/SageGame.h"
#include "GameLogic/TerrainLogic.h"

//-------------------------------------------------------------------------------------------------
namespace
{
/// (85AFE0, 85B280, E1) the points of the height map's grid that a building's ground plan holds, column by column (the bounds x 0.1, cut off;
/// in a round one: nearer than its radius)
class GroundPlan
{
public:
	explicit GroundPlan( const Object *building );
	const std::vector<ICoord2D> &points() const { return m_points; }

private:
	/// (85ACD0, E1: the original asks its two halves, their edges in)
	static Bool isLeftOf( const Coord2D &a, const Coord2D &b, Real x, Real y ) { return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x) >= 0.0f; }

	std::vector<ICoord2D> m_points;
};

GroundPlan::GroundPlan( const Object *building )
{
	const GeometryInfo &geometry = building->getGeometryInfo();
	const Coord3D &at = *building->getPosition();
	GeometryType type = geometry.getGeomType();
	Real major = geometry.getMajorRadius(), minor = geometry.getMinorRadius();
	RA3GeometryInfo::asOneShape( geometry, type, major, minor );

	const Real c = (Real)Cos( building->getOrientation() ), s = (Real)Sin( building->getOrientation() );
	// (against the clock: each side has the inside on its left)
	const Coord2D corners[4] =
	{
		{ at.x - c * major + s * minor, at.y - s * major - c * minor }, { at.x + c * major + s * minor, at.y + s * major - c * minor },
		{ at.x + c * major - s * minor, at.y + s * major + c * minor }, { at.x - c * major - s * minor, at.y - s * major + c * minor },
	};
	Coord2D lo, hi;
	if (type == GEOMETRY_BOX)
	{
		lo = hi = corners[0];
		for (const Coord2D &corner : corners)
		{
			lo.x = std::min<Real>( lo.x, corner.x );
			lo.y = std::min<Real>( lo.y, corner.y );
			hi.x = std::max<Real>( hi.x, corner.x );
			hi.y = std::max<Real>( hi.y, corner.y );
		}
	}
	else
	{
		const Real reach = geometry.getBoundingCircleRadius();
		lo.x = at.x - reach;
		lo.y = at.y - reach;
		hi.x = at.x + reach;
		hi.y = at.y + reach;
	}
	const Real perUnit = 1.0f / MAP_XY_FACTOR;
	const Int lastX = (Int)(hi.x * perUnit), lastY = (Int)(hi.y * perUnit);
	for (Int i = (Int)(lo.x * perUnit); i <= lastX; ++i)
		for (Int j = (Int)(lo.y * perUnit); j <= lastY; ++j)
		{
			const Real x = i * MAP_XY_FACTOR, y = j * MAP_XY_FACTOR;
			Bool inside = TRUE;
			if (type == GEOMETRY_BOX)
			{
				for (Int side = 0; side < 4 && inside; ++side)
					inside = isLeftOf( corners[side], corners[(side + 1) & 3], x, y );
			}
			else
				inside = (x - at.x) * (x - at.x) + (y - at.y) * (y - at.y) < major * major;
			if (inside)
				m_points.push_back( { i, j } );
		}
}
}

/** (85C020, E1) not under a small one, nor where the water stands over the ground. The ground goes down to the average of every other point of the
	* plan, no higher than the ground at its middle; each point takes its eight neighbours along. (A height is only ever lowered: setRawMapHeight) */
Bool RA3GameLogic::flattenGround( const Object *building )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FLATTEN_OLD");
	if (!Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'))
		return FALSE;
	if (building->getGeometryInfo().getIsSmall())
		return TRUE;
	const Coord3D &at = *building->getPosition();
	const Real middle = TheTerrainLogic->getGroundHeight( at.x, at.y );
	Real water;
	if (TheTerrainLogic->isUnderwater( at.x, at.y, &water ) && water > middle)
		return TRUE;
	const GroundPlan plan( building );
	Real sum = 0.0f;
	Int count = 0;
	for (size_t i = 0; i < plan.points().size(); i += 2, ++count)
		sum += TheTerrainLogic->getGroundHeight( plan.points()[i].x * MAP_XY_FACTOR, plan.points()[i].y * MAP_XY_FACTOR );
	if (count == 0)
		return TRUE;
	const Int height = std::min<Int>( (Int)(sum / (Real)count / MAP_HEIGHT_SCALE + 0.5f), (Int)(middle / MAP_HEIGHT_SCALE) );
	for (const ICoord2D &point : plan.points())
		for (Int dy = -1; dy <= 1; ++dy)
			for (Int dx = -1; dx <= 1; ++dx)
			{
				ICoord2D beside = { point.x + dx, point.y + dy };
				TheTerrainVisual->setRawMapHeight( &beside, height );
			}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3GameLogic::onScriptsReset()
{
	RA3Scripts::reset();
}

void RA3GameLogic::onScriptsNewMap()
{
	RA3Scripts::onNewMap();
}

/// (5AF510, E1, 4F83D9, E2) the sides' scripts and then their groups, in the first step of a frame, before the terrain and the commands
Bool RA3GameLogic::runScripts()
{
	if (!RA3Scripts::ownsTeamScripts())
		return FALSE;
	RA3Scripts::update();
	return TRUE;
}

/// (5AF510 -> 5AE550, E1) after the teams' states; the script events go then
Bool RA3GameLogic::runSequentialScripts()
{
	if (!RA3Scripts::ownsTeamScripts())
		return FALSE;
	RA3Scripts::updateSequences();
	return TRUE;
}

/// (6BAEC0, E2) the data's BreezeInfo, as the original takes it in; there nothing reads it (CB1330). CustomSageEngine: our own drawing of the trees sways by it
void RA3GameLogic::setBreeze( BreezeInfo &breeze ) const
{
	if (RA3VisualSettings6::visualSettingsOn() && RA3VisualSettings6::breezeInfo().valid)
	{
		const RA3VisualSettings6::BreezeInfoSpec &bz = RA3VisualSettings6::breezeInfo();
		breeze.m_direction = bz.direction;
		breeze.m_directionVec.x = Sin(breeze.m_direction);
		breeze.m_directionVec.y = Cos(breeze.m_direction);
		breeze.m_intensity = bz.intensity;
		breeze.m_lean = bz.lean;
		const Int periodFrames = static_cast<Int>(bz.breezePeriodSec * static_cast<Real>(LOGICFRAMES_PER_SECOND) + 0.5f);
		breeze.m_breezePeriod = static_cast<Short>(periodFrames > 1 ? periodFrames : 1);
		breeze.m_randomness = bz.randomness;
	}
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E259 12-14, AI_CHEAT_ALLINCOME: 841250 leaves out 20 SCRIPTED_MONEY_ACTION, 5848E0, E1 + E2). Generals' scripts
/// only: Red Alert 3's have their own (RA3ScriptOps.inl, ScriptMoney)
void RA3GameLogic::beginScriptedMoney()
{
	RA3Player::holdCheat( TRUE );
}

void RA3GameLogic::endScriptedMoney()
{
	RA3Player::holdCheat( FALSE );
}

//-------------------------------------------------------------------------------------------------
/// (5C60F0, 5C6290, E1) the border in use, or all of them; the second begins at 0 here, there with the least corner when that is below 0
Bool RA3GameLogic::placeMapArea( Region3D &extent, Bool all ) const
{
	return RA3Scripts::placeMapArea(extent, all);
}

//-------------------------------------------------------------------------------------------------
/// The original has none of these four: its script condition 67 (588970), its action 171 (584D10) and its search for a store (846F90, 8471D0)
/// know only SupplyWarehouseDockUpdate and SupplyCenterDockUpdate (E1), which its data does not use. Asked by Generals' scripts and by
/// CSE_RA3_LOCATENODE_OLD=1 / CSE_RA3_LOCATE_REFINERY_OLD=1; hasSupplies by nobody
Int RA3GameLogic::getStoredSupplies( const Object *obj ) const
{
	const RA3OreNodeBehavior *oreNode = RA3OreNodeBehavior::of( obj );
	return oreNode ? oreNode->getBoxesStored() : -1;
}

Bool RA3GameLogic::hasSupplies( const Object *obj ) const
{
	const RA3OreNodeBehavior *oreNode = RA3OreNodeBehavior::of( obj );
	return oreNode && oreNode->hasSupplies();
}

Bool RA3GameLogic::setStoredCash( Object *obj, Int cash )
{
	RA3OreNodeBehavior *oreNode = RA3OreNodeBehavior::of( obj );
	if (oreNode)
		oreNode->setCashValue( cash );
	return oreNode != nullptr;
}

/// a refinery
Bool RA3GameLogic::takesSupplies( const Object *obj ) const
{
	return RA3QueueDockBehavior::of( obj ) != nullptr && RA3OreNodeBehavior::of( obj ) == nullptr;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (push E rewrite 3, e4_grid20; IDA round 27 B 8.1, rules 4): a unit the 20-unit search serves
/// (RA3Pathfinder::ra3Grid20On) gets the asked point as it is; its move snaps it once (adjustGoalNearestRA3, 690F20).
/// CSE_RA3_GROUP_PREADJUST_OLD=1: Generals' adjustDestination here first, as before
/// (e8_deck, rules 4) asked as a search asks (ra3Grid20On's forSearch): a unit on a bridge's layer is served by the 20-unit
/// search too once the layers are built, so it skips the pre-adjust as a unit on the ground does (t30_bridge in message
/// mode: the move on bridge 1's deck kept at 981,3601, not moved to 980.5,3610.5 and then 981,3621).
/// CSE_RA3_GROUP_DECK_OLD=1: asked as before (a unit off the ground got Generals' adjustDestination)
Bool RA3GameLogic::adjustsOwnDestination( Object *obj, AIUpdateInterface *ai ) const
{
	if (CSE_LOGIC_ENV("CSE_RA3_GROUP_PREADJUST_OLD") && CSE_LOGIC_ENV("CSE_RA3_GROUP_PREADJUST_OLD")[0] == '1')
		return FALSE;
	const Bool deckOld = CSE_LOGIC_ENV("CSE_RA3_GROUP_DECK_OLD") && CSE_LOGIC_ENV("CSE_RA3_GROUP_DECK_OLD")[0] == '1';
	return ai != nullptr && RA3Pathfinder::get() != nullptr && RA3Pathfinder::get()->ra3Grid20On(obj, ai->getLocomotorSetValidSurfaces(), !deckOld);
}

//-------------------------------------------------------------------------------------------------
/// (82C320, E1) UnitAISettings' ScatterDistance (+136), whatever it is. CSE_RA3_SCATTER_ANY_OLD=1: Generals' when it is 0 or less, as before
Real RA3GameLogic::getScatterDistance( Real distance ) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RAU_AI_FSM_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || (old && old[0] == '1'))
		return distance;
	const char *anyOld = CSE_LOGIC_ENV("CSE_RA3_SCATTER_ANY_OLD");
	if (anyOld != nullptr && anyOld[0] == '1' && SageUnitAISettings::get().m_scatterDistance <= 0.0f)
		return distance;
	return SageUnitAISettings::get().m_scatterDistance;
}

/// (4F3C7E, 805290, 7454D0, E1 + E2: three seconds) it only looks so: SPECIAL_CHEERING, by the caller
Bool RA3GameLogic::cheers( Object *obj )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CHEER_EMOTION_OLD");
	if (!(old != nullptr && old[0] == '1') || !RA3GlobalSettings1C::emotionTrackerOn())
		return FALSE;
	RA3EmotionTrackerUpdate::ra3TriggerEmotion( obj, RA3GlobalSettings1C::EMOTION_TYPE_CHEER );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (Red Alert 3, IDA round 15, 15.6.2): the guard turns back at once: the way back queued now, not held back
/// because the chase's last path came within 3 frames (the Guardian of test9.1 drove on up to 2 frames more).
/// CSE_RA3_GUARD_RETURN_OLD=1: held back, as before. (786940, E1: the original holds no request back, nor do we unless
/// CSE_RA3_REQPATH_WAIT_OLD=1; and this guard is CSE_RA3_GUARD_OLD=1's alone)
static RA3AIUpdateInterface *returnsAtOnce( AIUpdateInterface *ai )
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_GUARD_RETURN_OLD") && CSE_LOGIC_ENV("CSE_RA3_GUARD_RETURN_OLD")[0] == '1';
	return old ? nullptr : RA3AIUpdateInterface::fromAI( ai );
}

void RA3GameLogic::beginGuardReturn( AIUpdateInterface *ai )
{
	if (RA3AIUpdateInterface *ra3Ai = returnsAtOnce( ai ))
		ra3Ai->setRA3PathAtOnce(TRUE);
}

void RA3GameLogic::endGuardReturn( AIUpdateInterface *ai )
{
	if (RA3AIUpdateInterface *ra3Ai = returnsAtOnce( ai ))
		ra3Ai->setRA3PathAtOnce(FALSE);
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, e14_s56: S5; IDA round 31 A 31.1.3 (2), E2: 8214C0 / 821570 / 821700, the enters of the three moves
	* inside a dock, C58450 / C584A8 / C58500) Red Alert 3's moves to the entry, the dock and the exit ignore the dock in
	* their path; its approach (C58390) sets none (ours clears it, as Generals: a stand-in, the original's C583F8 whose enter
	* clears it is not placed). The exits of the last two clear it: dockBlocksAgain. CSE_RA3_DOCK_IGNORE_OLD=1: as before */
static Bool docksAsRA3()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_DOCK_IGNORE_OLD") && CSE_LOGIC_ENV("CSE_RA3_DOCK_IGNORE_OLD")[0] == '1';
	return !old && ( CustomSageRules::has( CustomSageRules::FEATURE_NEW_PHYSICS ) || CustomSageRules::has( CustomSageRules::FEATURE_RA3_STATE_MACHINE ) );
}

/** (821543, 8215E6, 821774, E2) only a dock with AllowsPassthrough (its +72: 6D8B80), as Generals'. Red Alert 3's data has no DockUpdate, and its
	* QueueDockBehavior is none (C32300 and the four after it are all there are). CSE_RA3_DOCK_IGNORE_ALL_OLD=1, the older queue docks and the
	* other games: any dock, as before */
Bool RA3GameLogic::ignoresDockItself() const
{
	const Bool passthroughOnly = Sage::isRedAlert3Family() && !RA3QueueDockBehavior::isOld()
		&& RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_DOCK_IGNORE_ALL_OLD"));
	return docksAsRA3() && !passthroughOnly;
}

/// (814D80, 814E90, E1: the exits of the moves to the dock and out of it) CSE_RA3_DOCK_IGNORE_END_OLD=1: it goes on ignoring it
Bool RA3GameLogic::dockBlocksAgain() const
{
	return docksAsRA3() && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_DOCK_IGNORE_END_OLD"));
}

/// CustomSageEngine (Red Alert 3, the miner module): a turntable dock's miner drives on from its entry at once (its path to the
/// entry was just made, which would hold the next one back a second). CSE_RA3_QUEUE_DOCK_OLD=1 only: else it is no DockUpdate
Bool RA3GameLogic::drivesOnInDock( const Object *dock ) const
{
	AsciiString table;
	Real angle = 0.0f;
	const RA3QueueDockBehavior *queueDock = RA3QueueDockBehavior::of( dock );
	return queueDock && queueDock->getTurnTable( table, 0.0f, angle );
}

//-------------------------------------------------------------------------------------------------
void RA3GameLogic::onAIReset()
{
	RA3Orders::clearAIPlayerOrders();	// (AI timing package)
}

/// CustomSageEngine (rules 4, the AI timing package; IDA round 33 R33-12 (1), r33_results_B_p2.md 3-1, E2 4F81F0 + E3 t19m3: segment 5
/// runs TheAI's update (7EF530 -> ThePlayerList::update 859E10, return 4F8914) before the second batch (6B4F90, return
/// 4F8921), every frame of the game) the players' updates before the pathfinding queue's second batch, so that an AI player
/// decides without the paths that batch hands out. With RA3Orders' list (CSE_RA3_AI_ORDERLIST_OLD unset) its orders still
/// wait for the next frame's command segment. Rules 4 only (a rules-4 game); CSE_RA3_AI_PHASE_OLD=1: after it, as before
Bool RA3GameLogic::updatesPlayersBeforePaths() const
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_AI_PHASE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/// by the unit's own compare list (its target chooser's: COMBAT_CHAIN, IN_TURRET_ARC, DISTANCE)
Bool RA3GameLogic::chooseEnemy( const Object *me, Real range, PartitionFilter **filters, Object *&enemy ) const
{
	const char *aiFsmOld = CSE_LOGIC_ENV("CSE_RAU_AI_FSM_OLD");
	const RA3AIUpdateInterface *meAi = RA3AIUpdateInterface::of(me);
	const char *cmpSpec = (meAi != nullptr && RA3Pathfinder::ra3Rules4Game() && !(aiFsmOld != nullptr && aiFsmOld[0] == '1'))
		? meAi->ra3ActiveCompareList() : nullptr;
	if (cmpSpec == nullptr || cmpSpec[0] == '\0')
		return FALSE;
	auto chainPref = [](Int uA, Int uB, Int p1, Int p2) -> Int
	{
		// Exact native 0x00800030: returns 1 if A preferred, 2 if B preferred, 0 if tie
		auto rank = [p1, p2](Int u) -> Int { return u == p1 ? 0 : (u == p2 ? 1 : 2); };
		const Int rA = rank(uA), rB = rank(uB);
		return rA < rB ? 1 : (rB < rA ? 2 : 0);
	};
	auto combatChainCompare = [&chainPref](const Object *shooter, const Object *a, const Object *b) -> Int
	{
		const Int wCat = RA3GameObjectTemplate::of(shooter->getTemplate()).getWeaponCategory();
		const Int uA = RA3GameObjectTemplate::of(a->getTemplate()).getUnitCategory();
		const Int uB = RA3GameObjectTemplate::of(b->getTemplate()).getUnitCategory();
		if (uA == uB)
			return 0;
		switch (wCat)
		{
			case 0: return chainPref(uA, uB, 1, 3); // GUN: INFANTRY > AIRCRAFT
			case 1: return chainPref(uA, uB, 0, 1); // BLAST: STRUCTURE > INFANTRY
			case 2: return chainPref(uA, uB, 2, 0); // CANNON: VEHICLE > STRUCTURE
			case 3: return chainPref(uA, uB, 3, 2); // MISSILE: AIRCRAFT > VEHICLE
			case 5: return chainPref(uA, uB, 1, 2); // RADIATION (EP1 Desolator): INFANTRY > VEHICLE
			default: return 0;
		}
	};
	auto inTurretArcCompare = [meAi](const Object *shooter, const Object *a, const Object *b) -> Int
	{
		const RA3TurretAI *tur = meAi->ra3ActiveScanTurret();
		const Real angA = ThePartitionManager->getRelativeAngle2D(shooter, a->getPosition());
		const Real angB = ThePartitionManager->getRelativeAngle2D(shooter, b->getPosition());
		const Bool inA = tur != nullptr ? tur->isRA3InArc(angA) : meAi->ra3AnyTurretInArc(angA);
		const Bool inB = tur != nullptr ? tur->isRA3InArc(angB) : meAi->ra3AnyTurretInArc(angB);
		if (inA == inB)
			return 0;
		return inA ? 1 : 2;
	};
	auto distanceCompare = [](const Object *shooter, const Object *a, const Object *b, Real tol) -> Int
	{
		if (tol <= 0.001f)
			tol = 30.0f;
		const Real invTolSq = 1.0f / (tol * tol);
		const Coord3D *sp = shooter->getPosition();
		const Coord3D *ap = a->getPosition();
		const Coord3D *bp = b->getPosition();
		const Real dxa = sp->x - ap->x, dya = sp->y - ap->y, dza = sp->z - ap->z;
		const Real dxb = sp->x - bp->x, dyb = sp->y - bp->y, dzb = sp->z - bp->z;
		const Int ba = (Int)((dxa * dxa + dya * dya + dza * dza) * invTolSq);
		const Int bb = (Int)((dxb * dxb + dyb * dyb + dzb * dzb) * invTolSq);
		if (ba == bb)
			return 0;
		return ba < bb ? 1 : 2;
	};
	auto betterCandidate = [&](const Object *cand, const Object *best) -> Bool
	{
		const char *p = cmpSpec;
		while (*p)
		{
			while (*p == ' ' || *p == '+' || *p == ',')
				++p;
			if (!*p)
				break;
			const char *q = p;
			while (*q && *q != ' ' && *q != '+' && *q != ',')
				++q;
			const size_t len = (size_t)(q - p);
			Int res = 0;
			if (len == 12 && strncmp(p, "COMBAT_CHAIN", 12) == 0)
				res = combatChainCompare(me, cand, best);
			else if (len == 13 && strncmp(p, "IN_TURRET_ARC", 13) == 0)
				res = inTurretArcCompare(me, cand, best);
			else if (len >= 8 && strncmp(p, "DISTANCE", 8) == 0)
			{
				Real tol = 30.0f;
				if (len > 9 && p[8] == ':')
					tol = (Real)atof(p + 9);
				res = distanceCompare(me, cand, best, tol);
			}
			if (res != 0)
				return res == 1;
			p = q;
		}
		return ThePartitionManager->getDistanceSquared(me, cand, FROM_BOUNDINGSPHERE_2D) <
			ThePartitionManager->getDistanceSquared(me, best, FROM_BOUNDINGSPHERE_2D);
	};
	ObjectIterator *cIter = ThePartitionManager->iterateObjectsInRange(me, range, FROM_BOUNDINGSPHERE_2D, filters, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder cHolder(cIter);
	Object *best = nullptr;
	for (Object *cand = cIter->first(); cand; cand = cIter->next())
	{
		if (best == nullptr || betterCandidate(cand, best))
			best = cand;
	}
	enemy = best;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E131 2026-12-01, SD-4 / R44A-3): the original's draw for each object
Bool RA3GameLogic::objectRollOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_OBJ_ROLL_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

void RA3GameLogic::rollKeptID()
{
	if (objectRollOn())
		GameLogicRandomValue(1, 999);	// (the original's value goes to the object's looks: not used)
}

/// (SD-4) an object's draw that came with its kept ID (skipNextRoll) is taken here, before any object made inside this one
Bool RA3GameLogic::beforeObjectMade()
{
	const Bool skipped = m_skipNextRoll;
	m_skipNextRoll = FALSE;
	return skipped;
}

void RA3GameLogic::onObjectMade( Object *obj, Bool rollSkipped )
{
	// CustomSageEngine (rules 4, E131 12-01, SD-4 / R44A-3): the original's draw for the object (4DB930 at the start of 79DCC0: after the
	// first module loop, our create modules', before the second one, setUpPieces below; E2, t44s E3); its value goes to
	// the object's looks: not used
	if (!rollSkipped && objectRollOn())
		GameLogicRandomValue(1, 999);

	// CustomSageEngine (rules 4 data, E48 11-27, M-31; R39-02 (a), E1 + t39b E3: 703200 in Object_create 4D8420's second module loop,
	// after the create modules, once for each object as it is made) a building's pieces (nothing for others)
	RA3BuildingDestruction::setUpPieces( obj );
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (R5.12): its sound once a clip, its sound while it fires (sounds only)
void RA3GameLogic::onShotFired( Object *shooter, const Weapon *weapon )
{
	RA3WeaponSounds::shotFired( shooter, weapon );
}

/// (Generals' HeightDieUpdate only: RA3HeightDieUpdate asks itself)
/// (CustomSageEngine Phase 1B-3, 7AAAE0, E1 + E2: over water the water's surface unless CSE_RA3_HEIGHTDIE_WATER_OLD=1)
Real RA3GameLogic::getSurfaceToDieAt( const Coord3D &pos, Real ground ) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HEIGHTDIE_WATER_OLD");
	Real waterZ = 0.0f;
	if (RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1') && TheTerrainLogic->isUnderwater( pos.x, pos.y, &waterZ ))
		return waterZ;
	return ground;
}

/// (7AF7F0, E1) Generals' weapons only: RA3Weapon::positionProjectileForLaunch does so itself
Bool RA3GameLogic::sinksExperience( Object *projectile, const Object *launcher ) const
{
	RA3ExperienceTracker *tracker = RA3ObjectExtension::experienceTracker( projectile );
	if (tracker)
		tracker->setExperienceSink( launcher->getID() );
	return tracker != nullptr;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E131 2026-12-01, RI-1 of claude_docs/randint_audit_1130.md 6.2; the user's 11-30 decision): Red Alert 3's
/// Rand_rangeInt (600A80, E2: cmp lo, hi; jl draw; else return lo) draws nothing when lo >= hi and gives lo (t44s E3: 7F042F,
/// 6AD561, 774284 with lo = hi, no draw). Only asked when lo >= hi (the common case pays one compare). The real version is
/// the original's already (600B10: hi - lo <= 0 draws nothing, gives hi). CSE_RA3_RANDINT_EQ_OLD=1: as before (a draw even
/// for (n, n))
Bool RA3GameLogic::drawsForOneValue() const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_RANDINT_EQ_OLD");
	return !RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3GameLogic::onReplayEnd()
{
	RA3Game::gapReport("replay end");
}
