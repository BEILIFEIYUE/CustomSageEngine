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

// RA3ToggleAbilityUpdate.cpp -- Red Alert 3's ToggleStatusSpecialAbilityUpdate (RA3ToggleAbilityUpdate.h, R5.9)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"	// (rules 4, E228 12-11, L3 TOGGLE_BIRTH_UNMADE) ruleSetOf

#define DEFINE_LOCOMOTORSET_NAMES

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/ThingTemplate.h"	// (rules 4, R40D-5) CSE_RA3_TOGGLE_LOG's names
#include "Common/Xfer.h"
#include "GameLogic/RA3ArmorTemplateSet.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Pathfinder.h"	// (rules 4, R40D-5) RA3Pathfinder::ra3Rules4Game
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3SwitchLocomotorUpdate.h"
#include "GameLogic/Module/RA3LoseHealthUpdate.h"	// (rules 4, E153 12-05, package 9 Kirov: BHR-5) its Module list's wake
#include "GameLogic/Module/BodyModule.h"	// (rules 4, E153 12-05, BHR-4) the health look
#include "GameLogic/Module/RA3SpiderHoleUpdate.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"	// (the BUSY package, B4) parseAbilityOptions, optParseOn
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"	// (rules 4, E145 12-04, BHR-1) Weapon::ra3ToggleReload
#include "GameLogic/RA3Orders.h"	// (rules 4, R40D-5) the unit into 96
#include "GameClient/RA3ObjectScripts.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <cstring>

namespace
{
// State = NONE | STATUS:<name> CONDITION:<name> ARMOR:<name> MODIFIER:<name> SOUND:<name> LUA:<data> ...
void parseState(INI *ini, void *, void *store, const void *)
{
	RA3ToggleAbilityUpdateModuleData::State st;
	for (const char *token = INI::getNextTokenOrNull(); token; token = INI::getNextTokenOrNull())
	{
		if (strnicmp(token, "STATUS:", 7) == 0)
			st.statuses.push_back(AsciiString(token + 7));
		else if (strnicmp(token, "CONDITION:", 10) == 0)
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(token + 10);
			if (bit >= 0)
				st.conditions.set(bit);
		}
		else if (strnicmp(token, "ARMOR:", 6) == 0)
			st.armorSet = RA3ArmorTemplateSet::flagFromName(token + 6);
		else if (strnicmp(token, "MODIFIER:", 9) == 0)
			st.modifier = token + 9;
		else if (strnicmp(token, "SOUND:", 6) == 0)
			st.sound = token + 6;
		else if (strnicmp(token, "LUA:", 4) == 0)
			st.luaEvent = token + 4;
		else if (strnicmp(token, "DISABLED:", 9) == 0)
		{
			// (Red Alert 3's names: HELD; the engine's: DISABLED_HELD. 11-02 audit: USER_PARALYZED is the engine's PARALYZED;
			// a name the engine has not is said, not left out silently)
			const char *dis = stricmp(token + 9, "USER_PARALYZED") == 0 ? "PARALYZED" : token + 9;
			AsciiString name("DISABLED_");
			name.concat(dis);
			Int bit = DisabledMaskType::getSingleBitFromName(name.str());
			if (bit < 0)
				bit = DisabledMaskType::getSingleBitFromName(dis);
			if (bit >= 0)
				st.disabled.push_back(bit);
			else
				fprintf(stderr, "[ra3ini] RA3ToggleAbilityUpdate: disabled type %s not known, left out\n", dis);
		}
		else if (strnicmp(token, "WAKE:SWITCHLOCO:", 16) == 0)
		{
			st.ra3WakeSwitchLocoIds.push_back(AsciiString(token + 16));
		}
		else if (stricmp(token, "SETBYMODULE") == 0)
			st.setByModule = TRUE;
		else if (strnicmp(token, "AIMODULE:", 9) == 0)
			st.ra3AIModule = token + 9;	// (rules 4, E168 12-06, FIRSTMODULE)
		else if (strnicmp(token, "GEOMETRY:", 9) == 0)
			st.activeGeometries.push_back(AsciiString(token + 9));
		else if (stricmp(token, "WAKE:LOSEHEALTH") == 0)
			st.ra3WakeLoseHealth = TRUE;	// (E153 12-05, package 9 Kirov: BHR-5)
		else if (stricmp(token, "WAKE:SPIDERHOLE") == 0)
			st.ra3WakeSpiderHole = TRUE;
		else if (strnicmp(token, "LOCOMOTOR:", 10) == 0)
		{
			AsciiString set("SET_");
			set.concat(token + 10);
			for (Int i = 0; TheLocomotorSetNames[i]; ++i)
				if (set.compareNoCase(TheLocomotorSetNames[i]) == 0)
					st.locomotorSet = i;
		}
	}
	static_cast<std::vector<RA3ToggleAbilityUpdateModuleData::State> *>(store)->push_back(st);
}
} // namespace

