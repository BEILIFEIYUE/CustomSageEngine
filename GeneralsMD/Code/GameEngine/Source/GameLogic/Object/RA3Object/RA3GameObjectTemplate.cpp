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

// FILE: RA3GameObjectTemplate.cpp /////////////////////////////////////////////////////////////////
// Desc:   what a SAGE 2 game object's template has beyond Zero Hour's ThingTemplate
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/SageEnums.h"
#include "Common/ThingFactory.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3NameIndex.h"
#include "GameLogic/GameLogic.h"

RA3GameObjectStore *TheRA3GameObjectStore = nullptr;

/// CustomSageEngine (Red Alert 3, rules 4 M3): RA3GameObjectTemplate::RA3KindOfExtra's names (Red Alert 3's KindOf names)
static const char *const TheRA3KindOfExtraNames[] = { "MOVE_FOR_NOONE", "PATH_THROUGH_INFANTRY", "HORDE",
	"PATH_THROUGH_EACH_OTHER", "OPTIMIZED_PROP", "OPTIMIZED_SOUND",
	"COMMANDO", "CAN_PLACE_CHARGE", "SNIPER",	// (bridges, commit 4) 7D1030's three
	"CRUSHABLE_OBSTACLE", "CRUSHABLE_BUILDING",	// (round 24 C 24.6.2) 7A34E0's two
	"SIMPLE_OBJECT_PROP",	// (round 25 C c1) 7A3AD0's
	"WALL_PIECE", "CLASSIFY_ENTIRE_FOOTPRINT", "SCALEABLE_WALL", "CAN_BUILD_ON_WATER", "CAN_BUILD_ON_DEEP_WATER",
	"DO_NOT_CLASSIFY",	// (push E, round 26 A 26.1.1 / 26.1.2) 6A8EB0's six
	"WALL_HUB",	// (r28 B 8.10) 713950 item 4's other wall kind
	"DEBRIS",	// (P-D R32-30) 7D1030's: a bridge breaking under a debris kills it
	"CAN_CAPTURE",	// (S-C1) 7F6DB0's: an engineer waits before it takes an enemy building
	"EXPANSION_UNIT",	// (the exit package, R37-26') 7B6A00's gate: the exit path only while the AI is idle
	"ORE_NODE",	// (the miner package 2, M2) 696E40's: a miner leaving its factory passes its structure cells
	"LIMITED_PRODUCTION_AIRCRAFT",	// (the pad package, R38-11 (3)) 6F48F0 / 723F50's: the player's aircraft against its airfields' spots
	"PATH_THROUGH_ENEMY_VEHICLES",
	"HARVESTABLE", "TIBERIUM_FIELD",	// Command & Conquer 3's 686B90: no obstacles where a harvester looks for a place
	"AIRCRAFT_TRANSPORT_ONLY_GARRISONABLE_WHILE_PARKED", "CAN_SHOOT_OVER_WALLS", "LINE_OF_SIGHT_IGNORES_BUILDINGS", "WALL_SEGMENT",	// (E266 12-16, GARRISON_PARKED; R52TA-9) 71F570's: no one in while not parked
	nullptr };

/// an INI line's value to a member of the object's RA3GameObjectTemplate (the table's instance is the ThingTemplate)
#define RA3_ROW(name, member, parse) \
	{ name, [](INI *ini, void *instance, void *, const void *userData) \
		{ parse(ini, instance, &RA3GameObjectTemplate::make((ThingTemplate *)instance).member, userData); }, nullptr, 0 }

