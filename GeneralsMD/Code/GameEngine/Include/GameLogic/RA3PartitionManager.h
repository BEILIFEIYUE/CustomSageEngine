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

// RA3PartitionManager.h -- Red Alert 3's part of the partition manager: its contacts from farther off, what a unit takes as a target by
// itself, what is in the way of a place.

#pragma once

#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3ContactManager.h"
#include "GameLogic/RA3PartitionTree.h"

class AIUpdateInterface;

/**
 * OpenCNC (rules 4, the auto-acquire KindOf package, KQ-3 / R41C-1; IDA round 41 C: 836A80 / 717540, E1; 6FE340 / 6DE760 /
 * 7E51A0, E2) Red Alert 3's rule for what a unit takes by itself (the scans of its target chooser, 836A80, and 8361E0 /
 * 8058D0 / the scripts' find-enemy actions): a target whose template has KindOf 128 NOT_AUTOACQUIRABLE is refused unless it
 * also has 230 AUTO_ACQUIRABLE_BY_AI and the shooter may take it (717540: its StancesBehavior on AGGRESSIVE, its status 143
 * FORCE_ATTACK_MOVING, or a script's ALLOW_AI_AUTOACQUIRE on it, its team or its player: we have none of those scripts,
 * STAND-IN false); any other target is let through, whoever's the shooter is (836A80 does not look at the player's type:
 * 813AE0's human / computer branch is never reached). For a shooter whose template has Red Alert 3's KindOfs (appliesTo) it
 * stands for Generals' PartitionFilterRejectBuildings (AI::findClosestEnemy, AIGuardRetaliateMachine::lookForInnerTarget).
 * GGC_RA3_AUTOACQ_KIND_OLD=1 (or not rules 4): appliesTo false, as before
 */
class PartitionFilterRA3AutoAcquire : public PartitionFilter
{
private:
	Bool m_on;					///< appliesTo(the shooter)
	Bool m_shooterMay;			///< 717540's allowance (230 let through)
	Int m_notAutoBit;			///< 128 and 230 in the current game's KindOf table
	Int m_byAIBit;
public:
	PartitionFilterRA3AutoAcquire(const Object *shooter);
	Bool on() const { return m_on; }
	static Bool appliesTo(const Object *shooter);
protected:
	virtual Bool allow( Object *other ) override;
#if defined(RTS_DEBUG)
	virtual const char* debugGetName() override { return "PartitionFilterRA3AutoAcquire"; }
#endif
};

/** BEE200 (6D6530, 7A8B70; E2): everybody will do, the props too. Without it a query finds none of the KindOf 180 SIMPLE_OBJECT_PROP (parked cars, barriers,
	* trees that are objects): only 54C820 (what a building put down takes away), 784E00 (a prop to look like) and 7A0900 (who is in a dome) have it.
	* GGC_RA3_PART_PROPS_OLD=1: every query finds them */
class PartitionFilterRA3Props : public PartitionFilter
{
public:
	virtual Bool allow( Object * ) override { return TRUE; }
	virtual Bool takesProps() const override { return TRUE; }
#if defined(RTS_DEBUG)
	virtual const char* debugGetName() override { return "PartitionFilterRA3Props"; }
#endif
};

/**
 * The original has three managers for what is one here: the queries' (CE2F9C, "ThePartitionManager": m_tree), the shroud's (CE2FA0,
 * "TheShroudManager": the cells) and the collisions' (CE2FA4, "TheCollisionManager": m_contacts). Each part's switch, set to 1, is
 * PartitionManager's way, shared with Zero Hour; m_tree and m_contacts are kept up all the same
 */
class RA3PartitionManager : public PartitionManager
{
public:
	/// ThePartitionManager in a SAGE game, else nullptr
	static RA3PartitionManager *get();
	virtual ~RA3PartitionManager() override;

	virtual void init() override;
	virtual void update() override;
	virtual void loadPostProcess() override;
	/// the trees and the contacts by themselves, early in the frame: its update then does the cells and the looks only
	void updateContacts();
	static Bool hasOwnContacts();									///< FALSE: the cells find them (GGC_RA3_PART_CONTACT_OLD=1), in update
	void noteMapArea();										///< 995260: the map's border is another one: the queries' area with it
	/// the object has just been made, and the original's constructor was given this place (7C1C90's record +20): the queries find it there at
	/// once. (Ours is made at the origin and moved, and a move counts from the next update.) GGC_RA3_PART_BIRTH_OLD=1: so it is here too
	void madeAt( Object *obj, const Coord3D &at );
	/// (998670) from now on it touches nothing (its place among the contacts, +116, is given up). FALSE: GGC_RA3_TOUCH_NOTHING_OLD=1
	Bool touchesNothing( Object *obj );
	static Bool findsNewborn();
	/// 997820: whose place is in the box and whom the filters take, in the trees' order
	void findInBox( const Region2D &box, PartitionFilter **filters, std::vector<Object *> &found ) const;
	/// 996990: of those the one nearest to a place, by its circle
	Object *findClosestInBox( const Coord3D &at, const Region2D &box, Real radius, PartitionFilter **filters ) const;
	/// D074A4: what nobody has looked at counts as W3DDeviceSettings says. FALSE (GGC_RA3_SHROUD_UNSEEN_OLD=1): as black
	static Bool hasNeverSeenStatus();