//-------------------------------------------------------------------------------------------------
static UnsignedInt roundedUp( UnsignedInt ms ) { return (UnsignedInt)ceilf(ConvertDurationFromMsecsToFrames((Real)ms)); }
static void parseUnpackTime(INI *ini, void *instance, void *, const void *)
{
	const UnsignedInt ms = INI::scanUnsignedInt(ini->getNextToken());
	static_cast<RA3ToggleAbilityUpdateModuleData *>(instance)->setUnpackTime(ms, roundedUp(ms));
}
static void parsePackTime(INI *ini, void *instance, void *, const void *)
{
	const UnsignedInt ms = INI::scanUnsignedInt(ini->getNextToken());
	static_cast<RA3ToggleAbilityUpdateModuleData *>(instance)->setPackTime(ms, roundedUp(ms));
}
static void parseModifierFrames(INI *ini, void *instance, void *, const void *)
{
	static_cast<RA3ToggleAbilityUpdateModuleData *>(instance)->setModifierFrames(INI::scanInt(ini->getNextToken()));
}

void RA3ToggleAbilityUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	static const FieldParse dataFieldParse[] =
	{
		{ "State", parseState, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_states) },
		{ "TriggerModifier", INI::parseAsciiString, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_triggerModifier) },
		{ "UnpackTime", parseUnpackTime, nullptr, 0 },
		{ "PackTime", parsePackTime, nullptr, 0 },
		{ "HandOverCommand", INI::parseBool, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_handOver) },	// (S-A4)
		{ "ForceIdleAfterToggle", INI::parseBool, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_forceIdleAfterToggle) },
		{ "RA3ReloadAllOnToggle", INI::parseBool, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_ra3ReloadAll) },	// (E145 12-04, BHR-1)
		{ "RA3TriggerModifierFrames", parseModifierFrames, nullptr, 0 },	// (E188 / E194 12-07, R48B-8)
		{ "RA3ReloadEntry", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3ToggleAbilityUpdateModuleData, m_ra3ReloadEntries) },	// (E228 12-11, L3)
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);		// (first: its times)
	RA3SpecialAbilityUpdateModuleData::buildFieldParse(p);
}

