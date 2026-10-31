/*
**	Command & Conquer Generals Zero Hour(tm) / OpenCNC
**	Navigation redesign, Phase 1 (P1-S2): ORCA continuous steering layer.
**
**	See NAVIGATION-REDESIGN.md section 3.3/4. A per-frame pass, run after the AI
**	updates and before physics, that solves mutual velocity obstacles (RVO2) for
**	the ground units that have a path, replacing the spring-repulsion local
**	avoidance. Gated by OpenCNCRules::pathPart(PATH_STEERING) (the rules'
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

private:
	class Impl;                 // hides the RVO2 types from the rest of the engine
	Impl *m_impl = nullptr;
	Int m_agentCount = 0;
	Bool m_needsObstacleRebuild = false;	///< P1-S3: an obstacle went away: rebuild the RVO set
	std::vector<ObjectID> m_obstacleIds;	///< P1-S3: survives a rebuild of the RVO set
	std::map<ObjectID, Int> m_appliedFrame;	///< Audit B1: ObjectID -> the frame it was last steered (presence = applied this frame)

	void parkAgent(size_t ndx);	///< Audit A1: keep a freed RVO agent out of everyone's solve
	void retireAgent(ObjectID id);	///< Audit A1: unregisterUnit's body, shared with the update() sync loop

	void buildTerrainObstacles();	///< P1-S3: cliff edges as line obstacles, once per map
	void rebuildObstacleSet();	///< P1-S3: fresh RVO simulator, then terrain + structures again
	void applySolvedVelocities();	///< P1-S4: grid-check then motive-force the solved velocities
};

/// The one steering system (created by GameLogic::init, see SteeringSystem.cpp).
extern SteeringSystem *TheSteering;
