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

#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/DeletionUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3EjectPassengersUpdate.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3MovementSpecialPower.h"
#include "GameLogic/Module/RA3ReconstituteStateSpecialAbility.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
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
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/RA3Weapon/RA3WeaponEffectNugget.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameClient/RA3DrawableExtension.h"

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
RA3SpecialPowerModule *RA3SpecialPowerModule::fromBehavior( BehaviorModule *bm )
{
	if (bm == nullptr)
		return nullptr;
	if (RA3SpecialPowerModule *spm = dynamic_cast<RA3SpecialPowerModule *>(bm))
		return spm;
	if (RA3MovementSpecialPower *mov = dynamic_cast<RA3MovementSpecialPower *>(bm))
		return mov->getSpecialPowerHelper();
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3SpecialPowerModule *RA3SpecialPowerModule::fromBehavior( const BehaviorModule *bm )
{
	if (bm == nullptr)
		return nullptr;
	if (const RA3SpecialPowerModule *spm = dynamic_cast<const RA3SpecialPowerModule *>(bm))
		return spm;
	if (const RA3MovementSpecialPower *mov = dynamic_cast<const RA3MovementSpecialPower *>(bm))
		return mov->getSpecialPowerHelper();
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::isUpdateForPower( const BehaviorModule *m, const RA3SpecialPowerTemplate *sp )
{
	if (m == nullptr || sp == nullptr)
		return FALSE;
	if (const RA3SpecialAbilityUpdate *sa = dynamic_cast<const RA3SpecialAbilityUpdate *>(m))
		return sa->ra3IsForPower(sp);
	if (const RA3MovementSpecialPower *mov = dynamic_cast<const RA3MovementSpecialPower *>(m))
		return mov->ra3IsForPower(sp);
	if (const RA3EjectPassengersUpdate *ej = dynamic_cast<const RA3EjectPassengersUpdate *>(m))
		return ej->ra3IsForPower(sp);
	if (const RA3ReconstituteStateSpecialAbility *rc = dynamic_cast<const RA3ReconstituteStateSpecialAbility *>(m))
		return rc->ra3IsForPower(sp);
	if (const RA3ShieldSphereUpdate *sh = dynamic_cast<const RA3ShieldSphereUpdate *>(m))
		return sh->ra3IsForPower(sp);
	if (const RA3SpecialDisguiseUpdate *dg = dynamic_cast<const RA3SpecialDisguiseUpdate *>(m))
		return dg->ra3IsForPower(sp);
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
RA3SpecialPowerModule::RA3SpecialPowerModule( Thing *thing, const ModuleData *moduleData )
	: BehaviorModule( thing, moduleData )
{
#if RETAIL_COMPATIBLE_CRC
	m_availableOnFrame = 0;
#else
	m_availableOnFrame = 0xFFFFFFFF;
#endif
	m_pausedCount = 0;
	m_pausedOnFrame = 0;
	m_pausedPercent = 0.0f;
	m_chargeFrames = 0;

	if( !ra3SharedSyncOnCreation() && !getObject()->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
	{
		if ( getSpecialPowerTemplate() && getSpecialPowerTemplate()->isSharedNSync() == FALSE )
		{
			startPowerRecharge();

			if (startsReady())
				m_availableOnFrame = TheGameLogic->getFrame();
		}
	}

	const RA3SpecialPowerModuleData *md = getRA3SpecialPowerModuleData();
	if( md->m_startsPaused )
		pauseCountdown( TRUE );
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
	UnsignedInt vh = underAttack ? spt->getRA3VoiceHash(firstSlot + 2) : 0u;
	if (!vh)
		vh = spt->getRA3VoiceHash(firstSlot);
	if (vh == 0u)
		return nullptr;
	char key[24];
	snprintf(key, sizeof(key), "Named%08x", (unsigned)vh);
	const AudioEventRTS *named = getObject()->getTemplate()->getPerUnitSound(AsciiString(key));
	return named != nullptr && !named->getEventName().isEmpty() ? named : nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3SpecialPowerModule::~RA3SpecialPowerModule()
{
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::setReadyFrame( UnsignedInt frame )
{
	m_availableOnFrame = frame;
	if( getSpecialPowerTemplate() && getSpecialPowerTemplate()->ra3SharedSync() && getObject()->getControllingPlayer() )
	{
		if (RA3PlayerTechManager *ptm = RA3Player::techManagerOf(getObject()->getControllingPlayer()))
			ptm->expressSpecialPowerReadyFrame( getSpecialPowerTemplate(), frame );
	}
	m_pausedOnFrame = TheGameLogic->getFrame();
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::onSpecialPowerCreation()
{
	if( !ra3SharedSyncOnCreation() )
		startPowerRecharge();

	if ( getSpecialPowerTemplate() && getSpecialPowerTemplate()->isSharedNSync() )
	{
		Player *player = getObject()->getControllingPlayer();
		RA3PlayerTechManager *ptm = player ? RA3Player::techManagerOf(player) : nullptr;
		if ( ptm )
		{
			ptm->expressSpecialPowerReadyFrame( getSpecialPowerTemplate(), TheGameLogic->getFrame() );
			m_availableOnFrame = ptm->getOrStartSpecialPowerReadyFrame( getSpecialPowerTemplate() );
		}
	}

	const RA3SpecialPowerModuleData *md = getRA3SpecialPowerModuleData();
	if( md->m_startsPaused )
		pauseCountdown( TRUE );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::onPlayerTechUnlocked()
{
	onSpecialPowerCreation();
	if (TheGameLogic)
		setReadyFrame(TheGameLogic->getFrame());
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
Bool RA3SpecialPowerModule::isReady() const
{
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	if( TheGlobalData->m_specialPowerUsesDelay == FALSE )
		return TRUE;
#endif

	const Object *obj = getObject();
	const RA3SpecialPowerModuleData *modData = getRA3SpecialPowerModuleData();

	if ( obj && modData && modData->m_specialPowerTemplate )
	{
		Player *player = getObject()->getControllingPlayer();
		RA3PlayerTechManager *ptm = player ? RA3Player::techManagerOf(player) : nullptr;
		if ( ptm )
		{
			if ( modData->m_specialPowerTemplate->ra3SharedSync() && ra3SharedBuiltOn() &&
			     !ptm->hasSharedPowerTimer( modData->m_specialPowerTemplate ) )
				return FALSE;
			if ( modData->m_specialPowerTemplate->ra3SharedSync() )
				return m_pausedCount == 0 && TheGameLogic->getFrame() >= ptm->getOrStartSpecialPowerReadyFrame( modData->m_specialPowerTemplate );
			if ( modData->m_specialPowerTemplate->isSharedNSync() )
				return (TheGameLogic->getFrame() >= ptm->getOrStartSpecialPowerReadyFrame( modData->m_specialPowerTemplate ));
		}
	}

	return (m_pausedCount == 0) && (TheGameLogic->getFrame() >= m_availableOnFrame);
}

//-------------------------------------------------------------------------------------------------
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
Real RA3SpecialPowerModule::getPercentReady() const
{
	if( m_pausedCount > 0 && m_pausedPercent == 1.0f )
		return 0.99999f;

#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	if( TheGlobalData->m_specialPowerUsesDelay == FALSE )
		return 1.0f;
#endif

	if( isReady() )
		return 1.0f;

	if( m_pausedCount > 0 )
		return m_pausedPercent;

	const RA3SpecialPowerModuleData *modData = getRA3SpecialPowerModuleData();
	if( modData->m_specialPowerTemplate == nullptr )
		return 0.0f;

	UnsignedInt readyFrame = m_availableOnFrame;

	const Object *obj = getObject();
	if ( obj )
	{
		Player *player = getObject()->getControllingPlayer();
		RA3PlayerTechManager *ptm = player ? RA3Player::techManagerOf(player) : nullptr;
		if ( ptm )
		{
			if ( modData->m_specialPowerTemplate->ra3SharedSync() && ra3SharedBuiltOn() &&
			     !ptm->hasSharedPowerTimer( modData->m_specialPowerTemplate ) )
				return 0.0f;
			if ( modData->m_specialPowerTemplate->ra3SharedSync() )
				readyFrame = ptm->getOrStartSpecialPowerReadyFrame( getSpecialPowerTemplate() );
			if ( modData->m_specialPowerTemplate->isSharedNSync() )
				readyFrame = ptm->getOrStartSpecialPowerReadyFrame( getSpecialPowerTemplate() );
		}
	}

	const UnsignedInt chargeFrames = m_chargeFrames ? m_chargeFrames : modData->m_specialPowerTemplate->getReloadTime();
	if (chargeFrames == 0)
		return 1.0f;
	Real percent = 1.0f - ((readyFrame - TheGameLogic->getFrame()) / (Real)chargeFrames);
	return percent;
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
void RA3SpecialPowerModule::startPowerRecharge()
{
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	if( TheGlobalData->m_specialPowerUsesDelay == FALSE )
		return;
#endif

	const RA3SpecialPowerModuleData *modData = getRA3SpecialPowerModuleData();
	if( modData->m_specialPowerTemplate == nullptr )
	{
		DEBUG_CRASH(("special power not found"));
		return;
	}

	Object *obj = getObject();
	if (!obj)
		return;

	Player *player = getObject()->getControllingPlayer();
	RA3PlayerTechManager *ptm = player ? RA3Player::techManagerOf(player) : nullptr;

	if ( modData->m_specialPowerTemplate->ra3SharedSync() )
	{
		if (!player || !ptm)
			return;
		Int frames = ra3ReloadFrames();
		if (modData->m_specialPowerTemplate->ra3RespectRechargeDiscount() && RA3Pathfinder::ra3Rules4Game() &&
			!(GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD") && GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD")[0] == '1'))
		{
			Real scale = RA3Player::of(player)->isRA3RedAlert() ? RA3Player::of(player)->getRA3RedAlertModifier(SageAttributeModifierPool::RECHARGE_TIME) : 1.0f;
			if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
				scale *= pool->multiplier(SageAttributeModifierPool::RECHARGE_TIME);
			if (scale != 1.0f)
				frames = (Int)(scale * (Real)frames);
		}
		const UnsignedInt reload = (UnsignedInt)( frames > 1 ? frames : 1 );
		ptm->expressSpecialPowerReadyFrame( modData->m_specialPowerTemplate, TheGameLogic->getFrame() + reload );
		m_chargeFrames = reload != modData->m_specialPowerTemplate->getReloadTime() ? reload : 0;
		return;
	}
	if ( modData->m_specialPowerTemplate->isSharedNSync() )
	{
		if (!ptm)
			return;
		ptm->resetOrStartSpecialPowerReadyFrame( modData->m_specialPowerTemplate );
	}
	else
	{
		UnsignedInt reload = getSpecialPowerTemplate()->getReloadTime();
		if (TheGlobalData->m_ra3Only)
		{
			Real scale = (player && RA3Player::of(player)->isRA3RedAlert()) ? RA3Player::of(player)->getRA3RedAlertModifier(SageAttributeModifierPool::RECHARGE_TIME) : 1.0f;
			if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
				scale *= pool->multiplier(SageAttributeModifierPool::RECHARGE_TIME);
			if (scale != 1.0f)
				reload = (UnsignedInt)REAL_TO_INT_CEIL(reload * scale);
			if (ra3ReloadTruncOn(modData->m_specialPowerTemplate))
			{
				Int frames = (Int)(modData->m_specialPowerTemplate->getRA3ReloadSeconds() * 15.0f);
				if (scale != 1.0f)
				{
					const Int scaled = (Int)(scale * (Real)frames);
					frames = scaled > 1 ? scaled : 1;
				}
				reload = (UnsignedInt)frames;
			}
			m_chargeFrames = scale != 1.0f || reload != getSpecialPowerTemplate()->getReloadTime() ? reload : 0;
		}
		m_availableOnFrame = TheGameLogic->getFrame() + reload;
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::initiateIntentToDoSpecialPower( const Object *targetObj, const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions )
{
	Bool valid = false;
	if( AIUpdateInterface *ra3Ai = getObject()->getAI() )
		RA3AIUpdateInterface::fromAI(ra3Ai)->ra3AbilityDropsKeptPath();
	for( BehaviorModule **u = getObject()->getBehaviorModules(); *u; ++u )
	{
		RA3SpecialPowerUpdateInterface *spu = dynamic_cast<RA3SpecialPowerUpdateInterface *>(*u);
		if( spu )
		{
			if( isModuleForPower( getRA3SpecialPowerModuleData()->m_specialPowerTemplate ) )
			{
				if( spu->doesSpecialPowerUpdatePassScienceTest() )
				{
					if( spu->initiateIntentToDoSpecialPower( getRA3SpecialPowerModuleData()->m_specialPowerTemplate, targetObj, targetPos, way, commandOptions ) )
					{
						valid = true;
						break;
					}
				}
			}
		}
	}

#if RETAIL_COMPATIBLE_CRC
	if (m_availableOnFrame == 0xFFFFFFFF)
	{
		DEBUG_ASSERTCRASH(!valid, ("Using MissileLauncherBuildingUpdate escape path when valid is set to true"));
		return false;
	}
#endif

	if( !valid && getRA3SpecialPowerModuleData()->m_updateModuleStartsAttack )
	{
		DEBUG_CRASH(( "Object does not contain a special power module to execute.  Did you forget to add it to the object INI?" ));
	}

	return valid;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::ra3CanAfford() const
{
	const RA3SpecialPowerTemplate *sp = getRA3SpecialPowerModuleData()->m_specialPowerTemplate;
	const Int money = sp ? sp->getRA3Money() : 0;
	if (money >= 0 || !getObject()->getControllingPlayer())
		return TRUE;
	return getObject()->getControllingPlayer()->getMoney()->countMoney() >= (UnsignedInt)-money;
}

//-------------------------------------------------------------------------------------------------
static UnsignedInt ra3LookupTriggerFX(const Object *obj, const RA3SpecialPowerTemplate *sp)
{
	if (!obj || !sp || !TheSageAssetManager)
		return 0;
	static std::map<std::pair<const ThingTemplate *, const RA3SpecialPowerTemplate *>, UnsignedInt> known;
	const auto key = std::make_pair(obj->getTemplate(), sp);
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
				fx = refId(m, "TriggerFX", "FXList");
				if (fx)
					break;
			}
	known[key] = fx;
	fprintf(stderr, "[ra3power] %s's %s: TriggerFX %s (%08x)\n", obj->getTemplate()->getName().str(), sp->getName().str(),
	        !go ? "(no GameObject)" : fx ? "found" : "none", fx);
	return fx;
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::triggerSpecialPower( const Coord3D *location, Bool recharge )
{
	aboutToDoSpecialPower( location );

	if (TheGlobalData->m_ra3Only)
		if (const UnsignedInt fx = ra3LookupTriggerFX(getObject(), getRA3SpecialPowerModuleData()->m_specialPowerTemplate))
		{
			const Bool turnOld = GGC_LOGIC_ENV("GGC_RA3_TRIGGERFX_TURN_OLD") && GGC_LOGIC_ENV("GGC_RA3_TRIGGERFX_TURN_OLD")[0] == '1';
			SageFXListStore::playFXListById(fx, location ? location : getObject()->getPosition(), turnOld ? nullptr : getObject()->getTransformMatrix(),
			                               getObject(), nullptr, nullptr);
		}

	const Int money = getRA3SpecialPowerModuleData()->m_specialPowerTemplate->getRA3Money();
	if (money != 0 && getObject()->getControllingPlayer())
	{
		Money *purse = getObject()->getControllingPlayer()->getMoney();
		if (money < 0)
			purse->withdraw((UnsignedInt)-money);
		else
			purse->deposit((UnsignedInt)money);
	}

	const AsciiString &selfModifier = getRA3SpecialPowerModuleData()->m_selfAttributeModifier;
	if (selfModifier.isNotEmpty())
		if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(getObject()))
			pool->add(selfModifier);

	if (getRA3SpecialPowerModuleData()->m_idleWhenStarting && RA3WeaponEffectNugget::powerNuggetOn())
		if (AIUpdateInterface *ai = getObject()->getAI())
		{
			if (RA3WeaponEffectNugget::nuggetLog())
				fprintf(stderr, "[nugget] frame %u power %s: %s %u told to idle (IdleWhenStartingPower)\n", TheGameLogic->getFrame(),
						getRA3SpecialPowerModuleData()->m_specialPowerTemplate ? getRA3SpecialPowerModuleData()->m_specialPowerTemplate->getName().str() : "?",
						getObject()->getTemplate()->getName().str(), (unsigned)getObject()->getID());
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);
		}

	const RA3SpecialPowerModuleData *md = getRA3SpecialPowerModuleData();

	const char *laserOrdOld = GGC_LOGIC_ENV("GGC_RA3_LASER_TARGET_BONE_ORDERING_OLD");
	const Bool spTimedMcOn = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(laserOrdOld != nullptr && laserOrdOld[0] == '1');
	if (spTimedMcOn && md->m_setModelConditionTime > 0 && md->m_setModelCondition.isNotEmpty())
		if (Drawable *draw = getObject()->getDrawable())
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(md->m_setModelCondition.str());
			if (bit >= 0)
				RA3DrawableExtension::setTimedModelCondition(draw, (ModelConditionFlagType)bit, TheGameLogic->getFrame() + md->m_setModelConditionTime);
		}

	if (md->m_areaModifier.isNotEmpty() && md->m_areaModifierRange > 0.0f)
	{
		const Bool ra3Filter = ra3AreaFilterOn() && md->m_areaModifierFilter.isSet();
		Bool allies = FALSE, enemies = FALSE, neutral = FALSE;
		for (const AsciiString &a : md->m_areaModifierAffects)
		{
			allies |= a.compareNoCase("ALLIES") == 0;
			enemies |= a.compareNoCase("ENEMIES") == 0;
			neutral |= a.compareNoCase("NEUTRAL") == 0;
		}
		const Coord3D *at = location ? location : getObject()->getPosition();
		const char *distOld = GGC_LOGIC_ENV("GGC_RA3_SP_FILTER_DISTTYPE_OLD");
		const Bool useDistType = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!(distOld && distOld[0] == '1');
		const DistanceCalculationType distType = (useDistType && md->m_objectFilterDistType == 1)
			? FROM_BOUNDINGSPHERE_2D : FROM_CENTER_2D;
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(at, md->m_areaModifierRange, distType);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == getObject() || o->isEffectivelyDead())
				continue;
			if (ra3Filter)
			{
				if (!md->m_areaModifierFilter.matches(o, getObject()) ||
					(o->testStatus(OBJECT_STATUS_STEALTHED) && !o->testStatus(OBJECT_STATUS_DETECTED)))
					continue;
				if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(o))
					pool->add(md->m_areaModifier);
				continue;
			}
			const Relationship r = getObject()->getRelationship(o);
			if ((r == ALLIES && allies) || (r == ENEMIES && enemies) || (r == NEUTRAL && neutral))
				if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(o))
					pool->add(md->m_areaModifier);
		}
	}

	onTriggerSpecialPower(location);

	createViewObject(location);
	if (recharge)
		startPowerRecharge();
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::createViewObject( const Coord3D *location )
{
	const RA3SpecialPowerModuleData *modData = getRA3SpecialPowerModuleData();
	const RA3SpecialPowerTemplate *powerTemplate = modData ? modData->m_specialPowerTemplate : nullptr;
	if( modData == nullptr || powerTemplate == nullptr )
		return;

	Real visionRange = powerTemplate->getViewObjectRange();
	UnsignedInt visionDuration = powerTemplate->getViewObjectDuration();
	if( visionRange == 0 || visionDuration == 0 )
		return;

	AsciiString objectName = TheGlobalData->m_specialPowerViewObjectName;
	if( objectName.isEmpty() )
		return;

	const ThingTemplate *viewObjectTemplate = TheThingFactory->findTemplate( objectName );
	if( viewObjectTemplate == nullptr )
		return;

	Object *viewObject = TheThingFactory->newObject( viewObjectTemplate, getObject()->getControllingPlayer()->getDefaultTeam() );
	if( viewObject == nullptr )
		return;

	viewObject->setPosition( location );
	viewObject->setShroudClearingRange( visionRange );

	static NameKeyType key_DeletionUpdate = NAMEKEY("DeletionUpdate");
	DeletionUpdate *dup = (DeletionUpdate *)viewObject->findUpdateModule(key_DeletionUpdate);
	if( dup )
		dup->setLifetimeRange( visionDuration, visionDuration );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::markSpecialPowerTriggered( const Coord3D *location, Bool recharge )
{
	triggerSpecialPower( location, recharge );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::aboutToDoSpecialPower( const Coord3D *location )
{
	if (RA3Scripts::ownsTeamScripts())
		RA3Scripts::notifySpecialPowerTriggered(getObject()->getControllingPlayer(),
			getRA3SpecialPowerModuleData()->m_specialPowerTemplate->getName(), getObject()->getID(), location);

	Player *localPlayer = rts::getObservedOrLocalPlayer();
	Relationship relationship = localPlayer->getRelationship(getObject()->getTeam());

	if (TheGlobalData->m_ra3Only && TheEva)
	{
		const RA3SpecialPowerTemplate *spt = getRA3SpecialPowerModuleData()->m_specialPowerTemplate;
		const Int toWhom = localPlayer == getObject()->getControllingPlayer() ? 0 : relationship == ALLIES ? 1 : relationship == ENEMIES ? 2 : -1;
		if (spt && toWhom >= 0)
			RA3Eva::get()->playRA3(spt->getRA3EvaInitiate(toWhom));
		if (spt && toWhom == 0)
			RA3Eva::get()->playRA3(spt->getRA3EvaSuccess());
	}

	const RA3SpecialPowerModuleData *modData = getRA3SpecialPowerModuleData();

	AudioEventRTS audioEvent = *modData->m_specialPowerTemplate->getInitiateSound();
	if (TheGlobalData->m_ra3Only)
		if (const AudioEventRTS *named = getNamedVoice(ra3ClickVoiceOn() ? 4 : 0))
			audioEvent = *named;
	audioEvent.setObjectID(getObject()->getID());
	TheAudio->addAudioEvent( &audioEvent );

	if( location )
	{
		AudioEventRTS soundAtLocation = *modData->m_specialPowerTemplate->getInitiateAtTargetSound();
		soundAtLocation.setPosition( location );
		soundAtLocation.setPlayerIndex(getObject()->getControllingPlayer()->getPlayerIndex());
		TheAudio->addAudioEvent( &soundAtLocation );
	}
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
	if( low == nullptr || low == this || low->isReady() || low->getSpecialPowerTemplate()->ra3SharedSync() ||
		low->getSpecialPowerTemplate()->isSharedNSync() )
		return;
	if( low->m_pausedCount > 0 || m_pausedCount > 0 )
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
Bool RA3SpecialPowerModule::isBlockedByDisabled() const
{
	const Object *obj = getObject();
	if (!obj->isDisabled())
		return FALSE;
	if (TheGlobalData->m_ra3Only)
	{
		DisabledMaskType flags = obj->getDisabledFlags();
		flags.set(DISABLED_HELD, 0);
		return flags.any();
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::ra3GateBlocks() const
{
	if (!ra3DisabledGateOn())
		return isBlockedByDisabled();
	return ra3PausesFor( getObject()->getDisabledFlags() );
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
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::ra3ReloadTruncOn( const RA3SpecialPowerTemplate *sp )
{
	return sp != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && sp->getRA3ReloadSeconds() >= 0.0f &&
		   !ra3SptOld( GGC_LOGIC_ENV( "GGC_RA3_SP_RELOAD_TRUNC_OLD" ) );
}

Int RA3SpecialPowerModule::ra3ReloadFrames() const
{
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	if (!sp)
		return 0;
	return ra3ReloadTruncOn( sp ) ? (Int)( sp->getRA3ReloadSeconds() * 15.0f ) : (Int)sp->getReloadTime();
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::ra3SharedSyncOnCreation()
{
	const RA3SpecialPowerTemplate *sp = getSpecialPowerTemplate();
	if( sp == nullptr || !sp->ra3SharedSync() )
		return FALSE;
	if( ra3SharedBuiltOn() && getObject()->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
		return TRUE;
	Player *player = getObject()->getControllingPlayer();
	RA3PlayerTechManager *ptm = player ? RA3Player::techManagerOf(player) : nullptr;
	if( ptm != nullptr && !ptm->hasSharedPowerTimer( sp ) )
	{
		Int frames = ra3ReloadFrames();
		if( sp->ra3RespectRechargeDiscount() )
		{
			Real scale = RA3Player::of(player)->isRA3RedAlert() ? RA3Player::of(player)->getRA3RedAlertModifier( SageAttributeModifierPool::RECHARGE_TIME ) : 1.0f;
			if( const SageAttributeModifierPool *pool = SageAttributeModifierPool::of( getObject() ) )
				scale *= pool->multiplier( SageAttributeModifierPool::RECHARGE_TIME );
			if( scale != 1.0f )
				frames = (Int)( scale * (Real)frames );
		}
		ptm->expressSpecialPowerReadyFrame( sp, TheGameLogic->getFrame() + ( startsReady() ? 0u : (UnsignedInt)( frames > 1 ? frames : 1 ) ) );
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

Bool RA3SpecialPowerModule::ra3SharedSourceUsable() const
{
	const Object *obj = getObject();
	return obj != nullptr && !obj->isEffectivelyDead() && !obj->isDestroyed() && !obj->getDisabledFlags().any() &&
	       !obj->testStatus( OBJECT_STATUS_SOLD ) && ra3ConditionsAllow( nullptr );
}

Bool RA3SpecialPowerModule::ra3BuiltChargeOn()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_BUILT_POWER_CHARGE_OLD" );
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::ra3ChargeOnBuilt( Object *obj )
{
	if( obj == nullptr || !ra3BuiltChargeOn() )
		return;
	static const Bool log = getenv( "GGC_RA3_BUILT_POWER_LOG" ) != nullptr && getenv( "GGC_RA3_BUILT_POWER_LOG" )[0] == '1';
	for( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
	{
		RA3SpecialPowerModule *spm = fromBehavior( *m );
		const RA3SpecialPowerTemplate *sp = spm != nullptr ? spm->getSpecialPowerTemplate() : nullptr;
		if( sp != nullptr && sp->ra3SharedSync() && ra3SharedBuiltOn() )
		{
			Player *ra3Player = obj->getControllingPlayer();
			RA3PlayerTechManager *ptm = ra3Player ? RA3Player::techManagerOf(ra3Player) : nullptr;
			if( ptm != nullptr && !ptm->hasSharedPowerTimer( sp ) )
			{
				const Int ra3Frames = spm->ra3ReloadFrames();
				ptm->expressSpecialPowerReadyFrame( sp, TheGameLogic->getFrame() +
					( spm->startsReady() ? 0u : (UnsignedInt)( ra3Frames > 1 ? ra3Frames : 1 ) ) );
				if( ra3SharedTimerLog() )
					fprintf( stderr, "[sharedtimer] f%u player %d %s: made at the finish of %u %s, ready %u\n", TheGameLogic->getFrame(),
						(int)ra3Player->getPlayerIndex(), sp->getName().str(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(),
						spm->getReadyFrame() );
			}
			continue;
		}
		if( sp == nullptr || sp->ra3SharedSync() || sp->isSharedNSync() )
			continue;
		spm->startPowerRecharge();
		if( spm->startsReady() )
			spm->m_availableOnFrame = TheGameLogic->getFrame();
		if( log )
			fprintf( stderr, "[builtpower] f%u %u %s: %s charged from its finish, ready %u (reload %u)\n", TheGameLogic->getFrame(),
				(unsigned)obj->getID(), obj->getTemplate()->getName().str(), sp->getName().str(), spm->getReadyFrame(),
				(unsigned)sp->getReloadTime() );
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerModule::ra3TargetValid( const Object *user, const RA3SpecialPowerTemplate *sp, const Coord3D *loc, const Object *target, const char **why,
											Bool only83FA00 )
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
	const Int tt = sp->getRA3TargetType();
	const char *no = nullptr;
	auto dependency = [&]() -> const char *
	{
		if( cmdOn && TheRA3SpecialPowerStore && !TheRA3SpecialPowerStore->canUseSpecialPower( const_cast<Object *>( user ), sp ) )
			return "its player may not use it now (canUseSpecialPower: its protocol, ForbiddenPlayerTech, the objects it needs; SPT-8)";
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
		if( terrainOn && !sp->ra3WaterOK() && TheTerrainLogic != nullptr &&
			ra3AnyInCircle( *loc, r, r / 5.0f > 2.0f ? r / 5.0f : 2.0f, []( Real x, Real y ) -> Bool { return TheTerrainLogic->isUnderwater( x, y ); } ) )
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
			SimpleObjectIterator *it = ThePartitionManager->iterateObjectsInRange( loc, sp->getRA3ForbiddenObjectRange(), FROM_CENTER_2D );
			MemoryPoolObjectHolder hold( it );
			for( Object *o = it->first(); o != nullptr; o = it->next() )
				if( o != user && !o->isEffectivelyDead() && sp->getRA3ForbiddenObjectFilter()->matches( o, user ) )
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
			ra3AnyInCircle( *loc, r, r / 5.0f > 1.0f ? r / 5.0f : 1.0f, [&]( Real x, Real y ) -> Bool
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
void RA3SpecialPowerModule::doSpecialPowerAtPoints( const Coord3D *points, Int count, UnsignedInt commandOptions )
{
	for( Int i = 0; points != nullptr && i < count; ++i )
		doSpecialPowerAtLocation( &points[i], INVALID_ANGLE, commandOptions );
}

//-------------------------------------------------------------------------------------------------
static Bool ra3SPHeldWhileLeaving( Object *me, const RA3SpecialPowerTemplate *power, const Object *target, const Coord3D *pos,
	Real angle, UnsignedInt options )
{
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
void RA3SpecialPowerModule::doSpecialPower( UnsignedInt commandOptions )
{
	const Bool byScript = ra3FiredByScript( commandOptions );
	if (!byScript && ra3GateBlocks())
		return;
	if (ra3SPHeldWhileLeaving( getObject(), getRA3SpecialPowerModuleData()->m_specialPowerTemplate, nullptr, nullptr, INVALID_ANGLE, commandOptions ))
		return;
	if (!byScript && (m_pausedCount > 0 || !ra3CanAfford() || !ra3ConditionsAllow( nullptr )))
		return;

	initiateIntentToDoSpecialPower( nullptr, nullptr, nullptr, commandOptions );

	if( !getRA3SpecialPowerModuleData()->m_updateModuleStartsAttack )
		triggerSpecialPower( nullptr );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	const Bool byScript = ra3FiredByScript( commandOptions );
	if (!obj || (!byScript && ra3GateBlocks()))
		return;
	if (ra3SPHeldWhileLeaving( getObject(), getRA3SpecialPowerModuleData()->m_specialPowerTemplate, obj, nullptr, INVALID_ANGLE, commandOptions ))
		return;
	if (!byScript && (m_pausedCount > 0 || !ra3CanAfford() || !ra3ConditionsAllow( obj )))
		return;

	if (TheGlobalData->m_ra3Only)
		RA3AI::noticePower(getObject(), getRA3SpecialPowerModuleData()->m_specialPowerTemplate, obj->getPosition());

	initiateIntentToDoSpecialPower( obj, nullptr, nullptr, commandOptions );

	if( !getRA3SpecialPowerModuleData()->m_updateModuleStartsAttack )
		triggerSpecialPower( obj->getPosition() );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	const Bool byScript = ra3FiredByScript( commandOptions );
	if (loc == nullptr || (!byScript && ra3GateBlocks()))
		return;
	if (ra3SPHeldWhileLeaving( getObject(), getRA3SpecialPowerModuleData()->m_specialPowerTemplate, nullptr, loc, angle, commandOptions ))
		return;
	if (!byScript && (m_pausedCount > 0 || !ra3CanAfford() || !ra3ConditionsAllow( nullptr )))
		return;

	if (TheGlobalData->m_ra3Only)
		RA3AI::noticePower(getObject(), getRA3SpecialPowerModuleData()->m_specialPowerTemplate, loc);

	RA3SpecialAbilityUpdate::s_orderAngle = angle;
	initiateIntentToDoSpecialPower( nullptr, loc, nullptr, commandOptions );
	RA3SpecialAbilityUpdate::s_orderAngle = INVALID_ANGLE;

#if RETAIL_COMPATIBLE_CRC
	if (m_availableOnFrame == 0xFFFFFFFF)
		return;
#endif

	if( !getRA3SpecialPowerModuleData()->m_updateModuleStartsAttack )
		triggerSpecialPower( loc );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::doSpecialPowerUsingWaypoints( const Waypoint *way, UnsignedInt commandOptions )
{
	if (m_pausedCount > 0 || ra3GateBlocks() || !ra3CanAfford() || !ra3ConditionsAllow( nullptr ))
		return;

	initiateIntentToDoSpecialPower( nullptr, nullptr, way, commandOptions );

	if( !getRA3SpecialPowerModuleData()->m_updateModuleStartsAttack )
		triggerSpecialPower( nullptr );
}

//-------------------------------------------------------------------------------------------------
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
UnsignedInt RA3SpecialPowerModule::getReadyFrame() const
{
	if ( getSpecialPowerTemplate() && ( getSpecialPowerTemplate()->isSharedNSync() || getSpecialPowerTemplate()->ra3SharedSync() ) )
	{
		const Object *obj = getObject();
		if ( obj )
		{
			Player *player = getObject()->getControllingPlayer();
			RA3PlayerTechManager *ptm = player ? RA3Player::techManagerOf(player) : nullptr;
			if ( ptm && getSpecialPowerTemplate()->ra3SharedSync() && ra3SharedBuiltOn() &&
			     !ptm->hasSharedPowerTimer( getSpecialPowerTemplate() ) )
			{
				const Int ra3Frames = ra3ReloadFrames();
				return TheGameLogic->getFrame() + (UnsignedInt)( ra3Frames > 1 ? ra3Frames : 1 );
			}
			if ( ptm )
				return ptm->getOrStartSpecialPowerReadyFrame( getSpecialPowerTemplate() );
		}
	}

	if (m_pausedCount > 0 || isBlockedByDisabled())
	{
		Int pausedFrames = TheGameLogic->getFrame() - m_pausedOnFrame;
		return m_availableOnFrame + pausedFrames;
	}
	return m_availableOnFrame;
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::crc( Xfer *xfer )
{
	BehaviorModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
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
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerModule::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