//-------------------------------------------------------------------------------------------------
RA3ToggleAbilityUpdate::RA3ToggleAbilityUpdate( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialAbilityUpdate( thing, moduleData ), m_state(0), m_pending(-1), m_pendingFrame(0), m_flowStage(0), m_flowNext(0),
	  m_flowEnd(0)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3ToggleAbilityUpdate::~RA3ToggleAbilityUpdate()
{
}

//-------------------------------------------------------------------------------------------------
Int RA3ToggleAbilityUpdate::stateOf( const Object *obj, const RA3SpecialPowerTemplate *sp )
{
	static const NameKeyType key = NAMEKEY("RA3ToggleAbilityUpdate");
	if (!obj || !sp)
		return -1;
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		const RA3ToggleAbilityUpdate *t = static_cast<const RA3ToggleAbilityUpdate *>(*m);
		if (t->getRA3ToggleAbilityUpdateModuleData()->m_specialPowerTemplate == sp)
			return t->m_state;
	}
	return -1;
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::luaEventsOf( const Object *obj, std::vector<AsciiString> &out )
{
	static const NameKeyType key = NAMEKEY("RA3ToggleAbilityUpdate");
	if (!obj)
		return;
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		const RA3ToggleAbilityUpdate *t = static_cast<const RA3ToggleAbilityUpdate *>(*m);
		const std::vector<RA3ToggleAbilityUpdateModuleData::State> &states = t->getRA3ToggleAbilityUpdateModuleData()->m_states;
		if (t->m_state >= 0 && t->m_state < (Int)states.size() && states[t->m_state].luaEvent.isNotEmpty())
			out.push_back(states[t->m_state].luaEvent);
	}
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E145 12-04, the weapon package one: T26B-4 / B-2; claude_docs/wpnpkg_1204.md) CSE_RA3_SPIDER_NOCOLL_OLD (=1: as before)
static Bool ra3SpiderNoCollOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SPIDER_NOCOLL_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/** A state's statuses, model conditions, armor set and attribute modifier on (entering it) or off (leaving it). */
//-------------------------------------------------------------------------------------------------
static Bool rauToggleOn()
{
	const char *compatOld = CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD");
	const char *toggleOld = CSE_LOGIC_ENV("CSE_RAU_TOGGLE_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(compatOld && compatOld[0] == '1') && !(toggleOld && toggleOld[0] == '1');
}

/** CustomSageEngine (rules 4, E168 12-06, the Sea-wing package FIRSTMODULE; r47_result_C 3-3, E1 + E2: 7CB660 old[26] / new[26]) the AI module a
	state names (the data's AIUpdateModuleId: AIMODULE:<our tag>), when made (RA3AIUpdateInterface::ra3FirstModuleOn); nullptr none */
AIUpdateInterface *RA3ToggleAbilityUpdate::ra3StateAI( Int state )
{
	const std::vector<RA3ToggleAbilityUpdateModuleData::State> &states = getRA3ToggleAbilityUpdateModuleData()->m_states;
	if (state < 0 || state >= (Int)states.size() || states[state].ra3AIModule.isEmpty() || !RA3AIUpdateInterface::ra3FirstModuleOn())
		return nullptr;
	const NameKeyType tag = TheNameKeyGenerator->nameToKey(states[state].ra3AIModule);
	for (BehaviorModule **m = getObject()->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleTagNameKey() == tag)
			return (*m)->getAIUpdateInterface();
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (745030, 7CBA40, E1) the first toggle of an object that is put into a container goes to its first state: no packing, no order kept, as one
	* that comes out of a spider hole. CSE_RA3_TOGGLE_ENTER_OLD=1: it stays as it is */
void RA3ToggleAbilityUpdate::entered( Object *obj )
{
	static const NameKeyType key = NAMEKEY("RA3ToggleAbilityUpdate");
	if (!RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_TOGGLE_ENTER_OLD") ))
		return;
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		RA3ToggleAbilityUpdate *toggle = static_cast<RA3ToggleAbilityUpdate *>(*m);
		if (toggle->m_state != 0 && !toggle->getRA3ToggleAbilityUpdateModuleData()->m_states.empty())
		{
			if (!toggle->ownMachine())
				toggle->switchToOld( 0 );
			else
			{
				toggle->m_state = 0;
				toggle->enterState();
			}
		}
		return;
	}
}

static Bool rauForceIdleOn(const RA3ToggleAbilityUpdateModuleData *d)
{
	return d && d->m_forceIdleAfterToggle && rauToggleOn();
}

/// (rules 4, R40D-5) status 73 while it unpacks or packs up (758730 / 774230)
static const char *const RA3_FLOW_STATUS = "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING";

/// (rules 4, R40D-5) CSE_RA3_TOGGLE_LOG=1: each step (prints only)
static Bool toggleLog()
{
	static const Bool on = getenv("CSE_RA3_TOGGLE_LOG") != nullptr && getenv("CSE_RA3_TOGGLE_LOG")[0] == '1';
	return on;
}

#include "RA3ToggleAbilityUpdateOld.inl"

//-------------------------------------------------------------------------------------------------
/** The toggle is a special ability (C44DE0): its trigger puts it into its next state (7CB9A0), its states are its data's. All else, the order, the
	* unpacking and packing, the command given back, is the ability's. CSE_RA3_ABILITY_KINDS_OLD=1: RA3ToggleAbilityUpdateOld.inl */
Bool RA3ToggleAbilityUpdate::initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *power, const Object *target, const Coord3D *at,
	const Waypoint *way, UnsignedInt options )
{
	return ownMachine() ? RA3SpecialAbilityUpdate::initiateIntentToDoSpecialPower( power, target, at, way, options ) : pressOld( power, options );
}

/// (787500: command 85 is kept like any other, for a unit whose AI does not process what disables it too)
Bool RA3ToggleAbilityUpdate::keepsForLater( AIUpdateInterface *ai, const RA3SpecialPowerTemplate *power, const Object *, const Coord3D *, UnsignedInt options )
{
	return RA3AIUpdateInterface::fromAI( ai )->ra3KeepToggleOrder( power, options );
}

/// (7CB9A0) the ability's trigger; then the state after this one, after the last the first: its sound, then itself
void RA3ToggleAbilityUpdate::trigger()
{
	RA3SpecialAbilityUpdate::trigger();
	const std::vector<RA3ToggleAbilityUpdateModuleData::State> &states = getRA3ToggleAbilityUpdateModuleData()->m_states;
	if( states.empty() )
		return;
	m_state = ( m_state + 1 ) % (Int)states.size();
	if( states[m_state].sound.isNotEmpty() )
	{
		AudioEventRTS sound( states[m_state].sound );
		sound.setObjectID( getObject()->getID() );
		TheAudio->addAudioEvent( &sound );
	}
	enterState();
	if( toggleLog() )
		fprintf( stderr, "[ra3ability] frame %u %s %u: toggle switched to %d\n", TheGameLogic->getFrame(), getObject()->getTemplate()->getName().str(),
			(unsigned)getObject()->getID(), (int)m_state );
}

/// (716E90 -> 7CBA40, E1) an object's toggle, without unpacking or packing up
/*static*/ void RA3ToggleAbilityUpdate::backToFirst( Object *obj )
{
	for( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
	{
		RA3ToggleAbilityUpdate *toggle = dynamic_cast<RA3ToggleAbilityUpdate *>( *m );
		if( toggle == nullptr || !toggle->ownMachine() )
			continue;
		if( toggle->m_state != 0 )
		{
			toggle->m_state = 0;
			toggle->enterState();
		}
		return;
	}
}

/** (7CB660) out of the state before m_state in the data (which it need not have been in): its statuses, conditions, modifier, armor and what it
	* disabled go, the AI module it names has the new state's locomotor set, its modules sleep. Then the new state's: the scripts' event comes before
	* its AI module takes over and its set is taken; its modules wake; its unit's weapons reload (7A8420). (Not here, for no data of Red Alert 3 has
	* it: an upgrade of a state, +92) */
void RA3ToggleAbilityUpdate::enterState( Bool born )
{
	const RA3ToggleAbilityUpdateModuleData *d = getRA3ToggleAbilityUpdateModuleData();
	const Int count = (Int)d->m_states.size();
	if( count == 0 )
		return;
	const Int before = ( m_state + count - 1 ) % count;
	const RA3ToggleAbilityUpdateModuleData::State &was = d->m_states[before], &is = d->m_states[m_state];
	Object *obj = getObject();
	SageAttributeModifierPool *modifiers = SageAttributeModifierPool::of( obj );
	const Int set = is.setByModule ? -1 : is.locomotorSet;
	const Bool swaps = !obj->isEffectivelyDead();

	for( const AsciiString &status : was.statuses )
	{
		RA3WeaponStatuses::setByData( obj, status.str(), FALSE );
		if( ra3SpiderNoCollOn() && status.compareNoCase( "IN_SPIDER_HOLE" ) == 0 )
			obj->clearStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_NO_COLLISIONS ) );		// (E3, test26 J: in this frame)
	}
	if( was.conditions.any() )
		obj->clearModelConditionFlags( was.conditions );
	if( was.modifier.isNotEmpty() && modifiers != nullptr )
		modifiers->remove( was.modifier );
	if( was.armorSet > 0 )
		RA3ArmorTemplateSet::setObjectFlag( obj, (RA3ArmorSetType)was.armorSet, FALSE );
	for( Int type : was.disabled )
		obj->clearDisabled( (DisabledType)type );
	AIUpdateInterface *next = swaps ? ra3StateAI( m_state ) : nullptr;
	if( next == obj->getAI() || obj->getAI() == nullptr )
		next = nullptr;
	if( next != nullptr && set >= 0 )
		obj->getAI()->chooseLocomotorSet( (LocomotorSetType)set );
	ra3ListWake( before, FALSE );

	for( const AsciiString &status : is.statuses )
		RA3WeaponStatuses::setByData( obj, status.str(), TRUE );
	if( is.conditions.any() )
		obj->setModelConditionFlags( is.conditions );
	if( is.modifier.isNotEmpty() && modifiers != nullptr )
		modifiers->add( is.modifier );
	if( is.armorSet > 0 )
		RA3ArmorTemplateSet::setObjectFlag( obj, (RA3ArmorSetType)is.armorSet, TRUE );
	if( rauToggleOn() && !is.activeGeometries.empty() )
	{
		std::vector<Int> shapes;
		for( const AsciiString &name : is.activeGeometries )
			if( name.isNotEmpty() )
				shapes.push_back( (Int)TheNameKeyGenerator->nameToKey( name ) );
		if( !shapes.empty() )
			obj->setGeometryInfo( RA3GeometryInfo::filteredByNames( obj->getTemplate()->getTemplateGeometryInfo(), shapes ) );
	}
	if( !born )		// (+1239: not in the world yet)
		RA3ObjectScripts::genericEvent( obj, is.luaEvent );
	if( next != nullptr )
	{
		m_madeBusy = FALSE;		// (that was its old module)
		m_switching = TRUE;
		RA3AIUpdateInterface::fromAI( obj->getAI() )->ra3SwapTo( next, set );		// (7AF220, and its new module's set)
		if( rauForceIdleOn( d ) )		// (Uprising's 7D4590)
			RA3Orders::aiIdle( next, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI );
		m_switching = FALSE;
	}
	else if( AIUpdateInterface *ai = set >= 0 ? obj->getAI() : nullptr )
	{
		const Bool ground = ai->isDoingGroundMovement();
		ai->chooseLocomotorSet( (LocomotorSetType)set );
		if( ground != ai->isDoingGroundMovement() && !obj->isEffectivelyDead() )
		{
			TheAI->pathfinder()->removePos( obj );
			TheAI->pathfinder()->updatePos( obj, obj->getPosition() );
		}
		ai->wakeAIUpNow();		// (ours sleeps: it rises, or comes down, without an order)
	}
	for( Int type : is.disabled )
		obj->setDisabled( (DisabledType)type );
	ra3ListWake( m_state, TRUE );
	if( !born || !ra3BirthReloadOn() )
		ra3ReloadAll();
}

