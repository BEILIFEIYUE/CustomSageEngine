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

#include "Common/AsciiString.h"
#include "Common/GameType.h"
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

class DamageInfo;
class Object;
class Player;
class ThingTemplate;
class Xfer;

//-------------------------------------------------------------------------------------------------
// RA3ConstructionQueue -- non-module structure-building queue helper owned by RA3ProductionUpdate
//-------------------------------------------------------------------------------------------------
class RA3ConstructionQueue
{
public:
	enum { MAX_QUEUES = 4 };
	enum State { NONE, BUILDING, READY };

	RA3ConstructionQueue( Object *owner, const std::vector<AsciiString> &queues );
	~RA3ConstructionQueue();

	Object *getObject() const { return m_owner; }
	Bool isAwake() const { return m_awake; }
	void wake() { m_awake = TRUE; }
	void stepUpdate();

	static RA3ConstructionQueue *of( const Object *obj );
	static Bool ra3YardPayOn();
	static Bool ra3YardUnpackOn();
	static Bool instantBuildPlaceOn();
	const char *ra3LeftClick( const ThingTemplate *what );

	const char *start( const ThingTemplate *what );
	const char *whyNot( const ThingTemplate *what, Int *slotIndex = nullptr ) const;
	const char *place( const ThingTemplate *what, const Coord3D &pos, Real angle, Object **placed );
	const char *whyNotHere( const ThingTemplate *what, const Coord3D &pos, Real angle ) const;
	const char *placeLine( const ThingTemplate *what, const Coord3D &from, const Coord3D &to, Object **first, Int *count );
	State stateOf( const ThingTemplate *what, Real *progress = nullptr ) const;
	const char *cancel( const ThingTemplate *what );
	void cancelAll();
	void cancelQueue( const AsciiString &type );		///< what is in the one of that type
	void refreshConstructing();
	const char *hold( const ThingTemplate *what, Bool onHold );
	Bool isOnHold( const ThingTemplate *what ) const;
	Bool mainBusy() const { return m_slotCount > 0 && m_slots[0].what != nullptr; }
	Int queueCount() const { return m_slotCount; }
	const AsciiString &queueName( Int i ) const { return m_slots[i].queue; }
	const ThingTemplate *queueWhat( Int i, Real *progress = nullptr, Bool *held = nullptr, Bool withPlaced = FALSE ) const;

	UpdateSleepTime update();
	void onDie( const DamageInfo *damageInfo );
	static void noteDisabled( Object *yard, DisabledType type, Bool on );		///< 7CE7A0, 757CD0
	static void placedIsUp( const Object *b );									///< 7591B0: it has unpacked
	static Bool takesHalt( const Object *building, Bool halt );				///< 741020, 7410F0: its yard's list has seen to it
	void xfer( Xfer *xfer );

private:
	struct Slot
	{
		AsciiString queue;
		const ThingTemplate *what;
		Real progress;
		Bool held;
		Real ra3P = 0.0f;
		Bool ra3Done = FALSE;		///< (SAVE, version 6; the entry's +77) it was done in the frame before
		UnsignedInt ra3Cost = 0;
		UnsignedInt ra3Paid = 0;
		ObjectID ra3Placed = INVALID_ID;
		UnsignedInt ra3Entry = 0;
		UnsignedInt ra3Gate = 0;
		UnsignedInt ra3NextEntry = 0;
		Bool ra3Lost = FALSE;		///< (SAVE, version 7) its building was destroyed as it went up: it can be put down again, and only that
	};
	Object *m_owner;
	Bool m_awake;
	Slot m_slots[MAX_QUEUES];
	Int m_slotCount;
	UnsignedInt m_ra3StepFrame = ~0u;
	Bool m_outOfWork = FALSE;		///< (SAVE, version 5; its ProductionUpdate's +308) noteDisabled

	UpdateSleepTime ra3Update();
	Bool ra3HasWork() const;
	void ra3StepQueues();
	void ra3StepPlaced( Slot &s, Player *player );
	void ra3StepQueuesOld();
	void ra3StepPlacedOld( Slot &s, Player *player );
	Bool isCurrent( const Slot &s ) const;
	Bool mayGoOn( Slot &s, const Player *player );
	Bool payFor( Slot &s, Real percent, Player *player );
	void settleDone( Slot &s, const Player *player );
	static void haltPlaced( Object *b, Bool halt );
	Bool hold757( const ThingTemplate *what, Bool halt );
	Bool ra3PlacedPaused( const Slot &s ) const;
	Slot *ra3SlotFor( const ThingTemplate *what );
	const char *ra3RightClick( Slot &s );
	Bool ra3Resume757( const ThingTemplate *what );
	void ra3Cancel( Slot &s, Int a, Bool ordered = TRUE );
	void ra3CancelOrPause( Slot &s, Int a, Bool ordered = TRUE );
	static void ra3ClearSlot( Slot &s );
	static Bool keepsLost();
	void leave( Slot &s );
	void tellFinished( const Slot &s ) const;
};