const FieldParse RA3GameObjectTemplate::s_fieldParseTable[] =
{
	RA3_ROW("RA3QueueType", m_queueType, INI::parseAsciiString),
	RA3_ROW("RA3ButtonImage", m_buttonImage, INI::parseAsciiString),
	RA3_ROW("RA3Portrait", m_portrait, INI::parseAsciiString),
	RA3_ROW("RA3HealthBoxHeight", m_healthBoxHeight, INI::parseReal),
	RA3_ROW("RA3HealthBoxOffset", m_healthBoxOffset, INI::parseReal),
	RA3_ROW("RA3SubGroupPriority", m_subGroupPriority, INI::parseInt),
	RA3_ROW("RA3PathPriority", m_pathPriority, INI::parseInt),
	RA3_ROW("RA3MaxSimultaneousOfType", m_maxSimultaneousOfType, INI::parseUnsignedInt),
	RA3_ROW("RA3RefundValue", m_resourceInfo.m_refundValue, INI::parseUnsignedInt),
	RA3_ROW("RA3ShroudClearingHeight", m_visionInfo.m_shroudClearingHeight, INI::parseReal),
	RA3_ROW("RA3VisionScanMultiplier", m_visionInfo.m_scanMultiplier, INI::parseReal),
	RA3_ROW("RA3UnitCategory", m_unitCategory, INI::parseInt),
	RA3_ROW("RA3WeaponCategory", m_weaponCategory, INI::parseInt),
	RA3_ROW("RA3JustBuiltTime", m_justBuiltTime, INI::parseReal),
	RA3_ROW("KWCaptureTime", m_captureTime, INI::parseReal),
	RA3_ROW("RA3HasObjectStatuses", m_hasObjectStatuses, INI::parseBool),
	RA3_ROW("RA3WeaponStatusSlots", m_weaponStatusSlots, INI::parseAsciiStringVector),
	RA3_ROW("RA3InitialStatuses", m_initialStatuses, INI::parseAsciiStringVector),
	RA3_ROW("RA3Rules4Statuses", m_rules4Statuses, INI::parseAsciiStringVector),
	RA3_ROW("RA3UnitIntroVideo", m_unitIntroVideo, INI::parseAsciiString),
	RA3_ROW("RA3UnitIntroAudio", m_unitIntroAudio, INI::parseAsciiString),
	RA3_ROW("RA3ReinvisibilityDelay", m_reinvisibilityDelay, INI::parseReal),
	RA3_ROW("RA3CrushKillDelay", m_crusherInfo.m_killDelayMs, INI::parseInt),
	RA3_ROW("RA3CrushDirectionCheck", m_crusherInfo.m_useDirectionCheck, INI::parseBool),
	RA3_ROW("RA3VehicleStyleCrush", m_crusherInfo.m_vehicleStyleCrush, INI::parseBool),
	RA3_ROW("RA3AllowAllyCrush", m_crusherInfo.m_allowAllyCrush, INI::parseBool),
	RA3_ROW("RA3CrushAllies", m_crusherInfo.m_crushAllies, INI::parseBool),
	RA3_ROW("RA3CrushWeapon", m_crusherInfo.m_crushWeapon, INI::parseWeaponTemplate),
	RA3_ROW("RA3CrushWhileStationary", m_crusherInfo.m_crushWhileStationary, INI::parseBool),
	RA3_ROW("RA3CannotCrushTarget", m_crusherInfo.m_cannotCrushTarget, INI::parseBool),
	RA3_ROW("RA3CrushAircraftWhileStationary", m_crusherInfo.m_crushAircraftWhileStationary, INI::parseBool),
	RA3_ROW("RA3ShouldSquishOnCollide", m_crusherInfo.m_shouldSquishOnCollide, INI::parseBool),
	RA3_ROW("RA3DecelerateForAllCollides", m_crusherInfo.m_decelerateForAllCollides, INI::parseBool),
	RA3_ROW("RA3MinCrushVelocity", m_crusherInfo.m_minCrushVelocity, INI::parseReal),
	{ "RA3ExtraCrushLevels", [](INI *ini, void *instance, void *, const void *)
		{ make((ThingTemplate *)instance).m_crusherInfo.parseExtraLevels(ini); }, nullptr, 0 },
	{ "RA3ExtraCrushDelay", [](INI *ini, void *instance, void *, const void *)
		{ make((ThingTemplate *)instance).m_crusherInfo.parseExtraKillDelay(ini); }, nullptr, 0 },
	{ "RA3GeometryShape", [](INI *ini, void *instance, void *, const void *)
		{ RA3GeometryInfo::parseShape(ini, ((ThingTemplate *)instance)->friend_getGeometryInfo()); }, nullptr, 0 },
	{ "RA3PlacementType", [](INI *ini, void *instance, void *, const void *userData)
		{ INI::parseAsciiString(ini, instance, &make((ThingTemplate *)instance).makeProjectedBuildability().m_placementType, userData); }, nullptr, 0 },
	{ "RA3PlacementQueue", [](INI *ini, void *instance, void *, const void *userData)
		{ INI::parseAsciiString(ini, instance, &make((ThingTemplate *)instance).makeProjectedBuildability().m_queueType, userData); }, nullptr, 0 },
	{ "RA3BuildOn", [](INI *ini, void *instance, void *, const void *)
		{ make((ThingTemplate *)instance).makeProjectedBuildability().parseBuildOn(ini); }, nullptr, 0 },
	{ "RA3BuildArea", [](INI *ini, void *instance, void *, const void *)
		{ make((ThingTemplate *)instance).makeProjectedBuildability().parseArea(ini); }, nullptr, 0 },
	{ "RA3PlacementShape", [](INI *ini, void *instance, void *, const void *)
		{ make((ThingTemplate *)instance).m_geometryInfo.parsePlacementShape(ini); }, nullptr, 0 },
	{ "RA3ContactPoint", parseContactPoint, nullptr, 0 },
	{ "RA3Eva", parseEva, nullptr, 0 },
	{ "RA3KindOf", parseKindOf, nullptr, 0 },
	{ "RA3EquivalentTo", parseEquivalentTo, nullptr, 0 },
	{ "RA3WeaponSlot", parseWeaponSlot, nullptr, 0 },
	{ "RA3WeaponSlotEntry", parseWeaponSlotEntry, nullptr, 0 },
	{ "RA3LocomotorSet", RA3AIUpdateModuleData::parseRA3LocomotorSet, nullptr, 0 },
	{ nullptr, nullptr, nullptr, 0 }
};