/** (773E10) (its AI module that takes over is given its command as it was: out of the 96 it was left in when it last gave over. That ends this ability
	* while it is still at its trigger, and a second time when it is packed up: once is the same) */
void RA3ToggleAbilityUpdate::end( Bool over, Bool aborted )
{
	if( !m_switching )
		RA3SpecialAbilityUpdate::end( over, aborted );
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3ToggleAbilityUpdate::update()
{
	return ownMachine() ? RA3SpecialAbilityUpdate::update() : stepOld();
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::ra3ListWake( Int state, Bool on )
{
	const std::vector<RA3ToggleAbilityUpdateModuleData::State> &states = getRA3ToggleAbilityUpdateModuleData()->m_states;
	if (state < 0 || state >= (Int)states.size())
		return;
	const RA3ToggleAbilityUpdateModuleData::State &st = states[state];
	Object *obj = getObject();
	if (st.ra3WakeLoseHealth && RA3LoseHealthUpdate::ra3TickOn())
		RA3LoseHealthUpdate::ra3ListWake(obj, on);
	if (st.ra3WakeSpiderHole)
		RA3SpiderHoleUpdate::ra3ListWake(obj, on);
	for (const AsciiString &modId : st.ra3WakeSwitchLocoIds)
		RA3SwitchLocomotorUpdate::ra3ListWake(obj, modId, on, st.locomotorSet >= 0 && !(ownMachine() && st.setByModule));
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (rules 4, E228 12-11, the third cycle's L3: R49-25 (4)) TOGGLE_RELOAD_UNMADE's switch: TOGGLE_BIRTH_RELOAD's on (the weapons made
/// before the state 0's reload) and CSE_RA3_TOGGLE_RELOAD_UNMADE_OLD not 1
static Bool ra3ReloadUnmadeOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TOGGLE_RELOAD_UNMADE_OLD");
	return RA3ToggleAbilityUpdate::ra3BirthReloadOn() && !(old != nullptr && old[0] == '1');
}

/// (E228, L3) TOGGLE_BIRTH_UNMADE's switch: TOGGLE_BIRTH_RELOAD's on and CSE_RA3_TOGGLE_BIRTH_UNMADE_OLD not 1
static Bool ra3BirthUnmadeOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TOGGLE_BIRTH_UNMADE_OLD");
	return RA3ToggleAbilityUpdate::ra3BirthReloadOn() && !(old != nullptr && old[0] == '1');
}

/// (E228, L3) the weapon of obj's weapon set an entry names, its slot not taken yet (then taken); nullptr: the engine has not made it
static Weapon *ra3TakeMade(Object *obj, const AsciiString &name, Bool taken[RA3_WEAPONSLOT_COUNT], Int &slot)
{
	for (Int k = 0; k < RA3_WEAPONSLOT_COUNT; ++k)
		if (!taken[k])
			if (Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)k))
				if (w->getName() == name)
				{
					taken[k] = TRUE;
					slot = k;
					return w;
				}
	return nullptr;
}

