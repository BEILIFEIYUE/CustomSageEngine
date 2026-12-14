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

// RA3DisguiseUpdate.cpp -- when a Red Alert 3 object disguises itself (RA3DisguiseUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine


#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3DisguiseUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/WeaponSetType.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "Common/ThingSort.h"
#include "Common/MapObject.h"

#include <cstdlib>
#include "GameLogic/RA3Orders.h"	// (S2) commands to units go through here
#include "Common/GlobalData.h"	// OpenCNC (rules 4, E256 12-14, DISGUISE_DISABLE_REVEAL)
#include "GameLogic/AIPathfind.h"	// (E256 12-14) Pathfinder::ra3Rules4Game
#include "Common/LogicSwitch.h"	// (E256 12-14) GGC_LOGIC_ENV

namespace
{
	RA3DisguiseUpdate::TerrainClassQuery s_terrainClassQuery = nullptr;

	/// TerrainDisguise = <TerrainClassType> <object>
	void parseTerrainDisguise(INI *ini, void *, void *store, const void *)
	{
		std::vector<std::pair<Int, AsciiString>> &list = *(std::vector<std::pair<Int, AsciiString>> *)store;
		const Int cls = INI::scanInt(ini->getNextToken());
		const char *name = ini->getNextToken();
		list.push_back(std::make_pair(cls, AsciiString(name)));
	}

	/// (2026-10-28) a tree: a map object that topples (Red Alert 3's CAN_TOPPLE; the import files it as SHRUBBERY)
	class TreeFilter : public PartitionFilter
	{
	public:
		virtual Bool allow(Object *other) override
		{
			return other && !other->isEffectivelyDead() && other->getTemplate() &&
				other->getTemplate()->getEditorSorting() == ES_SHRUBBERY;
		}
#if defined(RTS_DEBUG)
		virtual const char *debugGetName() override { return "RA3DisguiseUpdate::TreeFilter"; }
#endif
	};
}

void RA3DisguiseUpdate::setTerrainClassQuery(TerrainClassQuery q)
{
	s_terrainClassQuery = q;
}

