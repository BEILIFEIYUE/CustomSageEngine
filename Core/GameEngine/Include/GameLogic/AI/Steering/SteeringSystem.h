/*
**	Command & Conquer Generals Zero Hour(tm) / CustomSageEngine
**	Navigation redesign, Phase 1 (P1-S2): ORCA continuous steering layer.
**
**	See NAVIGATION-REDESIGN.md section 3.3/4. A per-frame pass, run after the AI
**	updates and before physics, that solves mutual velocity obstacles (RVO2) for
**	the ground units that have a path, replacing the spring-repulsion local
**	avoidance. The solved velocities act through the locomotors (B2): the next
**	frame's doLocomotor bends its goal and caps its speed with them.
**	Gated by CustomSageRules::pathPart(PATH_STEERING) (the rules'
**	FEATURE_NEW_PATHFINDING; -ra3steering for tests on one machine): off by
**	default, the engine behaves exactly as before.
**
**	P1-S2 status: skeleton. Registration, agent sync, RVO stepping and desired
**	velocities work; the solved velocities are NOT yet applied to the units
**	(that is P1-S4, with the arbitration rules), so enabling the flag changes
**	nothing in behaviour yet.
*/

#pragma once

#include "Common/GameType.h"

#include <map>
#include <vector>

class Object;

class SteeringSystem
{
public:
	SteeringSystem();
	~SteeringSystem();

	/// Zeroes everything (new map). Recreates the RVO simulator.
	void reset();

	/// One logic frame. Called from GameLogic::update after the AI pass
	/// (flag off: returns immediately, zero cost).
	void update();

	/// The given moving ground unit takes part (called from
	/// AIUpdateInterface::doLocomotor; cheap when already registered).
	void registerUnit(const Object *obj);

	/// The unit left the game / stopped moving.
	void unregisterUnit(ObjectID id);

	/// (C1) Not used by default: RVO2 avoids units only (structures and cliffs
	/// are the path's and the grid probe's; CSE_STEER_OBSTACLES=1 as before).
	/// P1-S3: a structure's real footprint as a static obstacle polygon (a
	/// rotated box's four true corners; a circle as a 12-gon). Called from
	/// Pathfinder::classifyObjectFootprint (insert=true/false); the object
	/// must not move between the two, same as the pathfind map.
	void registerObstacle(const Object *obj);
	void unregisterObstacle(ObjectID id);

	Bool isEnabled() const;

	/// Debug: how many agents took part in the last frame.
	Int getAgentCount() const { return m_agentCount; }

	/// P1-S4: is this unit driven by the steering layer this frame? (Physics
	/// skips its spring repulsion for it: one layer of avoidance only.)
	Bool isSteered(ObjectID id) const;

	/// (B2, pathfinding bug 1) AIUpdateInterface::doLocomotor, before its
	/// locomotor moves the unit along its path: the last frame's solved velocity
	/// for this unit, if any, turns goalPos round the unit onto the solved
	/// direction (same distance) and caps speed (per frame) by the solved speed.
	/// The locomotor then drives the unit as always. Returns whether it did
	/// (the unit then counts as steered this frame).
	Bool steerLocomotorGoal(const Object *obj, Coord3D &goalPos, Real &speed);

private:
	class Impl;                 // hides the RVO2 types from the rest of the engine
	Impl *m_impl = nullptr;
	Int m_agentCount = 0;
	Bool m_needsObstacleRebuild = false;	///< P1-S3: an obstacle went away: rebuild the RVO set
	std::vector<ObjectID> m_obstacleIds;	///< P1-S3: survives a rebuild of the RVO set
	std::map<ObjectID, Int> m_appliedFrame;	///< Audit B1: ObjectID -> the frame it was last steered (presence = applied this frame)

	/// (B2) a solved velocity (per frame) waiting for the unit's next doLocomotor
	struct Solved
	{
		Real vx, vy;
		UnsignedInt frame;	///< the frame it was solved in
	};
	std::map<ObjectID, Solved> m_solved;

	/// (B2) what this frame's doLocomotor wanted for the unit: the locomotor's goal point on the path and its speed (per
	/// frame), before the steering bent them; the steering's preferred velocity
	struct Intent
	{
		Real gx, gy, speed;
		UnsignedInt frame;
	};
	std::map<ObjectID, Intent> m_intent;
	Bool m_obstaclesDirty = false;	///< (B2) RVO2's obstacle tree is rebuilt once a frame, before the solve

	void parkAgent(size_t ndx);	///< Audit A1: keep a freed RVO agent out of everyone's solve
	void retireAgent(ObjectID id);	///< Audit A1: unregisterUnit's body, shared with the update() sync loop

	void buildTerrainObstacles();	///< P1-S3: cliff edges as line obstacles, once per map
	void rebuildObstacleSet();	///< P1-S3: fresh RVO simulator, then terrain + structures again
	void storeSolvedVelocities();	///< P1-S4 / B2: turn-cone and grid-check the solved velocities, keep them for doLocomotor
};

/// The one steering system (created by GameLogic::init, see SteeringSystem.cpp).
extern SteeringSystem *TheSteering;
