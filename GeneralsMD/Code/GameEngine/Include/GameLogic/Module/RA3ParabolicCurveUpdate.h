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

#pragma once

#include "GameLogic/Damage.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class FXList;
class WeaponTemplate;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3ParabolicCurveUpdateModuleData : public UpdateModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p) { UpdateModuleData::buildFieldParse(p); }
};

//-------------------------------------------------------------------------------------------------
class RA3ParabolicCurveUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ParabolicCurveUpdate, "RA3ParabolicCurveUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ParabolicCurveUpdate, RA3ParabolicCurveUpdateModuleData )

public:
	struct Flight
	{
		Coord3D target;            ///< where it strikes (the offset in)
		ObjectID targetID = INVALID_ID;   ///< followed while it lives (TrackTarget)
		Coord3D offset;            ///< (from the followed object: forward, to the left)
		Real dirX = 1, dirY = 0;   ///< the way it flies
		UnsignedInt delay = 0;     ///< frames out of play first
		UnsignedInt approach = 1;  ///< frames from the start to the target
		Real startDistance = 0, endDistance = 0;
		Real cruiseHeight = 0, attackHeight = 0;
	};

	RA3ParabolicCurveUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static RA3ParabolicCurveUpdate *of(const Object *obj);
	/// it starts at the beginning of its curve (placed there), out of play for the delay
	void launch(const Flight &f);

	/// the object an at-object power is used on (OCLSpecialPower sets it while it makes its OCL; INVALID_ID otherwise)
	static ObjectID powerTarget() { return s_powerTarget; }
	static void setPowerTarget(ObjectID id) { s_powerTarget = id; }

	/// OpenCNC (rules 4, E146 12-04, spec A: r46_result_A 2-(a); 746C60 / 73D8E0 / 7B9F60 / 7576E0, E1 + E2; claude_docs/chronopkg_1204.md)
	/// the original's curve (a Red Alert 3 game of rules 4, GGC_RA3_PP_CURVE_OLD not 1): the target (T), the place it comes from (S:
	/// PPW-2's nearest construction yard not made, the power's way or its maker's place: STAND-IN), the OCL's seconds and rolls
	struct RA3Curve
	{
		Coord3D target, source, offset;
		ObjectID targetID = INVALID_ID;
		Real initialDelay = 0, approachTime = 1, startDistance = 0, endDistance = 0, cruiseHeight = 0, attackHeight = 0;
		Real approachRoll = 0, leaveRoll = 0;
	};
	static Bool ra3CurveOn();
	/// 73D8E0: its curve worked out, its first wake InitialDelay later (it waits where it was made)
	void ra3Launch(const RA3Curve &c);

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;

private:
	enum Phase { WAITING, APPROACHING, LEAVING, AWAY, DONE };
	void setOutOfPlay(Bool on);
	Real heightAt(Real groundZ) const;

	static ObjectID s_powerTarget;

	Flight m_flight;
	Int m_phase;
	UnsignedInt m_startFrame;
	Real m_speed;       ///< a frame
	Real m_progress;    ///< APPROACHING: how far it is from the start (of StartDistance); LEAVING: past the target
	Real m_groundZ;     ///< the target's ground
	UnsignedInt m_awayFrames;
	// OpenCNC (rules 4, E146 12-04, spec A) the original's curve (ParabolicCurveUpdate +0x24..+0xA0)
	UpdateSleepTime ra3Update();
	Bool ra3GiveUp() const;
	void ra3HandWeapon(Bool giveUp);
	Bool m_ra3On;
	Coord3D m_ra3T;          ///< +0x24 the target (its z the water's or the ground's)
	Coord3D m_ra3P;          ///< +0x6C where it is
	Coord3D m_ra3V;          ///< +0x78 its step
	Coord3D m_ra3Q;          ///< +0x84 where it was
	Real m_ra3Total;         ///< +0x90 |P1 - P0|
	Real m_ra3Turn;          ///< +0x94 |T - P0| / the total
	Real m_ra3Dist;          ///< +0x98 how far it went
	Real m_ra3Step;          ///< +0x9C |T - P0| / (15 x ApproachTime)
	Real m_ra3Cruise, m_ra3Attack, m_ra3ApproachRoll, m_ra3LeaveRoll;
	ObjectID m_ra3Target;    ///< +0x48 (TRACK_TARGET_OBJECT)
	Bool m_ra3Handed;        ///< +0xA0 its target handed to its weapon
	UnsignedByte m_ra3HandAge = 0;   ///< (rules 4, E259 12-14, PP_CURVE_HAND_REACH) its updates since the hand (up to 2: the shot)
};

