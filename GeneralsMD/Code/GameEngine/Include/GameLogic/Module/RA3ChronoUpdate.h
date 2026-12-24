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

#include "GameLogic/Module/SageChronoSpecialPower.h"
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3ChronoUpdateModuleData : public UpdateModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p) { UpdateModuleData::buildFieldParse(p); }
};

//-------------------------------------------------------------------------------------------------
class RA3ChronoUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ChronoUpdate, "RA3ChronoUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ChronoUpdate, RA3ChronoUpdateModuleData )

public:
	RA3ChronoUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static RA3ChronoUpdate *of(const Object *obj);
	/// these leave play after `delay` frames and come back `duration` frames later (`by`: the power, for what happens
	/// when they arrive)
	void startRift(const std::vector<ObjectID> &ids, UnsignedInt delay, UnsignedInt duration, const SageChronoSpecialPower *by);
	/// a and b change places after `delay` frames
	void startSwap(ObjectID a, ObjectID b, UnsignedInt delay, const SageChronoSpecialPower *by);
	/// a goes to `to` after `delay` frames (the ones sent in the same frame by the same power arrive together)
	void startMove(ObjectID a, const Coord3D &to, UnsignedInt delay, const SageChronoSpecialPower *by);
	/// OpenCNC (rules 4, E146 12-04, r45 2.2: 76BD10 / 7B62D0 -> 6ED260) the original's teleport: A (where from), B (where to), `by` the
	/// power whose data it is; its first wake InitialDelay later (7D4ED0: the store's list gone), the second DelayTime after (7D4740:
	/// back at their places - A + B)
	void ra3StartTeleport(const Coord3D &a, const Coord3D &b, const SageChronoSpecialPower *by);
	/// awake now (a store of its object has markers to keep: SageChronoSpecialPower::ra3TendMarkers)
	void ra3WakeNow();

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

private:
	enum Kind { RIFT_LEAVE, RIFT_RETURN, SWAP, MOVE, RA3_TELEPORT };	// (rules 4, E146 12-04: RA3_TELEPORT)
	struct Job
	{
		Int kind = RIFT_LEAVE;
		UnsignedInt frame = 0;
		UnsignedInt duration = 0;      ///< RIFT_LEAVE: how long they stay away
		std::vector<ObjectID> ids;
		std::vector<Bool> wasIndestructible;
		Coord3D to;
		Int link = 0;                  ///< the power's LinkID and Mode (SageChronoSpecialPower::find)
		Int mode = 0;
		Coord3D from;                  ///< (RA3_TELEPORT) A
		Int stage = 0;                 ///< (RA3_TELEPORT) 0: the first wake to come, 1: the second
		ObjectID partner = INVALID_ID; ///< (RA3_TELEPORT) the swap's second (it goes to A)
	};
	static void setOutOfTime(Object *o, Bool on);
	/// what arrived together (sent there, or back from out of time) and what is there: InstaKillFilter (sent), Telefrag
	void arrived(const std::vector<ObjectID> &ids, Int link, Int mode, Bool sent);
	/// (rules 4, E146 12-04) 7D4ED0 (FALSE: done) and 7D4740 with 7D9E50's end
	Bool ra3FirstWake(Job &j, UnsignedInt now);
	void ra3SecondWake(Job &j);
	static void ra3Vanish(Job &j, Object *o);
	static void ra3Appear(Object *o, const Coord3D &to, UnsignedInt frames, Bool wasIndestructible);
	Bool m_ra3InUpdate = FALSE;    ///< (not saved) TRUE while its update runs (ra3WakeNow: nothing then)

	std::vector<Job> m_jobs;
};