//-------------------------------------------------------------------------------------------------
void RA3DisguiseUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", INI::parseSpecialPowerTemplate, nullptr, offsetof(RA3DisguiseUpdateModuleData, m_specialPowerTemplate) },
		{ "UnpackTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3DisguiseUpdateModuleData, m_unpackTime) },
		{ "PropDisguise", INI::parseAsciiString, nullptr, offsetof(RA3DisguiseUpdateModuleData, m_propDisguise) },
		{ "PropScanRadius", INI::parseReal, nullptr, offsetof(RA3DisguiseUpdateModuleData, m_propScanRadius) },
		{ "TerrainDisguise", parseTerrainDisguise, nullptr, offsetof(RA3DisguiseUpdateModuleData, m_terrainDisguise) },
		{ "AutoDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3DisguiseUpdateModuleData, m_autoDelay) },
		{ "PreventStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3DisguiseUpdateModuleData, m_preventStatus) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3DisguiseUpdate::RA3DisguiseUpdate( Thing *thing, const ModuleData *moduleData )
	: SpecialPowerUpdateModule( thing, moduleData )
{
	// (only one that disguises by itself needs to look around)
	setWakeFrame(getObject(), getRA3DisguiseUpdateModuleData()->m_propDisguise.isEmpty() ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3DisguiseUpdate::~RA3DisguiseUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/** Whether one of PreventStatus is on: Red Alert 3's statuses (RA3WeaponStatuses), the engine's of that name,
	* REALLYDAMAGED (its body) or INVISIBLE_DETECTED (the engine's DETECTED) */
//-------------------------------------------------------------------------------------------------
Bool RA3DisguiseUpdate::prevented() const
{
	const Object *obj = getObject();
	for (const AsciiString &st : getRA3DisguiseUpdateModuleData()->m_preventStatus)
	{
		if (st == "REALLYDAMAGED")
		{
			const BodyModuleInterface *body = obj->getBodyModule();
			if (body && body->getDamageState() >= BODY_REALLYDAMAGED)
				return TRUE;
			continue;
		}
		if (st == "INVISIBLE_DETECTED")
		{
			if (obj->testStatus(OBJECT_STATUS_DETECTED))
				return TRUE;
			continue;
		}
		if (RA3WeaponStatuses::isOn(obj, st.str()))
			return TRUE;
		const Int bit = ObjectStatusMaskType::getSingleBitFromName(st.str());
		if (bit >= 0 && obj->getStatusBits().test((ObjectStatusTypes)bit))
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
RA3DisguiseUpdate *RA3DisguiseUpdate::of( Object *obj )
{
	if ( obj == nullptr )
		return nullptr;
	for ( BehaviorModule **m = obj->getBehaviorModules(); *m; ++m )
		if ( RA3DisguiseUpdate *d = dynamic_cast<RA3DisguiseUpdate *>( *m ) )
			return d;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3DisguiseUpdate::ra3PropUsable() const
{
	if ( getRA3DisguiseUpdateModuleData()->m_propDisguise.isEmpty() || getObject()->getStealth() == nullptr )
		return FALSE;
	return !prevented();
}

//-------------------------------------------------------------------------------------------------
Bool RA3DisguiseUpdate::ra3PropDisguised() const
{
	const StealthUpdate *stealth = getObject()->getStealth();
	return stealth && stealth->isDisguised();
}

//-------------------------------------------------------------------------------------------------
void RA3DisguiseUpdate::ra3Undisguise()
{
	m_stillSince = 0;
	if ( StealthUpdate *stealth = getObject()->getStealth() )
		if ( stealth->isDisguised() )
			stealth->disguiseAsObject( nullptr );
}

//-------------------------------------------------------------------------------------------------
/** (PropDisguise) whether it is moving or attacking: what ends the disguise as a prop */
//-------------------------------------------------------------------------------------------------
Bool RA3DisguiseUpdate::busy() const
{
	const Object *obj = getObject();
	if (obj->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON) || obj->testStatus(OBJECT_STATUS_IS_ATTACKING))
		return TRUE;
	const AIUpdateInterface *ai = obj->getAI();
	return ai && ai->isMoving();
}

//-------------------------------------------------------------------------------------------------
/** (2026-10-28) what it looks like by itself: the nearest tree within PropScanRadius; else the TerrainDisguise for
	* the ground it stands on; else PropDisguise */
//-------------------------------------------------------------------------------------------------
const ThingTemplate *RA3DisguiseUpdate::propToLookLike() const
{
	const RA3DisguiseUpdateModuleData *d = getRA3DisguiseUpdateModuleData();
	const Object *obj = getObject();
	// GGC_RA3_DISGUISE_LOG=1: which it took
	static const bool log = getenv("GGC_RA3_DISGUISE_LOG") && getenv("GGC_RA3_DISGUISE_LOG")[0] == '1';
	if (d->m_propScanRadius > 0.0f && ThePartitionManager)
	{
		TreeFilter trees;
		PartitionFilter *filters[] = { &trees, nullptr };
		Real dist = 0.0f;
		if (Object *tree = ThePartitionManager->getClosestObject(obj, d->m_propScanRadius, FROM_CENTER_2D, filters, &dist))
		{
			if (log)
				fprintf(stderr, "[ra3disguise] %u: the tree %s (id %u) %.1f away\n", obj->getID(), tree->getTemplate()->getName().str(),
				        tree->getID(), dist);
			return tree->getTemplate();
		}
		// the map's trees that are no objects: the engine makes the map's fluff (CLEARED_BY_BUILD, the trees among it)
		// the terrain's props, not objects (GameLogic::startNewGame: forceFluffToProp), so they are looked for among
		// the map's objects (the map file's list, kept while the map is played)
		const Coord3D *at = obj->getPosition();
		const MapObject *best = nullptr;
		Real bestSqr = d->m_propScanRadius * d->m_propScanRadius;
		for (const MapObject *m = MapObject::getFirstMapObject(); m; m = m->getNext())
		{
			const ThingTemplate *t = m->getThingTemplate();
			if (!t || t->getEditorSorting() != ES_SHRUBBERY)
				continue;
			const Real dx = m->getLocation()->x - at->x, dy = m->getLocation()->y - at->y;
			const Real sqr = dx * dx + dy * dy;
			if (sqr <= bestSqr)
			{
				bestSqr = sqr;
				best = m;
			}
		}
		if (best)
		{
			if (log)
				fprintf(stderr, "[ra3disguise] %u: the map's tree %s %.1f away\n", obj->getID(), best->getThingTemplate()->getName().str(),
				        sqrtf(bestSqr));
			return best->getThingTemplate();
		}
	}
	if (s_terrainClassQuery && !d->m_terrainDisguise.empty())
	{
		const Int cls = s_terrainClassQuery(obj->getPosition()->x, obj->getPosition()->y);
		if (log)
			fprintf(stderr, "[ra3disguise] %u: no tree within %.0f; the ground's class %d\n", obj->getID(), d->m_propScanRadius, cls);
		for (const std::pair<Int, AsciiString> &t : d->m_terrainDisguise)
			if (t.first == cls)
				if (const ThingTemplate *prop = TheThingFactory->findTemplate(t.second, FALSE))
					return prop;
	}
	return TheThingFactory->findTemplate(d->m_propDisguise, FALSE);
}

//-------------------------------------------------------------------------------------------------
/** Disguised as a prop (propToLookLike), the neutral player's */
//-------------------------------------------------------------------------------------------------
void RA3DisguiseUpdate::disguiseAsProp()
{
	StealthUpdate *stealth = getObject()->getStealth();
	const ThingTemplate *prop = propToLookLike();
	Player *neutral = ThePlayerList->getNeutralPlayer();
	if (stealth && prop && neutral)
		stealth->disguiseAsTemplate(prop, neutral->getPlayerIndex());
}

//-------------------------------------------------------------------------------------------------
/** Its special power: at an object, disguised as that one once unpacked; without one, as the prop now */
//-------------------------------------------------------------------------------------------------
Bool RA3DisguiseUpdate::initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
	const Coord3D *, const Waypoint *, UnsignedInt )
{
	const RA3DisguiseUpdateModuleData *d = getRA3DisguiseUpdateModuleData();
	Object *obj = getObject();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || obj->isEffectivelyDead() ||
	    !obj->getStealth() || prevented())
		return FALSE;
	if (!targetObj)
	{
		if (d->m_propDisguise.isEmpty())
			return FALSE;
		disguiseAsProp();
		return TRUE;
	}
	if (targetObj == obj || targetObj->isEffectivelyDead())
		return FALSE;
	// (2026-10-30, test6) already disguised (or becoming) as what that one looks like: as it is (the spy's weapon, which
	// uses this power at what it hits, fires on: the disguise would start over each shot)
	{
		StealthUpdate *stealth = obj->getStealth();
		StealthUpdate *theirs = targetObj->getStealth();
		const ThingTemplate *looks = theirs && theirs->getDisguisedTemplate() ? theirs->getDisguisedTemplate() : targetObj->getTemplate();
		const Int player = theirs && theirs->getDisguisedTemplate() ? theirs->getDisguisedPlayerIndex()
		                   : targetObj->getControllingPlayer() ? targetObj->getControllingPlayer()->getPlayerIndex() : -1;
		if (stealth->getDisguisedTemplate() == looks && stealth->getDisguisedPlayerIndex() == player && m_target == INVALID_ID)
			return TRUE;
	}
	m_target = targetObj->getID();
	m_triggerFrame = TheGameLogic->getFrame() + d->m_unpackTime;
	// (it stands while it unpacks)
	if (d->m_unpackTime > 0)
		if (AIUpdateInterface *ai = obj->getAI())
			RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI);
	setWakeFrame(obj, d->m_unpackTime > 0 ? UPDATE_SLEEP(d->m_unpackTime) : UPDATE_SLEEP_NONE);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime RA3DisguiseUpdate::update()
{
	const RA3DisguiseUpdateModuleData *d = getRA3DisguiseUpdateModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	StealthUpdate *stealth = obj->getStealth();
	const UnsignedInt now = TheGameLogic->getFrame();

	// at an object: once unpacked
	if (m_target != INVALID_ID)
	{
		if (now < m_triggerFrame)
			return UPDATE_SLEEP(m_triggerFrame - now);
		const Object *target = TheGameLogic->findObjectByID(m_target);
		m_target = INVALID_ID;
		if (stealth && target && !target->isEffectivelyDead() && !prevented())
			stealth->disguiseAsObject(target);
	}
	if (d->m_propDisguise.isEmpty() || !stealth)
		return UPDATE_SLEEP_FOREVER;
	// (rules 4, round 24 D 24.9 (c)) its state machine's 0 -> 2000 and leaving 2000 do it (ra3DisguiseByMachine)
	if (ra3DisguiseByMachine(obj))
		return UPDATE_SLEEP(3);

	// by itself: after standing still for AutoDelay; moving, attacking or a PreventStatus ends it
	const Bool stop = busy() || prevented();
	if (stop)
	{
		m_stillSince = 0;
		if (stealth->isDisguised())
			stealth->disguiseAsObject(nullptr);
	}
	else if (!stealth->isDisguised())
	{
		if (m_stillSince == 0)
			m_stillSince = now;
		else if (now - m_stillSince >= d->m_autoDelay)
		{
			disguiseAsProp();
			m_stillSince = 0;
		}
	}
	return UPDATE_SLEEP(3);
}

//-------------------------------------------------------------------------------------------------
void RA3DisguiseUpdate::crc( Xfer *xfer )
{
	SpecialPowerUpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the target, when, since when it stands still */
//-------------------------------------------------------------------------------------------------
void RA3DisguiseUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerUpdateModule::xfer( xfer );
	xfer->xferObjectID( &m_target );
	xfer->xferUnsignedInt( &m_triggerFrame );
	xfer->xferUnsignedInt( &m_stillSince );
}

//-------------------------------------------------------------------------------------------------
void RA3DisguiseUpdate::loadPostProcess()
{
	SpecialPowerUpdateModule::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E256 12-14, the fourth cycle's no. 6 DISGUISE_DISABLE_REVEAL; R51-80 = R51E-60, r51_result_E-cont R51-80 2: 753C70 is
	SpecialDisguiseUpdate's "disabled begins" listener (its +0x28 interface C43CCC, slot 1, xref alone), called by 7AE860 through 6DD630
	when a disabled bit goes from 0 to 1; its mask 76B520 = 4DABC0(1, 4, 2, 5), and the owner not INFANTRY (template +0xC0 & 0x400) ->
	the disguise off (753BB0); E2 mask / KindOf + E1) see the header. The Mirage tank, the Sudden transport revealed by an EMP, a
	paralysis, a sniped driver; a disguised infantry (the spy) not. The reveal: ra3Undisguise (StealthUpdate, DISGUISE_REVEAL_INSTANT's
	way when that is on). GGC_RA3_DISGUISE_LOG=1: a line. =1 (or not rules 4): nothing, as before */
//-------------------------------------------------------------------------------------------------
void RA3DisguiseUpdate::ra3NoteDisabled( Object *obj, DisabledType type )
{
	const char *v = GGC_LOGIC_ENV( "GGC_RA3_DISGUISE_DISABLE_REVEAL_OLD" );
	if ( obj == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() || ( v != nullptr && v[0] == '1' ) )
		return;
	const Bool typeReveals = type == DISABLED_PARALYZED || type == DISABLED_EMP || type == DISABLED_UNMANNED ||
		( type == DISABLED_SUBDUED && Object::ra3FreezeTypeOn() );
	if ( !typeReveals || obj->isKindOf( KINDOF_INFANTRY ) )
		return;
	RA3DisguiseUpdate *m = of( obj );
	if ( m == nullptr )
		return;
	const StealthUpdate *stealth = obj->getStealth();
	const Bool was = stealth != nullptr && stealth->isDisguised();
	m->ra3Undisguise();
	static const bool log = getenv("GGC_RA3_DISGUISE_LOG") && getenv("GGC_RA3_DISGUISE_LOG")[0] == '1';
	if ( log && was )
		fprintf( stderr, "[ra3disguise] f%u %s %u: revealed by its disabling (type %d, 753C70)\n", (unsigned)TheGameLogic->getFrame(),
			obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (int)type );
}