/// an object's INI lines are ThingTemplate's and these (its own table is asked first)
static const Bool s_fieldParseAdded = (ThingTemplate::setExtensionFieldParse(RA3GameObjectTemplate::getFieldParse()), TRUE);

//-------------------------------------------------------------------------------------------------
/*static*/ const RA3GameObjectTemplate &RA3GameObjectTemplate::of(const ThingTemplate *tt)
{
	if (has(tt))
		return *static_cast<const RA3GameObjectTemplate *>(tt->getExtension());
	static const RA3GameObjectTemplate none;
	return none;
}

//-------------------------------------------------------------------------------------------------
/*static*/ RA3GameObjectTemplate &RA3GameObjectTemplate::make(ThingTemplate *tt)
{
	if (tt->getExtension() == nullptr)
	{
		tt->setExtension(NEW RA3GameObjectTemplate);
		tt->getExtension()->takeBaseData(tt->getBaseData());
	}
	return *static_cast<RA3GameObjectTemplate *>(tt->getExtension());
}

//-------------------------------------------------------------------------------------------------
void RA3GameObjectTemplate::takeBaseData(const ThingTemplateBaseData &base)
{
	m_resourceInfo.m_buildCost = base.buildCost;
	m_resourceInfo.m_buildTime = base.buildTime;
	m_energyProduction = base.energyProduction;
	m_energyBonus = base.energyBonus;
	m_visionInfo.m_visionRange = base.visionRange;
	m_visionInfo.m_shroudClearingRange = base.shroudClearingRange;
	m_crusherInfo.m_crusherLevel = base.crusherLevel;
	m_crusherInfo.m_crushableLevel = base.crushableLevel;
	m_transportSlotCount = base.transportSlotCount;
	m_isTrainable = base.isTrainable;
}

//-------------------------------------------------------------------------------------------------
void RA3GameObjectTemplate::applyToEngine(ThingTemplate &tt) const
{
	ThingTemplateBaseData base;
	base.buildCost = m_resourceInfo.m_buildCost;
	base.buildTime = m_resourceInfo.m_buildTime;
	base.energyProduction = m_energyProduction;
	base.energyBonus = m_energyBonus;
	base.visionRange = m_visionInfo.m_visionRange;
	base.shroudClearingRange = m_visionInfo.m_shroudClearingRange;
	base.crusherLevel = m_crusherInfo.m_crusherLevel;
	base.crushableLevel = m_crusherInfo.m_crushableLevel;
	base.transportSlotCount = m_transportSlotCount;
	base.isTrainable = m_isTrainable;
	tt.setBaseData(base);
}