	virtual void onRegistered( PartitionData *data ) override;
	virtual void onUnregister( PartitionData *data ) override;
	virtual void onMoved( PartitionData *data ) override;
	virtual void onOwnerMayChange( PartitionData *data ) override;
	virtual Bool findCellsCovered( const GeometryInfo *whole, GeometryType type, Bool isSmall, Real major, Real minor, const Coord3D &pos, Real angle,
		std::vector<PartitionCell *> &cells ) override;		///< 993010

	virtual SimpleObjectIterator *iterateAllObjects( PartitionFilter **filters ) override;		///< 996FC0
	virtual Bool geomCollidesWithGeom( const Coord3D *pos1, const GeometryInfo &geom1, Real angle1, const Coord3D *pos2,
		const GeometryInfo &geom2, Real angle2 ) const override;		///< 9881D0
	virtual Bool isColliding( const Object *a, const Object *b ) const override;		///< 6FBE70 with no frame ahead
	virtual Bool isClearLineOfSightTerrain( const Object *obj, const Coord3D &objPos, const Object *other, const Coord3D &otherPos ) override;	///< 5C63F0

	virtual Bool isHiddenInFog( const Object *obj, Int playerIndex, Bool everSeen ) const override;		///< 6FCD90
	virtual Real getEyeHeight( const Object *obj ) const override;		///< 717F70
	virtual void doShroudReveal( Real centerX, Real centerY, Real radius, PlayerMaskType playerMask, Real eyeHeight ) override;		///< 992960
	virtual void undoShroudReveal( Real centerX, Real centerY, Real radius, PlayerMaskType playerMask, Real eyeHeight ) override;		///< 992A90
	virtual void queueUndoShroudReveal( Real centerX, Real centerY, Real radius, PlayerMaskType playerMask, Real eyeHeight ) override;	///< 992DF0

	virtual void getGridExtent( Region3D *extent ) const override;
	virtual Bool findPositionAround( const Coord3D *center, const FindPositionOptions *options, Coord3D *result ) override;	///< 866350
	virtual PartitionFilter *newAutoAcquireFilter( const Object *shooter ) const override;
	virtual Bool isNearContact( Object *a, Object *b ) const override;
	virtual void onNearContact( Object *a, Object *b ) const override;
	virtual void onContact( Object *a, Object *b ) const override;

protected:
	virtual void afterContacts() const override;
	virtual void findInRange( const Object *obj, const Coord3D *pos, Real maxDist, DistanceCalculationType dc, PartitionFilter **filters,
		IterOrderType order, SimpleObjectIterator *iter ) override;		///< 9970F0
	virtual Object *findClosest( const Object *obj, const Coord3D *pos, Real maxDist, DistanceCalculationType dc, PartitionFilter **filters,
		Real *closestDist, Coord3D *closestVec ) override;						///< 996020
	virtual Bool findsContactsByCells() const override;
	virtual void undoSight( const SightingInfo &sight ) override;

private:
	/// an object's places in m_tree and m_contacts (nullptr: it is not in it): its PartitionData's index entry
	struct Entry
	{
		RA3PartitionTree::Node *node;
		RA3ContactManager::Body *body;
		const Player *player;									///< whose it was when it was put into m_tree
	};

	/// 9917E0: a circle of cells of which each player in the mask has one looker more, or less
	void lookAround( Real centerX, Real centerY, Real radius, PlayerMaskType playerMask, Real eyeHeight, Bool look );
	Bool isClearOver( const Coord3D &from, const Coord3D &to ) const;		///< 8E6F60
	void coverRow( Int fromX, Int toX, Int y, std::vector<PartitionCell *> &cells );		///< 98FFD0
	void coverBox( Real major, Real minor, const Coord3D &pos, Real angle, std::vector<PartitionCell *> &cells );		///< 990A80

	RA3PartitionTree m_tree;
	RA3ContactManager m_contacts;
	Bool m_contactsDone = FALSE;		///< updateContacts has run, update has not yet
	std::vector<Real> m_ground;		///< (9939D0, a cell's +44) the ground's height in the middle of each cell as the map began

	/// 8645F0: whether the place at that distance and angle from center will do
	Bool tryPosition( const Coord3D &center, Real dist, Real angle, const FindPositionOptions &options, Coord3D *result );
	static Bool groundWillDo( const Coord3D &pos, Int layer, const FindPositionOptions &options );	///< (8645F0) its cliff, its cell, its water
	Bool isFree( const Coord3D &pos, Real angle, const FindPositionOptions &options );				///< (8645F0) nothing in the way
	Bool isInTheWay( const Object *obj, const FindPositionOptions &options ) const;		///< (8645F0) an object standing there
	static Bool isTiberium( const Object *obj );
	static Bool isNoBlocker( const Object *obj );
	Bool mayReach( const Object *obj, const AIUpdateInterface *ai, const Coord3D &pos ) const;
};
