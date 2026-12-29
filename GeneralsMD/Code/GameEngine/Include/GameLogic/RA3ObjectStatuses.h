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

// ---------------------------------------------------------------------------
// RA3ObjectStatuses.h -- Non-module per-Object Red Alert 3 / SAGE 2.0 native
// ObjectStatus storage, timed model conditions, timed statuses, shield/leech
// body lists, and static query/mutation facade (RA3WeaponStatuses).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Damage.h"
#include <utility>
#include <vector>

class Object;
class Xfer;

//-------------------------------------------------------------------------------------------------
class RA3WeaponStatuses
{
public:
	explicit RA3WeaponStatuses(Object *obj);
	~RA3WeaponStatuses();

	static void initForObject(Object *obj);
	static void destroyForObject(Object *obj);
	static void tickActive(UnsignedInt now);
	static void clearActive();

	static Bool set(Object *obj, const char *status, Bool on);
	static void takeAllOff(Object *obj);	///< (727530 with the object's own statuses) each it has, off
	/// a status the data names, on or off: its bit here and, where the engine does not keep it itself (mirrorsToEngine), the
	/// engine's of that name
	static void setByData(Object *obj, const char *status, Bool on);
	static Bool isOn(const Object *obj, const char *status);
	/// the model states the original's modules set by themselves: ATTACHED, HIT_REACTION, REACT_1..3. GGC_RA3_REACTION_STATES_OLD=1: not
	static Bool setsReactionStates();
	/// whether it has a status the data names: isOn, or for an object with no statuses of its own the engine's of that name
	static Bool has(const Object *obj, const char *status);
	static Bool isOnForWeaponSlot(const Object *obj, const char *status);
	static Bool isOn(const Object *obj, Int index);
	static void setByEngine(Object *obj, const char *status, Bool on);
	static Bool engineStatuses();
	static Bool mirrorsToEngine(Int engineBit);
	/// the engine's bit that is all there is of a status, -1: it is kept here (or in both places, as before)
	static Int onlyInEngine(Int index);
	static Int statusIndex(const char *status);

	Int slotOf(const char *status) const;

	static Bool setTimedCondition(Object *obj, Int condition, UnsignedInt until);
	static Bool setTimedStatus(Object *obj, Int index, UnsignedInt from, UnsignedInt until);
	/// 0x6332D5 (CC3 E2) / 0x76CC20 (RA3 E2): extends an existing timed status or adds one for
	/// durationFrames if the status is not already permanently active on obj.
	static Bool addOrExtendTimedStatus(Object *obj, const char *status, UnsignedInt durationFrames);

	static void setRA3PowersOnlyLow(Object *obj, Bool low);
	static Bool isRA3PowersOnlyLow(const Object *obj);

	static void protectorAdd(Object *obj, ObjectID protector);
	static void protectorRemove(Object *obj, ObjectID protector);
	static const std::vector<ObjectID> *protectors(const Object *obj);

	static void turnedToSet(Object *obj, ObjectID armor, UnsignedInt frame);
	static ObjectID turnedTo(const Object *obj, UnsignedInt *frame);

	static void ra3LeecherAdd(Object *obj, ObjectID leecher);
	static void ra3LeecherRemove(Object *obj, ObjectID leecher);
	static const std::vector<ObjectID> *ra3Leechers(const Object *obj);
	static void ra3LeechQueue(Object *obj, const DamageInfoInput &in, UnsignedInt due);
	/// (78E360) the places (RA3WeaponTemplateStore::ra3TakeOrder) of its leeched hits that are due; those of one place dealt
	static void ra3DueLeeched(const Object *obj, UnsignedInt now, std::vector<UnsignedInt> &places);
	static void ra3LeechDeliverOne(Object *obj, UnsignedInt place, UnsignedInt now);

	// Non-module Mirage-field / InvisibilityBroadcast per-object state (replaces synthetic StealthUpdate)
	static void grantFieldInvisibility(Object *obj, UnsignedInt frames);
	static void revokeFieldInvisibility(Object *obj);
	static void markFieldInvisibilityDetected(Object *obj, UnsignedInt numFrames);
	static Bool hasFieldInvisibilityGrant(const Object *obj);
	static Real getFieldInvisibilityFriendlyOpacity(const Object *obj);

	void xfer(Xfer *xfer);

private:
	void registerActive();
	Bool hasActiveTimers() const;
	void tickOne(UnsignedInt now);
	void ra3LeechDeliver(UnsignedInt now);
	void ra3LeechDeal(const DamageInfoInput &in, UnsignedInt now);
	void tickFieldInvisibility(UnsignedInt now);
	Bool allowedToFieldStealth() const;
	void noteFieldSeen(UnsignedInt now);
	Bool fieldReinvisWaits(UnsignedInt now) const;

	enum { STATUS_WORDS = 8 };
	Object *m_obj = nullptr;
	UnsignedInt m_on[STATUS_WORDS];
	std::vector<std::pair<Int, UnsignedInt> > m_timedConditions;
	struct TimedStatus { Int index = 0; UnsignedInt from = 0; UnsignedInt until = 0; Bool started = FALSE; };
	std::vector<TimedStatus> m_timedStatuses;
	Bool m_powersOnlyLow = FALSE;
	std::vector<ObjectID> m_ra3Protectors;
	ObjectID m_ra3TurnedTo = INVALID_ID;
	UnsignedInt m_ra3TurnedFrame = 0;
	std::vector<ObjectID> m_ra3Leechers;
	struct RA3LeechHit { UnsignedInt due = 0; DamageInfoInput in; UnsignedInt place = 1; };
	std::vector<RA3LeechHit> m_ra3LeechHits;
	Bool m_fieldInvisEnabled = FALSE;
	UnsignedInt m_fieldInvisFrames = 0;
	UnsignedInt m_fieldInvisReinvisFrame = 0;
	UnsignedInt m_fieldInvisDetectionExpiresFrame = 0;
	Real m_fieldInvisPulsePhase = 0.0f;
	Bool m_inActiveList = FALSE;
};
