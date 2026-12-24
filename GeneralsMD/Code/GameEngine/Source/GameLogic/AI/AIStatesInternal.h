// The parts of Generals' AI states shared by AIStates.cpp and SageAIStates.cpp
#pragma once

Bool outOfWeaponRangeObjectSage( State *thisState, void* userData );
Bool isSamePosition( const Coord3D *ourPos, const Coord3D *prevTargetPos, const Coord3D *curTargetPos );
Bool canPursue( Object *source, Weapon *weapon, Object *victim );

#define IDLE_COUNTDOWN_DELAY ((UnsignedInt)(LOGICFRAMES_PER_SECOND * 2))