/// (E228, L3: R49-25 (4)) the draw an entry the engine has not made takes entering its Reload: at a switch as Weapon::ra3ToggleReload (an
/// InstantLoadClip weapon's, one without a clip or without its own reload: none), at birth as Weapon::ra3StartNew's first (an aircraft's,
/// CSE_RA3_INSTANT_CLIP_OLD=1's, a Generals rule set's: none); its reload time drawn and dropped (WeaponTemplate::getClipReloadTimeForReload:
/// no draw for a fixed time). For CSE_RA3_BIRTH_WEAPONS_OLD=1: else every weapon is made with its unit (78B830, RA3WeaponSet::ra3MakeAll) and none is missing
static void ra3UnmadeDraw(Object *obj, const AsciiString &name, Bool birth)
{
	const WeaponTemplate *t = TheWeaponStore != nullptr ? TheWeaponStore->findWeaponTemplate(name) : nullptr;
	// CustomSageEngine (rules 4, E253 12-14, BIRTH_RELOAD_ALL: R51A-8, 725830 reads neither AutoReloadsClip nor the aircraft, E2) at birth as
	// Weapon::ra3StartNew's (Weapon::ra3BirthReloads: with it on a RETURN_TO_BASE / NONE entry's and an aircraft's draws too; =1 as before); at
	// a switch as before (Weapon::ra3ToggleReload's: none without its own reload)
	if (t == nullptr || (birth ? !RA3Weapon::ra3BirthReloads(&RA3WeaponTemplate::of(t), obj) : (RA3WeaponTemplate::of(t).isRA3InstantLoadClip() || t->getClipSize() <= 0 || !t->getAutoReloadsClip())))
		return;
	const Int frames = RA3WeaponTemplate::of(t).getClipReloadTimeForReload(WeaponBonus());
	if (toggleLog())
		fprintf(stderr, "[ra3ability] frame %u %s %u: %s %s not made: its reload drawn (%d frames)\n", TheGameLogic->getFrame(),
		  obj->getTemplate()->getName().str(), (unsigned)obj->getID(), birth ? "born," : "toggle,", name.str(), (int)frames);
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E145 12-04, the weapon package one: BHR-1 / T26B-2 / T26B-3; claude_docs/wpnpkg_1204.md) 7CB660's tail jump to
	7A8420 (R45C-1 / R45C-2, E1 + E2; test26 W / J, E3): each switch, either way (and the state 0 put on as the unit is made), with
	ReloadAllWeaponsOnToggle (every toggle's but the Tesla trooper's) reloads every weapon of its unit from this frame
	(Weapon::ra3ToggleReload): the Peacekeeper's first shot 15-16 frames after its shield goes down, the Guardian's cannon 27-28
	after its painter is off, the Tank Bounty Hunter's reload begun again as it digs in and again as it comes out. One reloading or
	loaded already starts again (the original's bug B-1, kept: wpnpkg_1204.md). Every weapon of every slot (79A980), those of other weapon
	sets too (below). CSE_RA3_TOGGLE_RELOAD_OLD=1: none, as before */
void RA3ToggleAbilityUpdate::ra3ReloadAll()
{
	if (!RA3Weapon::ra3ToggleReloadOn() || !getRA3ToggleAbilityUpdateModuleData()->m_ra3ReloadAll)
		return;
	Object *obj = getObject();
	// CustomSageEngine (rules 4, E228 12-11, the third cycle's L3 TOGGLE_RELOAD_UNMADE: R49-25 (4), r49_result_C 2 (4); 79B860 -> 78B830 makes every
	// entry of its slots' data at the start, upgrades and statuses not looked at, and 7A8420 -> 79A980 reloads them all, E1 + E2; R47T3-12,
	// E3: the Hammer's 17 weapons, 5 draws a switch) every entry of its weapon slots in the original's order (RA3ReloadEntry): one of its
	// weapon set reloaded as before; one the engine has not made (another status's, an upgrade's) the draw its reload would take
	// (ra3UnmadeDraw); its weapon set's weapons no entry
	// names after them, as before. Not with CSE_RA3_TOGGLE_BIRTH_RELOAD_OLD=1 (its birth reload then comes before its weapons are made).
	// CSE_RA3_TOGGLE_RELOAD_UNMADE_OLD=1: those of its weapon set now alone, as before
	const std::vector<AsciiString> &ra3Entries = getRA3ToggleAbilityUpdateModuleData()->m_ra3ReloadEntries;
	if (ra3ReloadUnmadeOn() && !ra3Entries.empty())
	{
		Bool taken[RA3_WEAPONSLOT_COUNT] = {};
		std::vector<RA3Weapon *> ra3ParkedTaken;	// (rules 4, E268 12-16, PARKED_STEP: the parked weapons an entry has reloaded)
		for (const AsciiString &name : ra3Entries)
		{
			Int slot = -1;
			if (Weapon *w = ra3TakeMade(obj, name, taken, slot))
			{
				RA3Weapon::orNone(w).ra3ToggleReload(obj);
				if (toggleLog())
					fprintf(stderr, "[ra3ability] frame %u %s %u: toggle reloads %s (entry, slot %d): next shot %u\n", TheGameLogic->getFrame(),
					  obj->getTemplate()->getName().str(), (unsigned)obj->getID(), w->getName().str(), (int)slot, w->getPossibleNextShotFrame());
			}
			// CustomSageEngine (rules 4, E268 12-16, the fifth cycle's no. 4 PARKED_STEP: R52TB-28, 7AD200 keeps every weapon of the slots going;
			// R49-25 (4): 7A8420 reloads every entry) an entry not in its weapon set now but made before and parked (WEAPON_CACHE): that
			// weapon reloaded, its state kept. CSE_RA3_PARKED_STEP_OLD=1: the draw only
			else if (Weapon *ra3P = RA3WeaponSet::of(obj).ra3ParkedTake(name, ra3ParkedTaken))
			{
				RA3Weapon::orNone(ra3P).ra3ToggleReload(obj);
				if (toggleLog())
					fprintf(stderr, "[ra3ability] frame %u %s %u: toggle reloads %s (entry, parked): next shot %u\n", TheGameLogic->getFrame(),
					  obj->getTemplate()->getName().str(), (unsigned)obj->getID(), ra3P->getName().str(), ra3P->getPossibleNextShotFrame());
			}
			else
				ra3UnmadeDraw(obj, name, FALSE);
		}
		for (Int k = 0; k < RA3_WEAPONSLOT_COUNT; ++k)
			if (!taken[k])
				if (Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)k))
				{
					RA3Weapon::orNone(w).ra3ToggleReload(obj);
					if (toggleLog())
						fprintf(stderr, "[ra3ability] frame %u %s %u: toggle reloads %s (slot %d, no entry): next shot %u\n", TheGameLogic->getFrame(),
						  obj->getTemplate()->getName().str(), (unsigned)obj->getID(), w->getName().str(), (int)k, w->getPossibleNextShotFrame());
				}
		return;
	}
	for (Int i = 0; i < RA3_WEAPONSLOT_COUNT; ++i)
		if (Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)i))
		{
			RA3Weapon::orNone(w).ra3ToggleReload(obj);
			if (toggleLog())
				fprintf(stderr, "[ra3ability] frame %u %s %u: toggle reloads %s (slot %d): next shot %u\n", TheGameLogic->getFrame(),
				  obj->getTemplate()->getName().str(), (unsigned)obj->getID(), w->getName().str(), (int)i, w->getPossibleNextShotFrame());
		}
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::onObjectCreated()
{
	m_state = 0;
	if (ownMachine())		// (742470, then 7CB660; ours has no weapons yet: ra3BirthReload)
	{
		enterState( TRUE );
		return;
	}
	// RAU 1.0 E2: ToggleStatusSpecialAbilityUpdate::switchToState (0x007D42D0 -> 0x0070F460 -> 0x007BFC40)
	// activates state 0's AIUpdateModuleId and LocomotorSet on object creation.
	AIUpdateInterface *ra3NewAI = rauToggleOn() ? ra3StateAI(m_state) : nullptr;
	if (ra3NewAI == getObject()->getAI() || getObject()->getAI() == nullptr)
		ra3NewAI = nullptr;
	applyStateOld(m_state, TRUE, ra3NewAI);
	// (rules 4, E153 12-05, BHR-4 / BHR-5; R45C-6 E1) the state 0 put on as it is made: the last state's list asleep, then state 0's
	ra3ListWake((Int)getRA3ToggleAbilityUpdateModuleData()->m_states.size() - 1, FALSE);
	ra3ListWake(m_state, TRUE);
	// CustomSageEngine (rules 4, E203 12-07, 8c TOGGLE_BIRTH_RELOAD) with it on, the state 0's reload once the weapons are made (ra3BirthReload)
	if (!ra3BirthReloadOn())
		ra3ReloadAll();    // (rules 4, E145 12-04, BHR-1: its state 0 put on as it is made, 7CB660 too; its weapons not made yet mostly)
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E203 12-07, 8c TOGGLE_BIRTH_RELOAD) see RA3ToggleAbilityUpdate.h */
//-------------------------------------------------------------------------------------------------
Bool RA3ToggleAbilityUpdate::ra3BirthReloadOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TOGGLE_BIRTH_RELOAD_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

