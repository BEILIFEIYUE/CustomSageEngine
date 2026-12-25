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

class RA3PartitionManager : public PartitionManager
{
public:
	virtual void getGridExtent( Region3D *extent ) const override;
	virtual Bool findPositionAround( const Coord3D *center, const FindPositionOptions *options, Coord3D *result ) override;	///< 866350
	virtual PartitionFilter *newAutoAcquireFilter( const Object *shooter ) const override;
	virtual Bool isNearContact( Object *a, Object *b ) const override;
	virtual void onNearContact( Object *a, Object *b ) const override;
	virtual void onContact( Object *a, Object *b ) const override;

protected:
	virtual void afterContacts() const override;

private:
	/// 8645F0: whether the place at that distance and angle from center will do
	Bool tryPosition( const Coord3D &center, Real dist, Real angle, const FindPositionOptions &options, Coord3D *result );
	Bool isInTheWay( const Object *obj, const FindPositionOptions &options ) const;		///< (8645F0) an object standing there
	static Bool isTiberium( const Object *obj );
	static Bool isNoBlocker( const Object *obj );
	Bool mayReach( const Object *obj, const AIUpdateInterface *ai, const Coord3D &pos ) const;
};
