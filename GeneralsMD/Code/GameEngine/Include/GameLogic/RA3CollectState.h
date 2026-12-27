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

// RA3CollectState.h -- Red Alert 3's way to a crate: only a unit sent to fetch it gets it, one that walks over it does not.

#pragma once

#include "Common/GameType.h"
#include "GameLogic/SageAIStates.h"
#include "GameLogic/SageFsm.h"

class Object;

/// 55 AIMoveToAndCollectState (vtable C57CF0: enter 8208F0, update 8089F0, cleanup 8138C0; E1)
class RA3CollectState : public SageAIInternalMoveToState
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3CollectState, "RA3CollectState")
public:
	RA3CollectState( StateMachine *machine ) : SageAIInternalMoveToState( machine, "AIMoveToAndCollectState" ) { }
	virtual StateReturnType onEnter() override;
	virtual StateReturnType update() override;
	virtual void onExit( StateExitType status ) override;

protected:
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:
	ObjectID m_crate = INVALID_ID;		///< the one that expects us
};
EMPTY_DTOR(RA3CollectState)

namespace RA3Collect
{
	State *makeState( StateMachine *machine, const SageFsm::StateDef &def );

	/// the state is in the machines' tables (RA3FsmTable tells): until then every crate goes to whoever touches it.
	/// GGC_RA3_CRATE_COLLECT_OLD=1: always
	void setBuilt();
	Bool on();

	Bool isCrate( const Object *obj );
	/// (command 62, 76DF00) it goes and fetches the crate. FALSE: not a crate, or one that cannot be sent
	Bool send( Object *unit, Object *crate, CommandSourceType source );
}
