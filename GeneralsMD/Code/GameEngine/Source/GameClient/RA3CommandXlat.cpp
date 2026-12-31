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

// RA3CommandXlat.cpp -- how Red Alert 3's player gives orders: CommandXlatExtension's hooks (the voices, what the selected ones can
// reach, the moves on what is not one's own, the interface's hold on the mouse and the view). Client only.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <cstdio>
#include <map>

#include "GameClient/RA3InGameUI.h"
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/RA3Tutorial.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"

#include "GameClient/CommandXlatExtension.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Module/RA3SoundSelectorClientUpdate.h"
#include "GameClient/RA3AudioSettings4.h"
#include "GameClient/RA3ContextOrders.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameClient/RA3GameAPI.h"
#include "GameClient/RA3PickAndPlayInfo.h"
#include "GameClient/RA3Selection.h"
#include "GameClient/RA3ViewControls.h"
#include "GameClient/RA3UI.h"

#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/AI.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GhostObject.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3CollectState.h"
#include "GameLogic/RA3Commands.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/RA3TargetScan.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (Red Alert 3, R5.12): the voice of a unit that answers an order by Red Alert 3's voice types (its data's
// AudioArrayVoice: the unit's named sounds, by type: VoiceSelect, VoiceSelectUnderFire...), the ones for the model's
// conditions now where it has others for them (RA3SoundSelectorClientUpdate: the Riptide's on the water); nullptr to
// keep the engine's choice. Under fire: hurt by an enemy within the last 3 s; retreating: told to move while under fire
// with an enemy within 500 (its AudioSettings' TimeSinceLastAttackForVoiceRetreatToCastle,
// DistanceToLookForEnemiesForVoiceRetreatToCastle: the defaults); in battle: attacking. Reads only.
struct RA3VoiceAttrs
{
	AsciiString name;
	Real underFireDamageTime = 3.0f;
	Real underFireTimeout = 0.0f;
	Real minZHigherGround = -1.0f;
	Int voicePriority = 0;
	Int campness = 0;				///< (+180) how much of a base it makes the places within campnessRadius (+184)
	Real campnessRadius = 600.0f;
};

static const RA3VoiceAttrs &ra3VoiceAttrsOf( const ThingTemplate *t )
{
	static std::map<const ThingTemplate *, RA3VoiceAttrs> s_cache;
	static const RA3VoiceAttrs s_default;
	if( !t || !TheSageAssetManager )
		return s_default;
	std::map<const ThingTemplate *, RA3VoiceAttrs>::const_iterator it = s_cache.find( t );
	if( it != s_cache.end() && it->second.name == t->getName() )
		return it->second;
	RA3VoiceAttrs a;
	a.name = t->getName();
	if( SageAssetManager *mgr = SageAssetManager::forEngineName( t->getName().str() ) )
	{
		Sage::ScopedGame sg( mgr->game() );
		Sage::AssetDatabase &db = mgr->database();
		const Sage::Asset *listed = mgr->find( "GameObject", Sage::dataObjectName( t->getName().str() ).c_str() );
		const Sage::Asset *go = listed ? db.find( listed->typeId, listed->instanceId ) : nullptr;
		if( go && db.ensureData( go ) )
		{
			const Sage::TokenObject root = Sage::TokenObject::root( *go );
			a.underFireDamageTime = root.getFloat( "VoiceSelectUnderFireDamageTime", 3.0f );
			a.underFireTimeout = root.getFloat( "VoiceSelectUnderFireTimeout", 0.0f );
			a.minZHigherGround = root.getFloat( "MinZIncreaseForVoiceMoveToHigherGround", -1.0f );
			a.voicePriority = root.getInt( "VoicePriority", 0 );
			a.campness = root.getInt( "CampnessValue", 0 );
			a.campnessRadius = root.getFloat( "CampnessValueRadius", 600.0f );
		}
	}
	RA3VoiceAttrs &slot = s_cache[t];
	slot = a;
	return slot;
}

static const AudioEventRTS *ra3NamedVoice( const Object *obj, const AsciiString &kind )
{
	const AudioEventRTS *v = RA3SoundSelectorClientUpdate::find( obj, kind );
	return v && TheAudio->isValidAudioEvent( v ) ? v : nullptr;
}

static Bool ra3UnderFire( const Object *obj )
{
	const BodyModuleInterface *body = obj->getBodyModule();
	const UnsignedInt *last = body ? body->getLastDamageTimestamp() : nullptr;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Real dmgSec = ra3VoiceAttrsOf( obj->getTemplate() ).underFireDamageTime;
	const UnsignedInt maxFrames = dmgSec > 0.0f ? (UnsignedInt)( dmgSec * (Real)LOGICFRAMES_PER_SECOND + 0.5f ) : 0u;
	if( !last || *last > now || now - *last > maxFrames )
		return FALSE;
	const DamageInfo *di = body->getLastDamageInfo();
	const Player *me = obj->getControllingPlayer();
	if( !di || !me )
		return FALSE;
	// by its player, else (a damage that does not say: a crush) by the object
	if( Player *source = di->in.m_sourcePlayerMask ? ThePlayerList->getPlayerFromMask( di->in.m_sourcePlayerMask ) : nullptr )
		return me->getRelationship( source->getDefaultTeam() ) == ENEMIES;
	const Object *by = TheGameLogic->findObjectByID( di->in.m_sourceID );
	return by && obj->getRelationship( by ) == ENEMIES;
}

/// 821240 -> 813AE0 with the flags 44 (E1, all of its filters): what makes a unit call out that it draws back. Not looked at here: the
/// FiringArc of 719040, 360 for everything in the data
class PartitionFilterVoiceEnemy : public PartitionFilter
{
public:
	PartitionFilterVoiceEnemy( const Object *obj ) : m_obj( obj ) { }
	virtual Bool allow( Object *other ) override
	{
		// (C51EDC, 7F75F0)
		if( !RA3TargetScan::isFoe( m_obj, other ) )
			return FALSE;
		// (C202E4, 719810; C20738, 6FE2E0)
		if( RA3Visibility::hiddenInScan( other, m_obj ) ||
				( RA3WeaponStatuses::isOn( other, "FLEE_OFF_MAP" ) && !other->testStatus( OBJECT_STATUS_DESTROYED ) ) )
			return FALSE;
		// (BEE1F0, 6FE3C0: neither fogged nor shrouded)
		const ObjectShroudStatus shroud = other->getShroudedStatus( m_obj->getControllingPlayer()->getPlayerIndex() );
		if( shroud == OBJECTSHROUD_FOGGED || shroud == OBJECTSHROUD_SHROUDED )
			return FALSE;
		return !other->isKindOf( KINDOF_STRUCTURE ) || isAThreat( other );
	}
#if defined(RTS_DEBUG)
	virtual const char *debugGetName() override { return "PartitionFilterVoiceEnemy"; }
#endif

private:
	/// 719890: a building that is armed or thinks, or one a garrison is in (Contain +24, +268); one that holds nothing and nobody could enter too
	static Bool isAThreat( const Object *building )
	{
		if( building->getTemplate()->canPossiblyHaveAnyWeapon() || building->getAI() != nullptr )
			return TRUE;
		const ContainModuleInterface *contain = building->getContain();
		return contain == nullptr || ( contain->isGarrisonable() && contain->getContainCount() != 0 );
	}

	const Object *m_obj;
};

static Bool ra3EnemyNear( const Object *obj, Real range )
{
	// (the original measures from the place it stands at to the edge of the other. CSE_RA3_VOICE_ENEMY_OLD=1: any enemy alive, from its own edge)
	if( RA3SpecialPowerModule::ra3VoiceSwitch( CSE_LOGIC_ENV("CSE_RA3_VOICE_ENEMY_OLD") ) && !Sage::tiberiumGame() && obj->getControllingPlayer() != nullptr )
	{
		PartitionFilterVoiceEnemy enemy( obj );
		PartitionFilter *one[] = { &enemy, nullptr };
		return ThePartitionManager->getClosestObject( obj->getPosition(), range, FROM_BOUNDINGSPHERE_2D, one ) != nullptr;
	}
	PartitionFilterRelationship enemies( obj, PartitionFilterRelationship::ALLOW_ENEMIES );
	PartitionFilterAlive alive;
	PartitionFilter *filters[] = { &enemies, &alive, nullptr };
	return ThePartitionManager->getClosestObject( obj, range, FROM_BOUNDINGSPHERE_2D, filters ) != nullptr;
}