//-------------------------------------------------------------------------------------------------
/** The rules of Red Alert 3 and Uprising; the other games' objects have the ThingTemplate's */
//-------------------------------------------------------------------------------------------------
Bool RA3GameObjectTemplate::calcCostToBuild(const Player *player, Int &cost) const
{
	if (!Sage::isRedAlert3Family())
		return FALSE;
	cost = m_resourceInfo.calcCost(player, RA3ObjectResourceInfo::WITH_PRODUCER);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (0x007E2E90) the seconds, whole ones, times the frames of a second */
//-------------------------------------------------------------------------------------------------
Bool RA3GameObjectTemplate::calcTimeToBuild(const Player *player, Int &frames) const
{
	if (!Sage::isRedAlert3Family())
		return FALSE;
	frames = m_resourceInfo.calcSeconds(player, RA3ObjectResourceInfo::WITH_PRODUCER) * LOGICFRAMES_PER_SECOND;
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	if (player && player->buildsInstantly())
		frames = 1;
#endif
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
const WeaponTemplateSet *RA3GameObjectTemplate::findWeaponTemplateSet(const WeaponSetFlags &t) const
{
	return m_weaponTemplateSets.empty() ? nullptr : m_weaponTemplateSetFinder.findBestInfo(m_weaponTemplateSets, t);
}

//-------------------------------------------------------------------------------------------------
Bool RA3GameObjectTemplate::canPossiblyHaveAnyWeapon() const
{
	for (const RA3WeaponTemplateSet &set : m_weaponTemplateSets)
		if (set.hasAnyWeapons())
			return TRUE;
	for (const WeaponSlotSpec &slot : m_weaponSlots)
		for (const WeaponSlotEntry &entry : slot.entries)
			if (entry.weaponName.isNotEmpty())
				return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (M-45; R34-11, 7E43F0) whether its EquivalentTo has that name (CSE_RA3_EQUIV_OLD=1: not) */
//-------------------------------------------------------------------------------------------------
Bool RA3GameObjectTemplate::namesEquivalent(const AsciiString &name) const
{
	if (m_equivalentTo.empty())
		return FALSE;
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_EQUIV_OLD") && CSE_LOGIC_ENV("CSE_RA3_EQUIV_OLD")[0] == '1';
	if (old || !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	for (const AsciiString &other : m_equivalentTo)
		if (other.compareNoCase(name) == 0)
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3GameObjectTemplate::hasEva(const char *type) const
{
	for (size_t i = 0; i < m_eva.size(); ++i)
		if (m_eva[i].first.compareNoCase(type) == 0)
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** "RA3ContactPoint = <x> <y> <z>", one a line */
//-------------------------------------------------------------------------------------------------
/*static*/ void RA3GameObjectTemplate::parseContactPoint(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	Coord3D p;
	p.x = INI::scanReal(ini->getNextToken());
	p.y = INI::scanReal(ini->getNextToken());
	p.z = INI::scanReal(ini->getNextToken());
	make((ThingTemplate *)instance).m_geometryInfo.m_contactPoints.push_back(p);
}

//-------------------------------------------------------------------------------------------------
/** "RA3Eva = <type> <EvaEvent>" */
//-------------------------------------------------------------------------------------------------
/*static*/ void RA3GameObjectTemplate::parseEva(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	const AsciiString type(ini->getNextToken());
	const AsciiString event(ini->getNextToken());
	make((ThingTemplate *)instance).m_eva.push_back(std::make_pair(type, event));
}

//-------------------------------------------------------------------------------------------------
void RA3GameObjectTemplate::addWeaponSlot( const WeaponSlotSpec &spec, Int maxEngineSlots, Bool slotChoice )
{
	if (m_weaponSlotsCopiedFromDefault)
	{
		m_weaponSlotsCopiedFromDefault = FALSE;
		m_weaponSlots.clear();
	}
	m_maxEngineWeaponSlots = maxEngineSlots;
	m_weaponSlotChoice = slotChoice;
	m_weaponSlots.push_back(spec);
}

//-------------------------------------------------------------------------------------------------
/** "RA3WeaponSlot = <slotId> <TURRET|HARDPOINT> <interleaved 0|1> <criteria 0..5> <maxEngineSlots> <slotChoice 0|1> <combined 0|1>" */
//-------------------------------------------------------------------------------------------------
/*static*/ void RA3GameObjectTemplate::parseWeaponSlot( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	RA3GameObjectTemplate *self = &make((ThingTemplate *)instance);
	WeaponSlotSpec spec;
	spec.slotId = INI::scanInt(ini->getNextToken());
	const char *kind = ini->getNextToken();
	spec.isTurret = (stricmp(kind, "HARDPOINT") != 0);
	spec.interleaved = (INI::scanInt(ini->getNextToken()) != 0);
	spec.criteria = INI::scanInt(ini->getNextToken());
	const Int maxEngineSlots = INI::scanInt(ini->getNextToken());
	const Bool slotChoice = (INI::scanInt(ini->getNextToken()) != 0);
	const char *combTok = ini->getNextTokenOrNull();
	spec.checkCombinedAttached = (combTok != nullptr && INI::scanInt(combTok) != 0);
	self->addWeaponSlot(spec, maxEngineSlots, slotChoice);
}

//-------------------------------------------------------------------------------------------------
/** "RA3WeaponSlotEntry = <ordering> <weaponName> <upgradeName|-> [+<reqStatus>... -<forbidStatus>...]" */
//-------------------------------------------------------------------------------------------------
/*static*/ void RA3GameObjectTemplate::parseWeaponSlotEntry( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	RA3GameObjectTemplate *self = &make((ThingTemplate *)instance);
	if (self->m_weaponSlots.empty())
		return;
	WeaponSlotEntry entry;
	entry.ordering = INI::scanInt(ini->getNextToken());
	entry.weaponName = ini->getNextToken();
	const char *upg = ini->getNextToken();
	if (strcmp(upg, "-") != 0)
		entry.upgradeName = upg;
	for (const char *token = ini->getNextTokenOrNull(); token != nullptr; token = ini->getNextTokenOrNull())
	{
		if (token[0] == '+' && token[1] != '\0')
			entry.requiredStatuses.push_back(AsciiString(token + 1));
		else if (token[0] == '-' && token[1] != '\0')
			entry.forbiddenStatuses.push_back(AsciiString(token + 1));
	}
	std::vector<WeaponSlotEntry> &entries = self->m_weaponSlots.back().entries;
	std::vector<WeaponSlotEntry>::iterator pos = entries.end();
	for (std::vector<WeaponSlotEntry>::iterator it = entries.begin(); it != entries.end(); ++it)
	{
		if (entry.ordering < it->ordering)
		{
			pos = it;
			break;
		}
	}
	entries.insert(pos, entry);
}

//-------------------------------------------------------------------------------------------------
/** "RA3KindOf = <names>": every KindOf of the object, by the current game's table (a name not in it is left out) */
//-------------------------------------------------------------------------------------------------
/*static*/ void RA3GameObjectTemplate::parseKindOf(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	std::vector<AsciiString> names;
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		names.push_back(AsciiString(token));
	make((ThingTemplate *)instance).setKindOf(names);
}

//-------------------------------------------------------------------------------------------------
/** The bits are Red Alert 3's and Uprising's alone (their readers ask for some by number); the other games' objects get the
	mask of the named ones */
//-------------------------------------------------------------------------------------------------
void RA3GameObjectTemplate::setKindOf(const std::vector<AsciiString> &names)
{
	// (CC4 package 1) beside Red Alert 3 the second game's objects get Red Alert 3's bits, by name (a KindOf it has not: none)
	m_hasKindOf = Sage::isRedAlert3Family() || Sage::inDualGame();
	m_kindOfExtra = 0;
	for (UnsignedInt &word : m_kindOf)
		word = 0;
	for (UnsignedInt &word : m_gameKindOf)
		word = 0;
	for (const AsciiString &name : names)
	{
		const Int own = cc3KindOfModelCondOn() ? gameKindOfBit(name.str()) : kindOfBit(name.str());
		if (own >= 0 && own < KINDOF_WORDS * 32)
			m_gameKindOf[own >> 5] |= 1u << (own & 31);
		const Int bit = m_hasKindOf ? kindOfBit(name.str()) : -1;
		if (bit >= 0 && bit < KINDOF_WORDS * 32)
			m_kindOf[bit >> 5] |= 1u << (bit & 31);
		for (Int k = 0; k < RA3_KIND_EXTRA_COUNT; ++k)
			if (name == TheRA3KindOfExtraNames[k])
				m_kindOfExtra |= 1u << k;
	}
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3GameObjectTemplate::cc3KindOfModelCondOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_KINDOF_MODELCOND_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
/*static*/ Int RA3GameObjectTemplate::gameKindOfBit( const char *name )
{
	if (!name)
		return -1;
	for (const Sage::EnumName *e = Sage::KindOfNames; e->name; ++e)
		if (strcmp(e->name, name) == 0)
			return e->value;
	return -1;
}

//-------------------------------------------------------------------------------------------------
/** Sage::KindOfNames is Red Alert 3's until another game is chosen */
//-------------------------------------------------------------------------------------------------
/*static*/ Int RA3GameObjectTemplate::kindOfBit( const char *name )
{
	if (!name)
		return -1;
	if (Sage::isRedAlert3Family() || Sage::inDualGame())
	{
		static const RA3NameIndex s_names( Sage::Enums::RedAlert3::KindOfNames, false );
		if (const Sage::EnumName *e = s_names.find( name ))
			return e->value;
		if (strcmp(name, "PRODUCED_FROM_ABOVE") == 0)
			return 300;
		if (strcmp(name, "PATH_THROUGH_ENEMY_VEHICLES") == 0)
			return 301;
		if (strcmp(name, "FLINGABLE_PROP") == 0)	// (Uprising's 284: another one's number in this table)
			return 302;
		return -1;
	}
	for (const Sage::EnumName *e = Sage::KindOfNames; e->name; ++e)
		if (strcmp(e->name, name) == 0)
			return e->value;
	return -1;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3GameObjectTemplate::parseEquivalentTo(INI *ini, void *instance, void * /*store*/, const void * /*userData*/)
{
	RA3GameObjectTemplate &self = make((ThingTemplate *)instance);
	self.m_equivalentTo.clear();
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		self.m_equivalentTo.push_back(AsciiString(token));
}

//-------------------------------------------------------------------------------------------------
const RA3GameObjectTemplate *RA3GameObjectStore::findGameObjectTemplate(const AsciiString &name) const
{
	const ThingTemplate *tt = TheThingFactory ? TheThingFactory->findTemplate(name, FALSE) : nullptr;
	return RA3GameObjectTemplate::has(tt) ? &RA3GameObjectTemplate::of(tt) : nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3GameObjectTemplate *RA3GameObjectStore::createOrFind(const AsciiString &name, ThingTemplate *&thing)
{
	thing = TheThingFactory ? const_cast<ThingTemplate *>(TheThingFactory->findTemplate(name, FALSE)) : nullptr;
	if (!thing && TheThingFactory)
		thing = TheThingFactory->newTemplate(name);
	return thing ? &RA3GameObjectTemplate::make(thing) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Int RA3GameObjectStore::getTemplateCount() const
{
	Int count = 0;
	for (const ThingTemplate *tt = TheThingFactory ? TheThingFactory->firstTemplate() : nullptr; tt; tt = tt->friend_getNextTemplate())
		if (RA3GameObjectTemplate::has(tt))
			++count;
	return count;
}

//-------------------------------------------------------------------------------------------------
/// what a script has set (559B70, E1: by the type, kept by the game's logic), else its own
/*static*/ BuildableStatus RA3GameObjectTemplate::buildableOf(const ThingTemplate *tt)
{
	BuildableStatus scripted;
	return TheGameLogic != nullptr && TheGameLogic->findBuildableStatusOverride( tt, scripted ) ? scripted : tt->getBuildableOfData();
}
