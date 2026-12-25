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

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/PerfStats.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/ResourceGatheringManager.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AssistedPlacementBehavior.h"
#include "GameLogic/Module/RA3AssistedPlacementInfoBehavior.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3QueueDockBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "Common/StateMachine.h"

#include <stdio.h>

namespace
{

enum { RA3_MAX_QUEUE_BONES = 28 };		///< (7047A0) no line has more places

void queueDockLog( const Object *dock, const char *what, const Object *docker )
{
	static const bool log = getenv("GGC_RA3_DOCK_LOG") && getenv("GGC_RA3_DOCK_LOG")[0] == '1';
	if ( log && dock && docker )
		fprintf( stderr, "ra3dock: frame %u %s: %s (id %u) %s at %.0f,%.0f facing %.0f\n", TheGameLogic->getFrame(),
			dock->getTemplate()->getName().str(), docker->getTemplate()->getName().str(), (unsigned)docker->getID(), what,
			docker->getPosition()->x, docker->getPosition()->y, docker->getOrientation() * 180.0f / PI );
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool RA3QueueDockBehavior::isOld()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_QUEUE_DOCK_OLD");
	return !RA3Pathfinder::ra3Rules4Game() || ( v != nullptr && v[0] == '1' );
}

Bool RA3QueueDockBehavior::ra3RefineLog()
{
	static const Bool log = getenv( "GGC_RA3_REFINE_LOG" ) != nullptr && getenv( "GGC_RA3_REFINE_LOG" )[0] == '1';
	return log;
}

//-------------------------------------------------------------------------------------------------
RA3QueueDockBehaviorModuleData::RA3QueueDockBehaviorModuleData()
{
	m_numberApproachPositionsData = 5;
	m_isAllowPassthrough = FALSE;
	m_queueBonePrefix = "DockWaiting";
	m_dockingCondition = MODELCONDITION_INVALID;
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehaviorModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	UpdateModuleData::buildFieldParse( p );
	static const FieldParse dataFieldParse[] =
	{
		{ "NumberApproachPositions", INI::parseInt, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_numberApproachPositionsData ) },
		{ "AllowsPassthrough", INI::parseBool, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_isAllowPassthrough ) },
		{ "ApproachBonePrefix", INI::parseAsciiString, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_queueBonePrefix ) },
		{ "QueueBonePrefix", INI::parseAsciiString, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_queueBonePrefix ) },
		{ "TurnTableBoneName", INI::parseAsciiString, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_turnTableBone ) },
		{ "DockStartBoneName", INI::parseAsciiString, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_dockStartBone ) },
		{ "DockActionBoneName", INI::parseAsciiString, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_dockActionBone ) },
		{ "DockEndBoneName", INI::parseAsciiString, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_dockEndBone ) },
		{ "DockingAnimation", ModelConditionFlags::parseSingleBitFromINI, nullptr, offsetof( RA3QueueDockBehaviorModuleData, m_dockingCondition ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
/** (704600) nobody anywhere, no table; its object keeps it (79D530) */
RA3QueueDockBehavior::RA3QueueDockBehavior( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	RA3ObjectExtension::make( getObject() ).m_queueDock = this;

	m_enterPosition.zero();
	m_dockPosition.zero();
	m_exitPosition.zero();
	m_turnFromPos.zero();
	initApproachOld();
}

//-------------------------------------------------------------------------------------------------
RA3QueueDockBehavior::~RA3QueueDockBehavior()
{
	if ( RA3ObjectExtension *x = RA3ObjectExtension::get( getObject() ) )
		if ( x->m_queueDock == this )
			x->m_queueDock = nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3QueueDockBehavior *RA3QueueDockBehavior::of( Object *obj )
{
	const RA3ObjectExtension *x = RA3ObjectExtension::get( obj );
	return x != nullptr ? x->m_queueDock : nullptr;
}

const RA3QueueDockBehavior *RA3QueueDockBehavior::of( const Object *obj )
{
	const RA3ObjectExtension *x = RA3ObjectExtension::get( obj );
	return x != nullptr ? x->m_queueDock : nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::onObjectCreated()
{
	if ( isOld() )
		onObjectCreatedOld();
}

//-------------------------------------------------------------------------------------------------
/** (C22620's first: 5FF8A0) nothing */
void RA3QueueDockBehavior::onCreate()
{
	if ( isOld() )
		onCreateOld();
}

//-------------------------------------------------------------------------------------------------
/** (7047A0, E1) the building done: its places from its bones. (Its +188, a time of its own from its BuildTime, is only saved: none
	* of the dock's twelve readers in the program reads it) */
void RA3QueueDockBehavior::onBuildComplete()
{
	if ( isOld() )
	{
		onBuildCompleteOld();
		return;
	}
	m_needToRunOnBuildComplete = FALSE;
	loadPlaces();
}

//-------------------------------------------------------------------------------------------------
/** (7047A0) the line: every place QueueBonePrefix has, from its 01 on; then the three bones. One without a bone is at the
	* building's own place (704600: the identity) */
void RA3QueueDockBehavior::loadPlaces()
{
	const Drawable *draw = getObject()->getDrawable();
	if ( draw == nullptr )
		return;
	m_placesFound = TRUE;

	const RA3QueueDockBehaviorModuleData *data = getRA3QueueDockBehaviorModuleData();
	Matrix3D found[RA3_MAX_QUEUE_BONES];
	Int count = 0;
	if ( !data->m_queueBonePrefix.isEmpty() )
		count = draw->getPristineBonePositions( data->m_queueBonePrefix.str(), 1, nullptr, found, RA3_MAX_QUEUE_BONES );
	if ( count > 0 )
	{
		m_line.assign( count, Place() );
		for ( Int i = 0; i < count; ++i )
			m_line[i].bone = found[i];
	}

	const AsciiString *names[BONES] = { &data->m_dockStartBone, &data->m_dockActionBone, &data->m_dockEndBone };
	for ( Int i = 0; i < BONES; ++i )
		if ( !names[i]->isEmpty() && draw->getPristineBonePositions( names[i]->str(), 0, nullptr, found, 1 ) == 1 )
			m_bones[i].bone = found[0];
}

//-------------------------------------------------------------------------------------------------
RA3QueueDockBehavior::Place *RA3QueueDockBehavior::place( UnsignedInt which )
{
	if ( which < BONES )
		return &m_bones[which];
	return which >= PLACE_LINE && which < PLACE_LINE + m_line.size() ? &m_line[which - PLACE_LINE] : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (6D4D90, E1) the three bones first, then the line */
UnsignedInt RA3QueueDockBehavior::placeOf( ObjectID id ) const
{
	for ( UnsignedInt i = 0; i < BONES; ++i )
		if ( m_bones[i].user == id )
			return i;
	for ( UnsignedInt i = 0; i < m_line.size(); ++i )
		if ( m_line[i].user == id )
			return PLACE_LINE + i;
	return PLACE_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (6D5080, E1) */
ObjectID RA3QueueDockBehavior::userOf( UnsignedInt which ) const
{
	return which < BONES ? m_bones[which].user : INVALID_ID;
}

//-------------------------------------------------------------------------------------------------
/** (6D4EA0, E1) a place there is not is not free */
Bool RA3QueueDockBehavior::isFreeFor( UnsignedInt which, ObjectID id ) const
{
	const Place *p = place( which );
	return p != nullptr && ( p->user == INVALID_ID || p->user == id );
}

//-------------------------------------------------------------------------------------------------
/** (6D50A0, E1) */
Bool RA3QueueDockBehavior::isInUseByOther( ObjectID id ) const
{
	for ( const Place &p : m_bones )
		if ( p.user != INVALID_ID && p.user != id )
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (6D4DE0, E1) nothing if it is there already; else out of wherever it is, and there without a look at who has it (the original's:
	* the one that had it is in nobody's books from then on). PLACE_NONE: only out */
void RA3QueueDockBehavior::take( UnsignedInt which, ObjectID id )
{
	if ( placeOf( id ) == which )
		return;
	for ( Place &p : m_bones )
		if ( p.user == id )
			p.user = INVALID_ID;
	for ( Place &p : m_line )
		if ( p.user == id )
			p.user = INVALID_ID;
	if ( Place *p = which < PLACE_NONE ? place( which ) : nullptr )
		p->user = id;
	if ( hasTurnTable() )
		if ( const Object *who = TheGameLogic->findObjectByID( id ) )
			queueDockLog( getObject(), which == PLACE_NONE ? "leaves" : which >= PLACE_LINE ? "waits" : which == PLACE_ENTER ? "is at the entry"
				: which == PLACE_DOCK ? "is at the dock" : "is at the exit", who );
}

//-------------------------------------------------------------------------------------------------
/** (6D4EF0, E1) the first place of the line that is free or its own and has the same behind it (or is the last, or is where it is);
	* none: the last. For the first one the entry itself, when the dock and the entry are free or its own. One that waits further back
	* than that moves up by one place, or stays while the one ahead is taken */
UnsignedInt RA3QueueDockBehavior::bestPlace( ObjectID id )
{
	findPlaces();
	const UnsignedInt count = (UnsignedInt)m_line.size();
	const UnsignedInt mine = placeOf( id );
	UnsignedInt best = PLACE_LINE + count - 1;
	for ( UnsignedInt i = 0; i < count; ++i )
	{
		if ( !isFreeFor( PLACE_LINE + i, id ) )
			continue;
		if ( i + 1 == count || mine == PLACE_LINE + i || isFreeFor( PLACE_LINE + i + 1, id ) )
		{
			best = PLACE_LINE + i;
			break;
		}
	}
	if ( best == PLACE_LINE && isFreeFor( PLACE_DOCK, id ) && isFreeFor( PLACE_ENTER, id ) )
		best = PLACE_ENTER;

	if ( mine == PLACE_NONE || best == mine || mine <= PLACE_LINE || best >= mine )
		return best;
	return isFreeFor( mine - 1, id ) ? mine - 1 : mine;
}

//-------------------------------------------------------------------------------------------------
/** (6D4D40, E1) */
void RA3QueueDockBehavior::getPlace( UnsignedInt which, Coord3D &at )
{
	findPlaces();
	const Place *p = place( which );
	if ( p == nullptr )
	{
		at = *getObject()->getPosition();
		return;
	}
	Matrix3D there;
	getObject()->convertBonePosToWorldPos( nullptr, &p->bone, nullptr, &there );
	at.set( there.Get_X_Translation(), there.Get_Y_Translation(), there.Get_Z_Translation() );
}

//-------------------------------------------------------------------------------------------------
/** (6E4590, E1) in space, not on the ground */
Bool RA3QueueDockBehavior::serves( const Object *miner )
{
	Coord3D at;
	getPlace( PLACE_DOCK, at );
	const Coord3D *m = miner->getPosition();
	const Real dx = m->x - at.x, dy = m->y - at.y, dz = m->z - at.z;
	return sqrtf( dz * dz + dy * dy + dx * dx ) <= 20.0f && m_bones[PLACE_DOCK].user == miner->getID();
}

//-------------------------------------------------------------------------------------------------
/** (74CA20, E1; its frame, +188, nobody reads) */
void RA3QueueDockBehavior::showDocking( UnsignedInt frames )
{
	const ModelConditionFlagType look = getRA3QueueDockBehaviorModuleData()->m_dockingCondition;
	if ( look != MODELCONDITION_INVALID && frames > 0 )
		RA3WeaponStatuses::setTimedCondition( getObject(), look, TheGameLogic->getFrame() + frames );
}

//-------------------------------------------------------------------------------------------------
/** (71D0B0, E1) no miner or no name: as it was. The turntable's bone in the world and how far off it the miner stands, in the
	* world's directions. Without the bone: the building's own place, and what there was goes on */
void RA3QueueDockBehavior::putOnTable( const Object *miner )
{
	const AsciiString &name = getRA3QueueDockBehaviorModuleData()->m_turnTableBone;
	if ( miner == nullptr || name.isEmpty() )
		return;
	const Object *obj = getObject();
	const Drawable *draw = obj->getDrawable();
	Matrix3D bone;
	if ( draw != nullptr && draw->getPristineBonePositions( name.str(), 0, nullptr, &bone, 1 ) == 1 )
	{
		obj->convertBonePosToWorldPos( nullptr, &bone, nullptr, &m_tableAt );
		const Coord3D *at = miner->getPosition();
		m_minerOffset.x = at->x - m_tableAt.Get_X_Translation();
		m_minerOffset.y = at->y - m_tableAt.Get_Y_Translation();
		m_minerOffset.z = at->z - m_tableAt.Get_Z_Translation();
		m_onTable = TRUE;
	}
	else
		m_tableAt = *obj->getTransformMatrix();
}

//-------------------------------------------------------------------------------------------------
/** (6D50E0, E1) half a turn in the frames, from 0 or from the other side */
Real RA3QueueDockBehavior::tableAngle( UnsignedInt frames, UnsignedInt end ) const
{
	const Real from = m_tableFlipped ? PI : 0.0f;
	const UnsignedInt now = TheGameLogic->getFrame();
	if ( end <= now )
		return from + PI;
	return (Real)( (double)( frames + now - end ) / (double)frames * PI + from );
}

//-------------------------------------------------------------------------------------------------
/** (7B1790, E1 + E2) not one that nobody got on, nor a dead building's, nor a sold one's. The miner stands where the table takes it:
	* the table's place, turned half a turn more than the table, less its offset; at the height it has. Its own heading as it got on is
	* made into a matrix there and left (7B1966): it always turns from the table's heading's back to its front. The original's: the offset is
	* the world's and is turned with the building once more */
void RA3QueueDockBehavior::turnTable( Object *miner, UnsignedInt frames, UnsignedInt end )
{
	Object *obj = getObject();
	if ( !m_onTable || obj->isEffectivelyDead() || obj->testStatus( OBJECT_STATUS_SOLD ) )
		return;
	const Real angle = tableAngle( frames, end );
	m_tableDrawn = angle;
	m_tableFrame = TheGameLogic->getFrame();
	m_tableFrames = frames;
	if ( miner == nullptr )
		return;
	Matrix3D at = m_tableAt;
	at.Rotate_Z( angle - ( m_tableFlipped ? 0.0f : PI ) );
	at.Translate( -m_minerOffset.x, -m_minerOffset.y, -m_minerOffset.z );
	at.Set_Z_Translation( miner->getPosition()->z );
	miner->setTransformMatrix( &at );
}

//-------------------------------------------------------------------------------------------------
/** (7B1790: 99F610 sets the bone's turn outright, each frame, and nobody sets it back) between the last two frames as it is drawn */
Bool RA3QueueDockBehavior::getTurnTable( AsciiString &bone, Real logicFrame, Real &angle ) const
{
	if ( isOld() )
		return getTurnTableOld( bone, logicFrame, angle );
	if ( !hasTurnTable() )
		return FALSE;
	bone = getRA3QueueDockBehaviorModuleData()->m_turnTableBone;
	angle = m_tableDrawn;
	if ( m_tableFrames > 0 && TheGameLogic->getFrame() <= m_tableFrame + 1 )
	{
		const Real behind = min( 1.0f, max( 0.0f, (Real)m_tableFrame - logicFrame ) );
		angle -= behind * PI / (Real)m_tableFrames;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (7B16D0, E1) a refinery that is taken over takes the miner that unloads at it with it */
void RA3QueueDockBehavior::onCapture( Player *oldOwner, Player *newOwner )
{
	UpdateModule::onCapture( oldOwner, newOwner );
	if ( isOld() || newOwner == nullptr || !RA3GameObjectTemplate::isNamedKindOf( getObject()->getTemplate(), "REFINERY" ) )
		return;
	const ObjectID id = m_bones[PLACE_DOCK].user;
	Object *miner = id != INVALID_ID ? TheGameLogic->findObjectByID( id ) : nullptr;
	const Drawable *look = miner != nullptr ? miner->getDrawable() : nullptr;
	if ( look == nullptr || miner->isEffectivelyDead() || !look->getModelConditionFlags().test( MODELCONDITION_DOCKING_ACTIVE ) )
		return;
	RA3ObjectExtension::defectWith( miner, RA3Player::givenTeam( newOwner ), 0, FALSE, FALSE );
	if ( AIUpdateInterface *ai = miner->getAI() )
		if ( StateMachine *machine = ai->getRootStateMachine() )
			machine->resetToDefaultState();		// (6D9A80)
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueDockBehavior::getPlacementOffset( Coord3D &offset ) const
{
	if ( const RA3AssistedPlacementInfoBehaviorModuleData *info = RA3AssistedPlacementInfoBehavior::dataOf( getObject()->getTemplate() ) )
	{
		offset = info->m_suggestedOffset;
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3QueueDockBehavior::hasAssistedPlacement() const
{
	return RA3AssistedPlacementBehavior::dataOf( getObject()->getTemplate() ) != nullptr;
}

//-------------------------------------------------------------------------------------------------
/** it has no update */
UpdateSleepTime RA3QueueDockBehavior::update()
{
	return isOld() ? updateOld() : UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void RA3QueueDockBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** (6E46A0) who has which place, how many are in the line, the turntable.
	* 1: Zero Hour's dock (RA3QueueDockBehaviorOld.inl)
	* 2: this one's. (6E46A0 leaves out who waits in the line; here it is saved) */
void RA3QueueDockBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	if ( isOld() )
		currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, 2 );
	UpdateModule::xfer( xfer );
	if ( version < 2 )
	{
		xferOld( xfer );
		return;
	}

	UnsignedShort count = (UnsignedShort)m_line.size();
	xfer->xferUnsignedShort( &count );
	xfer->xferBool( &m_placesFound );
	if ( xfer->getXferMode() == XFER_LOAD )
		m_line.assign( count, Place() );
	for ( Place &p : m_bones )
	{
		xfer->xferObjectID( &p.user );
		xfer->xferMatrix3D( &p.bone );
	}
	for ( Place &p : m_line )
	{
		xfer->xferObjectID( &p.user );
		xfer->xferMatrix3D( &p.bone );
	}
	xfer->xferMatrix3D( &m_tableAt );
	xfer->xferCoord3D( &m_minerOffset );
	xfer->xferBool( &m_onTable );
	xfer->xferBool( &m_tableFlipped );
	xfer->xferReal( &m_tableDrawn );
	xfer->xferBool( &m_needToRunOnBuildComplete );
}

//-------------------------------------------------------------------------------------------------
/** one saved with Zero Hour's dock: who was in it and who waited keep their places */
void RA3QueueDockBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	if ( isOld() || m_placesFound )
		return;
	loadPlaces();
	if ( m_activeDocker != INVALID_ID )
		m_bones[m_dockerInside ? PLACE_DOCK : PLACE_ENTER].user = m_activeDocker;
	for ( size_t i = 0; i < m_approachPositionOwners.size() && i < m_line.size(); ++i )
		m_line[i].user = m_approachPositionOwners[i];
	m_activeDocker = INVALID_ID;
}

#include "RA3QueueDockBehaviorOld.inl"
