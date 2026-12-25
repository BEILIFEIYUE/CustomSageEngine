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

// RA3ContactManager.h -- Red Alert 3's collision manager (CE2FA4, "TheCollisionManager": 9987B0's 49264 bytes): which objects meet, and
// their onCollide.
//
// Each object has a box, its bounding circle's round where it will be in two frames; the boxes' ends are kept sorted along x and y (997DA0:
// two ways, not the height). Two whose boxes overlap both ways, and whose kinds may meet (6FD080), are a contact as long as they do; of
// each contact it is asked once, and again after one of the two has moved, whether their shapes meet two frames ahead (6FBE70), and as
// long as they do both are told, every frame. The contacts go by 1171 lists, by the two objects' IDs, the last one first; the object of
// the smaller ID is told first. (E1: 997890 - 999000; E2: 998880, 994340)
//
// Command & Conquer 3 1.9 has the same manager (7FBCAC, 8016DB, 801945, 80172C, E1; Kane's Wrath 1.2's 84A9DC, 850558, 8507C2, 8505A9 are
// the same code), but its objects answer otherwise: boxes and shapes where they are now, other groups (5E01FE), its own test of the heights
// (80E1F0), and each is told unless it has NO_COLLISIONS itself (5EE2A8). Not here: two allied vehicles that touch do not meet while the
// first may stand where it is (5DF45E, 709C88: its cells' units, by rules that are not 69D240's).

#pragma once

#include <unordered_map>
#include <vector>

#include "Lib/BaseType.h"

class Object;

class RA3ContactManager
{
public:
	struct Body;
	struct Pair;

	/// one end of a body's box along x or y
	struct End
	{
		End *prev, *next;
		Body *body;
		Bool isMax;
		Real at;
	};

	struct Body
	{
		Object *object;				///< nullptr: it is gone, and so will this be
		Bool going;						///< taken out while the contacts were handled: gone at the next update
		UnsignedInt id;
		UnsignedShort group;	///< (6FD080's low word) 0: it meets nothing
		UnsignedShort shuns;	///< (its high word) the groups it does not meet
		Bool placed;					///< its ends are among the others
		End ends[2][2];				///< [x or y][min, max]
		Body *next, **link;							///< all of them, the last one first
		Body *nextMoved, **linkMoved;		///< linkMoved nullptr: it has not moved
		Body *nextOpen, **linkOpen;			///< while the ends are gone through: those begun and not ended
		Pair *pairs;
	};

	/// two bodies whose boxes overlap one way (1) or both (2)
	struct Pair
	{
		Body *body[2];				///< the smaller ID first
		Int ways;
		Pair *next[2], **link[2];		///< in each body's list
		Int state;						///< of a contact: NOT_ASKED, MEET, APART
		Pair *nextContact, **linkContact;	///< nullptr: not a contact
	};

	RA3ContactManager();
	~RA3ContactManager();
	RA3ContactManager( const RA3ContactManager & ) = delete;
	RA3ContactManager &operator=( const RA3ContactManager & ) = delete;

	Body *add( Object *object );				///< 997B90
	void remove( Body *body );					///< 998550
	void noteMoved( Body *body );				///< 997990
	void update();											///< 999000
	void rebuild();											///< (ours, after a load) every body as if it had just come, with its object's ID

	/// 6FC830, 1.9's 5DF8E6: whether the object takes part at all
	static Bool takesPart( const Object *object );
	/// 6FBE70: whether their shapes meet so many frames ahead, each going on the way it faces at its locomotor's speed
	static Bool meet( const Object *a, const Object *b, Int frames );

private:
	enum { WAYS = 2, CONTACT_LISTS = 1171 };
	enum { NOT_ASKED = 0, MEET = 1, APART = 2 };

	void askAgain();										///< 998010
	void findContacts();								///< 998880
	void tellContacts();								///< 9980E0

	Int box( Body *body );							///< 997E60: its ends' places; what the move costs
	void insertEnds( Body *body );
	void takeOutEnds( Body *body );
	void destroy( Body *body );					///< 997DD0
	void unlinkMoved( Body *body );

	void join( Body *a, Body *b );			///< 998680: they overlap one way more
	void part( Body *a, Body *b );			///< 998390: one way less
	void removePairs( Body *body );			///< 998490
	void freePair( Pair *pair );
	void addContact( Pair *pair );			///< 9985E0
	void removeContact( Pair *pair );		///< 9982B0
	void sortAll();											///< 9979C0 and the sweep after it
	void sortAgain();

	static UnsignedInt groupsOf( const Object *object );		///< 6FD080, 1.9's 5E01FE

	Body *m_all;
	Int m_count;
	Body *m_moved;
	End *m_ends[WAYS];
	std::unordered_map<UnsignedInt64, Pair *> m_pairs;		///< by the two IDs (only asked, never gone through)
	Pair *m_contacts[CONTACT_LISTS];
	Pair *m_nextContact;				///< the one tellContacts goes on with
	Bool m_updating;
	Bool m_unsorted = TRUE;			///< (+49260) no update has been yet: the ends are only gathered, then all sorted
};