void RA3ToggleAbilityUpdate::ra3BirthReload( Object *obj )
{
	if (obj == nullptr || !ra3BirthReloadOn() || RA3Weapon::ra3ScenarioLoadedClipsOn())
		return;
	static const NameKeyType key = NAMEKEY("RA3ToggleAbilityUpdate");
	// CustomSageEngine (rules 4, E228 12-11, the third cycle's L3 TOGGLE_BIRTH_UNMADE: R49-25 (4), 79B860 -> 78B830 makes every entry at the start and
	// each new weapon enters its Reload (742470), E1 + E2; R47T3-11, E3: the Conscript's 4 draws in its frame, its AK47's and Molotov's
	// twice) before its state 0's reload, each entry the engine has not made the draw of its first Reload (ra3UnmadeDraw), in the entries'
	// order, once an object (its first toggle with entries). They come after its weapon set's own first reloads (Weapon::ra3StartNew in
	// updateWeaponSet), not among them in the entries' order (the same order when they come first: the data's toggles' default weapons
	// are their slots' first); a toggle unit's only (the original's every unit's, 79B860: a weapons package's). Not with "loadclips"
	// (above). CSE_RA3_TOGGLE_BIRTH_UNMADE_OLD=1: none, as before
	if (ra3BirthUnmadeOn())
		for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
			if ((*m)->getModuleNameKey() == key)
			{
				const std::vector<AsciiString> &entries =
					static_cast<RA3ToggleAbilityUpdate *>(*m)->getRA3ToggleAbilityUpdateModuleData()->m_ra3ReloadEntries;
				if (entries.empty())
					continue;
				Bool taken[RA3_WEAPONSLOT_COUNT] = {};
				std::vector<RA3Weapon *> parked;	// (78B830: made with the unit, each has drawn its own already. None with CSE_RA3_BIRTH_WEAPONS_OLD=1)
				for (const AsciiString &name : entries)
				{
					Int slot = -1;
					if (ra3TakeMade(obj, name, taken, slot) == nullptr && RA3WeaponSet::of(obj).ra3ParkedTake(name, parked) == nullptr)
						ra3UnmadeDraw(obj, name, TRUE);
				}
				break;
			}
	for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
		if ((*m)->getModuleNameKey() == key)
		{
			if (getenv("CSE_RA3_DRAW_ENTER_LOG") != nullptr && getenv("CSE_RA3_DRAW_ENTER_LOG")[0] == '1')
				fprintf(stderr, "[drawenter] f%u %u %s: born: its toggle's state 0 reload\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
					obj->getTemplate()->getName().str());
			static_cast<RA3ToggleAbilityUpdate *>(*m)->ra3ReloadAll();
		}
}

