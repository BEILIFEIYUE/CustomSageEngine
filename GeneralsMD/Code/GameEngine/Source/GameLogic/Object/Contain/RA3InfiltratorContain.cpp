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

#include "PreRTS.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/Module/RA3InfiltratorContain.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/ScoreKeeper.h"
#include "Common/GameAudio.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/ThingFactory.h"
#include "Common/Xfer.h"
#include "GameClient/RA3Eva.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3LifetimeUpdate.h"
#include "GameLogic/Module/RA3UnitVisionBehavior.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace
{
const char *const InfiltrateEffectNames[] = {"RADAR_FREEZE", "DISABLE", "STEAL_MONEY", "VISION", "ENERGY", "RESET",
                                             "VISION_UNITS", "PARALYZE", "KILL", nullptr};

void parseInfFilter(INI *ini, void *, void *store, const void *)
{
	static_cast<WeaponObjectFilter *>(store)->parse(ini);
}

void parseInfEva(INI *ini, void *instance, void *, const void *)
{
	RA3InfiltratorContainModuleData *d = static_cast<RA3InfiltratorContainModuleData *>(instance);
	const char *a = ini->getNextTokenOrNull();
	const char *b = a ? ini->getNextTokenOrNull() : nullptr;
	d->m_evaInfiltrating = a && strcmp(a, "-") != 0 ? a : "";
	d->m_evaInfiltrated = b && strcmp(b, "-") != 0 ? b : "";
}

void parseInfDuration(INI *ini, void *instance, void *, const void *userData)
{
	RA3InfiltratorContainModuleData *d = static_cast<RA3InfiltratorContainModuleData *>(instance);
	const Int ms = INI::scanInt(ini->getNextToken());
	const UnsignedInt frames = ms > 0 ? (UnsignedInt)ceilf(ms * LOGICFRAMES_PER_SECOND / 1000.0f) : 0;
	if (userData)
		d->m_unitDuration = frames;
	else
	{
		d->m_duration = frames;
		d->m_forever = ms < 0;
	}
}

Bool ra3InfContainerParalyzed(const Object *us)
{
	if (us == nullptr)
		return FALSE;
	return RA3ObjectExtension::isUserParalyzed(us) || RA3WeaponStatuses::isOn(us, "USER_PARALYZED");
}
} // namespace

//-------------------------------------------------------------------------------------------------
RA3InfiltratorContainModuleData::RA3InfiltratorContainModuleData()
{
	m_containMax = 1;
	const char *pipsOld = CSE_LOGIC_ENV("CSE_RA3_CONTAIN_PIPS_REPAIR_ANCHOR_OLD");
	if (!(pipsOld && pipsOld[0] == '1'))
		m_showPips = FALSE;
}

