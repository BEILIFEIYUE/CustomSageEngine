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

// RA3SpecialPowerModule.cpp -- Red Alert 3's SpecialPowerModule (SpecialPower.xsd)

#include "PreRTS.h"
#include "Common/LogicSwitch.h"

#include "Common/BitFlagsIO.h"
#include "Common/GameAudio.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/ScoreKeeper.h"
#include "Common/PlayerList.h"
#include "Common/SageAssetManager.h"
#include "Common/SageAssetStream.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"

#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3AudioSettings4.h"
#include "GameClient/RA3Eva.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameClient/RA3InGameUI.h"

#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3SpawnHordeMemberSpecialPower.h"
#include "GameLogic/Module/DeletionUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3EjectPassengersUpdate.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3ModuleCast.h"
#include "GameLogic/Module/RA3MovementSpecialPower.h"
#include "GameLogic/Module/RA3ReconstituteStateSpecialAbility.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3RestrictSpecialPowerBehavior.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3ShapeTest.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameClient/RA3DrawableExtension.h"

#include <algorithm>
#include <map>
#include <string>

//-------------------------------------------------------------------------------------------------
RA3SpecialPowerModuleData::RA3SpecialPowerModuleData()
{
	m_disabledTypesToIgnore.set( DISABLED_HELD );
}

//-------------------------------------------------------------------------------------------------
static void parseRA3SPFilter( INI *ini, void *, void *store, const void * )
{
	static_cast<RA3ObjectFilter *>( store )->parse( ini );
}

static void parseRA3SPCanAffectFilter( INI *ini, void *instance, void *store, const void * )
{
	static_cast<RA3SpecialPowerModuleData *>( instance )->m_hasCanAffectFilter = TRUE;
	static_cast<RA3ObjectFilter *>( store )->parse( ini );
}