//-------------------------------------------------------------------------------------------------
/** Its special power: on to the next state (after the last, the first). */
//-------------------------------------------------------------------------------------------------
/** (7A8350) not to a state whose locomotors cannot be where it is (a Sea-wing over land stays in the air) */
Bool RA3ToggleAbilityUpdate::ra3CanUseAt( const Coord3D *at, Real angle ) const
{
	const RA3ToggleAbilityUpdateModuleData *d = getRA3ToggleAbilityUpdateModuleData();
	const AIUpdateInterface *ai = getObject()->getAI();
	if (ownMachine() && !RA3SpecialAbilityUpdate::ra3CanUseAt( at, angle ))
		return FALSE;
	if (d->m_states.empty() || ai == nullptr)
		return TRUE;
	const RA3ToggleAbilityUpdateModuleData::State &next = d->m_states[(m_state + 1) % (Int)d->m_states.size()];
	const Int set = ownMachine() && next.setByModule ? -1 : next.locomotorSet;
	return set < 0 || RA3AIUpdateInterface::fromAI(ai)->ra3LocomotorSetWorksHere((LocomotorSetType)set);
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::crc( Xfer *xfer )
{
	if (ownMachine())
	{
		RA3SpecialAbilityUpdate::crc( xfer );
		xfer->xferInt( &m_state );
		return;
	}
	UpdateModule::crc( xfer );
	xfer->xferInt( &m_state );
	xfer->xferInt( &m_pending );
	xfer->xferUnsignedInt( &m_pendingFrame );
	// (rules 4, R40D-5) the sequence's step (none with CSE_RA3_TOGGLE_FLOW_OLD=1: as before)
	if (toggleFlowOn())
	{
		xfer->xferInt( &m_flowStage );
		xfer->xferInt( &m_flowNext );
		xfer->xferUnsignedInt( &m_flowEnd );
	}
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the state
	* 2: (R5.13) the state it is unpacking / packing to, and when
	* 3: (rules 4, R40D-5) the sequence's step, the state it switches to once unpacked, when the step is over
	* 4: (rules 4, E153 12-05, BHR-4) when its SwitchLocomotorUpdate looks at the health next
	* 5: (rules 4, E168 12-06, FIRSTMODULE) nothing more: the object's AI module set by its state on load (loadPostProcess)
	* 6: the ability it is, whole */
//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 6;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	if (version >= 6)
		RA3SpecialAbilityUpdate::xfer( xfer );
	else
		UpdateModule::xfer( xfer );
	xfer->xferInt( &m_state );
	if (version >= 2)
	{
		xfer->xferInt( &m_pending );
		xfer->xferUnsignedInt( &m_pendingFrame );
	}
	if (version >= 3)
	{
		xfer->xferInt( &m_flowStage );
		xfer->xferInt( &m_flowNext );
		xfer->xferUnsignedInt( &m_flowEnd );
	}
	if (version >= 4)
	{
		UnsignedInt dummyLocoCheck = 0;
		xfer->xferUnsignedInt( &dummyLocoCheck );
	}
	// (rules 4, E168 12-06, FIRSTMODULE) one saved before 5 had one AI module (its RA3JetAIUpdate): that one stays the object's AI
	if (xfer->getXferMode() == XFER_LOAD)
		m_ra3LoadedOld = version < 5;
}

//-------------------------------------------------------------------------------------------------
void RA3ToggleAbilityUpdate::loadPostProcess()
{
	RA3SpecialAbilityUpdate::loadPostProcess();
	// (R10.10) the loaded state's script event (the drawable was made in the first state)
	const std::vector<RA3ToggleAbilityUpdateModuleData::State> &states = getRA3ToggleAbilityUpdateModuleData()->m_states;
	if (m_state > 0 && m_state < (Int)states.size())
		RA3ObjectScripts::genericEvent(getObject(), states[m_state].luaEvent);
	// CustomSageEngine (rules 4, E168 12-06, FIRSTMODULE) the object's AI module is the one its state names (the other asleep); saved before
	// version 5: the one it had then (not the marked first one, made now beside it)
	Object *obj = getObject();
	AIUpdateInterface *want = m_ra3LoadedOld ? nullptr : ra3StateAI(m_state);
	if (m_ra3LoadedOld && RA3AIUpdateInterface::ra3FirstModuleOn())
		for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
			if (AIUpdateInterface *ai = (*m)->getAIUpdateInterface())
				if (!RA3AIUpdateInterface::fromAI(ai)->ra3IsFirstAIModule())
					want = ai;
	if (want != nullptr && want != obj->getAI())
	{
		AIUpdateInterface *was = obj->getAI();
		RA3AIUpdateInterface::fromAI(want)->ra3BecomeObjectsAI();
		if (was != nullptr)
			RA3AIUpdateInterface::fromAI(was)->ra3SleepForGood();
	}
}