void RA3InfiltratorContainModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3OpenContainModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "InfiltratorFilter", parseInfFilter, nullptr, offsetof(RA3InfiltratorContainModuleData, m_infiltratorFilter) },
		{ "InfiltrateBlocked", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3InfiltratorContainModuleData, m_infiltrateBlocked) },
		{ "InfiltrateFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3InfiltratorContainModuleData, m_infiltrateFX) },
		{ "InfiltrateEva", parseInfEva, nullptr, 0 },
		{ "Infiltrate", INI::parseIndexList, InfiltrateEffectNames, offsetof(RA3InfiltratorContainModuleData, m_effect) },
		{ "InfiltrateDuration", parseInfDuration, nullptr, 0 },
		{ "InfiltrateUnitDuration", parseInfDuration, (const void *)1, 0 },
		{ "InfiltrateAmount", INI::parseReal, nullptr, offsetof(RA3InfiltratorContainModuleData, m_amount) },
		{ "InfiltrateUnits", parseInfFilter, nullptr, offsetof(RA3InfiltratorContainModuleData, m_units) },
		{ "InfiltrateStructures", parseInfFilter, nullptr, offsetof(RA3InfiltratorContainModuleData, m_structures) },
		{ "InfiltrateObject", INI::parseAsciiString, nullptr, offsetof(RA3InfiltratorContainModuleData, m_leaves) },
		{ "InfiltrateDeathVoice", INI::parseAsciiString, nullptr, offsetof(RA3InfiltratorContainModuleData, m_deathVoice) },
		{ "InfiltrateStatus", INI::parseAsciiStringVector, nullptr, offsetof(RA3InfiltratorContainModuleData, m_infiltrateStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3InfiltratorContain::RA3InfiltratorContain( Thing *thing, const ModuleData *moduleData )
	: RA3OpenContain( thing, moduleData ), m_blockedUntil(0), m_nextScan(0)
{
}

RA3InfiltratorContain::~RA3InfiltratorContain() {}

Bool RA3InfiltratorContain::ra3InfiltrateContainExactOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_INFILTRATE_CONTAIN_EXACT_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool RA3InfiltratorContain::isInfiltrator( const Object *obj ) const
{
	const RA3InfiltratorContainModuleData *d = getRA3InfiltratorContainModuleData();
	return obj && d->m_infiltratorFilter.isSet() && d->m_infiltratorFilter.matches(obj, getObject()) &&
	       obj->getControllingPlayer() != getObject()->getControllingPlayer() && obj->getRelationship(getObject()) == ENEMIES;
}

Int RA3InfiltratorContain::getInfiltratorEffectFor( const Object *obj ) const
{
	if (!isInfiltrator(obj))
		return -1;
	const Object *us = getObject();
	if (!us || us->isEffectivelyDead() || us->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || us->testStatus(OBJECT_STATUS_SOLD))
		return -1;
	if (ra3InfiltrateContainExactOn() && ra3InfContainerParalyzed(us))
		return -1;
	return getRA3InfiltratorContainModuleData()->m_effect;
}

//-------------------------------------------------------------------------------------------------
/** CSE_RA3_SPY_OLD=1: as before (RA3InfiltratorContainOld.inl) */
Bool RA3InfiltratorContain::atOnceOn()
{
	return RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_SPY_OLD") );
}

/// INFILTRATED (11) is our HACKED
DisabledType RA3InfiltratorContain::stoppedBy()
{
	return atOnceOn() ? DISABLED_HACKED : DISABLED_PARALYZED;
}

//-------------------------------------------------------------------------------------------------
/** (6E87D0, E1) BlockedDuration after the last one was in; not USER_PARALYZED; none of InfiltratedStatusFilter (all data: gone, being built, sold,
	* packing); whom CanEnterFilter takes; not under the iron curtain. (It opens when the building is complete, 6D6850. Whether he gets there,
	* 6AFFC0: whoever orders him asks) */
Bool RA3InfiltratorContain::isValidContainerFor( const Object *obj, Bool checkCapacity ) const
{
	if (!atOnceOn())
		return isValidContainerForOld(obj, checkCapacity);
	const Object *us = getObject();
	const WeaponObjectFilter &filter = getRA3InfiltratorContainModuleData()->m_infiltratorFilter;
	return obj != nullptr && m_blockedUntil <= TheGameLogic->getFrame() && !isParalyzed(us) && !us->isDestroyed() &&
		!us->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !us->testStatus(OBJECT_STATUS_SOLD) && !RA3WeaponStatuses::isOn(us, "UNPACKING") &&
		filter.isSet() && filter.matches(obj, us) && !RA3WeaponStatuses::isOn(us, "UNDER_IRON_CURTAIN");
}

//-------------------------------------------------------------------------------------------------
/** (750580, E1) whom his order sends in here, when he may; each module taking him adds +1 to 8399D0 */
void RA3InfiltratorContain::onCollide( Object *other, const Coord3D *loc, const Coord3D *normal )
{
	if (!atOnceOn())
	{
		RA3OpenContain::onCollide(other, loc, normal);
		return;
	}
	AIUpdateInterface *ai = other != nullptr ? other->getAIUpdateInterface() : nullptr;
	if (ai == nullptr || ai->getEnterTarget() != getObject() || !isValidContainerFor(other, TRUE) || other->getContainedBy() == getObject())
		return;
	Player *spyOwner = other->getControllingPlayer();
	if (!RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_SPY_EACH_MODULE_OLD") ))
	{
		addToContain(other);
		if (ScoreKeeper::ra3PostGameStatsOn() && spyOwner != nullptr)
			spyOwner->getScoreKeeper()->addEnemyStructureInfiltrated(1);
		return;
	}
	// (each module is told of the touch by itself there; ours has no order of his left once the first has destroyed him)
	std::vector<RA3InfiltratorContain *> takers;
	for (BehaviorModule **module = getObject()->getBehaviorModules(); *module != nullptr; ++module)
		if (RA3InfiltratorContain *way = dynamic_cast<RA3InfiltratorContain *>(*module))
			if (way == this || way->isValidContainerFor(other, TRUE))
				takers.push_back(way);
	for (RA3InfiltratorContain *way : takers)
	{
		way->addToContain(other);
		if (ScoreKeeper::ra3PostGameStatsOn() && spyOwner != nullptr)
			spyOwner->getScoreKeeper()->addEnemyStructureInfiltrated(1);
	}
}

//-------------------------------------------------------------------------------------------------
/** (7C5E20, E1) at once, he never is inside: ObjectStatusToSet on him; the effect; the player whose spy it is hears of it, else the one whose
	* building it is; the FX; he is gone, but for KILL, which throws him out; nobody else for BlockedDuration. A second module of the building does
	* its own with him too */
void RA3InfiltratorContain::addToContain( Object *spy )
{
	if (!atOnceOn())
	{
		RA3OpenContain::addToContain(spy);
		return;
	}
	if (spy == nullptr)
		return;
	Object *us = getObject();
	const RA3InfiltratorContainModuleData *d = getRA3InfiltratorContainModuleData();
	const Player *local = rts::getObservedOrLocalPlayer();
	const Bool his = spy->getControllingPlayer() == local, ours = us->getControllingPlayer() == local;
	for (const AsciiString &status : d->m_infiltrateStatus)
		RA3WeaponStatuses::set(spy, status.str(), TRUE);
	take(spy);
	if (his)
		RA3Eva::get()->playRA3(d->m_evaInfiltrating);
	else if (ours)
		RA3Eva::get()->playRA3(d->m_evaInfiltrated);
	SageFXList::doFXObj(d->m_infiltrateFX, us, spy);
	if (d->m_effect != RA3InfiltratorContainModuleData::KILL)
	{
		// (86AEA0's two listeners, E1: B18B60, his radar shows the place; 539730, StructureInfiltrated, the same announcement as above)
		if (ours)
			TheRadar->createEvent(us->getPosition(), RADAR_EVENT_INFILTRATION);
		TheGameLogic->destroyObject(spy);
	}
	m_blockedUntil = TheGameLogic->getFrame() + d->m_infiltrateBlocked;
}

namespace
{
/// its look while that lasts; 0: for good
void shows( const Object *building, const char *condition, UnsignedInt frames )
{
	RA3Scripts::setBuildingState(building, condition, std::max(frames, 1u));
}
}

//-------------------------------------------------------------------------------------------------
/** (7C5E20's nine) */
void RA3InfiltratorContain::take( Object *spy )
{
	Object *us = getObject();
	const RA3InfiltratorContainModuleData *d = getRA3InfiltratorContainModuleData();
	Player *victim = us->getControllingPlayer(), *thief = spy->getControllingPlayer();
	const UnsignedInt now = TheGameLogic->getFrame();
	switch (d->m_effect)
	{
		case RA3InfiltratorContainModuleData::RADAR_FREEZE:		// (750600; 7C5E20 case 0 -> 8399D0(-1), E1) no radar for Duration
			if (ScoreKeeper::ra3PostGameStatsOn() && thief != nullptr)
				thief->getScoreKeeper()->addEnemyStructureInfiltrated(-1);
			RA3Player::of(victim)->takeRadarJam(now + d->m_duration);
			shows(us, "INFILTRATED_RADAR_FREEZE", d->m_duration);
			break;
		case RA3InfiltratorContainModuleData::DISABLE:			// (7B4340) Duration more than it is stopped for already
			shows(us, "INFILTRATED_DISABLE", d->m_duration);
			us->setDisabledUntil(stoppedBy(), std::max(now, us->getDisabledUntil(stoppedBy())) + d->m_duration);
			break;
		case RA3InfiltratorContainModuleData::STEAL_MONEY:		// (750780) he gets Amount, whatever the other has; the other loses what he has of it
		{
			const UnsignedInt amount = (UnsignedInt)d->m_amount;
			RA3Player::gain(thief, amount);
			const UnsignedInt lost = std::min(amount, victim->getMoney()->countMoney());
			RA3Player::pay(victim, lost);
			if (RA3AIPlayer::yardPaysByAccount())
				RA3AIPlayer::notePayment(victim, nullptr, FALSE, lost);
			shows(us, "INFILTRATED_STEAL_MONEY", LOGICFRAMES_PER_SECOND);
			break;
		}
		case RA3InfiltratorContainModuleData::VISION:
			watchBuilding(thief);
			break;
		case RA3InfiltratorContainModuleData::ENERGY:
			cutEnergy(victim);
			break;
		case RA3InfiltratorContainModuleData::RESET:			// (750D40, 6EC7A0) its powers that are IS_PLAYER_POWER, from nothing
		{
			static const Int s_super = RA3GameObjectTemplate::kindOfBit("SUPER_WEAPON");
			if (!RA3GameObjectTemplate::of(us->getTemplate()).hasKindOfBit(s_super))
				break;
			for (BehaviorModule **module = us->getBehaviorModules(); *module != nullptr; ++module)
				if (RA3SpecialPowerModule *power = RA3SpecialPowerModule::fromBehavior(*module))
					if (power->getSpecialPowerTemplate() != nullptr && power->getSpecialPowerTemplate()->ra3IsPlayerPower())
						power->startPowerRecharge();
			shows(us, "INFILTRATED_RESET", LOGICFRAMES_PER_SECOND);
			break;
		}
		case RA3InfiltratorContainModuleData::VISION_UNITS:
			watchUnits(thief, victim);
			stopAll(spy, d->m_structures);
			break;
		case RA3InfiltratorContainModuleData::PARALYZE:
			stopAll(spy, d->m_units);
			break;
		case RA3InfiltratorContainModuleData::KILL:
			killSpy(spy);
			break;
	}
}

//-------------------------------------------------------------------------------------------------
/** ObjectRef's object of that player's, where the building is and turned as it is; it lives that long (forever: for good) */
Object *RA3InfiltratorContain::leave( Player *owner, UnsignedInt frames, Bool forever ) const
{
	const Object *us = getObject();
	const ThingTemplate *what = TheThingFactory->findTemplate(getRA3InfiltratorContainModuleData()->m_leaves);
	Object *left = what != nullptr ? TheThingFactory->newObject(what, RA3Player::givenTeam(owner)) : nullptr;		// (75091A, 750B48, 7B485B)
	static const Bool s_log = getenv("CSE_RA3_SPY_LOG") != nullptr;
	if (s_log)
		fprintf(stderr, "[ra3spy] f=%u %s %u: %s %s (id %u) for player %d, %d frames, lifetime %s\n", TheGameLogic->getFrame(),
			us->getTemplate()->getName().str(), (unsigned)us->getID(), getRA3InfiltratorContainModuleData()->m_leaves.str(),
			what == nullptr ? "NOT KNOWN" : left == nullptr ? "NOT MADE" : "made", left != nullptr ? (unsigned)left->getID() : 0u,
			(int)owner->getPlayerIndex(), forever ? -1 : (int)frames, RA3LifetimeUpdate::of(left) != nullptr ? "yes" : "none");
	if (left == nullptr)
		return nullptr;
	left->setOrientation(us->getOrientation());
	left->setPosition(us->getPosition());
	if (RA3LifetimeUpdate *lifetime = RA3LifetimeUpdate::of(left))
	{
		const UnsignedInt lives = forever ? 0x3FFFFFFF : frames;
		lifetime->setLifetimeRange(lives, lives);
	}
	return left;
}

//-------------------------------------------------------------------------------------------------
/** (7508C0, E1) an observer of the spy's player sees as far as the building does, and stays on it */
void RA3InfiltratorContain::watchBuilding( Player *thief )
{
	Object *us = getObject();
	const RA3InfiltratorContainModuleData *d = getRA3InfiltratorContainModuleData();
	Object *observer = leave(thief, d->m_duration, d->m_forever);
	if (observer == nullptr)
		return;
	observer->setVisionRange(us->getVisionRange());
	observer->setShroudClearingRange(us->getShroudClearingRange());
	RA3Scripts::setBuildingState(us, "INFILTRATED_VISION", d->m_forever ? 0 : std::max(d->m_duration, 1u));
	if (RA3AttachUpdate *on = RA3AttachUpdate::of(observer))
		on->attachTo(us);
}

//-------------------------------------------------------------------------------------------------
/** (7B4770, E1) no energy for Amount seconds for each unit the building makes (whole seconds): an EnergyDisabler of his own; the building is
	* UNDERPOWERED as long; those StructureFilter takes show it, those he builds meanwhile too (7B4A30) */
void RA3InfiltratorContain::cutEnergy( Player *victim )
{
	Object *us = getObject();
	const RA3InfiltratorContainModuleData *d = getRA3InfiltratorContainModuleData();
	const Int seconds = (Int)(RA3GameObjectTemplate::of(us->getTemplate()).getEnergyProduction() * d->m_amount);
	const UnsignedInt frames = std::max(seconds, 0) * LOGICFRAMES_PER_SECOND;
	if (leave(victim, frames, FALSE) != nullptr)
	{
		shows(us, "INFILTRATED_ENERGY", frames);
		us->setDisabledUntil(DISABLED_UNDERPOWERED, TheGameLogic->getFrame() + frames);
	}
	for (Object *one = TheGameLogic->getFirstObject(); one != nullptr; one = one->getNextObject())
		if (one->getControllingPlayer() == victim && d->m_structures.isSet() && d->m_structures.matches(one, nullptr))
			shows(one, "INFILTRATED_ENERGY", frames);
	RA3Player::of(victim)->addLastingDark(us, &d->m_structures, TheGameLogic->getFrame() + frames);
}

//-------------------------------------------------------------------------------------------------
/** (750AE0, E1) for UnitDuration an observer sees what those of his units see that UnitFilter takes */
void RA3InfiltratorContain::watchUnits( Player *thief, const Player *victim )
{
	const Object *us = getObject();
	const UnsignedInt frames = getRA3InfiltratorContainModuleData()->m_unitDuration;
	Object *observer = leave(thief, frames, FALSE);
	if (observer == nullptr)
		return;
	for (BehaviorModule **module = observer->getBehaviorModules(); *module != nullptr; ++module)
		if (RA3UnitVisionBehavior *vision = dynamic_cast<RA3UnitVisionBehavior *>(*module))
			vision->watch(victim->getPlayerIndex(), us->getTemplate());
	shows(us, "INFILTRATED_VISION_UNITS", frames);
}

//-------------------------------------------------------------------------------------------------
/** (7B4480, E1) all of the building's player's the filter takes are stopped for Duration, and those he gets meanwhile (850D40, 84A020); what flies
	* falls: killed */
void RA3InfiltratorContain::stopAll( const Object *spy, const WeaponObjectFilter &filter )
{
	const Object *us = getObject();
	const RA3InfiltratorContainModuleData *d = getRA3InfiltratorContainModuleData();
	Player *victim = us->getControllingPlayer();
	const UnsignedInt until = TheGameLogic->getFrame() + d->m_duration;
	shows(us, "INFILTRATED_DISABLE", d->m_duration);
	if (!filter.isSet())
		return;
	std::vector<Object *> all;
	for (Object *one = TheGameLogic->getFirstObject(); one != nullptr; one = one->getNextObject())
		if (one->getControllingPlayer() == victim && filter.matches(one, nullptr))
			all.push_back(one);
	for (Object *one : all)
	{
		one->setDisabledUntil(stoppedBy(), until);
		shows(one, "INFILTRATED_DISABLE", d->m_duration);
		if (one->isKindOf(KINDOF_AIRCRAFT))
			killBy(one, spy);
	}
	RA3Player::of(victim)->addLastingParalysis(us, &filter, until);
}

/// (79EA50, E1) UNRESISTABLE, NORMAL, all its health
void RA3InfiltratorContain::killBy( Object *who, const Object *killer )
{
	DamageInfo kill;
	kill.in.m_damageType = DAMAGE_UNRESISTABLE;
	kill.in.m_deathType = DEATH_NORMAL;
	kill.in.m_sourceID = killer->getID();
	kill.in.m_amount = who->getBodyModule()->getMaxHealth();
	kill.in.m_kill = TRUE;
	who->attemptDamage(&kill);
}

//-------------------------------------------------------------------------------------------------
/** (7A54D0, E1) his NameOfVoiceToUseForInfiltrationDeath; dead by the building, from its middle thrown any way and up, by Amount. Two random numbers */
void RA3InfiltratorContain::killSpy( Object *spy )
{
	const Object *us = getObject();
	const AudioEventRTS *voice = spy->getTemplate()->getPerUnitSound(getRA3InfiltratorContainModuleData()->m_deathVoice);
	if (voice != nullptr && !voice->getEventName().isEmpty())
	{
		AudioEventRTS says = *voice;
		says.setObjectID(spy->getID());
		TheAudio->addAudioEvent(&says);
	}
	killBy(spy, us);
	RA3PhysicsBehavior *physics = RA3PhysicsBehavior::of(spy);
	if (physics == nullptr)
		return;
	Coord3D way;
	way.x = GameLogicRandomValueReal(-1.0f, 1.0f);
	way.y = GameLogicRandomValueReal(-1.0f, 1.0f);
	way.z = 1.0f;
	way.scale(getRA3InfiltratorContainModuleData()->m_amount / sqrtf(way.x * way.x + way.y * way.y + 1.0f));
	placeAt(spy, *us->getPosition());
	physics->ra3LaunchWithVelocity(way, nullptr, nullptr, FALSE);
}

//-------------------------------------------------------------------------------------------------
/// (none is in it with the new; an older file's are)
UpdateSleepTime RA3InfiltratorContain::update()
{
	RA3OpenContain::update();
	updateOld();
	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
/** (750E00, E1) whoever takes it has none of it */
void RA3InfiltratorContain::onCapture( Player *oldOwner, Player *newOwner )
{
	Object *us = getObject();
	if (!atOnceOn())
		RA3OpenContain::onCapture( oldOwner, newOwner );
	else if (us->isDisabledByType( stoppedBy() ))
		us->clearDisabled( stoppedBy() );
	RA3Scripts::clearBuildingStates( us );
}

//-------------------------------------------------------------------------------------------------
// what an older file has
void RA3InfiltratorContain::onDelete()
{
	while (!m_lasting.empty())
		endInfiltration(m_lasting.size() - 1);
	RA3OpenContain::onDelete();
}

void RA3InfiltratorContain::crc( Xfer *xfer ) { RA3OpenContain::crc( xfer ); }

void RA3InfiltratorContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3OpenContain::xfer( xfer );
	xfer->xferUnsignedInt( &m_blockedUntil );
	xfer->xferUnsignedInt( &m_nextScan );
	UnsignedShort n = (UnsignedShort)m_lasting.size();
	xfer->xferUnsignedShort( &n );
	if (xfer->getXferMode() == XFER_LOAD)
		m_lasting.resize(n);
	for (Lasting &l : m_lasting)
	{
		xfer->xferInt( &l.spy );
		xfer->xferInt( &l.victim );
		xfer->xferUnsignedInt( &l.end );
		xfer->xferUnsignedInt( &l.unitEnd );
		UnsignedShort c = (UnsignedShort)l.spied.size();
		xfer->xferUnsignedShort( &c );
		if (xfer->getXferMode() == XFER_LOAD)
			l.spied.resize(c);
		for (ObjectID &id : l.spied)
			xfer->xferObjectID( &id );
	}
}

void RA3InfiltratorContain::loadPostProcess() { RA3OpenContain::loadPostProcess(); }

#include "RA3InfiltratorContainOld.inl"