//-------------------------------------------------------------------------------------------------
/// 7188A0: it was hurt in the last seconds, whoever did it
static Bool ra3HurtLately( const Object *obj, Real seconds )
{
	const BodyModuleInterface *body = obj->getBodyModule();
	const UnsignedInt *last = body ? body->getLastDamageTimestamp() : nullptr;
	const UnsignedInt now = TheGameLogic->getFrame();
	return last != nullptr && *last <= now && now - *last <= (UnsignedInt)( seconds * (Real)LOGICFRAMES_PER_SECOND );
}

/// (813AE0's flag 2, BEF5C0) one that it may attack
class PartitionFilterMayAttack : public PartitionFilter
{
public:
	explicit PartitionFilterMayAttack( const Object *obj ) : m_obj( obj ) { }
	virtual Bool allow( Object *other ) override { return RA3TargetRecord::mayAttackByItself( m_obj, other ); }
#if defined(RTS_DEBUG)
	virtual const char *debugGetName() override { return "PartitionFilterMayAttack"; }
#endif
private:
	const Object *m_obj;
};

/// 821240: the enemy nearest to a place that it might call out about; mayAttack (its flag 2): it can attack now, and that one
static const Object *ra3EnemyAt( const Object *obj, const Coord3D &at, Real range, Bool mayAttack = FALSE )
{
	if( obj->getControllingPlayer() == nullptr || ( mayAttack && !obj->isAbleToAttack() ) )
		return nullptr;
	PartitionFilterVoiceEnemy enemy( obj );
	PartitionFilterMayAttack attackable( obj );
	PartitionFilter *one[] = { &enemy, mayAttack ? &attackable : nullptr, nullptr };
	return ThePartitionManager->getClosestObject( &at, range, FROM_BOUNDINGSPHERE_2D, one );
}

/// 87A8F0: from a place with no base of its player's to one with a base: his structures' CampnessValue within their CampnessValueRadius
static Bool ra3GoesBackToBase( const Object *obj, const Coord3D &to )
{
	const Player *player = obj->getControllingPlayer();
	if( player == nullptr )
		return FALSE;
	Int atStart = 0, atEnd = 0;
	for( const ObjectID id : RA3GlobalSettings1C::playerObjectSet( player->getPlayerIndex(), RA3GlobalSettings1C::SET_STRUCTURES ) )
	{
		const Object *building = TheGameLogic->findObjectByID( id );
		if( building == nullptr )
			continue;
		const RA3VoiceAttrs &a = ra3VoiceAttrsOf( building->getTemplate() );
		const Coord3D &at = *building->getPosition();
		const auto isWithin = [&at, &a]( const Coord3D &p )
		{
			return ( at.x - p.x ) * ( at.x - p.x ) + ( at.y - p.y ) * ( at.y - p.y ) <= a.campnessRadius * a.campnessRadius;
		};
		atStart += isWithin( *obj->getPosition() ) ? a.campness : 0;
		atEnd += isWithin( to ) ? a.campness : 0;
	}
	return atStart <= RA3AudioSettings4::mostCampAtStart() && atEnd >= RA3AudioSettings4::leastCampAtEnd();
}

/// the VoiceRetreat of one that was hurt lately with an enemy near (877870)
static const AudioEventRTS *ra3RetreatVoice( const Object *obj )
{
	return ra3HurtLately( obj, RA3AudioSettings4::voiceAttackSeconds() ) && ra3EnemyAt( obj, *obj->getPosition(), RA3AudioSettings4::voiceEnemyRange() ) != nullptr
		? ra3NamedVoice( obj, "VoiceRetreat" ) : nullptr;
}

