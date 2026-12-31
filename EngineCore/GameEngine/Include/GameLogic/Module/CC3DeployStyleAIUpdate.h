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

// CC3DeployStyleAIUpdate.h -- Command & Conquer 3's units that unpack to fight (DeployStyleAIUpdate, 1.9: the Juggernaut)
// Told to attack, it goes within reach, unpacks (UnpackTime: DEPLOYING, then DEPLOYED), fires, and packs up when that is over
// (PackTime, TEMPORARILY_BUSY): AttackDeployMachine, 59C537. Told something else while it is unpacked, it packs up first; what
// it was told waits (61B22D). Once its attack is cut short it stays unpacked, till it is told something.
// Not here: the guard's machine has the two states of its own (59BBDE, 102 and 106; ours attacks through the same attack state),
// and the condition for fast ones and those that cannot move whose target is about to be out of reach (595B9A)

#pragma once

#include "GameLogic/Module/RA3DeployStyleAIUpdate.h"

class SageAIAttackState;
class SageAttackStateMachine;
class State;
class StateMachine;

//-------------------------------------------------------------------------------------------------
class CC3DeployStyleAIUpdate : public RA3DeployStyleAIUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3DeployStyleAIUpdate, "CC3DeployStyleAIUpdate" )
	MAKE_CC3_MODULE_MACRO( CC3DeployStyleAIUpdate )

public:
	CC3DeployStyleAIUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's AI, if it is one of these
	static CC3DeployStyleAIUpdate *of( const Object *obj );
	/// (59D9E3, 59D6CB) the machine of an attack of one of these; nullptr: another object's, the usual one
	static SageAttackStateMachine *makeAttackMachine( Object *owner, SageAIAttackState *attack, Bool follow, Bool attackingObject, Bool forceAttacking );
	/// (59838D) that machine goes on once the victim is dead: it packs up
	static Bool packsUpAfter( const SageAttackStateMachine *machine );
	/// the root state 82 (84 in Command & Conquer 3): packing up
	static State *makeUnDeployState( StateMachine *machine );

	/// (58C368) nothing of it runs till then; 0: it does again
	void setPacking( UnsignedInt until );

	virtual void aiDoCommand( const AICommandParms *parms ) override;

private:
	Bool staysFor( const AICommandParms *parms ) const;
};