//-------------------------------------------------------------------------------------------------
/* static */ void RA3SpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	BehaviorModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate",      RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI, nullptr, offsetof( RA3SpecialPowerModuleData, m_specialPowerTemplate ) },
		{ "UpdateModuleStartsAttack",  INI::parseBool,                 nullptr, offsetof( RA3SpecialPowerModuleData, m_updateModuleStartsAttack ) },
		{ "StartsPaused",              INI::parseBool,                 nullptr, offsetof( RA3SpecialPowerModuleData, m_startsPaused ) },
		{ "StartsReady",               INI::parseBool,                 nullptr, offsetof( RA3SpecialPowerModuleData, m_startsReady ) },
		{ "InitiateSound",             INI::parseAudioEventRTS,        nullptr, offsetof( RA3SpecialPowerModuleData, m_initiateSound ) },
		{ "ScriptedSpecialPowerOnly",  INI::parseBool,                 nullptr, offsetof( RA3SpecialPowerModuleData, m_scriptedSpecialPowerOnly ) },
		{ "SelfAttributeModifier",     INI::parseAsciiString,          nullptr, offsetof( RA3SpecialPowerModuleData, m_selfAttributeModifier ) },
		{ "AreaModifier",              INI::parseAsciiString,          nullptr, offsetof( RA3SpecialPowerModuleData, m_areaModifier ) },
		{ "RA3AreaModifier",           INI::parseAsciiString,          nullptr, offsetof( RA3SpecialPowerModuleData, m_areaModifier ) },
		{ "AreaModifierRange",         INI::parseReal,                 nullptr, offsetof( RA3SpecialPowerModuleData, m_areaModifierRange ) },
		{ "RA3AreaModifierRange",      INI::parseReal,                 nullptr, offsetof( RA3SpecialPowerModuleData, m_areaModifierRange ) },
		{ "AreaModifierAffects",       INI::parseAsciiStringVector,    nullptr, offsetof( RA3SpecialPowerModuleData, m_areaModifierAffects ) },
		{ "RA3AreaModifierAffects",    INI::parseAsciiStringVector,    nullptr, offsetof( RA3SpecialPowerModuleData, m_areaModifierAffects ) },
		{ "DisabledTypesToIgnore",     DisabledMaskType::parseFromINI, nullptr, offsetof( RA3SpecialPowerModuleData, m_disabledTypesToIgnore ) },
		{ "RA3DisabledTypesToIgnore",  DisabledMaskType::parseFromINI, nullptr, offsetof( RA3SpecialPowerModuleData, m_disabledTypesToIgnore ) },
		{ "LeechTrigger",              INI::parseAsciiString,          nullptr, offsetof( RA3SpecialPowerModuleData, m_leechTrigger ) },
		{ "RA3LeechTrigger",           INI::parseAsciiString,          nullptr, offsetof( RA3SpecialPowerModuleData, m_leechTrigger ) },
		{ "LeechFrom",                 INI::parseAsciiString,          nullptr, offsetof( RA3SpecialPowerModuleData, m_leechFrom ) },
		{ "RA3LeechFrom",              INI::parseAsciiString,          nullptr, offsetof( RA3SpecialPowerModuleData, m_leechFrom ) },
		{ "AreaModifierFilter",        parseRA3SPFilter,               nullptr, offsetof( RA3SpecialPowerModuleData, m_areaModifierFilter ) },
		{ "RA3AreaModifierFilter",     parseRA3SPFilter,               nullptr, offsetof( RA3SpecialPowerModuleData, m_areaModifierFilter ) },
		{ "IgnoreTemporarilyBusy",     INI::parseBool,                 nullptr, offsetof( RA3SpecialPowerModuleData, m_ignoreTemporarilyBusy ) },
		{ "RA3IgnoreTemporarilyBusy",  INI::parseBool,                 nullptr, offsetof( RA3SpecialPowerModuleData, m_ignoreTemporarilyBusy ) },
		{ "IdleWhenStartingPower",     INI::parseBool,                 nullptr, offsetof( RA3SpecialPowerModuleData, m_idleWhenStarting ) },
		{ "RA3IdleWhenStartingPower",  INI::parseBool,                 nullptr, offsetof( RA3SpecialPowerModuleData, m_idleWhenStarting ) },
		{ "ObjectFilterDistType",      INI::parseInt,                  nullptr, offsetof( RA3SpecialPowerModuleData, m_objectFilterDistType ) },
		{ "RA3ObjectFilterDistType",   INI::parseInt,                  nullptr, offsetof( RA3SpecialPowerModuleData, m_objectFilterDistType ) },
		{ "CanAffectFilter",           parseRA3SPCanAffectFilter,      nullptr, offsetof( RA3SpecialPowerModuleData, m_canAffectFilter ) },
		{ "RA3CanAffectFilter",        parseRA3SPCanAffectFilter,      nullptr, offsetof( RA3SpecialPowerModuleData, m_canAffectFilter ) },
		{ "SetModelCondition",         INI::parseAsciiString,          nullptr, offsetof( RA3SpecialPowerModuleData, m_setModelCondition ) },
		{ "RA3SetModelCondition",      INI::parseAsciiString,          nullptr, offsetof( RA3SpecialPowerModuleData, m_setModelCondition ) },
		{ "SetModelConditionTime",     INI::parseDurationUnsignedInt,  nullptr, offsetof( RA3SpecialPowerModuleData, m_setModelConditionTime ) },
		{ "RA3SetModelConditionTime",  INI::parseDurationUnsignedInt,  nullptr, offsetof( RA3SpecialPowerModuleData, m_setModelConditionTime ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
/// (6DDC40: the module's +0x24, 6E87A0; the one that moves its object, 0x11B, is both a power and an update)
RA3SpecialPowerModule *RA3SpecialPowerModule::fromBehavior( BehaviorModule *bm )
{
	if (bm == nullptr)
		return nullptr;
	if (RA3SpecialPowerModule *spm = ra3ModuleAs<RA3SpecialPowerModule>(bm))
		return spm;
	if (RA3MovementSpecialPower *mov = ra3ModuleAs<RA3MovementSpecialPower>(bm))
		return mov->getSpecialPowerHelper();
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/// (as above)
const RA3SpecialPowerModule *RA3SpecialPowerModule::fromBehavior( const BehaviorModule *bm )
{
	return fromBehavior(const_cast<BehaviorModule *>(bm));
}

//-------------------------------------------------------------------------------------------------
/// (6DDCA0: the module's +0x84, its +0x14)
Bool RA3SpecialPowerModule::isUpdateForPower( const BehaviorModule *m, const RA3SpecialPowerTemplate *sp )
{
	const RA3SpecialPowerUpdateInterface *update = dynamic_cast<const RA3SpecialPowerUpdateInterface *>( m );
	return update != nullptr && sp != nullptr && update->ra3IsForPower( sp );
}

//-------------------------------------------------------------------------------------------------
/** (6EB920) it counts nothing yet: that begins when its object is done (720300), for a spell book's as it is made (737EA0) */
RA3SpecialPowerModule::RA3SpecialPowerModule( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
	m_pausedCount = 0;
	m_pausedOnFrame = 0;
	m_pausedPercent = 0.0f;
	m_chargeFrames = 0;
	m_availableOnFrame = 0x7FFFFFFF;
	if( !ownerComesLast() )
		beginClock();
}

//-------------------------------------------------------------------------------------------------
/// (7C1C90, RA3ObjectExtension::makeModules) an object's modules are made before it has its owner. GGC_RA3_TEAM_FIRST_OLD=1, and Command & Conquer 3's: after
Bool RA3SpecialPowerModule::ownerComesLast()
{
	return RA3ObjectExtension::isNew( GGC_LOGIC_ENV( "GGC_RA3_TEAM_FIRST_OLD" ) );
}

/** (737EA0; 737EE0 and 737EC0 for what is made whole) told that all its object's modules are there: it has its owner by now, whose clock may be the one that
	* counts. Its own clock is his object's too: without him nothing began */
void RA3SpecialPowerModule::onObjectCreated()
{
	if( ownerComesLast() )
		beginClock();
}

void RA3SpecialPowerModule::beginClock()
{
	if( !ra3ChargeOn() )
		constructOld();
	else if( !getObject()->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
		startCounting();
}

//-------------------------------------------------------------------------------------------------
/// what is another game's, or 1 in its switch, goes the way before 1.12's
static Bool ra3Is112( const char *old )
{
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
}

/// GGC_RA3_SP_CHARGE_OLD=1: when it counts, is ready, is paused (RA3SpecialPowerModuleOld.inl)
Bool RA3SpecialPowerModule::ra3ChargeOn() { return ra3Is112( GGC_LOGIC_ENV( "GGC_RA3_SP_CHARGE_OLD" ) ); }
/// GGC_RA3_SP_FIRE_OLD=1: what it asks and does when it is used (RA3SpecialPowerModuleOld.inl)
Bool RA3SpecialPowerModule::ra3FireOn() { return ra3Is112( GGC_LOGIC_ENV( "GGC_RA3_SP_FIRE_OLD" ) ); }

//-------------------------------------------------------------------------------------------------
/** (720300) its object is done (737EE0; one loaded from the map as it wakes, 737EC0): it counts from now, or is ready at once
	* (AvailableAtStart). A power all of its owner's objects share has one clock with him: made here when he has none. (871240 puts a player's
	* power in the list of the clocks on the screen, 77C710 its object in its manager's: ours look for them, RA3UIData, updateSharedPowerTimers) */
void RA3SpecialPowerModule::startCounting()
{
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	if( sp == nullptr )
		return;
	const Bool shared = sp->ra3SharedSync();
	if( !shared && !getObject()->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
		startPowerRecharge();
	if( getRA3SpecialPowerModuleData()->m_startsPaused )
		pauseCountdown( TRUE );
	if( shared )
		startSharedClock( getObject()->getControllingPlayer() );
	else if( startsReady() )
		setReadyFrame( TheGameLogic->getFrame() );
}

/// (8455D0, 845430 with their last argument 1) none if he has one
void RA3SpecialPowerModule::startSharedClock( Player *player )
{
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	RA3PlayerTechManager *clocks = player != nullptr ? RA3Player::techManagerOf( player ) : nullptr;
	if( clocks != nullptr && !clocks->hasSharedPowerTimer( sp ) )
		clocks->expressSpecialPowerReadyFrame( sp, TheGameLogic->getFrame() + ( startsReady() ? 0u : sharedFrames() ) );
}

/** (839C50) its ReloadTime in whole frames, the rest cut off */
UnsignedInt RA3SpecialPowerModule::reloadFrames() const
{
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	if( sp == nullptr )
		return 0;
	const Real seconds = sp->getRA3ReloadSeconds();
	return seconds >= 0.0f ? (UnsignedInt)(Int)( seconds * 15.0f ) : sp->getReloadTime();
}

/** (83BA20) by the object's RECHARGE_TIME, one frame at least. (RESPECT_RECHARGE_TIME_DISCOUNT makes it 1 + the player's +504 as long:
	* 8557A0 sets that to 0 and nobody else writes it) */
UnsignedInt RA3SpecialPowerModule::chargeFrames() const
{
	const SageAttributeModifierPool *pool = SageAttributeModifierPool::of( getObject() );
	const Real scale = pool != nullptr ? pool->multiplier( SageAttributeModifierPool::RECHARGE_TIME ) : 1.0f;
	const Int frames = (Int)( scale * (Real)reloadFrames() );
	return frames != 0 ? (UnsignedInt)frames : 1u;
}

/// (845430) a shared clock's: no object's modifier has a part in it
UnsignedInt RA3SpecialPowerModule::sharedFrames() const
{
	const UnsignedInt frames = reloadFrames();
	return frames != 0 ? frames : 1u;
}

//-------------------------------------------------------------------------------------------------
const AudioEventRTS &RA3SpecialPowerModule::getInitiateSound() const
{
	return getRA3SpecialPowerModuleData()->m_initiateSound;
}

//-------------------------------------------------------------------------------------------------
/** (87AFF0, E1: voice requests 31..34, a click, read the first four names; 35, the power starting, the last four) */
//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::ra3ClickVoiceOn()
{
	return ra3VoiceSwitch( GGC_LOGIC_ENV("GGC_RA3_ABILITY_VOICE_CLICK_OLD") );
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::ra3VoiceSwitch( const char *old )
{
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
const AudioEventRTS *RA3SpecialPowerModule::getNamedVoice( Int firstSlot ) const
{
	const RA3SpecialPowerTemplate *spt = getRA3SpecialPowerModuleData()->m_specialPowerTemplate;
	const BodyModuleInterface *body = getObject()->getBodyModule();
	const UnsignedInt *lastDmg = body != nullptr ? body->getLastDamageTimestamp() : nullptr;
	// (87AFF0, E1: 7188A0 and 877870) hurt within the data's time and an enemy within its range; GGC_RA3_VOICE_ATTACK_TIME_OLD=1:
	// hurt within 5 seconds
	const Bool byData = ra3VoiceSwitch( GGC_LOGIC_ENV("GGC_RA3_VOICE_ATTACK_TIME_OLD") );
	const Real seconds = byData ? RA3AudioSettings4::voiceAttackSeconds() : 5.0f;
	Bool underAttack = lastDmg != nullptr && *lastDmg != 0 && *lastDmg != 0xFFFFFFFFu &&
		TheGameLogic->getFrame() <= *lastDmg + (UnsignedInt)(LOGICFRAMES_PER_SECOND * seconds);
	if (underAttack && byData)
	{
		PartitionFilterRelationship enemies( getObject(), PartitionFilterRelationship::ALLOW_ENEMIES );
		PartitionFilterAlive alive;
		PartitionFilter *filters[] = { &enemies, &alive, nullptr };
		underAttack = ThePartitionManager->getClosestObject( getObject(), RA3AudioSettings4::voiceEnemyRange(), FROM_BOUNDINGSPHERE_2D, filters ) != nullptr;
	}
	const auto its = [this]( UnsignedInt hash ) -> const AudioEventRTS *
	{
		if (hash == 0u)
			return nullptr;
		const AudioEventRTS *named = getObject()->getTemplate()->getPerUnitSound(AsciiString(Sage::namedSoundKey(hash).c_str()));
		return named != nullptr && !named->getEventName().isEmpty() ? named : nullptr;
	};
	// (87AFF0, E1: 878D40, 878C10) a unit that has no such line has the ordinary one: the MiG called home. GGC_RA3_ABILITY_VOICE_FALLBACK_OLD=1: it says nothing
	if (const UnsignedInt hurried = underAttack ? spt->getRA3VoiceHash(firstSlot + 2) : 0u)
	{
		const AudioEventRTS *line = its( hurried );
		if (line != nullptr || !ra3VoiceSwitch( GGC_LOGIC_ENV("GGC_RA3_ABILITY_VOICE_FALLBACK_OLD") ))
			return line;
	}
	return its( spt->getRA3VoiceHash(firstSlot) );
}

//-------------------------------------------------------------------------------------------------
RA3SpecialPowerModule::~RA3SpecialPowerModule()
{
}

//-------------------------------------------------------------------------------------------------
/** (838720) its own clock only: a power its owner's objects share does not hear of it */
void RA3SpecialPowerModule::setReadyFrame( UnsignedInt frame )
{
	if( !ra3ChargeOn() )
		setReadyFrameOld( frame );
	else
		m_availableOnFrame = frame;
}

//-------------------------------------------------------------------------------------------------
/// a test's: ready now, whichever clock it goes by
void RA3SpecialPowerModule::setReadyNow()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	setReadyFrame( now );
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	RA3PlayerTechManager *clocks = getObject()->getControllingPlayer() != nullptr ? RA3Player::techManagerOf( getObject()->getControllingPlayer() ) : nullptr;
	if( sp != nullptr && sp->ra3SharedSync() && clocks != nullptr )
		clocks->expressSpecialPowerReadyFrame( sp, now );
}

//-------------------------------------------------------------------------------------------------
/** (6EBA50) */
void RA3SpecialPowerModule::onSpecialPowerCreation()
{
	if( !ra3ChargeOn() )
	{
		onSpecialPowerCreationOld();
		return;
	}
	startPowerRecharge();
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	RA3PlayerTechManager *clocks = getObject()->getControllingPlayer() != nullptr ? RA3Player::techManagerOf( getObject()->getControllingPlayer() ) : nullptr;
	if( sp != nullptr && sp->ra3SharedSync() && clocks != nullptr )
		m_availableOnFrame = clocks->getOrStartSpecialPowerReadyFrame( sp );
	if( getRA3SpecialPowerModuleData()->m_startsPaused )
		pauseCountdown( TRUE );
}

//-------------------------------------------------------------------------------------------------
/** (854300 -> 839490 -> 70AAA0) a technology its player gets starts no clock: a power of the spell book has counted since the book was
	* made, or was ready then. What a module does hear of is ra3Leech's */
void RA3SpecialPowerModule::onPlayerTechUnlocked()
{
	if( !ra3ChargeOn() )
		onPlayerTechUnlockedOld();
}

//-------------------------------------------------------------------------------------------------
const RA3PlayerTech *RA3SpecialPowerModule::getRequiredPlayerTech() const
{
	const RA3SpecialPowerTemplate *sp = getRA3SpecialPowerModuleData()->m_specialPowerTemplate;
	return sp ? sp->getRequiredPlayerTech() : nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3SpecialPowerTemplate *RA3SpecialPowerModule::getSpecialPowerTemplate() const
{
	return getRA3SpecialPowerModuleData()->m_specialPowerTemplate;
}

//-------------------------------------------------------------------------------------------------
AsciiString RA3SpecialPowerModule::getPowerName() const
{
	const RA3SpecialPowerTemplate *sp = getRA3SpecialPowerModuleData()->m_specialPowerTemplate;
	return sp ? sp->getName() : AsciiString::TheEmptyString;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::isModuleForPower( const RA3SpecialPowerTemplate *specialPowerTemplate ) const
{
	return getRA3SpecialPowerModuleData()->m_specialPowerTemplate == specialPowerTemplate;
}

//-------------------------------------------------------------------------------------------------
/** (70A580) not one that a script has set off and that is not over, nor with its object still unpacking. One with a clock of its own is not ready while that
	* stands still (70A5EB, E2: +52 must be 0); a shared one's does not. (GameLogic's +165, off only while a game is made).
	* GGC_RA3_SP_PAUSED_READY_OLD=1: a power held past its frame was ready, and could not be used */
Bool RA3SpecialPowerModule::isReady() const
{
	if( !ra3ChargeOn() )
		return isReadyOld();
	const Object *obj = getObject();
	if( m_firedByScript || RA3WeaponStatuses::isOn( obj, "UNPACKING" ) )
		return FALSE;
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	const UnsignedInt now = TheGameLogic->getFrame();
	Player *player = obj->getControllingPlayer();
	if( player == nullptr || sp == nullptr || !sp->ra3SharedSync() )
		return now >= m_availableOnFrame && ( m_pausedCount == 0 || !ra3Is112( GGC_LOGIC_ENV( "GGC_RA3_SP_PAUSED_READY_OLD" ) ) );
	// (83EC70) without a clock of his: never
	RA3PlayerTechManager *clocks = RA3Player::techManagerOf( player );
	return clocks != nullptr && clocks->hasSharedPowerTimer( sp ) && now >= clocks->getOrStartSpecialPowerReadyFrame( sp );
}

//-------------------------------------------------------------------------------------------------
/** for the screen: held (6D4AF0), or a shared one that no object of its owner's may use now (6E4070) */
Bool RA3SpecialPowerModule::isCountdownPaused() const
{
	if (m_pausedCount > 0)
		return TRUE;
	const RA3SpecialPowerTemplate *sp = getRA3SpecialPowerModuleData()->m_specialPowerTemplate;
	const Object *obj = getObject();
	const Player *player = obj ? obj->getControllingPlayer() : nullptr;
	const RA3PlayerTechManager *ptm = player ? RA3Player::techManagerOf(player) : nullptr;
	if (sp && sp->ra3SharedSync() && ptm && ra3SharedPauseOn())
	{
		if (ra3SharedBuiltOn() && !ptm->hasSharedPowerTimer(sp))
			return TRUE;
		for (const Object *o = TheGameLogic ? TheGameLogic->getFirstObject() : nullptr; o; o = o->getNextObject())
		{
			if (o->getControllingPlayer() != player || o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				continue;
			const RA3SpecialPowerModule *m = RA3ObjectExtension::specialPowerModule(o, sp);
			if (m != nullptr && m->ra3SharedSourceUsable())
				return FALSE;
		}
		return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (6EBAF0) */
Real RA3SpecialPowerModule::getPercentReady() const
{
	if( !ra3ChargeOn() )
		return getPercentReadyOld();
	const Object *obj = getObject();
	if( m_firedByScript || RA3WeaponStatuses::isOn( obj, "CARRYING_FLAG" ) )
		return 0.0f;
	if( isReady() )
		return 1.0f;
	if( m_pausedCount > 0 )
		return m_pausedPercent;
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	const Drawable *look = obj->getDrawable();
	// (6EBB54, E2: +160's bit 12 is STRUCTURE_UNPACKING, a building put down.) GGC_RA3_SP_UNPACK_PERCENT_OLD=1: UNPACKING, a unit that gets its ability out
	const ModelConditionFlagType unpacks = ra3Is112( GGC_LOGIC_ENV( "GGC_RA3_SP_UNPACK_PERCENT_OLD" ) ) ? MODELCONDITION_STRUCTURE_UNPACKING : MODELCONDITION_UNPACKING;
	if( sp == nullptr || ( look != nullptr && look->getModelConditionFlags().test( unpacks ) ) )
		return 0.0f;
	const UnsignedInt now = TheGameLogic->getFrame();
	Player *player = obj->getControllingPlayer();
	if( player != nullptr && sp->ra3SharedSync() )
	{
		// (83EC00) no clock, or more to go than a whole charge: nothing
		RA3PlayerTechManager *clocks = RA3Player::techManagerOf( player );
		if( clocks == nullptr || !clocks->hasSharedPowerTimer( sp ) )
			return 0.0f;
		const UnsignedInt ready = clocks->getOrStartSpecialPowerReadyFrame( sp ), whole = sharedFrames();
		if( ready <= now )
			return 1.0f;
		return ready - now <= whole ? 1.0f - (Real)( (double)(Int)( ready - now ) / (double)whole ) : 0.0f;
	}
	if( m_availableOnFrame == 0 || m_availableOnFrame < now )
		return 1.0f;
	// (none counted yet: 1.12 divides by 0 there)
	return m_chargeFrames != 0 ? 1.0f - (Real)( (double)( m_availableOnFrame - now ) / (double)m_chargeFrames ) : 0.0f;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::startsReady() const
{
#if RETAIL_COMPATIBLE_CRC
	if (!TheGlobalData->m_ra3Only)
		return false;
#endif
	return getRA3SpecialPowerModuleData()->m_startsReady;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::isScriptOnly() const
{
	return getRA3SpecialPowerModuleData()->m_scriptedSpecialPowerOnly;
}

//-------------------------------------------------------------------------------------------------
/** (6EBBF0) the whole charge from now; or from where it is, that part of a charge less of what it has: nothing when it has none. A shared
	* power's clock always starts over (845430). What a script has set off is over with it */
void RA3SpecialPowerModule::startPowerRecharge( Real part )
{
	if( !ra3ChargeOn() )
	{
		startPowerRechargeOld();
		return;
	}
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	Player *player = getObject()->getControllingPlayer();
	if( sp == nullptr || player == nullptr )
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if( sp->ra3SharedSync() )
	{
		if( RA3PlayerTechManager *clocks = RA3Player::techManagerOf( player ) )
			clocks->expressSpecialPowerReadyFrame( sp, now + sharedFrames() );
		m_firedByScript = FALSE;
		return;
	}
	const UnsignedInt whole = chargeFrames();
	if( part >= 1.0f )
	{
		m_firedByScript = FALSE;
		m_availableOnFrame = now + whole;
		m_chargeFrames = whole;
		return;
	}
	const Real percent = getPercentReady();
	if( percent == 0.0f )
		return;
	const Real left = percent - part > 0.0f ? percent - part : 0.0f;
	m_firedByScript = FALSE;
	m_availableOnFrame = now + (UnsignedInt)(Int)( ( 1.0 - left ) * (double)whole );
}

//-------------------------------------------------------------------------------------------------
/** (6EC680) Money below 0: its owner has that much. (The original adds what his storage buildings hold, +20 of the account: only a
	* DistributedMoneyBehavior gives it room there, 84CB90, and nothing of Red Alert 3 has one) */
Bool RA3SpecialPowerModule::ra3CanAfford() const
{
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	const Int money = sp != nullptr ? sp->getRA3Money() : 0;
	Player *player = getObject()->getControllingPlayer();
	return money >= 0 || player == nullptr || player->getMoney()->countMoney() >= (UnsignedInt)-money;
}

//-------------------------------------------------------------------------------------------------
/// the FXList one of its data's fields names (0: none), read once
static UnsignedInt ra3LookupFX(const Object *obj, const RA3SpecialPowerTemplate *sp, const char *field = "TriggerFX")
{
	if (!obj || !sp || !TheSageAssetManager)
		return 0;
	static std::map<std::pair<std::pair<const ThingTemplate *, const RA3SpecialPowerTemplate *>, std::string>, UnsignedInt> known;
	const auto key = std::make_pair(std::make_pair(obj->getTemplate(), sp), std::string(field));
	const auto it = known.find(key);
	if (it != known.end())
		return it->second;
	UnsignedInt fx = 0;
	std::string name = Sage::stripDefinitionPrefix(sp->getName().str());
	const uint32_t spId = Sage::instanceHash(name.c_str());
	auto refId = [](const Sage::TokenObject &m, const char *field, const char *type) -> uint32_t
	{
		const uint32_t off = m.offset(field);
		if (!off || !m.asset())
			return 0;
		const uint32_t v = m.u32At(off);
		const Sage::Asset &a = *m.asset();
		if (v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == Sage::hash(type))
			return a.refs[v - 1].instanceId;
		return v;
	};
	SageAssetManager *mgr = SageAssetManager::forEngineName(obj->getTemplate()->getName().str());
	Sage::ScopedGame sg(mgr ? mgr->game() : Sage::currentGame());
	const Sage::Asset *go = mgr ? mgr->find("GameObject", Sage::dataObjectName(obj->getTemplate()->getName().str()).c_str()) : nullptr;
	if (go && go->data)
		for (const Sage::TokenObject &m : Sage::TokenObject::root(*go).list("Behaviors"))
			if (refId(m, "SpecialPowerTemplate", "SpecialPowerTemplate") == spId)
			{
				fx = refId(m, field, "FXList");
				if (fx)
					break;
			}
	known[key] = fx;
	fprintf(stderr, "[ra3power] %s's %s: %s %s (%08x)\n", obj->getTemplate()->getName().str(), sp->getName().str(), field,
	        !go ? "(no GameObject)" : fx ? "found" : "none", fx);
	return fx;
}

/// (52A660) on an object, turned as it is
static void ra3PlayOn(UnsignedInt fx, const Object *obj)
{
	if (fx != 0)
		SageFXListStore::playFXListById(fx, obj->getPosition(), obj->getTransformMatrix(), obj, nullptr, nullptr);
}

//-------------------------------------------------------------------------------------------------
/** 73F6E0 (E1): with a target or a place, and not an IMMOBILE one, its machine begins with the way there (1), and leaving that drops a path that is
	* left over (7F6D30); else it begins with 99 (7EE300, 758730), which leaves the path alone, as the order's own way does (787500, 787EC0, 7F56E0).
	* Without an update for the power there is no machine. GGC_RA3_ABILITY_PATH_APPROACH_OLD=1, and the other games: always dropped */
static Bool ra3DropsPath( const Object *obj, Bool hasUpdate, Bool aimed )
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_ABILITY_PATH_APPROACH_OLD" );
	return Sage::tiberiumGame() || ( old != nullptr && old[0] == '1' ) || ( hasUpdate && aimed && !obj->isKindOf( KINDOF_IMMOBILE ) );
}

/** (76B600; not the last part, the voice: 87C1D0's 35 and the announcement, 536060, which only a player hears) its update for the power is told what to
	* do. With none, a modifier that is its own object's too is given at once (+92). It idles first when it is to; what a script has set off keeps it
	* from being ready till it is over; InitiateFX */
void RA3SpecialPowerModule::begin( Object *target, const Coord3D *at, UnsignedInt options )
{
	const RA3SpecialPowerModuleData *d = getRA3SpecialPowerModuleData();
	const RA3SpecialPowerTemplate *sp = d->m_specialPowerTemplate;
	Object *obj = getObject();
	if( ScoreKeeper::ra3PostGameStatsOn() && sp != nullptr && !BitIsSet( options, COMMAND_FIRED_BY_SCRIPT ) )
	{
		// (0x7176C0 -> 0x839970 / 0x839990, E1) IS_PLAYER_POWER (+28 & 0x4000) increments commander powers used, else unit abilities used
		if( Player *owner = obj != nullptr ? obj->getControllingPlayer() : nullptr )
		{
			if( sp->ra3IsPlayerPower() )
				owner->getScoreKeeper()->addCommanderPowerUsed( 1 );
			else
				owner->getScoreKeeper()->addUnitAbilityUsed( 1 );
		}
	}
	AIUpdateInterface *ai = obj->getAI();
	RA3SpecialPowerUpdateInterface *update = nullptr;
	for( BehaviorModule **m = obj->getBehaviorModules(); update == nullptr && *m; ++m )
	{
		update = dynamic_cast<RA3SpecialPowerUpdateInterface *>( *m );
		if( update != nullptr && !update->ra3IsForPower( sp ) )
			update = nullptr;
	}
	if( ai != nullptr && ra3DropsPath( obj, update != nullptr, target != nullptr || at != nullptr ) )
		RA3AIUpdateInterface::fromAI( ai )->ra3AbilityDropsKeptPath();
	if( update != nullptr )
		update->initiateIntentToDoSpecialPower( sp, target, at, nullptr, options );
	else if( d->m_selfAttributeModifier.isNotEmpty() )
		giveTo( obj );
	if( d->m_idleWhenStarting && ai != nullptr )
	{
		// (76B600 -> 54B0A0, E1: a command as any other, remembered by 6EFC50)
		RA3AIUpdateInterface::Ra3DupOrderScope asCommand( !Sage::tiberiumGame() && RA3AIUpdateInterface::ra3DupModuleOn( "GGC_RA3_DUPCMD_ABILITY_OLD" ) );
		RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI );
	}
	if( update != nullptr && update->isActive() && BitIsSet( options, COMMAND_FIRED_BY_SCRIPT ) )
		m_firedByScript = TRUE;

	if( const UnsignedInt fx = ra3LookupFX( obj, sp, "InitiateFX" ) )
		SageFXListStore::playFXListById( fx, obj->getPosition(), obj->getTransformMatrix(), obj, target != nullptr ? target->getPosition() : nullptr, target );
	if( const AudioEventRTS *voice = getNamedVoice( ra3ClickVoiceOn() ? 4 : 0 ) )
	{
		AudioEventRTS said = *voice;
		said.setObjectID( obj->getID() );
		TheAudio->addAudioEvent( &said );
	}
	const Player *viewer = rts::getObservedOrLocalPlayer();
	if( TheEva != nullptr && viewer != nullptr )
		RA3Eva::get()->playRA3( sp->getRA3EvaInitiate( viewer == obj->getControllingPlayer() ? 0 :
			viewer->getRelationship( obj->getTeam() ) == ALLIES ? 1 : 2 ), obj->getPosition() );
}

//-------------------------------------------------------------------------------------------------
/** (76B840) its attribute modifier, for as long as that lasts by itself, and AttributeModifierFX, but on no HORDE. (GiveLevels: Red Alert 3's data
	* has none) */
void RA3SpecialPowerModule::giveTo( Object *target )
{
	const RA3SpecialPowerModuleData *d = getRA3SpecialPowerModuleData();
	const AsciiString &modifier = d->m_selfAttributeModifier.isNotEmpty() ? d->m_selfAttributeModifier : d->m_areaModifier;
	if( modifier.isNotEmpty() )
		if( SageAttributeModifierPool *pool = SageAttributeModifierPool::of( target ) )
			pool->add( modifier );
	if( !RA3GameObjectTemplate::isNamedKindOf( target->getTemplate(), "HORDE" ) )
		ra3PlayOn( ra3LookupFX( getObject(), d->m_specialPowerTemplate, "AttributeModifierFX" ), target );
}

//-------------------------------------------------------------------------------------------------
/** (737F00, 6EBD90) to those within AttributeModifierRange of the place (its own without one) that AttributeModifierAffects takes and its player can
	* see (719810), and to itself when AttributeModifierAffectsSelf says so; else not to itself, but a spell book's. None that is IGNORED_IN_GUI.
	* (AffectAllies is true throughout Red Alert 3's data) */
void RA3SpecialPowerModule::giveAround( const Coord3D *at )
{
	const RA3SpecialPowerModuleData *d = getRA3SpecialPowerModuleData();
	Object *obj = getObject();
	const Bool self = d->m_selfAttributeModifier.isNotEmpty();
	if( !self && d->m_areaModifier.isEmpty() )
		return;
	std::vector<Object *> all;
	if( d->m_areaModifierRange > 0.0f )
	{
		const Bool book = RA3GameObjectTemplate::isNamedKindOf( obj->getTemplate(), "SPELL_BOOK" );
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( at != nullptr ? at : obj->getPosition(), d->m_areaModifierRange,
			d->m_objectFilterDistType == 1 ? FROM_BOUNDINGSPHERE_2D : FROM_CENTER_2D );
		MemoryPoolObjectHolder hold( iter );
		for( Object *o = iter->first(); o != nullptr; o = iter->next() )
			if( ( o != obj || book ) && !o->isEffectivelyDead() && ( !d->m_areaModifierFilter.isSet() || d->m_areaModifierFilter.matches( o, obj ) ) &&
				!RA3Visibility::hiddenInScan( o, obj ) )
				all.push_back( o );
	}
	if( self && !RA3GameObjectTemplate::isNamedKindOf( obj->getTemplate(), "HORDE" ) && std::find( all.begin(), all.end(), obj ) == all.end() )
		all.push_back( obj );
	for( Object *o : all )
		if( !RA3GameObjectTemplate::isNamedKindOf( o->getTemplate(), "IGNORED_IN_GUI" ) && ( self || o != obj ) )
			giveTo( o );
}

//-------------------------------------------------------------------------------------------------
/** (7B5A80, 6EBE00) it goes off: the scripts are told, its two sounds, its charge begins (UpdateModuleStartsAttack: its update sees to that),
	* the model condition, the money, TriggerFX (at the place, unturned; without one, or at the map's corner, on its object) and its modifier.
	* at: where it is used, nullptr: nowhere; fxAt: the place it is shown at. (Not in Red Alert 3's data: OnTriggerRechargeSpecialPower,
	* DisableDuringAnimDuration, ChildModuleHandlesFX, a weather) */
void RA3SpecialPowerModule::fire( const Coord3D *at, const Coord3D *fxAt )
{
	const RA3SpecialPowerModuleData *d = getRA3SpecialPowerModuleData();
	const RA3SpecialPowerTemplate *sp = d->m_specialPowerTemplate;
	Object *obj = getObject();
	Player *player = obj->getControllingPlayer();
	if( RA3Scripts::ownsTeamScripts() )
		RA3Scripts::notifySpecialPowerTriggered( player, sp->getName(), obj->getID(), at != nullptr ? at : fxAt );

	AudioEventRTS sound = *sp->getInitiateSound();
	sound.setObjectID( obj->getID() );
	TheAudio->addAudioEvent( &sound );
	if( at != nullptr )
	{
		AudioEventRTS there = *sp->getInitiateAtTargetSound();
		there.setPosition( at );
		if( player != nullptr )
			there.setPlayerIndex( player->getPlayerIndex() );
		TheAudio->addAudioEvent( &there );
	}

	if( !d->m_updateModuleStartsAttack )
		startPowerRecharge();

	const UnsignedInt shown = d->m_setModelConditionMs > 0 ? d->m_setModelConditionMs * 15u / 1000u : d->m_setModelConditionTime;
	if( shown > 0 && d->m_setModelCondition.isNotEmpty() )
		if( Drawable *look = obj->getDrawable() )
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName( d->m_setModelCondition.str() );
			if( bit >= 0 )
				RA3DrawableExtension::setTimedModelCondition( look, (ModelConditionFlagType)bit, TheGameLogic->getFrame() + shown );
		}

	const Int money = sp->getRA3Money();
	if( money < 0 && player != nullptr )
		RA3AIPlayer::notePowerPayment( player, RA3Player::pay( player, (UnsignedInt)-money ) );
	else if( money > 0 && player != nullptr )
		RA3Player::gain( player, (UnsignedInt)money );
	if( money != 0 )
		RA3InGameUI::addPowerCashText( obj, money, at != nullptr ? *at : *obj->getPosition() );		// (86AA20)

	if( const UnsignedInt fx = ra3LookupFX( obj, sp ) )
	{
		if( fxAt != nullptr && fxAt->x * fxAt->x + fxAt->y * fxAt->y + fxAt->z * fxAt->z > 0.0001f )
			SageFXListStore::playFXListById( fx, fxAt, nullptr, nullptr, nullptr, nullptr );
		else
			ra3PlayOn( fx, obj );
	}
	giveAround( at );
	onTriggerSpecialPower( at != nullptr ? at : fxAt );
}

//-------------------------------------------------------------------------------------------------
/// used at the place by itself; its charge begins unless told not to
void RA3SpecialPowerModule::triggerSpecialPower( const Coord3D *location, Bool recharge )
{
	if( !ra3FireOn() )
	{
		triggerSpecialPowerOld( location, recharge );
		return;
	}
	fire( location, location );
	if( recharge && getRA3SpecialPowerModuleData()->m_updateModuleStartsAttack )
		startPowerRecharge();
}

//-------------------------------------------------------------------------------------------------
/** (7B5E60, from its update: 740440) the place is one to show it at only; then its charge (7BBFD0), unless that waits for the update's end
	* (773E10) */
void RA3SpecialPowerModule::markSpecialPowerTriggered( const Coord3D *location, Bool recharge )
{
	if( !ra3FireOn() )
	{
		triggerSpecialPowerOld( location, recharge );
		return;
	}
	fire( nullptr, location );
	if( recharge )
		startPowerRecharge();
}

//-------------------------------------------------------------------------------------------------
static Bool ra3SPPpSwitch( const char *v )
{
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !( v != nullptr && v[0] == '1' );
}
Bool RA3SpecialPowerModule::ra3DisablePauseOn() { return ra3SPPpSwitch( GGC_LOGIC_ENV( "GGC_RA3_PP_DISABLEPAUSE_OLD" ) ); }
Bool RA3SpecialPowerModule::ra3LeechOn() { return ra3SPPpSwitch( GGC_LOGIC_ENV( "GGC_RA3_PP_LEECH_OLD" ) ); }
Bool RA3SpecialPowerModule::ra3AreaFilterOn() { return ra3SPPpSwitch( GGC_LOGIC_ENV( "GGC_RA3_PP_AREAMOD_FILTER_OLD" ) ); }
Bool RA3SpecialPowerModule::ra3DisabledGateOn() { return ra3SPPpSwitch( GGC_LOGIC_ENV( "GGC_RA3_SP_DISABLED_GATE_OLD" ) ); }

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::ra3PausesFor( const DisabledMaskType &flags ) const
{
	return flags.any() && !TEST_DISABLEDMASK_ANY( flags, getRA3SpecialPowerModuleData()->m_disabledTypesToIgnore );
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3SpecialPowerModule::ra3TotalFrames() const
{
	return m_chargeFrames ? m_chargeFrames : getSpecialPowerTemplate()->getReloadTime();
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::ra3Leech( const RA3PlayerTech *tech )
{
	const RA3SpecialPowerModuleData *md = getRA3SpecialPowerModuleData();
	if( !ra3LeechOn() || tech == nullptr || md->m_leechTrigger.isEmpty() || md->m_leechFrom.isEmpty() ||
		TheRA3PlayerTechStore == nullptr || TheRA3SpecialPowerStore == nullptr )
		return;
	if( TheRA3PlayerTechStore->findPlayerTech( md->m_leechTrigger ) != tech )
		return;
	const RA3SpecialPowerTemplate *from = TheRA3SpecialPowerStore->findSpecialPowerTemplate( md->m_leechFrom );
	RA3SpecialPowerModule *low = from != nullptr ? RA3ObjectExtension::specialPowerModule(getObject(), from ) : nullptr;
	// (70AAD0, E2: 6EC980 is not come to when the lower one is ready: this one charges on as it was.) GGC_RA3_LEECH_ASKS_READY_OLD=1: then this one was ready as
	// well, but for GGC_RA3_LEECH_READY_OLD=1
	const char *readyOld = GGC_LOGIC_ENV( "GGC_RA3_LEECH_READY_OLD" ), *asksOld = GGC_LOGIC_ENV( "GGC_RA3_LEECH_ASKS_READY_OLD" );
	const Bool readyToo = !Sage::tiberiumGame() && !( readyOld != nullptr && readyOld[0] == '1' ) && asksOld != nullptr && asksOld[0] == '1';
	if( low == nullptr || low == this || ( !readyToo && low->isReady() ) || low->getSpecialPowerTemplate()->ra3SharedSync() ||
		low->getSpecialPowerTemplate()->isSharedNSync() )
		return;
	if( low->m_pausedCount > 0 || m_pausedCount > 0 || low->m_firedByScript )	// (6EC980)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt ready = low->m_availableOnFrame;
	if( ready > now )
	{
		const UnsignedInt left = ready - now;
		const UnsignedInt lowTotal = low->ra3TotalFrames();
		if( lowTotal == 0 || left >= lowTotal )
			return;
		const Real part = (Real)(Int)left / (Real)(Int)lowTotal;
		const Real frames = part * (Real)(Int)ra3TotalFrames();
		setReadyFrame( now + (UnsignedInt)(Int)frames );
	}
	else
		setReadyFrame( ready );
}

//-------------------------------------------------------------------------------------------------
/** (70AB10) disabled, by none of the types it ignores (DisabledTypesToIgnore) */
Bool RA3SpecialPowerModule::ra3GateBlocks() const
{
	return ra3FireOn() || ra3DisabledGateOn() ? ra3PausesFor( getObject()->getDisabledFlags() ) : isBlockedByDisabled();
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::ra3ConditionsAllow( const Object *target ) const
{
	const RA3SpecialPowerTemplate *sp = getRA3SpecialPowerModuleData()->m_specialPowerTemplate;
	return sp == nullptr || ( sp->ra3UserAllows( getObject() ) && sp->ra3TargetAllows( target ) && sp->ra3DepAllows( getObject() ) );
}

namespace
{
Bool ra3SptOld( const char *v )
{
	return v != nullptr && v[0] == '1';
}

Bool ra3OnBridge( const Coord3D &p )
{
	for( Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr; b = b->getNext() )
		if( b->isPointOnBridge( &p ) )
			return TRUE;
	return FALSE;
}

Bool ra3UnderBridge( const Object *o )
{
	if( o == nullptr || TheTerrainLogic == nullptr || o->getLayer() != LAYER_GROUND )
		return FALSE;
	const Coord3D p = *o->getPosition();
	for( Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr; b = b->getNext() )
		if( b->isPointOnBridge( &p ) && b->getBridgeHeight( &p, nullptr ) > p.z )
			return TRUE;
	return FALSE;
}

template <class F> Bool ra3AnyInCircle( const Coord3D &p, Real r, Real step, F f )
{
	if( f( p.x, p.y ) )
		return TRUE;
	if( r <= 1.0f )
		return FALSE;
	for( Real dy = -r; dy <= r; dy += step )
		for( Real dx = -r; dx <= r; dx += step )
			if( dx * dx + dy * dy <= r * r && f( p.x + dx, p.y + dy ) )
				return TRUE;
	return FALSE;
}

/** the points of its circle that are asked, whole numbers, a fifth of its radius apart. (6EBF70, E1) for the water: at least 2, those nearer than the whole
	* number of its radius, and its middle; (6EC330, E1) for cliffs and what is in the way: at least 1, those nearer than its radius or 1; without a radius its
	* middle as a whole number. GGC_RA3_SP_CIRCLE_OLD=1: from its middle outwards, not on whole numbers */
template <class F> Bool ra3AnyTried( const Coord3D &p, Real r, Bool water, F f )
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_SP_CIRCLE_OLD" );
	const Int whole = (Int)r, least = water ? 2 : 1;
	if( Sage::tiberiumGame() || ( old != nullptr && old[0] == '1' ) )
		return ra3AnyInCircle( p, r, r / 5.0f > (Real)least ? r / 5.0f : (Real)least, f );
	const Int step = whole / 5 >= least ? whole / 5 : least;
	const Real reach = water ? (Real)whole : r, off = water ? (Real)( whole * whole ) : ( r * r >= 1.0f ? r * r : 1.0f );
	const Int x0 = (Int)( p.x - reach ), x1 = (Int)( p.x + reach ), y1 = (Int)( p.y + reach );
	if( !water || whole > 0 )
		for( Int y = (Int)( p.y - reach ); y <= y1; y += step )
			for( Int x = x0; x <= x1; x += step )
			{
				const Real dx = (Real)x - p.x, dy = (Real)y - p.y;
				if( ( off > dx * dx + dy * dy || ( !water && r <= 1.0f ) ) && f( (Real)x, (Real)y ) )
					return TRUE;
			}
	return water && f( p.x, p.y );
}
}

//-------------------------------------------------------------------------------------------------
/** (70A610) what it needs: no flag carried, its GameDependency (unless it is to be ignored), no script against it, the money (asked for or not),
	* no bridge above it, its technologies. (RequirementsFilterMP: Red Alert 3's data has none) */
Bool RA3SpecialPowerModule::meetsRequirements( Bool moneyToo ) const
{
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	const Object *obj = getObject();
	const Player *player = obj->getControllingPlayer();
	if( sp == nullptr || player == nullptr || RA3WeaponStatuses::isOn( obj, "CARRYING_FLAG" ) )
		return FALSE;
	if( !ignoresRequirements() && !sp->ra3DepAllows( obj ) )
		return FALSE;
	if( RA3Scripts::hasRA3Scripts() && RA3Scripts::specialPowerAvailabilityForPlayer( player, sp->getName().str() ) != RA3Scripts::POWER_AVAIL_AVAILABLE )
		return FALSE;
	if( moneyToo && !ra3CanAfford() )
		return FALSE;
	if( sp->ra3NotWhileBeneathBridge() && ra3UnderBridge( obj ) )
		return FALSE;
	return sp->playerTechAllows( player );
}

//-------------------------------------------------------------------------------------------------
/** (7204C0) it may be used at the place, ready or not: not disabled, what it needs, not CLONED, not OUT_OF_PHASE, not scrambled. (8479E0, the
	* behaviors that forbid powers around them, and UseDistanceFromCommandCenter: Red Alert 3's data has none) */
Bool RA3SpecialPowerModule::ra3CanUse( const Coord3D *at ) const
{
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	const Object *obj = getObject();
	return sp != nullptr && !ra3PausesFor( obj->getDisabledFlags() ) && meetsRequirements( TRUE ) && !RA3WeaponStatuses::isOn( obj, "CLONED" ) &&
		!RA3WeaponStatuses::isOn( obj, "OUT_OF_PHASE" ) && !sp->ra3ScrambleBlocks( obj ) &&
		( at == nullptr || !RA3SpecialPowerRestrictionInterface::anyRestrictsLocation( sp, *at ) );
}

//-------------------------------------------------------------------------------------------------
/** (83FA00, E1) it has the power, it is ready, it may be used there (7204C0), and its own statuses let it (PreventConditions, RequiredConditions) */
Bool RA3SpecialPowerModule::usableAt( const Object *user, const RA3SpecialPowerTemplate *sp, const Coord3D *at, Real angle )
{
	const RA3SpecialPowerModule *spm = user != nullptr && sp != nullptr ? RA3ObjectExtension::specialPowerModule( user, sp ) : nullptr;
	return spm != nullptr && spm->isReady() && spm->ra3CanUse( at ) && spm->ra3UpdateAllows( at, angle ) && sp->ra3UserAllows( user );
}

//-------------------------------------------------------------------------------------------------
/** (7176C0 with 83FA00) an order for one of its powers: a disabled one takes none; ready, what it needs, its object's statuses (PreventConditions,
	* RequiredConditions), unless it is not to be asked. Then at the object, the place or nowhere */
Bool RA3SpecialPowerModule::order( Object *user, const RA3SpecialPowerTemplate *sp, Object *target, const Coord3D *at, Real angle, UnsignedInt options, Bool unasked )
{
	RA3SpecialPowerModule *spm = user != nullptr && sp != nullptr ? RA3ObjectExtension::specialPowerModule( user, sp ) : nullptr;
	if( spm == nullptr || spm->ra3PausesFor( user->getDisabledFlags() ) )
		return FALSE;
	if( !unasked && !usableAt( user, sp, at, angle ) )
		return FALSE;
	if( target != nullptr )
		spm->doSpecialPowerAtObject( target, options );
	else if( at != nullptr )
		spm->doSpecialPowerAtLocation( at, angle, options );
	else
		spm->doSpecialPower( options );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (7204C0's end: 6DDCA0, its +24) what its update says; without one, yes. GGC_RA3_SP_ASK_UPDATE_OLD=1: not asked, as before */
Bool RA3SpecialPowerModule::ra3UpdateAllows( const Coord3D *at, Real angle ) const
{
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	if( !( ra3Is112( GGC_LOGIC_ENV( "GGC_RA3_SP_ASK_UPDATE_OLD" ) ) || Sage::cc3UnitAbilityGateOn() ) || sp == nullptr )
		return TRUE;
	// (ours alone: the computer and the tests give one that is to be turned no turn; its update picks it)
	if( at != nullptr && angle == INVALID_ANGLE && sp->getRA3TargetType() == RA3_SPTARGET_LOCATION_AND_ANGLE )
		return TRUE;
	for( BehaviorModule *const *m = getObject()->getBehaviorModules(); m != nullptr && *m != nullptr; ++m )
	{
		const RA3SpecialPowerUpdateInterface *update = dynamic_cast<const RA3SpecialPowerUpdateInterface *>( *m );
		if( update != nullptr && update->ra3IsForPower( sp ) )
			return update->ra3CanUseAt( at, angle );
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::ra3SharedBuiltOn()
{
	if( !ra3BuiltChargeOn() )
		return FALSE;
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_SHARED_SYNC_BUILT_OLD" );
	return !( old != nullptr && old[0] == '1' );
}

Bool RA3SpecialPowerModule::ra3SharedPauseOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_PP_SHAREDPAUSE_OLD" );
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

Bool RA3SpecialPowerModule::ra3SharedTimerLog()
{
	static const Bool on = getenv( "GGC_RA3_SHARED_TIMER_LOG" ) != nullptr && getenv( "GGC_RA3_SHARED_TIMER_LOG" )[0] == '1';
	return on;
}

/** (70AA40, for 6E4070) alive, not disabled at all, not sold, no POWERED_POWERS_ONLY one without power (+0x300), and has what it needs but the money:
	* its clock goes on */
Bool RA3SpecialPowerModule::ra3SharedSourceUsable() const
{
	if( !ra3FireOn() )
		return ra3SharedSourceUsableOld();
	const Object *obj = getObject();
	return !obj->isEffectivelyDead() && !obj->getDisabledFlags().any() && !obj->isDestroyed() && !obj->testStatus( OBJECT_STATUS_SOLD ) &&
		!RA3WeaponStatuses::isRA3PowersOnlyLow( obj ) && meetsRequirements( FALSE );
}

Bool RA3SpecialPowerModule::ra3BuiltChargeOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_BUILT_POWER_CHARGE_OLD" );
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
/** (6FB280 -> 737EE0) its object is done */
void RA3SpecialPowerModule::ra3ChargeOnBuilt( Object *obj )
{
	if( obj == nullptr )
		return;
	if( !ra3ChargeOn() )
	{
		chargeOnBuiltOld( obj );
		return;
	}
	for( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
		if( RA3SpecialPowerModule *spm = fromBehavior( *m ) )
			spm->startCounting();
}

//-------------------------------------------------------------------------------------------------
/** (6EC7E0) taken over: a player's power has a clock with its new owner, his own if he has one; another's charge starts again unless it is
	* AvailableAtStart */
void RA3SpecialPowerModule::onCapture( Player *oldOwner, Player *newOwner )
{
	BehaviorModule::onCapture( oldOwner, newOwner );
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	if( !ra3ChargeOn() || sp == nullptr )
		return;
	if( sp->ra3IsPlayerPower() )
		startSharedClock( newOwner );
	else if( !startsReady() )
		startPowerRecharge();
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::ra3TargetValid( const Object *user, const RA3SpecialPowerTemplate *sp, const Coord3D *loc, const Object *target, const char **why,
											Bool only83FA00, Real angle )
{
	static char s_why[192];
	if( why != nullptr )
		*why = nullptr;
	if( user == nullptr || sp == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game() || sp->getRA3TargetType() < 0 )
		return TRUE;
	const Bool shroudOn = !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_SHROUD_OLD" ) );
	const Bool swarmOn = !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_NANOSWARM_OLD" ) );
	const Bool stateOn = !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_USERSTATE_OLD" ) );
	const Bool terrainOn = !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_TERRAIN_OLD" ) );
	const Bool forbiddenOn = !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_FORBIDDEN_OLD" ) );
	const Bool filterOn = !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_OBJFILTER_OLD" ) );
	const Bool castOn = !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_CASTLIMIT_OLD" ) );
	const Bool cmdOn = !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_CMDCHECK_OLD" ) );
	const Bool shapeOn = !Sage::tiberiumGame() && !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_FORBIDDEN_SHAPE_OLD" ) );
	const Bool deckOn = !Sage::tiberiumGame() && !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_WATER_DECK_OLD" ) );
	const Int tt = sp->getRA3TargetType();
	const char *no = nullptr;
	auto dependency = [&]() -> const char *
	{
		if( cmdOn && TheRA3SpecialPowerStore && !TheRA3SpecialPowerStore->canUseSpecialPower( const_cast<Object *>( user ), sp ) )
			return "its player may not use it now (canUseSpecialPower: its protocol, ForbiddenPlayerTech, the objects it needs; SPT-8)";
		if( ra3FireOn() || ( Sage::tiberiumGame() && CC3SpawnHordeMemberSpecialPower::kwSpawnHordeMemberOn() ) )
			if( const RA3SpecialPowerModule *module = RA3ObjectExtension::specialPowerModule( user, sp ) )
			{
				if( !module->ra3CanUse( loc ) )
					return "it may not be used now (7204C0: disabled, the money, what it needs)";
				if( ( ra3FireOn() || Sage::cc3UnitAbilityGateOn() ) && !module->ra3UpdateAllows( loc, angle ) )
					return "its ability cannot be used there (7204C0: the update's +24)";
			}
		if( stateOn && RA3WeaponStatuses::isOn( user, "CARRYING_FLAG" ) )
			return "its user carries a flag (CARRYING_FLAG; SPT-6)";
		if( stateOn && sp->ra3NotWhileBeneathBridge() && ra3UnderBridge( user ) )
			return "its user is under a bridge (NOT_WHILE_BENEATH_BRIDGE; SPT-6)";
		return nullptr;
	};
	auto phase = [&]() -> const char *
	{
		if( stateOn && RA3WeaponStatuses::isOn( user, "CLONED" ) )
			return "its user is CLONED (SPT-6)";
		if( stateOn && RA3WeaponStatuses::isOn( user, "OUT_OF_PHASE" ) )
			return "its user is OUT_OF_PHASE (SPT-6)";
		return nullptr;
	};
	auto dome = [&]( const Coord3D &p ) -> const char *
	{
		if( !swarmOn || !( sp->ra3NotInNanoswarm() || sp->ra3CannotLeaveEnclosure() ) )
			return nullptr;
		const Object *there = RA3EncloseUpdate::domeAt( p );
		if( sp->ra3NotInNanoswarm() && there != nullptr )
			return "in a nanoswarm dome (NOT_IN_NANOSWARM; SPT-2)";
		if( sp->ra3CannotLeaveEnclosure() && RA3EncloseUpdate::domeAt( *user->getPosition() ) != there )
			return "not in the dome its user is in (CANNOT_LEAVE_ENCLOSURE; SPT-2)";
		return nullptr;
	};
	auto modelStatesAllow = [&]( const Object *o ) -> Bool
	{
		if( !sp->ra3NoForbiddenModelStates() || o == nullptr || o->getDrawable() == nullptr )
			return TRUE;
		const ModelConditionFlags &mcFlags = o->getDrawable()->getModelConditionFlags();
		const std::vector<AsciiString> &disallowed = sp->getRA3DisallowedTargetModelStates();
		for( size_t i = 0; i < disallowed.size(); ++i )
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName( disallowed[i].str() );
			if( bit >= 0 && mcFlags.test( (ModelConditionFlagType)bit ) )
				return FALSE;
		}
		return TRUE;
	};
	auto refuse = [&]( const char *text ) -> Bool
	{
		if( why != nullptr )
			*why = text;
		return FALSE;
	};
	auto shape = [&]( const char *text ) -> Bool
	{
		return refuse( text );
	};
	if( only83FA00 )
	{
		if( ( no = dependency() ) != nullptr || ( no = phase() ) != nullptr )
			return refuse( no );
		return TRUE;
	}
	if( loc != nullptr )
	{
		if( filterOn && tt != 0 && tt != 1 && tt != 3 )
			return shape( "its TargetType is not a place's (SPT-16)" );
		if( ( no = dependency() ) != nullptr || ( no = phase() ) != nullptr )
			return refuse( no );
		const Real r = sp->getRA3RadiusLogic();
		if( terrainOn && TheTerrainLogic != nullptr )
		{
			Region3D ext;
			TheTerrainLogic->getExtent( &ext );
			const Real m = sp->ra3IgnoreMapExtents() ? 1.0f : r;
			if( !( loc->x > ext.lo.x + m && loc->x < ext.hi.x - m && loc->y > ext.lo.y + m && loc->y < ext.hi.y - m ) )
			{
				snprintf( s_why, sizeof( s_why ), "not within the playable area less %.0f (%.0f %.0f; the area %.0f %.0f .. %.0f %.0f; SPT-3)",
						  m, loc->x, loc->y, ext.lo.x, ext.lo.y, ext.hi.x, ext.hi.y );
				return refuse( s_why );
			}
		}
		const Real searchR = sp->getRA3SearchRadius();
		if( filterOn && sp->getRA3ObjectFilter() != nullptr && searchR != 0.0f && ThePartitionManager != nullptr )
		{
			Bool found = FALSE;
			SimpleObjectIterator *it = ThePartitionManager->iterateObjectsInRange( loc, searchR, FROM_CENTER_2D );
			MemoryPoolObjectHolder hold( it );
			for( Object *o = it->first(); o != nullptr && !found; o = it->next() )
				found = !o->isEffectivelyDead() && !( sp->ra3IgnoreSelfInFilter() && o == user ) &&
						sp->getRA3ObjectFilter()->matches( o, user ) && sp->ra3TargetAllows( o ) && modelStatesAllow( o );
			if( !found )
				return refuse( "nothing there its ObjectFilter takes (NEEDS_OBJECT_FILTER; SPT-5)" );
		}
		// (6EBF70, 6904B0, E1) the cell on the layer each point is on: a bridge's deck is no water. GGC_RA3_SP_WATER_DECK_OLD=1: the ground's height alone
		const RA3Pathfinder *waterGrid = deckOn ? RA3Pathfinder::get() : nullptr;
		if( waterGrid != nullptr && !waterGrid->ra3Spot20Cells() )
			waterGrid = nullptr;
		const auto isWater = [&]( Real x, Real y ) -> Bool
		{
			if( waterGrid == nullptr )
				return TheTerrainLogic->isUnderwater( x, y );
			Coord3D c;
			c.set( x, y, loc->z );
			const Int type = waterGrid->ra3TypeAt( waterGrid->ra3LayerOfPoint( c ), c );
			return type == 1 || type == 7;
		};
		if( terrainOn && !sp->ra3WaterOK() && TheTerrainLogic != nullptr && ra3AnyTried( *loc, r, TRUE, isWater ) )
			return refuse( "water there (WATER_OK not set; SPT-3)" );
		if( castOn && sp->ra3HasCastRange() )
		{
			const Coord3D *u = user->getPosition();
			const Real dx = loc->x - u->x, dy = loc->y - u->y, dz = loc->z - u->z;
			const Real d2 = dx * dx + dy * dy + dz * dz;
			const Real mx = sp->getRA3MaxCastRange(), mn = sp->getRA3MinCastRange();
			if( !( d2 <= mx * mx && d2 > mn * mn ) )
				return refuse( "too near or too far (LIMIT_DISTANCE; SPT-7)" );
		}
		if( forbiddenOn && sp->getRA3ForbiddenObjectFilter() != nullptr && ThePartitionManager != nullptr )
		{
			// (6EC2A0, 9970F0's test 4, E1) any part of it within the range, not its middle, whoever it is. GGC_RA3_SP_FORBIDDEN_SHAPE_OLD=1: its middle, and
			// not the user
			const Real range = sp->getRA3ForbiddenObjectRange();
			SimpleObjectIterator *it = ThePartitionManager->iterateObjectsInRange( loc, range, shapeOn ? FROM_BOUNDINGSPHERE_2D : FROM_CENTER_2D );
			MemoryPoolObjectHolder hold( it );
			for( Object *o = it->first(); o != nullptr; o = it->next() )
				if( ( shapeOn ? RA3ShapeTest::extentsTest( o, *loc, range ) : o != user ) && !o->isEffectivelyDead() &&
					sp->getRA3ForbiddenObjectFilter()->matches( o, user ) )
				{
					snprintf( s_why, sizeof( s_why ), "a forbidden object there: %s %u (NO_FORBIDDEN_OBJECTS; SPT-4)", o->getTemplate()->getName().str(),
							  (unsigned)o->getID() );
					return refuse( s_why );
				}
		}
		if( terrainOn && ( sp->ra3PathableOnly() || sp->ra3PathableOnlyNoLoco() || sp->ra3NotCliffCell() || sp->ra3NotOnObstacles() ) && TheAI != nullptr && TheTerrainLogic != nullptr )
		{
			const AIUpdateInterface *ai = user->getAI();
			// (6EC330, 68B0B0, E1) the cells of 20, each on the point's own layer. GGC_RA3_POWER_CELL20_OLD=1: ours of 10 on the ground, as before
			RA3Pathfinder *grid = RA3Pathfinder::get();
			const Bool cells20 = grid != nullptr && grid->ra3Spot20Cells() && RA3Pathfinder::ra3Search23( GGC_LOGIC_ENV("GGC_RA3_POWER_CELL20_OLD") );
			if( sp->ra3PathableOnly() && !sp->ra3PathableOnlyNoLoco() && ai != nullptr && ai->hasCurLocomotor() &&
				!( cells20 ? grid->ra3MoverMayBeOver( (PathfindLayerEnum)grid->ra3LayerOfPoint( *loc ), user, *loc )
					: TheAI->pathfinder()->validMovementPosition( user->getCrusherLevel() > 0, LAYER_GROUND, ai->getPathfindLocoProps(), loc ) ) )
				return refuse( "not where its user can go (PATHABLE_ONLY; SPT-3)" );
			const Bool cliff = sp->ra3NotCliffCell(), blocked = sp->ra3PathableOnly() || sp->ra3PathableOnlyNoLoco() || sp->ra3NotOnObstacles();
			const char *bad = nullptr;
			ra3AnyTried( *loc, r, FALSE, [&]( Real x, Real y ) -> Bool
			{
				Coord3D c;
				c.set( x, y, 0.0f );
				if( cliff && TheTerrainLogic->isCliffCell( x, y ) && !ra3OnBridge( c ) )
					bad = "a cliff there (NOT_CLIFF_CELL; SPT-3)";
				else if( blocked && cells20 )
				{
					c.z = loc->z;
					if( grid->ra3PointObstructed( c ) )
						bad = "an obstacle or impassable cell there (PATHABLE_ONLY / NOT_ON_OBSTACLES; SPT-3)";
				}
				else if( blocked )
				{
					const PathfindCell *cell = TheAI->pathfinder()->getCell( LAYER_GROUND, &c );
					const Int type = cell != nullptr ? (Int)cell->getType() : 0;
					if( type == PathfindCell::CELL_OBSTACLE || type == PathfindCell::CELL_BRIDGE_IMPASSABLE || type == PathfindCell::CELL_IMPASSABLE )
						bad = "an obstacle or impassable cell there (PATHABLE_ONLY / NOT_ON_OBSTACLES; SPT-3)";
				}
				return bad != nullptr;
			} );
			if( bad != nullptr )
				return refuse( bad );
		}
		if( terrainOn && TheTerrainLogic != nullptr )
		{
			if( sp->ra3NotOnBridge() )
			{
				const Real br = 2.0f * r;
				const Real pts[5][2] = { { loc->x, loc->y }, { loc->x - br, loc->y - br }, { loc->x + br, loc->y - br },
										 { loc->x - br, loc->y + br }, { loc->x + br, loc->y + br } };
				for( int pi = 0; pi < ( r > 0.0f ? 5 : 1 ); ++pi )
				{
					Coord3D bp;
					bp.set( pts[pi][0], pts[pi][1], loc->z );
					if( ra3OnBridge( bp ) )
						return refuse( "on a bridge (NOT_ON_BRIDGE)" );
				}
			}
			if( sp->ra3NotBeneathBridge() )
			{
				for( Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr; b = b->getNext() )
					if( b->isPointOnBridge( loc ) && b->getBridgeHeight( loc, nullptr ) > loc->z + 2.0f )
						return refuse( "beneath a bridge (NOT_BENEATH_BRIDGE)" );
			}
		}
		if( shroudOn && !sp->ra3FoggedCellsOK() && ThePartitionManager != nullptr && user->getControllingPlayer() != nullptr &&
			ThePartitionManager->getShroudStatusForPlayer( user->getControllingPlayer()->getPlayerIndex(), loc ) != CELLSHROUD_CLEAR )
			return refuse( "its place not seen now (FOGGED_SHROUDED_CELLS_OK not set; SPT-1)" );
		if( ( no = dome( *loc ) ) != nullptr )
			return refuse( no );
		return TRUE;
	}
	if( target != nullptr )
	{
		if( filterOn && tt != 2 && tt != 3 )
			return shape( "its TargetType is not an object's (SPT-16)" );
		if( filterOn && sp->ra3CannotTargetSelf() && target == user )
			return refuse( "at itself (CANNOT_TARGET_SELF; SPT-5)" );
		if( castOn && sp->ra3HasCastRange() )
		{
			const Coord3D *u = user->getPosition(), *v = target->getPosition();
			const Real dx = v->x - u->x, dy = v->y - u->y;
			Real d = sqrtf( dx * dx + dy * dy ) - user->getGeometryInfo().getBoundingCircleRadius() - target->getGeometryInfo().getBoundingCircleRadius();
			if( d < 0.0f )
				d = 0.0f;
			const Real d2 = d * d, mx = sp->getRA3MaxCastRange(), mn = sp->getRA3MinCastRange();
			if( !( d2 <= mx * mx && ( mn == 0.0f || d2 > mn * mn ) ) )
				return refuse( "too near or too far (LIMIT_DISTANCE; SPT-7)" );
		}
		if( filterOn && sp->getRA3ObjectFilter() != nullptr && !sp->getRA3ObjectFilter()->matches( target, user ) )
			return refuse( "not one its ObjectFilter takes (NEEDS_OBJECT_FILTER; SPT-5)" );
		if( forbiddenOn && sp->getRA3ForbiddenObjectFilter() != nullptr && sp->getRA3ForbiddenObjectFilter()->matches( target, user ) )
			return refuse( "a forbidden object (NO_FORBIDDEN_OBJECTS; SPT-4)" );
		if( filterOn && !modelStatesAllow( target ) )
			return refuse( "in a model state not allowed (NO_FORBIDDEN_MODEL_STATES; SPT-5)" );
		if( shapeOn && !sp->ra3TargetAllows( target ) )
			return refuse( "not in the statuses asked of it (6EC6D0: TARGET_NEEDS_OBJECT_STATUS)" );
		if( ( no = dependency() ) != nullptr || ( no = phase() ) != nullptr )
			return refuse( no );
		if( stateOn && RA3WeaponStatuses::isOn( target, "OUT_OF_PHASE" ) )
			return refuse( "its target is OUT_OF_PHASE (SPT-6)" );
		if( terrainOn && sp->ra3NotOnBridge() && ( target->isKindOf( KINDOF_BRIDGE ) || ( target->getLayer() != LAYER_GROUND && ra3OnBridge( *target->getPosition() ) ) ) )
			return refuse( "its target is on a bridge (NOT_ON_BRIDGE)" );
		if( terrainOn && sp->ra3NotBeneathBridge() && ra3UnderBridge( target ) )
			return refuse( "its target is beneath a bridge (NOT_BENEATH_BRIDGE)" );
		if( ( no = dome( *target->getPosition() ) ) != nullptr )
			return refuse( no );
		return TRUE;
	}
	if( filterOn && tt != 4 )
		return shape( "its TargetType is not none's (SPT-16)" );
	if( ( no = phase() ) != nullptr || ( no = dome( *user->getPosition() ) ) != nullptr || ( no = dependency() ) != nullptr )
		return refuse( no );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::ra3PathLineOn()
{
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SWEEP_PATHLINE_OLD" ) );
}

Bool RA3SpecialPowerModule::ra3PointsUncheckedOn()
{
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_MULTIPOINT_OLD" ) );
}

Bool RA3SpecialPowerModule::s_ra3FromAI = FALSE;

//-------------------------------------------------------------------------------------------------
/** 81D5E0 (E1): an order to use a power, a player's or a computer's, waits while its unit leaves its factory (93). The power itself asks nothing of the
	* kind: what a script fires (option 8: 7B5E70, 7B5ED0, 7B5F30) begins at once. GGC_RA3_SCRIPT_POWER_LEAVING_OLD=1, and the other games: that waits too */
static Bool ra3SPHeldWhileLeaving( Object *me, const RA3SpecialPowerTemplate *power, const Object *target, const Coord3D *pos,
	Real angle, UnsignedInt options )
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_SCRIPT_POWER_LEAVING_OLD" );
	const char *heldOld = GGC_LOGIC_ENV( "GGC_RA3_ABILITY_HELD_OLD" );	// (RA3SpecialAbilityUpdate.cpp)
	const Bool noOrder = RA3AIUpdateInterface::ra3AbilityStartsFirst() && !( heldOld != nullptr && heldOld[0] == '1' ) && !RA3Orders::givingPowerOrder();
	if( ( noOrder || BitIsSet( options, COMMAND_FIRED_BY_SCRIPT ) ) && RA3SpecialPowerModule::ra3FireOn() && !( old != nullptr && old[0] == '1' ) )
		return FALSE;
	AIUpdateInterface *ai = me != nullptr ? me->getAI() : nullptr;
	return ai != nullptr && RA3AIUpdateInterface::fromAI(ai)->ra3HoldWhileLeaving( power, target, pos, angle, options );
}

//-------------------------------------------------------------------------------------------------
/** 0x7B5F30: what a map script fires, option 8, is not asked whether it is ready, disabled, paid for or allowed. */
//-------------------------------------------------------------------------------------------------
static Bool ra3FiredByScript( UnsignedInt commandOptions )
{
	return BitIsSet( commandOptions, COMMAND_FIRED_BY_SCRIPT );
}

//-------------------------------------------------------------------------------------------------
/// (7B5F30, 7B5FA0, E1) what is disabled, whatever by, is told of no place. In Uprising (7C5870, 7C58D0, 7C5930, all by 71D600, E2) it is asked as without one:
/// not stopped by what its power ignores (pauses: ra3PausesFor). GGC_RAU_PLACE_DISABLED_OLD=1: as in Red Alert 3
static Bool ra3PlaceRefused( const Object *obj, Bool pauses )
{
	if( Sage::isUprisingData() )
	{
		const char *old = GGC_LOGIC_ENV( "GGC_RAU_PLACE_DISABLED_OLD" );
		if( !( old != nullptr && old[0] == '1' ) )
			return pauses;
	}
	return obj->getDisabledFlags().any();
}

//-------------------------------------------------------------------------------------------------
/** (7B6010) at more places than one: its update gets the first; it goes off nowhere. (Nothing of Red Alert 3's asks how many there are: 709EB0,
	* the satellite sweep's, has its own way) */
void RA3SpecialPowerModule::doSpecialPowerAtPoints( const Coord3D *points, Int count, UnsignedInt commandOptions )
{
	if( !ra3FireOn() )
	{
		doSpecialPowerAtPointsOld( points, count, commandOptions );
		return;
	}
	if( points == nullptr || count <= 0 || ( !ra3FiredByScript( commandOptions ) &&
		( m_pausedCount > 0 || ra3PlaceRefused( getObject(), ra3PausesFor( getObject()->getDisabledFlags() ) ) ) ) )
		return;
	begin( nullptr, points, commandOptions );
	if( !getRA3SpecialPowerModuleData()->m_updateModuleStartsAttack )
		fire( nullptr, nullptr );
}

//-------------------------------------------------------------------------------------------------
/** (7B5E70) what it needs is the order's to ask (order, RA3Commands): here only that its clock is not held and it is not disabled, and a script's
	* (option 8) not even that */
void RA3SpecialPowerModule::doSpecialPower( UnsignedInt commandOptions )
{
	if( !ra3FireOn() )
	{
		doSpecialPowerOld( commandOptions );
		return;
	}
	const RA3SpecialPowerModuleData *d = getRA3SpecialPowerModuleData();
	if( !ra3FiredByScript( commandOptions ) && ( m_pausedCount > 0 || ra3PausesFor( getObject()->getDisabledFlags() ) ) )
		return;
	if( ra3SPHeldWhileLeaving( getObject(), d->m_specialPowerTemplate, nullptr, nullptr, INVALID_ANGLE, commandOptions ) )
		return;
	begin( nullptr, nullptr, commandOptions );
	if( !d->m_updateModuleStartsAttack )
		fire( nullptr, nullptr );
}

//-------------------------------------------------------------------------------------------------
/** (7B5ED0) */
void RA3SpecialPowerModule::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if( !ra3FireOn() )
	{
		doSpecialPowerAtObjectOld( obj, commandOptions );
		return;
	}
	const RA3SpecialPowerModuleData *d = getRA3SpecialPowerModuleData();
	if( obj == nullptr || ( !ra3FiredByScript( commandOptions ) && ( m_pausedCount > 0 || ra3PausesFor( getObject()->getDisabledFlags() ) ) ) )
		return;
	if( ra3SPHeldWhileLeaving( getObject(), d->m_specialPowerTemplate, obj, nullptr, INVALID_ANGLE, commandOptions ) )
		return;
	RA3AI::noticePower( getObject(), d->m_specialPowerTemplate, obj->getPosition() );
	begin( obj, nullptr, commandOptions );
	if( !d->m_updateModuleStartsAttack )
		fire( obj->getPosition(), obj->getPosition() );
}

//-------------------------------------------------------------------------------------------------
/** (7B5F30, with an angle 7B5FA0) at a place, one that is disabled in any way takes nothing, whatever it ignores (not so in Uprising: ra3PlaceRefused) */
void RA3SpecialPowerModule::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if( !ra3FireOn() )
	{
		doSpecialPowerAtLocationOld( loc, angle, commandOptions );
		return;
	}
	const RA3SpecialPowerModuleData *d = getRA3SpecialPowerModuleData();
	if( loc == nullptr || ( !ra3FiredByScript( commandOptions ) &&
		( m_pausedCount > 0 || ra3PlaceRefused( getObject(), ra3PausesFor( getObject()->getDisabledFlags() ) ) ) ) )
		return;
	if( ra3SPHeldWhileLeaving( getObject(), d->m_specialPowerTemplate, nullptr, loc, angle, commandOptions ) )
		return;
	RA3AI::noticePower( getObject(), d->m_specialPowerTemplate, loc );
	RA3SpecialAbilityUpdate::s_orderAngle = angle;
	begin( nullptr, loc, commandOptions );
	RA3SpecialAbilityUpdate::s_orderAngle = INVALID_ANGLE;
	if( !d->m_updateModuleStartsAttack )
		fire( loc, loc );
}

//-------------------------------------------------------------------------------------------------
/** (6D7780) held as often as it is told, and let go as often: the time it stood is added to its frame */
void RA3SpecialPowerModule::pauseCountdown( Bool pause )
{
	if (pause)
	{
		if( m_pausedCount == 0 )
		{
			m_pausedOnFrame = TheGameLogic->getFrame();
			m_pausedPercent = getPercentReady();
		}
		++m_pausedCount;
	}
	else if( m_pausedCount > 0 )
	{
		--m_pausedCount;
		if( m_pausedCount == 0 )
			m_availableOnFrame += (TheGameLogic->getFrame() - m_pausedOnFrame);
	}
}

//-------------------------------------------------------------------------------------------------
/** (70A820) a clock that is held, and any disabled object's, goes on by as long as that has lasted. Asking makes no clock here (8456F0 makes one that
	* is ready now: only a building not done has none) */
UnsignedInt RA3SpecialPowerModule::getReadyFrame() const
{
	if( !ra3ChargeOn() )
		return getReadyFrameOld();
	const Object *obj = getObject();
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	const UnsignedInt now = TheGameLogic->getFrame();
	if( sp != nullptr && sp->ra3SharedSync() )
	{
		if( RA3WeaponStatuses::isOn( obj, "UNPACKING" ) )
			return now + reloadFrames();
		if( Player *player = obj->getControllingPlayer() )
		{
			RA3PlayerTechManager *clocks = RA3Player::techManagerOf( player );
			return clocks != nullptr && clocks->hasSharedPowerTimer( sp ) ? clocks->getOrStartSpecialPowerReadyFrame( sp ) : now;
		}
	}
	return m_pausedCount <= 0 && !obj->getDisabledFlags().any() ? m_availableOnFrame : m_availableOnFrame + now - m_pausedOnFrame;
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::xfer( Xfer *xfer )
{
	XferVersion currentVersion = xfer->getXferMode() != XFER_LOAD && !m_firedByScript ? 2 : 3;	// 3: set off by a script, not over (+64)
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	BehaviorModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_availableOnFrame );
	xfer->xferInt( &m_pausedCount );
	xfer->xferUnsignedInt( &m_pausedOnFrame );
	xfer->xferReal( &m_pausedPercent );
	xfer->xferUnsignedInt( &m_chargeFrames );
	if( version >= 2 )
		xfer->xferBool( &m_ignoreRequirements );
	if( version >= 3 )
		xfer->xferBool( &m_firedByScript );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
#include "RA3SpecialPowerModuleOld.inl"