/// 87C1D0's events 0 and 1: under fire (one time in VoiceSelectUnderFireTimeout), in battle (878BD0: engaged, and an enemy in sight), being built
static const AudioEventRTS *ra3SelectVoice( const Object *obj )
{
	const RA3VoiceAttrs &a = ra3VoiceAttrsOf( obj->getTemplate() );
	Drawable *draw = obj->getDrawable();
	const UnsignedInt now = TheGameLogic->getFrame();
	if( ( draw == nullptr || now >= RA3DrawableExtension::nextVoiceSelectUnderFireFrame( draw ) ) && ra3HurtLately( obj, a.underFireDamageTime ) )
	{
		const AudioEventRTS *v = ra3NamedVoice( obj, "VoiceSelectUnderFire" );
		if( v != nullptr && ra3EnemyAt( obj, *obj->getPosition(), RA3AudioSettings4::voiceEnemyRange() ) != nullptr )
		{
			if( draw != nullptr )
				RA3DrawableExtension::setNextVoiceSelectUnderFireFrame( draw, now + (UnsignedInt)( a.underFireTimeout * (Real)LOGICFRAMES_PER_SECOND ) );
			return v;
		}
	}
	const AudioEventRTS *v = nullptr;
	static const Int s_engaged = ModelConditionFlags::getSingleBitFromName( "ENGAGED" );
	// (878BD0: 46, where drawing back asks with 44.) CSE_RA3_VOICE_BATTLE_OLD=1: any enemy in sight
	static const char *const s_anyEnemy = getenv("CSE_RA3_VOICE_BATTLE_OLD");
	const Bool mayAttack = !Sage::tiberiumGame() && !( s_anyEnemy != nullptr && s_anyEnemy[0] == '1' );
	if( draw != nullptr && s_engaged >= 0 && draw->getModelConditionFlags().test( (ModelConditionFlagType)s_engaged ) && ra3EnemyAt( obj, *obj->getPosition(), obj->getVisionRange(), mayAttack ) != nullptr )
		v = ra3NamedVoice( obj, "VoiceSelectBattle" );
	if( v == nullptr && obj->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
		v = ra3NamedVoice( obj, "VoiceSelectUnderConstruction" );
	return v ? v : ra3NamedVoice( obj, "VoiceSelect" );
}

/// 87AA70: back to the base under fire, up, into the water or out of it, else the plain one. (Not here: what a module of its own says, 878DA0;
/// VoiceMoveToCamp, VoiceMoveWhileAttacking, VoiceMoveOverWalls: no unit has one)
static const AudioEventRTS *ra3MoveVoice( const Object *obj, const Coord3D *to )
{
	if( obj->getAI() == nullptr )
		return nullptr;
	const AudioEventRTS *v = nullptr;
	if( to != nullptr )
	{
		const Coord3D *at = obj->getPosition();
		if( ra3NamedVoice( obj, "VoiceRetreat" ) != nullptr && ra3GoesBackToBase( obj, *to ) )
			v = ra3RetreatVoice( obj );
		const Real minZ = ra3VoiceAttrsOf( obj->getTemplate() ).minZHigherGround;
		if( v == nullptr && minZ > 0.0f && to->z - at->z > minZ )
			v = ra3NamedVoice( obj, "VoiceMoveToHigherGround" );
		const Bool fromWater = TheTerrainLogic->isUnderwater( at->x, at->y );
		if( v == nullptr && fromWater != TheTerrainLogic->isUnderwater( to->x, to->y ) )
			v = ra3NamedVoice( obj, fromWater ? "VoiceMoveWaterToLand" : "VoiceMoveLandToWater" );
	}
	return v ? v : ra3NamedVoice( obj, "VoiceMove" );
}

/// 878E60: by what it is, a building with somebody in it or not; one out of reach by the going there; one in the air; else the plain one. (Not here:
/// the weapon's own, the charge's, VoiceAttackMachine and VoiceBombard: no data has one)
static const AudioEventRTS *ra3AttackVoice( const Object *obj, const Object *target, Bool force, Bool isInAir )
{
	const AudioEventRTS *v = nullptr;
	if( target != nullptr )
	{
		AsciiString name( "VoiceAttackUnit_" );
		name.concat( target->getTemplate()->getName() );
		v = ra3NamedVoice( obj, name );
		if( v == nullptr && target->isKindOf( KINDOF_STRUCTURE ) )
		{
			const Drawable *draw = target->getDrawable();
			if( draw != nullptr && draw->getModelConditionFlags().test( MODELCONDITION_GARRISONED ) )
				v = ra3NamedVoice( obj, "VoiceAttackGarrisonedStructure" );
			if( v == nullptr )
				v = ra3NamedVoice( obj, "VoiceAttackStructure" );
		}
		if( v == nullptr && obj->getAbleToAttackSpecificObject( force ? ATTACK_NEW_TARGET_FORCED : ATTACK_NEW_TARGET, target, CMD_FROM_PLAYER ) ==
				ATTACKRESULT_POSSIBLE_AFTER_MOVING )
			v = ra3NamedVoice( obj, "VoiceAttackAfterMoving" );
	}
	if( v == nullptr && isInAir )
		v = ra3NamedVoice( obj, "VoiceAttackAir" );
	return v ? v : ra3NamedVoice( obj, "VoiceAttack" );
}

/** 87C1D0 of a picture in the fog whose building is gone (E1). An attack (878E60): as on what it shows, by its kind and look; but nobody is asked whether he has to
	* go there first. Going in (37): by its kind alone, no line of the building's own. (Not here: an engineer's or a spy's line for it, 714F90) */
static const AudioEventRTS *ra3RememberedVoice( const Object *obj, GameMessage::Type msgType, const RA3PickAndPlayInfo &info )
{
	const ThingTemplate *kind = info.m_remembered;
	const AudioEventRTS *v = nullptr;
	if( msgType == GameMessage::MSG_ENTER )
	{
		v = ra3NamedVoice( obj, kind->isKindOf( KINDOF_HEAL_PAD ) ? "VoiceGetHealed" :
			kind->isKindOf( KINDOF_STRUCTURE ) && RA3GameObjectTemplate::isNamedKindOf( kind, "GARRISON" ) ? "VoiceGarrison" : "VoiceEnter" );
		return v ? v : ra3NamedVoice( obj, "VoiceMove" );
	}
	AsciiString name( "VoiceAttackUnit_" );
	name.concat( kind->getName() );
	v = ra3NamedVoice( obj, name );
	if( v == nullptr && kind->isKindOf( KINDOF_STRUCTURE ) && info.m_rememberedGarrisoned )
		v = ra3NamedVoice( obj, "VoiceAttackGarrisonedStructure" );
	if( v == nullptr && kind->isKindOf( KINDOF_STRUCTURE ) )
		v = ra3NamedVoice( obj, "VoiceAttackStructure" );
	return v ? v : ra3NamedVoice( obj, "VoiceAttack" );
}

/** 87C1D0 (E1), which of its lines a unit says to an order; nullptr: it has none of them. (Not here: a container's own line for who goes in, its +312,
	* and an aircraft's VoiceRetreat to a dock, its +88: neither was read) */
static const AudioEventRTS *ra3VoiceAsOriginal( const Object *obj, GameMessage::Type msgType, const PickAndPlayInfo *info, const Object *target )
{
	const Coord3D *to = info != nullptr ? info->m_destination : nullptr;
	const Bool isInAir = info != nullptr && info->m_air;
	const RA3PickAndPlayInfo *ours = target == nullptr ? dynamic_cast<const RA3PickAndPlayInfo *>( info ) : nullptr;
	if( ours != nullptr && ours->m_remembered != nullptr && ( msgType == GameMessage::MSG_ENTER || msgType == GameMessage::MSG_DO_ATTACK_OBJECT ||
			msgType == GameMessage::MSG_DO_FORCE_ATTACK_OBJECT ) )
		return ra3RememberedVoice( obj, msgType, *ours );
	if( msgType >= GameMessage::MSG_SELECT_TEAM0 && msgType <= GameMessage::MSG_SELECT_TEAM9 )
		return ra3SelectVoice( obj );
	switch( msgType )
	{
		case GameMessage::MSG_CREATE_SELECTED_GROUP:
			return ra3SelectVoice( obj );
		case GameMessage::MSG_DO_MOVETO:
		case GameMessage::MSG_DO_FORCEMOVETO:
		case GameMessage::MSG_RA3_REVERSE_MOVE:
			return ra3MoveVoice( obj, to );
		case GameMessage::MSG_DO_SALVAGE:			// (A81F30: no place with it)
			return ra3MoveVoice( obj, nullptr );
		case GameMessage::MSG_DO_ATTACKMOVETO:
		{
			// (event 9) an enemy in sight, or one near where it goes: an attack on him; else a move
			const Object *enemy = ra3EnemyAt( obj, *obj->getPosition(), obj->getVisionRange() );
			if( enemy == nullptr && to != nullptr )
				enemy = ra3EnemyAt( obj, *to, obj->getVisionRange() * 0.5f );
			return enemy != nullptr ? ra3AttackVoice( obj, enemy, FALSE, isInAir ) : ra3MoveVoice( obj, to );
		}
		case GameMessage::MSG_DO_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT:
			return ra3AttackVoice( obj, target, msgType == GameMessage::MSG_DO_FORCE_ATTACK_OBJECT, isInAir );
		case GameMessage::MSG_DO_FORCE_ATTACK_GROUND:
			return ra3AttackVoice( obj, nullptr, TRUE, isInAir );
		case GameMessage::MSG_DO_GUARD_POSITION:
		case GameMessage::MSG_DO_GUARD_OBJECT:
			return ra3NamedVoice( obj, "VoiceGuard" );
		case GameMessage::MSG_ENTER:
		{
			if( target == nullptr )
				return nullptr;
			AsciiString name( "VoiceEnterUnit_" );
			name.concat( target->getTemplate()->getName() );
			const AudioEventRTS *v = ra3NamedVoice( obj, name );
			if( v == nullptr && obj->isKindOf( KINDOF_AIRCRAFT ) && RA3GameObjectTemplate::isNamedKindOf( target->getTemplate(), "AIRFIELD" ) )
				v = ra3RetreatVoice( obj );
			if( v == nullptr )
				v = ra3NamedVoice( obj, target->isKindOf( KINDOF_HEAL_PAD ) ? "VoiceGetHealed" :
					target->isKindOf( KINDOF_STRUCTURE ) && RA3GameObjectTemplate::isNamedKindOf( target->getTemplate(), "GARRISON" ) ? "VoiceGarrison" : "VoiceEnter" );
			return v ? v : ra3NamedVoice( obj, "VoiceMove" );
		}
		case GameMessage::MSG_DOCK:
			return ra3NamedVoice( obj, target != nullptr && RA3GameObjectTemplate::isNamedKindOf( target->getTemplate(), "ORE_NODE" ) ? "VoiceSupply" : "VoiceDock" );
		default:
			return nullptr;
	}
}

/// CSE_RA3_VOICE_PICK_OLD=1 (and Command & Conquer 3, Kane's Wrath): as before
static Bool ra3PicksVoiceAsOriginal()
{
	return RA3ObjectExtension::isNew( getenv("CSE_RA3_VOICE_PICK_OLD") );
}

static const AudioEventRTS *ra3Voice( const Object *obj, GameMessage::Type msgType, const PickAndPlayInfo *info, const Object *target )
{
	if( ra3PicksVoiceAsOriginal() )
		return ra3VoiceAsOriginal( obj, msgType, info, target );
	const AudioEventRTS *v = nullptr;
	switch( msgType )
	{
		case GameMessage::MSG_SELECT_TEAM0:
		case GameMessage::MSG_SELECT_TEAM1:
		case GameMessage::MSG_SELECT_TEAM2:
		case GameMessage::MSG_SELECT_TEAM3:
		case GameMessage::MSG_SELECT_TEAM4:
		case GameMessage::MSG_SELECT_TEAM5:
		case GameMessage::MSG_SELECT_TEAM6:
		case GameMessage::MSG_SELECT_TEAM7:
		case GameMessage::MSG_SELECT_TEAM8:
		case GameMessage::MSG_SELECT_TEAM9:
		case GameMessage::MSG_CREATE_SELECTED_GROUP:
		{
			const char *visOld = CSE_LOGIC_ENV( "CSE_RA3_CLIENT_VISUAL_1B2_OLD" );
			const Bool useTimeout = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
				!( visOld && visOld[0] == '1' );
			Drawable *draw = obj ? obj->getDrawable() : nullptr;
			const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0u;
			if( ra3UnderFire( obj ) && ( !useTimeout || !draw || now >= RA3DrawableExtension::nextVoiceSelectUnderFireFrame(draw) ) )
			{
				v = ra3NamedVoice( obj, "VoiceSelectUnderFire" );
				if( v && useTimeout && draw )
				{
					const Real timeoutSec = ra3VoiceAttrsOf( obj->getTemplate() ).underFireTimeout;
					if( timeoutSec > 0.0f )
						RA3DrawableExtension::setNextVoiceSelectUnderFireFrame(draw, now + (UnsignedInt)( timeoutSec * (Real)LOGICFRAMES_PER_SECOND + 0.5f ) );
				}
			}
			if( !v && obj->getAI() && obj->getAI()->isAttacking() )
				v = ra3NamedVoice( obj, "VoiceSelectBattle" );
			return v ? v : ra3NamedVoice( obj, "VoiceSelect" );
		}

		case GameMessage::MSG_DO_MOVETO:
		case GameMessage::MSG_DO_FORCEMOVETO:
		case GameMessage::MSG_RA3_REVERSE_MOVE:
			// (877870 reads the range from the data; CSE_RA3_VOICE_RETREAT_OLD=1: 500)
			if( ra3UnderFire( obj ) && ra3EnemyNear( obj, RA3SpecialPowerModule::ra3VoiceSwitch( CSE_LOGIC_ENV("CSE_RA3_VOICE_RETREAT_OLD") )
					? RA3AudioSettings4::voiceEnemyRange() : 500.0f ) )
				v = ra3NamedVoice( obj, "VoiceRetreat" );
			// (an amphibious unit) from land into the water, or out of it
			if( !v && info && info->m_destination && TheTerrainLogic )
			{
				const Coord3D *at = obj->getPosition();
				const Bool fromWater = TheTerrainLogic->isUnderwater( at->x, at->y );
				const Bool toWater = TheTerrainLogic->isUnderwater( info->m_destination->x, info->m_destination->y );
				if( !fromWater && toWater )
					v = ra3NamedVoice( obj, "VoiceMoveLandToWater" );
				else if( fromWater && !toWater )
					v = ra3NamedVoice( obj, "VoiceMoveWaterToLand" );
				if( !v )
				{
					const Real minZ = ra3VoiceAttrsOf( obj->getTemplate() ).minZHigherGround;
					if( minZ > 0.0f && info->m_destination->z - at->z >= minZ )
						v = ra3NamedVoice( obj, "VoiceMoveToHigherGround" );
				}
			}
			return v ? v : ra3NamedVoice( obj, "VoiceMove" );

		case GameMessage::MSG_DO_ATTACKMOVETO:
			v = ra3NamedVoice( obj, "VoiceAttackAfterMoving" );
			if( !v )
				v = ra3NamedVoice( obj, "VoiceAttackMove" );
			return v ? v : ra3NamedVoice( obj, "VoiceMove" );

		case GameMessage::MSG_DO_ATTACK_OBJECT:
		case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT:
			if( target )
			{
				// a voice for that kind of target (ObjectSpecificEntry), else for a building, garrisoned or not
				AsciiString name( "VoiceAttackUnit_" );
				name.concat( target->getTemplate()->getName() );
				v = ra3NamedVoice( obj, name );
				if( !v )
				{
					AsciiString stateName( "VoiceEnterStateAttackUnit_" );
					stateName.concat( target->getTemplate()->getName() );
					v = ra3NamedVoice( obj, stateName );
				}
				if( !v && target->isKindOf( KINDOF_STRUCTURE ) )
				{
					const ContainModuleInterface *contain = target->getContain();
					if( contain && contain->isGarrisonable() && contain->getContainCount() > 0 )
						v = ra3NamedVoice( obj, "VoiceAttackGarrisonedStructure" );
					if( !v )
						v = ra3NamedVoice( obj, "VoiceAttackStructure" );
				}
			}
			if( !v && info && info->m_air )
				v = ra3NamedVoice( obj, "VoiceAttackAir" );
			return v ? v : ra3NamedVoice( obj, "VoiceAttack" );

		case GameMessage::MSG_DO_GUARD_POSITION:
		case GameMessage::MSG_DO_GUARD_OBJECT:
			return ra3NamedVoice( obj, "VoiceGuard" );

		case GameMessage::MSG_ENTER:
		{
			if( !target )
				return nullptr;
			AsciiString name( "VoiceEnterUnit_" );
			name.concat( target->getTemplate()->getName() );
			v = ra3NamedVoice( obj, name );
			if( !v )
			{
				AsciiString stateName( "VoiceEnterStateEnterUnit_" );
				stateName.concat( target->getTemplate()->getName() );
				v = ra3NamedVoice( obj, stateName );
			}
			return v;
		}

		case GameMessage::MSG_DOCK:
			// (a harvester) to its refinery; to the ore: VoiceSupply, the engine's
			return target && !target->isKindOf( KINDOF_SUPPLY_SOURCE ) ? ra3NamedVoice( obj, "VoiceDock" ) : nullptr;

		default:
			return nullptr;
	}
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (rules 4, P-F PF-10 UI-1; IDA round 33 R33-09, r33_results_B.md 2-1 .. 2-5, E1 + E2 + E3; round 34 D_p3 4): Red
// Alert 3's move, attack move and force move on the ground go only if a selected unit can reach the point. A87170 asks the
// selected drawables in turn (A9A710) and stops at the first that can; none can: no order at all -- the forbidden cursor,
// no message, no voice (r31 T1: 6670 times, E3; the user's test19-2: the room closed by 22 power plants, F1). A9A710:
// no object, a STRUCTURE, not mobile (717410) or no AI: skipped; the point not seen by the local player (our shroud not
// CLEAR, off the map too): the owner of the point's cell of type 4 (690B30) is ignored when live and registered in partition
// (E1 + E2: *(obj+248) != 0 in A9A710 / 735C90, CSE_RA3_UI_PLACE_QUEUE_R3_OLD); 7D1670's enclose veto (ra3UiEncloseVetoed,
// CSE_RA3_UI_ENCLOSE_REACH_OLD); 796D50 -> 6AF940 = RA3Pathfinder::ra3QuickReach (6AF3A0 on the level-1 zones, which keep the
// structures: what the hierarchical search asks too), with TransportShipLocomotorForUnitInteraction for ship garrisons.
// Rules 4 (RA3Pathfinder::ra3Rules4Game); CSE_RA3_UI_REACH_OLD=1:
// Generals' test (the shroud passes; isQuickPathAvailable without the structures) for the cursor only and the order always
// given, as before. Client only (no CRC); but an order refused is not in the replay
static Bool ra3UiReachOn()
{
	static const Bool old = getenv("CSE_RA3_UI_REACH_OLD") && getenv("CSE_RA3_UI_REACH_OLD")[0] == '1';
	return !old && TheGlobalData->m_ra3Only && TheAI != nullptr && TheAI->pathfinder() != nullptr && RA3Pathfinder::ra3Rules4Game();
}

static Bool ra3UiEncloseReachOn()
{
	const char *v = getenv("CSE_RA3_UI_ENCLOSE_REACH_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// (Phase 3, 0x7D1670) UI enclosure reach veto: when GLOBAL set 52 (ENCLOSURES) is non-empty and obj is not airborne/aircraft,
/// veto UI reach if obj and pos do not belong to the same Nano Swarm Hive dome.
static Bool ra3UiEncloseVetoed( const Object *obj, const Coord3D *pos )
{
	if( obj == nullptr || pos == nullptr || !ra3UiEncloseReachOn() )
		return FALSE;
	if( RA3GlobalSettings1C::globalObjectSet( RA3GlobalSettings1C::SET_ENCLOSURES ).empty() )
		return FALSE;
	const AIUpdateInterface *ai = obj->getAI();
	const Bool isAir = obj->isKindOf( KINDOF_AIRCRAFT ) ||
		( ai != nullptr && ai->hasCurLocomotor() && ( ai->getCurLocomotorLegalSurfaces() & LOCOMOTORSURFACE_AIR ) != 0 ) ||
		( ai != nullptr && !ai->hasCurLocomotor() && ( ai->getLocomotorSetValidSurfaces() & LOCOMOTORSURFACE_AIR ) != 0 );
	if( isAir )
		return FALSE;
	const Object *srcDome = RA3EncloseUpdate::domeAt( *obj->getPosition() );
	const Object *dstDome = RA3EncloseUpdate::domeAt( *pos );
	return srcDome != dstDome;
}

/// (Phase 3, 0xA8CF20) at least one selected drawable is a locally controlled unit whose locomotor is not AIR and status is not CLONED (bit 76)
static Bool ra3SelectionHasGroundOrNavalNonCloned()
{
	if( !TheInGameUI )
		return FALSE;
	const DrawableList *all = TheInGameUI->getAllSelectedDrawables();
	if( !all )
		return FALSE;
	for( DrawableList::const_iterator it = all->begin(); it != all->end(); ++it )
	{
		const Object *obj = (*it) ? (*it)->getObject() : nullptr;
		if( obj == nullptr || !obj->isLocallyControlled() )
			continue;
		const AIUpdateInterface *ai = obj->getAI();
		const Bool isAir = ( ai != nullptr && ai->hasCurLocomotor() && ( ai->getCurLocomotorLegalSurfaces() & LOCOMOTORSURFACE_AIR ) != 0 ) ||
			( ai != nullptr && !ai->hasCurLocomotor() && ( ai->getLocomotorSetValidSurfaces() & LOCOMOTORSURFACE_AIR ) != 0 ) ||
			( ai == nullptr && obj->isKindOf( KINDOF_AIRCRAFT ) );
		if( isAir )
			continue;
		if( RA3WeaponStatuses::isOn( obj, "CLONED" ) )
			continue;
		return TRUE;
	}
	return FALSE;
}

/// (P-F PF-10) A87170 / A9A710: some selected unit reaches pos
static Bool ra3SelectionCanReach( const Coord3D *pos )
{
	RA3Pathfinder *pf = RA3Pathfinder::get();
	// CustomSageEngine (rules 4, E161 12-06, the playtest's issue 1: PT6-1; the user's 12-06 leave to lift the coordinator's 11-15 "the
	// interface makes no zone table") asked outside the logic's update, a level-1 table part the last zone rebuild left dirty (a
	// structure put down or gone the frame before) is made now, the one the logic would make (RA3Pathfinder::RA3UiZoneScope). Before,
	// the zone itself was compared: a point in another 16-cell block "not reached", the forbidden cursor and the order not sent,
	// till a unit of the player's asked in the logic. CSE_RA3_UI_ZONEBUILD_OLD=1: as before
	static const Bool zoneBuildOld = getenv("CSE_RA3_UI_ZONEBUILD_OLD") && getenv("CSE_RA3_UI_ZONEBUILD_OLD")[0] == '1';
	RA3Pathfinder::RA3UiZoneScope zoneScope( !zoneBuildOld );
	ObjectID ignore = INVALID_ID;
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if( me == nullptr || ThePartitionManager->getShroudStatusForPlayer( me->getPlayerIndex(), pos ) != CELLSHROUD_CLEAR )
	{
		const RA3Pathfinder::RA3Cell *c = pf->ra3Cell( (Int)( pos->x * 0.05f ), (Int)( pos->y * 0.05f ) );
		if( c != nullptr && c->type == 4 && c->owner != INVALID_ID )
		{
			const char *uiR3Env = getenv("CSE_RA3_UI_PLACE_QUEUE_R3_OLD");
			const Bool uiR3On = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(uiR3Env != nullptr && uiR3Env[0] == '1');
			if( uiR3On )
			{
				const Object *ownerObj = TheGameLogic ? TheGameLogic->findObjectByID( c->owner ) : nullptr;
				if( ownerObj != nullptr && ownerObj->friend_getConstPartitionData() != nullptr )
					ignore = c->owner;
			}
			else
			{
				ignore = c->owner;
			}
		}
	}
	const DrawableList *all = TheInGameUI->getAllSelectedDrawables();
	for( DrawableList::const_iterator it = all->begin(); it != all->end(); ++it )
	{
		const Object *obj = (*it) ? (*it)->getObject() : nullptr;
		if( obj == nullptr || obj->isKindOf( KINDOF_STRUCTURE ) || !obj->isMobile() )
			continue;
		const AIUpdateInterface *ai = obj->getAI();
		if( ai == nullptr )
			continue;
		if( ra3UiEncloseVetoed( obj, pos ) )
			continue;
		if( ra3UiEncloseReachOn() && obj->getContain() != nullptr && obj->getTemplate() != nullptr && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOf() )
		{
			const Int garrisonBit = RA3GameObjectTemplate::kindOfBit( "GARRISON" );
			const Int shipBit = RA3GameObjectTemplate::kindOfBit( "SHIP" );
			if( garrisonBit >= 0 && shipBit >= 0 &&
				RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit( garrisonBit ) && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit( shipBit ) )
			{
				// (Phase 3, 0x796D50) TransportShipLocomotorForUnitInteraction: GROUND | WATER | DEEP_WATER (0x83u)
				if( pf->ra3QuickReachInteraction( obj, LOCOMOTORSURFACE_GROUND | LOCOMOTORSURFACE_WATER, 0x83u, obj->getPosition(), pos, ignore ) )
					return TRUE;
				continue;
			}
		}
		if( pf->ra3QuickReach( "ui", obj, ai->getPathfindLocoProps(), obj->getPosition(), pos, ignore ) )
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (Red Alert 3, test10 T1): every selected unit dug in (Red Alert 3's IMMOBILE or IMMOBILE_ALLOW_ROTATE: the tank
// busters in their holes). The original gives them no order on the ground (move, attack move, force attack or force move
// there): the forbidden cursor, and no message (test10: the cursor was the forbidden one, the replay has no command); out
// of the hole only by its toggle. CSE_RA3_IMMOBILE_CURSOR_OLD=1: given, as before (the move fails in the logic:
// AIInternalMoveToState)
static Bool ra3SelectionDugIn()
{
	static const Bool old = getenv("CSE_RA3_IMMOBILE_CURSOR_OLD") && getenv("CSE_RA3_IMMOBILE_CURSOR_OLD")[0] == '1';
	if( old || !TheGlobalData->m_ra3Only )
		return FALSE;
	static const Int immobile = RA3WeaponStatuses::statusIndex( "IMMOBILE" );
	static const Int allowRotate = RA3WeaponStatuses::statusIndex( "IMMOBILE_ALLOW_ROTATE" );
	const DrawableList *all = TheInGameUI->getAllSelectedDrawables();
	Int count = 0;
	for( DrawableList::const_iterator it = all->begin(); it != all->end(); ++it )
	{
		const Object *obj = (*it) ? (*it)->getObject() : nullptr;
		if( obj == nullptr )
			continue;
		if( !( immobile >= 0 && RA3WeaponStatuses::isOn( obj, immobile ) ) && !( allowRotate >= 0 && RA3WeaponStatuses::isOn( obj, allowRotate ) ) )
			return FALSE;
		++count;
	}
	return count > 0;
}

// (then: the forbidden cursor for a hint, nothing for an order)
static GameMessage::Type ra3DugInGroundOrder( const Coord3D *pos, CommandTranslator::CommandEvaluateType type )
{
	if( type == CommandTranslator::DO_HINT )
	{
		GameMessage *hint = TheMessageStream->appendMessage( GameMessage::MSG_DO_INVALID_HINT );
		hint->appendLocationArgument( *pos );
		return GameMessage::MSG_DO_INVALID_HINT;
	}
	return GameMessage::MSG_INVALID;
}

//-------------------------------------------------------------------------------------------------
static bool uiInputCamLetterboxOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_UI_INPUT_CAM_LETTERBOX_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(v != nullptr && v[0] == '1');
}

static bool isLookAtScrollBlocked()
{
	if (!uiInputCamLetterboxOn())
		return false;
	if (TheGameLogic && TheGameLogic->isGamePaused())
		return true;
	if (TheInGameUI && !TheInGameUI->getInputEnabled())
		return true;
	const RA3Tutorial::State &tut = RA3Tutorial::state();
	if (tut.inputDisabled || tut.letterbox)
		return true;
	if (RA3Scripts::isCameraScrollLocked())
		return true;
	if (TheScriptEngine && TheScriptEngine->isLetterBoxActive())
		return true;
	return false;
}

//-------------------------------------------------------------------------------------------------
/// (rules 4) a switch of the interface: on unless its variable is 1
static Bool rules4Switch( const char *value )
{
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(value != nullptr && value[0] == '1');
}

//-------------------------------------------------------------------------------------------------
class RA3CommandXlat : public CommandXlatExtension
{
public:
	virtual const DrawableList *voiceOrder( const DrawableList *list, DrawableList &reordered ) const override;
	virtual Object *speakerOf( Object *obj ) const override;
	virtual Bool refineTarget( const Coord3D *pos, Drawable *&draw, Object *&obj ) const override;
	virtual GameMessage::Type voiceTypeOf( GameMessage::Type msgType ) const override
	{
		return msgType == GameMessage::MSG_DO_FORCEMOVETO || msgType == GameMessage::MSG_RA3_REVERSE_MOVE ? GameMessage::MSG_DO_MOVETO : msgType;
	}
	virtual Bool specialPowerVoice( Object *obj, const PickAndPlayInfo *info, const AudioEventRTS *&sound ) const override;
	virtual const AudioEventRTS *voiceOf( const Object *obj, GameMessage::Type msgType, const PickAndPlayInfo *info, const Object *target ) const override
	{
		return ra3Voice( obj, msgType, info, target );
	}
	virtual GameMessage::Type moveVoiceType( GameMessage::Type msgType ) const override
	{
		return RA3InGameUI::cursorChainOn() ? msgType : GameMessage::MSG_DO_MOVETO;
	}

	virtual ContextOrder contextOrder( const Drawable *draw, const Coord3D *pos, Bool selects ) const override
	{
		return RA3ContextOrders::on() ? RA3ContextOrders::at( draw, pos, selects ) : CONTEXT_NOT_SAID;
	}
	virtual GameMessage::Type orderRemembered( CommandTranslator::CommandEvaluateType type ) const override { return RA3ContextOrders::orderRemembered( type ); }
	virtual void giveRallyPoint( const Coord3D *pos, const Object *under ) const override { RA3ContextOrders::giveRallyPoint( pos, under ); }
	virtual Bool commandsGuests() const override { return RA3ContextOrders::commandsGuests(); }
	virtual Bool refusesSelection( const Drawable *draw ) const override { return RA3Selection::refuses( draw ); }
	virtual Bool windowsHideSelectable() const override { return RA3Selection::asksWindows(); }
	virtual Bool refusesMove( GameMessage::Type msgType, const Coord3D *pos ) const override;
	virtual Bool refusesGroundOrder( const Coord3D *pos, CommandTranslator::CommandEvaluateType type, GameMessage::Type &result ) const override;
	virtual Bool ordersGroundOnly() const override
	{
		return RA3InGameUI::cursorChainOn() && (TheInGameUI->isInAttackMoveToMode() || RA3InGameUI::get()->isInReverseMoveMode());
	}
	virtual Bool canReach( const Drawable *draw, const Coord3D *pos, Bool &reaches ) const override;
	virtual Bool beginMoveToObject( const Drawable *draw ) override;
	virtual void endMoveToObject() override { m_reachAt = nullptr; }
	virtual Bool hintsAttackMoveFirst() const override { return RA3InGameUI::cursorChainOn(); }
	virtual void noteTarget( GameMessage *msg, const Object *target ) const override;
	virtual Bool beginWeighing( const Object *obj ) override;
	virtual void endWeighing() override { Object::setSeenTeam( nullptr, nullptr ); }
	virtual Bool ignoresWorldClicks() const override
	{
		return rules4Switch( CSE_LOGIC_ENV("CSE_RA3_UI_INPUT_CAM_LETTERBOX_OLD") ) && RA3UI::worldCaptured();
	}
	virtual Bool changeVeterancy( Object *obj, Bool up ) const override;

	virtual Bool hintsOrderFirst() const override
	{
		return RA3InGameUI::cursorChainOn() &&
			(TheInGameUI->isInForceAttackMode() || TheInGameUI->isInAttackMoveToMode() ||
			 TheInGameUI->isInForceMoveToMode() || RA3InGameUI::get()->isInReverseMoveMode() ||
			 (rules4Switch( CSE_LOGIC_ENV("CSE_RA3_TACTICAL_CMD_MODES_OLD") ) && RA3InGameUI::get()->isInPlaceRallyPointMode()));
	}
	virtual void setCursor( Mouse::MouseCursor cursor ) const override
	{
		if (RA3InGameUI::cursorChainOn())
			TheInGameUI->setMouseCursor( cursor );
		else
			CommandXlatExtension::setCursor( cursor );
	}
	virtual void restoreCursor( Mouse::MouseCursor cursor ) const override
	{
		setCursor( cursor );
		if (RA3InGameUI::cursorChainOn())
			RA3InGameUI::get()->refreshWorldCursor();
	}
	/// CustomSageEngine (E262 12-14: the tester's report 8; the calibration e262c1: with the real mouse over a building or a unit the selection's
	/// hint's "Select" / arrow came after InGameUI's each-frame hook, the cursor was drawn) while a building is being placed (Red Alert
	/// 3's ghost: RA3AimCursor::placing, never under CSE_RA3_PLACE_HIDE_POINTER_OLD=1) and the mouse is over the world: none here too
	virtual Bool hidesPointer() const override { return RA3AimCursor::placing() && !RA3UI::mouseOverInterface(); }
	virtual void onSelectionChanged() const override
	{
		if (rules4Switch( CSE_LOGIC_ENV("CSE_RA3_UI_SEL_CURSOR_OVERLAY_OLD") ))
			RA3InGameUI::get()->refreshWorldCursor();
	}

	virtual SelectAnswer selects( const std::list<Drawable *> &under, Bool isPoint ) const override
	{
		return isPoint ? RA3Selection::click( under ) : RA3Selection::box( under );
	}
	virtual SelectAnswer selectsAlike( const ICoord2D &at ) const override { return RA3Selection::doubleClick( at ); }
	virtual Bool takesGroupKey( GroupKey key, Int group ) const override { return RA3Selection::groupKey( key, group ); }
	virtual Bool selectsAll() const override { return RA3Selection::all(); }

	virtual Bool blocksScrolling() const override { return isLookAtScrollBlocked(); }
	virtual Bool stopsOnlyScrolls() const override { return uiInputCamLetterboxOn(); }
	virtual Bool dragsViewFarther() const override { return TRUE; }
	virtual Bool scrollsBy( ScrollWay way, const Coord2D &toward, Real held, Real frames, Coord2D &offset ) const override
	{
		return RA3ViewControls::scroll( way, toward, held, frames, offset );
	}
	virtual void stopsDragAt( Bool &inX, Bool &inY ) const override { RA3ViewControls::dragStops( inX, inY ); }
	virtual Real turnOfPixel() const override { return RA3ViewControls::turnOfPixel(); }
	virtual Bool zoomsBy( Real steps ) const override { return RA3ViewControls::zoom( steps ); }
	virtual void onViewSaved() const override { RA3ViewControls::saved(); }
	virtual Bool isCollectableCrate( const Object *obj ) const override;
	virtual Bool canSelectionCollectCrate( const Object *crate ) const override;
	virtual Bool postRallyPointForSelection( const Coord3D *pos ) const override;
	virtual Bool tryRallyOnSelectedFactory( const Object *under, CommandTranslator::CommandEvaluateType type, GameMessage::Type &result ) const override;
	virtual void appendExitContainerArg( GameMessage *exitMsg, const Object *objWantingExit ) const override;

private:
	/// (R10.1) in Red Alert 3 an order on what nothing else is done with and is not one's own (an ore node, a neutral building, an
	/// enemy's that cannot be attacked) is a move there
	static const Object *movedTo( const Drawable *draw )
	{
		const Object *other = draw ? draw->getObject() : nullptr;
		return other && !other->isLocallyControlled() ? other : nullptr;
	}

	/// (P-F PF-10) the point a move's reach is asked at, when not the click's (A8CF20: the object's position)
	const Coord3D *m_reachAt = nullptr;
};

//-------------------------------------------------------------------------------------------------
CommandXlatExtension &CommandXlatExtension::get()
{
	static CommandXlatExtension s_zeroHour;
	static RA3CommandXlat s_ra3;
	return TheGlobalData && TheGlobalData->m_ra3Only ? s_ra3 : s_zeroHour;
}

//-------------------------------------------------------------------------------------------------
/// the one with the highest VoicePriority first; of several, the one nearest the listener (87C1D0, E1;
/// CSE_RA3_VOICE_NEAREST_OLD=1: the first of them)
const DrawableList *RA3CommandXlat::voiceOrder( const DrawableList *list, DrawableList &reordered ) const
{
	// (87C1D0 asks 5045E0 for each, E1) no answer at all while one of them is still speaking (CSE_RA3_VOICE_BUSY_OLD=1: only
	// the one that would answer counts)
	if( rules4Switch( CSE_LOGIC_ENV("CSE_RA3_VOICE_BUSY_OLD") ) && !Sage::tiberiumGame() && TheAudio )
		for( DrawableListCIt it = list->begin(); it != list->end(); ++it )
		{
			const Object *one = (*it) ? (*it)->getObject() : nullptr;
			if( one && !one->isKindOf( KINDOF_IGNORED_IN_GUI ) && TheAudio->isObjectPlayingVoice( one->getID() ) )
				return &reordered;	// (empty)
		}
	if( list->size() <= 1 )
		return list;
	Drawable *bestDraw = nullptr;
	Int bestPri = -0x7fffffff;
	const Coord3D *ear = rules4Switch( CSE_LOGIC_ENV("CSE_RA3_VOICE_NEAREST_OLD") ) && !Sage::tiberiumGame() && TheAudio ? TheAudio->getListenerPosition() : nullptr;
	Real bestDistSqr = 0.0f;
	for( DrawableListCIt it = list->begin(); it != list->end(); ++it )
	{
		const Object *cand = (*it) ? (*it)->getObject() : nullptr;
		if( !cand || cand->isKindOf( KINDOF_IGNORED_IN_GUI ) )
			continue;
		if( const RA3HordeContain *horde = RA3HordeContain::of( cand ) )
			if( const Object *member = horde->getNearestMember( nullptr ) )
				cand = member;
		if( !cand->getTemplate() )
			continue;
		const Int pri = RA3SoundSelectorClientUpdate::voicePriorityOf( cand, ra3VoiceAttrsOf( cand->getTemplate() ).voicePriority );
		Real distSqr = 0.0f;
		if( ear )
		{
			Coord3D away = *(*it)->getPosition();
			away.sub( *ear );
			distSqr = away.lengthSqr();
		}
		if( !bestDraw || pri > bestPri || ( ear && pri == bestPri && distSqr < bestDistSqr ) )
		{
			bestDraw = *it;
			bestPri = pri;
			bestDistSqr = distSqr;
		}
	}
	if( !bestDraw || bestDraw == *list->begin() )
		return list;
	reordered.push_back( bestDraw );
	for( DrawableListCIt it = list->begin(); it != list->end(); ++it )
		if( *it != bestDraw )
			reordered.push_back( *it );
	return &reordered;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (multi-game 1.3.4): a Command & Conquer 3 squad answers with a member's voice (its voices are its members': the
/// squad has none), from where that member is
Object *RA3CommandXlat::speakerOf( Object *obj ) const
{
	if( const RA3HordeContain *horde = RA3HordeContain::of( obj ) )
		if( Object *member = horde->getNearestMember( nullptr ) )
			return member;
	return obj;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (multi-game 1.3.4): another player's Command & Conquer 3 squad (its box under the mouse): its member nearest
/// the point stands for it (the orders go to members: a unit shoots that one; a squad told to attack a member attacks
/// the whole squad, RA3HordeContain)
Bool RA3CommandXlat::refineTarget( const Coord3D *pos, Drawable *&draw, Object *&obj ) const
{
	if( obj && pos && !obj->isLocallyControlled() )
		if( const RA3HordeContain *horde = RA3HordeContain::of( obj ) )
			if( Object *member = horde->getNearestMemberTo( *pos ) )
				if( member->getDrawable() )
				{
					obj = member;
					draw = member->getDrawable();
					return TRUE;
				}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (Red Alert 3, R5.12): by the special power itself
Bool RA3CommandXlat::specialPowerVoice( Object *obj, const PickAndPlayInfo *info, const AudioEventRTS *&sound ) const
{
	const RA3PickAndPlayInfo *ra3Info = dynamic_cast<const RA3PickAndPlayInfo *>( info );
	if( ra3Info && ra3Info->m_ra3SpecialPowerTemplate )
	{
		if( RA3SpecialPowerModule *module = RA3ObjectExtension::specialPowerModule( obj, ra3Info->m_ra3SpecialPowerTemplate ) )
		{
			sound = &module->getInitiateSound();
			// (87AFF0, E1) the unit's own line for the power, the one for being under attack first. The importer writes the ordinary one into the module as well:
			// CSE_RA3_ABILITY_VOICE_HURRY_OLD=1: that one whenever there is one, so an Apollo called home under fire answered as at any time
			if( RA3SpecialPowerModule::ra3ClickVoiceOn() )
			{
				const Bool none = sound->getEventName().isEmpty();
				const AudioEventRTS *named = none || RA3SpecialPowerModule::ra3VoiceSwitch( CSE_LOGIC_ENV( "CSE_RA3_ABILITY_VOICE_HURRY_OLD" ) ) ? module->getNamedVoice( 0 ) : nullptr;
				if( none || named != nullptr )
					sound = named;
			}
		}
		return TRUE;
	}
	if( info && info->m_specialPowerTemplate )
	{
		if( SpecialPowerModuleInterface *module = obj->getSpecialPowerModule( info->m_specialPowerTemplate ) )
			sound = &module->getInitiateSound();
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, P-F PF-10 UI-1): a move, attack move or force move nobody selected can reach: no order, no voice
/// (A81EA0 not called: the click handler returns 1). The waypoint mode as before (the original's not read)
Bool RA3CommandXlat::refusesMove( GameMessage::Type msgType, const Coord3D *pos ) const
{
	return ra3UiReachOn()
		&& ( msgType == GameMessage::MSG_DO_MOVETO || msgType == GameMessage::MSG_DO_ATTACKMOVETO || msgType == GameMessage::MSG_DO_FORCEMOVETO )
		&& !ra3SelectionCanReach( m_reachAt != nullptr ? m_reachAt : pos );
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (Red Alert 3, test10 T1): no order on the ground with all of them dug in
Bool RA3CommandXlat::refusesGroundOrder( const Coord3D *pos, CommandTranslator::CommandEvaluateType type, GameMessage::Type &result ) const
{
	if( !ra3SelectionDugIn() )
		return FALSE;
	result = ra3DugInGroundOrder( pos, type );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, P-F PF-10 UI-1): Red Alert 3's test (ra3SelectionCanReach): no pass for the shroud, the structures
/// in, no CLIFF locomotor case (6AF3A0 asks the surfaces); on an object taken as a move at its position
Bool RA3CommandXlat::canReach( const Drawable *draw, const Coord3D *pos, Bool &reaches ) const
{
	if( !ra3UiReachOn() )
		return FALSE;
	const Object *other = movedTo( draw );
	reaches = ra3SelectionCanReach( other ? other->getPosition() : pos );
	if( reaches && other && ra3UiEncloseReachOn() && !ra3SelectionHasGroundOrNavalNonCloned() )
		reaches = FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, P-F PF-10; Phase 3, 0xA8CF20): on such an object the reach is to its position, and at least one
/// selected local unit must not be AIR and must not have CLONED status
Bool RA3CommandXlat::beginMoveToObject( const Drawable *draw )
{
	const Object *other = movedTo( draw );
	if( !other || ( ra3UiReachOn() && ra3UiEncloseReachOn() && !ra3SelectionHasGroundOrNavalNonCloned() ) )
		return FALSE;
	m_reachAt = other->getPosition();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (A827B0, A82720; 7776A0, E1) what he sees in the fog is a picture of the building as he last saw it, and the order says so: 1.12's holds the
/// picture's number, which is the building's own, as an argument of another kind (5, an object's is 4). Its logic has every player's pictures and
/// finds the place by it; ours has only the local player's, so the place goes with the order. CSE_RA3_FOG_ORDER_OLD=1: the number alone
void RA3CommandXlat::noteTarget( GameMessage *msg, const Object *target ) const
{
	if( Sage::tiberiumGame() || !rules4Switch( CSE_LOGIC_ENV("CSE_RA3_FOG_ORDER_OLD") ) || msg == nullptr || target == nullptr )
		return;
	const Player *me = ThePlayerList != nullptr ? ThePlayerList->getLocalPlayer() : nullptr;
	const PartitionData *pd = target->friend_getConstPartitionData();
	const GhostObject *picture = pd != nullptr ? pd->getGhostObject() : nullptr;
	if( me != nullptr && picture != nullptr && target->getShroudedStatus( me->getPlayerIndex() ) == OBJECTSHROUD_FOGGED &&
			picture->hasClientSnapshot( me->getPlayerIndex() ) )
		msg->appendLocationArgument( *picture->getParentPosition() );
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (R11.4): while an order on an object the local player sees only in the fog is weighed (its cursor, the order it
/// makes), the object counts as being of the team it was when he last saw it (Red Alert 3's pictures of what he saw:
/// GhostClientInfo; Object::setSeenTeam): a neutral building taken by an enemy in the fog is still taken for a neutral
/// one. CSE_RA3_SEEN_OLD=1: as it is now, as before
Bool RA3CommandXlat::beginWeighing( const Object *obj )
{
	static const bool old = getenv("CSE_RA3_SEEN_OLD") && getenv("CSE_RA3_SEEN_OLD")[0] == '1';
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (old || !obj || !me || !TheTeamFactory || obj->getShroudedStatus(me->getPlayerIndex()) < OBJECTSHROUD_FOGGED)
		return FALSE;
	const PartitionData *pd = obj->friend_getConstPartitionData();
	const GhostObject *ghost = pd ? pd->getGhostObject() : nullptr;
	GhostClientInfo seen;
	if (!ghost || !ghost->getClientSnapshot(me->getPlayerIndex(), seen) || seen.team == 0)
		return FALSE;
	Team *then = TheTeamFactory->findTeamByID((TeamID)seen.team);
	if (!then || then == obj->getTeam())
		return FALSE;
	Object::setSeenTeam(obj, then);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3CommandXlat::changeVeterancy( Object *obj, Bool up ) const
{
	if (RA3ExperienceTracker *ra3Et = RA3ObjectExtension::experienceTracker(obj))
	{
		if (!ra3Et->isTrainable())
			return TRUE;
		VeterancyLevel oldVet = ra3Et->getVeterancyLevel();
		VeterancyLevel newVet = oldVet;
		if (up)
		{
			if (oldVet < LEVEL_LAST)
				newVet = (VeterancyLevel)((Int)oldVet + 1);
		}
		else if (oldVet > LEVEL_FIRST)
		{
			newVet = (VeterancyLevel)((Int)oldVet - 1);
		}
		ra3Et->setVeterancyLevel(newVet);
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
static Bool ra3RalliesAll()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_RALLY_ALL_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1') && TheKeyboard != nullptr && TheKeyboard->isShift();
}

Bool RA3CommandXlat::isCollectableCrate( const Object *obj ) const
{
	return RA3Collect::on() && RA3Collect::isCrate( obj );
}

Bool RA3CommandXlat::canSelectionCollectCrate( const Object *crate ) const
{
	Bool reaches = TRUE;
	if (canReach( crate->getDrawable(), crate->getPosition(), reaches ) && !reaches)
		return FALSE;
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	for (DrawableListCIt it = selected->begin(); it != selected->end(); ++it)
	{
		const Object *unit = *it ? (*it)->getObject() : nullptr;
		if (unit && unit->isLocallyControlled() && !unit->isUsingAirborneLocomotor() && !RA3WeaponStatuses::isOn( unit, "CLONED" ))
			return TRUE;
	}
	return FALSE;
}

Bool RA3CommandXlat::postRallyPointForSelection( const Coord3D *pos ) const
{
	if (!ra3RalliesAll())
		return FALSE;
	for (const Drawable *draw : *TheInGameUI->getAllSelectedDrawables())
		if (draw != nullptr && draw->getObject() != nullptr)
			RA3Commands::postRallyPoint( draw->getObject(), *pos, nullptr, TRUE );
	return TRUE;
}

Bool RA3CommandXlat::tryRallyOnSelectedFactory( const Object *under, CommandTranslator::CommandEvaluateType type, GameMessage::Type &result ) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_RALLY_CANCEL_OLD");
	if (under == nullptr || !Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1') || under->getDrawable() == nullptr
		|| !under->getDrawable()->isSelected()
		|| !TheInGameUI->canSelectedObjectsDoAction( InGameUI::ACTIONTYPE_SET_RALLY_POINT, nullptr, InGameUI::SELECTION_ALL, FALSE ))
		return FALSE;
	if (type == CommandTranslator::DO_HINT)
	{
		GameMessage *hint = TheMessageStream->appendMessage( GameMessage::MSG_SET_RALLY_POINT_HINT );
		hint->appendLocationArgument( *under->getPosition() );
		result = GameMessage::MSG_SET_RALLY_POINT_HINT;
		return TRUE;
	}
	if (type == CommandTranslator::DO_COMMAND)
		for (const Drawable *draw : *TheInGameUI->getAllSelectedDrawables())
			if (draw != nullptr && draw->getObject() != nullptr)
				RA3Commands::postRallyPoint( draw->getObject(), *under->getPosition(), under, ra3RalliesAll() );
	result = GameMessage::MSG_SET_RALLY_POINT;
	return TRUE;
}

void RA3CommandXlat::appendExitContainerArg( GameMessage *exitMsg, const Object *objWantingExit ) const
{
	const char *exitOld = CSE_LOGIC_ENV("CSE_RA3_EXIT_ONE_OLD");
	if (Sage::isRedAlert3Family() && !(exitOld != nullptr && exitOld[0] == '1') && objWantingExit->getContainedBy() != nullptr)
		exitMsg->appendObjectIDArgument( objWantingExit->getContainedBy()->getID() );
}
