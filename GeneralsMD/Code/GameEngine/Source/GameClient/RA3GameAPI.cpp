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

// RA3GameAPI.cpp -- CustomSageEngine (Red Alert 3, R7.5): see RA3GameAPI.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3InGameUI.h"
#include "GameClient/RA3PickAndPlayInfo.h"
#include "GameClient/RA3MouseCursors.h"
#include "GameClient/RA3GameAPI.h"
#include "GameClient/RA3TacticalUIData.h"
#include "GameClient/RA3UI.h"
#include "GameClient/RA3UIData.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/RA3HotKeys.h"
#include "GameClient/RA3Commander.h"
#include "GameClient/RA3Movie.h"
#include "GameClient/RA3Music.h"
#include "GameClient/RA3Options.h"
#include "GameClient/RA3OrderFeedback.h"
#include "GameClient/RA3Plan.h"

#include "Common/ActionManager.h"
#include "Common/DrawModule.h"
#include "Common/LogicSwitch.h"
#include "Common/BuildAssistant.h"
#include "Common/MultiplayerSettings.h"
#include "Common/RA3Game.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/RA3Profile.h"
#include "Common/RAUChallenge.h"
#include "Common/RA3Tutorial.h"
#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/SageXmlView.h"
#include "Common/Energy.h"
#include "Common/FileSystem.h"
#include "Common/GameState.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/Money.h"
#include "Common/PerfStats.h"
#include "Common/Player.h"
#include "Common/ScoreKeeper.h"
#include "Common/CC3BuildAssistant.h"
#include "Common/RA3BuildAssistant.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RA3CampaignData5.h"
#include "Common/Radar.h"
#include "GameLogic/GhostObject.h"
#include "GameLogic/RA3Bridge.h"
#include "Common/Recorder.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/UserPreferences.h"	// CustomSageEngine (E243 12-13, V1 SKIRMISH_REMEMBER)
#include "GameClient/ControlBar.h"
#include "GameLogic/RA3LogicCommandSet.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/DebugMode.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameClient/MapUtil.h"
#include "GameClient/RA3Lan.h"
#include "GameClient/View.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3AllySignals.h"
#include "GameLogic/RA3Commands.h"
#include "GameLogic/Module/RA3RepairUpdate.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3GameDependency.h"
#include "GameLogic/RA3ObjectFilter.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameClient/RA3PlayerTechStoreTemplate.h"
#include "GameLogic/RA3PlayerTemplate.h"
#include "GameLogic/RA3RedAlertManager.h"
#include "GameLogic/RA3RedAlertTemplate.h"
#include "GameLogic/GameLogicExtension.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/VictoryConditions.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/DockUpdate.h"
#include "GameLogic/Module/RA3AssistedPlacementBehavior.h"
#include "GameLogic/Module/RA3AssistedPlacementInfoBehavior.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponEffect.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3HordeContainers.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/QueueProductionExitUpdate.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/RA3ProductionUpdateInfo.h"
#include "GameLogic/Module/RA3QueueProductionExitUpdate.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3StructureSellUpdate.h"
#include "GameLogic/Module/RA3WallPiece.h"
#include "GameLogic/Module/RA3TechUpgradeReceiver.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"    // CustomSageEngine (E121 11-30, BTN-1) placedBuilding, unpackCode
#include "GameLogic/Module/RA3InvisibilityBroadcastUpdate.h"
#include "GameLogic/Module/LifetimeUpdate.h"
#include "GameLogic/Module/RA3LifetimeUpdate.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"         // (E121) INSIDE_GARRISON
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameClient/DisconnectMenu.h"
#include "GameClient/LanguageFilter.h"

#include "lua.h"
#include "lauxlib.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameClient/RA3DrawableExtension.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

// (R10.15) the radius cursor (RA3GameAPI.h): set by game.aimCursor
namespace RA3AimCursor
{
namespace
{
std::vector<RA3UIData::DecalComponent> s_components;
float s_radius = 0;
}
const std::vector<RA3UIData::DecalComponent> &components()
{
	return s_components;
}
float radius()
{
	return s_radius;
}
void set(const std::vector<RA3UIData::DecalComponent> &c, float r)
{
	s_components = c;
	s_radius = r;
}
namespace
{
int s_valid = -1, s_invalid = -1, s_target = TARGET_POSITION;
unsigned s_relations = 0;
const RA3ObjectFilter *s_filter = nullptr;
const RA3SpecialPowerTemplate *s_powerTmpl = nullptr;
const RA3SpecialPowerModuleData *s_moduleData = nullptr;
ObjectID s_sourceID = INVALID_ID;
ObjectID s_hoveredID = INVALID_ID;
Coord3D s_aimWorldPos = {0.0f, 0.0f, 0.0f};
bool s_hasAimWorldPos = false;
int s_beacon = -1;
float s_beaconRadius = 0.0f;
RA3AI::ObjectFilter s_beaconFilter;
int s_beaconOn = -1, s_beaconAt = -1;		///< its cursors on an object and on the ground
bool s_beaconShown = false;					///< its circle's place now
Coord3D s_beaconPos = {0.0f, 0.0f, 0.0f};
}
namespace { const Object *resolveAimSource(); }
void setPointer(int valid, int invalid, int target, unsigned relations, const RA3ObjectFilter *filter,
                const RA3SpecialPowerTemplate *powerTmpl, ObjectID sourceID)
{
	s_valid = valid;
	s_invalid = invalid;
	s_target = target;
	s_relations = relations;
	s_filter = filter;
	s_powerTmpl = powerTmpl;
	s_sourceID = sourceID;
	s_moduleData = nullptr;
	if (valid < 0)
	{
		s_hoveredID = INVALID_ID;
		s_hasAimWorldPos = false;
	}
	else if (s_powerTmpl)
	{
		if (const Object *src = resolveAimSource())
			if (const RA3SpecialPowerModule *ra3sp = RA3ObjectExtension::specialPowerModule(src, s_powerTmpl))
				s_moduleData = ra3sp->getSpecialPowerData();
	}
}
bool aiming()
{
	return s_valid >= 0 || s_beacon >= 0;
}
bool beaconTakes(const Object *obj)
{
	const RA3TacticalUIData::BeaconTypeCursorSpec *spec = RA3TacticalUIData::placeAIBeacon(s_beacon);
	if (!spec)
		return false;
	if (!obj)
		return spec->canTargetPosition;
	return spec->canTargetObjects && !obj->isEffectivelyDead() && ThePlayerList &&
	       (!s_beaconFilter.isSet() || s_beaconFilter.matches(obj, ThePlayerList->getLocalPlayer()));
}
namespace
{
/// CustomSageEngine (E229 12-11, UI-3: the playtest 12-09 issue 35) CSE_RA3_AIM_HIDE_POINTER_OLD=1: the button's cursors while the radius
/// cursor is drawn, as before
bool hidePointerOn()
{
	static const bool old = getenv("CSE_RA3_AIM_HIDE_POINTER_OLD") && getenv("CSE_RA3_AIM_HIDE_POINTER_OLD")[0] == '1';
	return !old;
}
const Object *resolveAimSource()
{
	const Object *source = nullptr;
	if (s_sourceID != INVALID_ID && TheGameLogic)
		source = TheGameLogic->findObjectByID(s_sourceID);
	if (!source)
	{
		const DrawableList *list = TheInGameUI ? TheInGameUI->getAllSelectedDrawables() : nullptr;
		source = list && !list->empty() && list->front() ? list->front()->getObject() : nullptr;
	}
	if (!source)
	{
		const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		if (me && TheGameLogic && RA3Player::of(me)->getRA3SpellBook() != INVALID_ID)
			source = TheGameLogic->findObjectByID(RA3Player::of(me)->getRA3SpellBook());
	}
	return source;
}
/// CSE_RA3_AIM_STEPS_OLD=1: the pointer by the button's relationships and filter, and a place under a thing the power does not take is good
bool aimStepsOn()
{
	static const bool old = getenv("CSE_RA3_AIM_STEPS_OLD") && getenv("CSE_RA3_AIM_STEPS_OLD")[0] == '1';
	return !old && s_powerTmpl != nullptr && TheGlobalData && TheGlobalData->m_ra3Only && !Sage::tiberiumGame();
}
/// (A86C20 over 838500, A86CE0 over 838460) one of those it is aimed for may use the power on that thing, or there
bool aimTakes(const Coord3D *at, const Object *target)
{
	if (s_sourceID == INVALID_ID && TheInGameUI)
	{
		bool any = false;
		for (const Drawable *draw : *TheInGameUI->getAllSelectedDrawables())
		{
			const Object *obj = draw ? draw->getObject() : nullptr;
			if (!obj || !RA3ObjectExtension::specialPowerModule(obj, s_powerTmpl))
				continue;
			any = true;
			if (RA3SpecialPowerModule::ra3TargetValid(obj, s_powerTmpl, at, target, nullptr))
				return true;
		}
		if (any)
			return false;
	}
	const Object *source = resolveAimSource();
	return source == nullptr || RA3SpecialPowerModule::ra3TargetValid(source, s_powerTmpl, at, target, nullptr);
}
/// (7192F0) a bridge, or a part of one
bool isBridgePart(const Object *obj)
{
	const ThingTemplate *t = obj->getTemplate();
	return RA3GameObjectTemplate::isNamedKindOf(t, "BRIDGE") || RA3GameObjectTemplate::isNamedKindOf(t, "BRIDGE_SEGMENT") ||
	       RA3GameObjectTemplate::isNamedKindOf(t, "BRIDGE_ENDCAP") || RA3GameObjectTemplate::isNamedKindOf(t, "BRIDGE_GATEHOUSE");
}
bool validAimLocation(const Coord3D *worldPos)
{
	if (!RA3SpecialAbilityUpdate::spMinRangeCursorOn() || !worldPos || !s_powerTmpl)
		return true;
	const Object *src = resolveAimSource();
	return !src || RA3SpecialAbilityUpdate::isValidTargetLocation(src, s_powerTmpl, *worldPos) != FALSE;
}
}
int beaconPointer(const Object *hovered, const Coord3D *worldPos)
{
	s_beaconShown = true;
	if (hovered && beaconTakes(hovered))
	{
		s_beaconPos = *hovered->getPosition();
		return s_beaconOn;
	}
	Region3D map;
	if (TheTerrainLogic)
		TheTerrainLogic->getExtent(&map);
	if (worldPos && TheTerrainLogic && beaconTakes(nullptr) && worldPos->x >= map.lo.x && worldPos->x < map.hi.x &&
	    worldPos->y >= map.lo.y && worldPos->y < map.hi.y)
	{
		s_beaconPos = *worldPos;
		return s_beaconAt;
	}
	s_beaconShown = false;
	return s_invalid;
}
int pointer(const Object *hovered, const Coord3D *worldPos)
{
	if (s_beacon >= 0)
		return beaconPointer(hovered, worldPos);
	if (s_valid < 0)
		return -1;
	s_hoveredID = hovered ? hovered->getID() : INVALID_ID;
	if (worldPos)
	{
		s_aimWorldPos = *worldPos;
		s_hasAimWorldPos = true;
	}
	else
	{
		s_hasAimWorldPos = false;
	}
	// CustomSageEngine (E229 12-11, UI-3: the playtest 12-09 issue 35; the user's report of the original, E3: "while the circle is shown
	// the original's mouse cursor is not drawn") while the power's radius cursor is drawn under the mouse (game.aimCursor gave it
	// parts and a radius): no cursor (Mouse::NONE, InGameUI::setMouseCursor takes it; over the interface its own), whatever is under
	// the mouse (B14480, E1: the circle's mode always puts the pointer away). CSE_RA3_AIM_HIDE_POINTER_OLD=1: the button's cursors
	if (hidePointerOn() && !s_components.empty() && s_radius > 0)
		return Mouse::NONE;
	// CSE_RA3_AIM_LOG=1: what is under the mouse while aiming (each change)
	static const bool log = getenv("CSE_RA3_AIM_LOG") && getenv("CSE_RA3_AIM_LOG")[0] == '1';
	static const Object *told = nullptr;
	if (log && hovered != told)
	{
		told = hovered;
		const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		fprintf(stderr, "[ra3ui] aiming over %s (relationship %d), target kind %d, relations %u\n",
		        hovered ? hovered->getTemplate()->getName().str() : "nothing", hovered && me ? (int)me->getRelationship(hovered->getTeam()) : -1,
		        s_target, s_relations);
	}
	if (RA3InGameUI::cursorChainOn() && aimStepsOn())
	{
		// (B14480, E1) what is under the mouse first: one it takes is good, one it does not take is bad, though a click there gives the
		// place (B0F7C0); a bridge is ground to a power with TREAT_BRIDGES_AS_LOCATIONS. Then the place
		const Object *thing = s_target != TARGET_POSITION && hovered && !hovered->isEffectivelyDead() ? hovered : nullptr;
		if (thing && s_powerTmpl->ra3TreatBridgesAsLocations() && isBridgePart(thing))
			thing = nullptr;
		const bool good = thing ? aimTakes(nullptr, thing) : s_target != TARGET_OBJECT && (!worldPos || aimTakes(worldPos, nullptr));
		return good || s_invalid < 0 ? s_valid : s_invalid;
	}
	if (RA3InGameUI::cursorChainOn())
	{
		const int bad = s_invalid >= 0 ? s_invalid : s_valid;
		if (s_target == TARGET_POSITION)
			return validAimLocation(worldPos) ? s_valid : bad;
		if (!hovered || hovered->isEffectivelyDead())
		{
			if (s_target == TARGET_EITHER)
				return validAimLocation(worldPos) ? s_valid : bad;
			return bad;
		}
		const Coord3D *fallbackPos = worldPos ? worldPos : hovered->getPosition();
		if (s_filter)
		{
			const Object *source = resolveAimSource();
			if (!s_filter->matches(hovered, source))
				return (s_target == TARGET_EITHER && validAimLocation(fallbackPos)) ? s_valid : bad;
		}
		else if (s_relations)
		{
			const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
			const Relationship r = me ? me->getRelationship(hovered->getTeam()) : NEUTRAL;
			const unsigned bit = r == ENEMIES ? 1u : r == ALLIES ? 4u : 2u;
			if (!(s_relations & bit))
				return (s_target == TARGET_EITHER && validAimLocation(fallbackPos)) ? s_valid : bad;
		}
		if (s_powerTmpl && !s_powerTmpl->ra3TargetAllows(hovered))
			return (s_target == TARGET_EITHER && validAimLocation(fallbackPos)) ? s_valid : bad;
		return s_valid;
	}
	if (s_target != TARGET_OBJECT)
		return s_valid;
	if (!hovered || hovered->isEffectivelyDead())
		return s_invalid >= 0 ? s_invalid : s_valid;
	// (2026-10-30, test6) a power with an ObjectFilter (NEEDS_OBJECT_FILTER): the filter says, from the first one selected,
	// not the command's relationships (the original's Cryocopter aims its Shrink ray at its own side's Hydrofoil too, and
	// not at infantry)
	if (s_filter)
	{
		const DrawableList *list = TheInGameUI ? TheInGameUI->getAllSelectedDrawables() : nullptr;
		const Object *source = list && !list->empty() && list->front() ? list->front()->getObject() : nullptr;
		return s_filter->matches(hovered, source) ? s_valid : s_invalid >= 0 ? s_invalid : s_valid;
	}
	if (s_relations)
	{
		const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		const Relationship r = me ? me->getRelationship(hovered->getTeam()) : NEUTRAL;
		const unsigned bit = r == ENEMIES ? 1u : r == ALLIES ? 4u : 2u;
		if (!(s_relations & bit))
			return s_invalid >= 0 ? s_invalid : s_valid;
	}
	return s_valid;
}

unsigned evaluateHighlightFor(const Object *obj, const Object *hovered, const Coord3D *worldPos)
{
	const char *hlOld = CSE_LOGIC_ENV("CSE_RA3_CANAFFECT_HIGHLIGHT_OLD");
	if (!obj || obj->isEffectivelyDead() || s_valid < 0 || !TheGlobalData || !TheGlobalData->m_ra3Only ||
	    !RA3Pathfinder::ra3Rules4Game() || (hlOld != nullptr && hlOld[0] == '1'))
		return 0;
	if (obj->isKindOf(KINDOF_INERT) || obj->isKindOf(KINDOF_IGNORED_IN_GUI) || obj->isKindOf(KINDOF_PROJECTILE))
		return 0;
	const ThingTemplate *tt = obj->getTemplate();
	if (tt && RA3GameObjectTemplate::of(tt).hasKindOf())
	{
		static Int s_sbBit = -2, s_optPropBit = -2, s_passBit = -2;
		if (s_sbBit == -2)
		{
			s_sbBit = RA3GameObjectTemplate::kindOfBit("SPELL_BOOK");
			s_optPropBit = RA3GameObjectTemplate::kindOfBit("OPTIMIZED_PROP");
			s_passBit = RA3GameObjectTemplate::kindOfBit("PASS_THROUGH");
		}
		if ((s_sbBit >= 0 && RA3GameObjectTemplate::of(tt).hasKindOfBit(s_sbBit)) ||
		    (s_optPropBit >= 0 && RA3GameObjectTemplate::of(tt).hasKindOfBit(s_optPropBit)) ||
		    (s_passBit >= 0 && RA3GameObjectTemplate::of(tt).hasKindOfBit(s_passBit)))
			return 0;
	}
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	const Relationship rel = (me && obj->getTeam())
		? (me->getDefaultTeam() ? me->getDefaultTeam()->getRelationship(obj->getTeam()) : me->getRelationship(obj->getTeam()))
		: NEUTRAL;
	if (me)
	{
		if (obj->getShroudedStatus(me->getPlayerIndex()) > OBJECTSHROUD_PARTIAL_CLEAR)
			return 0;
		if (rel == ENEMIES && obj->testStatus(OBJECT_STATUS_STEALTHED) &&
		    !obj->testStatus(OBJECT_STATUS_DETECTED) && !obj->testStatus(OBJECT_STATUS_DISGUISED))
			return 0;
	}
	const Object *source = resolveAimSource();
	const RA3SpecialPowerModuleData *md = s_moduleData;
	if (!md && source && s_powerTmpl)
		if (const RA3SpecialPowerModule *ra3sp = RA3ObjectExtension::specialPowerModule(source, s_powerTmpl))
			md = ra3sp->getSpecialPowerData();
	if (s_radius > 0.0f)
	{
		if (!worldPos)
			return 0;
		const Coord3D *op = obj->getPosition();
		const Real dx = op->x - worldPos->x, dy = op->y - worldPos->y;
		Real dist = sqrtf(dx * dx + dy * dy);
		if (md && md->m_objectFilterDistType == 1)
			dist = std::max(0.0f, dist - obj->getGeometryInfo().getMajorRadius());
		if (dist > s_radius)
			return 0;
	}
	else
	{
		if (!hovered || obj != hovered)
			return 0;
	}
	if (md && md->m_hasCanAffectFilter && !md->m_canAffectFilter.matches(obj, source))
		return 0;
	if (s_filter)
	{
		if (!s_filter->matches(obj, source))
			return 0;
	}
	else if (s_relations)
	{
		const unsigned bit = rel == ENEMIES ? 1u : rel == ALLIES ? 4u : 2u;
		if (!(s_relations & bit))
			return 0;
	}
	if (s_powerTmpl && !s_powerTmpl->ra3TargetAllows(obj))
		return 0;
	// RA3Render::OUTLINE_ATTACK = 0xC0 (red), RA3Render::OUTLINE_HOVER = 0x80 (white)
	return rel == ENEMIES ? 0xC0u : 0x80u;
}

unsigned highlightOutlineFor(const Object *obj)
{
	if (RA3UI::mouseOverInterface())
		return 0;
	const Object *hovered = (s_hoveredID != INVALID_ID && TheGameLogic) ? TheGameLogic->findObjectByID(s_hoveredID) : nullptr;
	return evaluateHighlightFor(obj, hovered, s_hasAimWorldPos ? &s_aimWorldPos : nullptr);
}
}

namespace
{
/// (2026-10-29) the engine's cursor for one of Red Alert 3's MouseCursor names (GlobalData/MouseCursors.xml), as
/// SageGameData maps them (writeGameDataIni's cursors); -1 for one it does not have
int engineCursor(const std::string &ra3)
{
	if (RA3TacticalUIData::tacticalCursorsOn())
	{
		const Mouse::MouseCursor mc = RA3TacticalUIData::engineCursorForRA3(ra3.c_str());
		if (mc != Mouse::INVALID_MOUSE_CURSOR)
			return mc;
	}
	struct Pair
	{
		const char *ra3;
		Mouse::MouseCursor engine;
	};
	static const Pair map[] = {
		{"Arrow", Mouse::ARROW}, {"Normal", Mouse::NORMAL}, {"Selecting", Mouse::SELECTING}, {"TargetAbility", Mouse::CROSS},
		{"Invalid", Mouse::GENERIC_INVALID}, {"AttackObject", Mouse::ATTACK_OBJECT}, {"ForceAttackObject", Mouse::FORCE_ATTACK_OBJECT},
		{"ForceAttackGround", Mouse::FORCE_ATTACK_GROUND}, {"MoveTo", Mouse::MOVETO}, {"AttackMoveTo", Mouse::ATTACKMOVETO},
		{"Enter", Mouse::ENTER_FRIENDLY}, {"CaptureBuilding", Mouse::CAPTUREBUILDING}, {"Dock", Mouse::DOCK},
		{"ToggleRepair", Mouse::DO_REPAIR}, {"CantToggleRepair", (Mouse::MouseCursor)RA3Cursor::CANT_REPAIR}, {"ExplosiveCharge", Mouse::PLACE_REMOTE_CHARGE},
		{"Disguise", Mouse::DISGUISE_AS_VEHICLE}, {"Waypoint", Mouse::WAYPOINT}, {"SetRallyPoint", Mouse::SET_RALLY_POINT},
		{"PlaceMpBeacon", Mouse::PLACE_BEACON}, {"PlaceMpBeaconAttached", (Mouse::MouseCursor)RA3Cursor::PLACE_MP_BEACON_ATTACHED}, {"ChronoSwapSelect", (Mouse::MouseCursor)RA3Cursor::CHRONO_SWAP_SELECT},
		{"ChronoSwapTeleport", (Mouse::MouseCursor)RA3Cursor::CHRONO_SWAP_TELEPORT},
	};
	for (const Pair &m : map)
		if (_stricmp(m.ra3, ra3.c_str()) == 0)
			return m.engine;
	return -1;
}
}

// (R10.12) the placement grid (RA3GameAPI.h): set by game.grid
namespace RA3PlacementGrid
{
namespace
{
std::vector<Cell> s_cells;
unsigned s_version = 0;
}
const std::vector<Cell> &cells()
{
	return s_cells;
}
unsigned version()
{
	return s_version;
}
}

namespace
{

const double DEGREES = 180.0 / 3.14159265358979323846;	// in a radian

bool gameKindOf(const ThingTemplate *t, const char *kind);

// --- helpers --------------------------------------------------------------------------------------

Player *localPlayer()
{
	return ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
}

Sage::Game gameForPlayerOrName(const Player *p, const char *name = nullptr)
{
	if (name && (Sage::isDualEngineName(name) || Sage::isDualRauSide(name)))
		return Sage::dualGame();
	if (Sage::isDualMode() && name && _strnicmp(name, "RA3_", 4) == 0 && TheSageAssetManager)
		return TheSageAssetManager->game();
	if (p && Sage::isDualRauSide(p->getSide().str()))
		return Sage::Game::Uprising;
	return TheSageAssetManager ? TheSageAssetManager->game() : Sage::currentGame();
}

/// a player by index (the argument), else the local one
Player *playerArg(lua_State *L, int idx)
{
	if (lua_isnoneornil(L, idx))
		return localPlayer();
	const lua_Integer i = luaL_checkinteger(L, idx);
	return ThePlayerList && i >= 0 && i < ThePlayerList->getPlayerCount() ? ThePlayerList->getNthPlayer(static_cast<Int>(i)) : nullptr;
}

Object *objectArg(lua_State *L, int idx)
{
	if (!TheGameLogic || lua_type(L, idx) != LUA_TNUMBER)
		return nullptr;
	Object *o = TheGameLogic->findObjectByID(static_cast<ObjectID>(lua_tointeger(L, idx)));
	return o && !o->isEffectivelyDead() ? o : nullptr;
}

const ThingTemplate *templateArg(lua_State *L, int idx)
{
	const char *name = lua_tostring(L, idx);
	return name && TheThingFactory ? TheThingFactory->findTemplate(AsciiString(name), FALSE) : nullptr;
}

const RA3UpgradeTemplate *upgradeArg(lua_State *L, int idx)
{
	const char *name = lua_tostring(L, idx);
	return name && TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(AsciiString(name)) : nullptr;
}

void setNumber(lua_State *L, const char *key, lua_Number v)
{
	lua_pushnumber(L, v);
	lua_setfield(L, -2, key);
}

void setInteger(lua_State *L, const char *key, lua_Integer v)
{
	lua_pushinteger(L, v);
	lua_setfield(L, -2, key);
}

void setBool(lua_State *L, const char *key, bool v)
{
	lua_pushboolean(L, v);
	lua_setfield(L, -2, key);
}

void setString(lua_State *L, const char *key, const char *v)
{
	lua_pushstring(L, v);
	lua_setfield(L, -2, key);
}

void setUtf8(lua_State *L, const char *key, const UnicodeString &text);

/// false and why
int fail(lua_State *L, const char *why)
{
	lua_pushboolean(L, 0);
	lua_pushstring(L, why);
	return 2;
}

int posted(lua_State *L)
{
	lua_pushboolean(L, 1);
	return 1;
}

void pushPlayer(lua_State *L, Player *p)
{
	if (!p)
	{
		lua_pushnil(L);
		return;
	}
	lua_createtable(L, 0, 16);
	setInteger(L, "index", p->getPlayerIndex());
	AsciiString name;
	name.translate(p->getPlayerDisplayName());
	setString(L, "name", name.str());
	setString(L, "side", p->getSide().str());
	setInteger(L, "money", p->getMoney() ? p->getMoney()->countMoney() : 0);
	setInteger(L, "powerProduced", p->getEnergy()->getProduction());
	setInteger(L, "powerConsumed", p->getEnergy()->getConsumption());
	const RA3PlayerTechManager *ptm = RA3Player::techManagerOf(p);
	setInteger(L, "rank", ptm ? ptm->getRankLevel() : p->getRankLevel());
	setInteger(L, "rankPoints", ptm ? ptm->getRankPoints() : p->getSkillPoints());
	setInteger(L, "rankPointsNext", ptm ? ptm->getNextRankPoints() : p->getSkillPointsLevelUp());
	setInteger(L, "protocolPoints", ptm ? ptm->getTechPoints() : p->getSciencePurchasePoints());
	const RA3RedAlertManager *ram = RA3Player::of(p)->getRA3RedAlertManager();
	const RA3RedAlertTemplate *rat = ram ? ram->getTemplate() : nullptr;
	setNumber(L, "threat", RA3Player::of(p)->getRA3Threat());
	setNumber(L, "threatMax", rat ? rat->getMaxAllowedThreat() : 0);	// (R7.6)
	setInteger(L, "threatLevel", RA3Player::of(p)->getRA3ThreatLevel());
	setBool(L, "radar", p->hasRadar() != FALSE && !RA3UI::isRadarDisabled());
	setInteger(L, "radarJam", static_cast<lua_Integer>(RA3Player::of(p)->ra3RadarJamSeconds()));	// (B198A0)
	setBool(L, "active", p->isPlayerActive() != FALSE);
	setInteger(L, "spellBook", static_cast<lua_Integer>(RA3Player::of(p)->getRA3SpellBook()));
	setInteger(L, "color", static_cast<lua_Integer>(static_cast<UnsignedInt>(p->getPlayerColor())));	// (R7.6) ARGB
	setBool(L, "defeated", p->isPlayerDead() != FALSE);	// (R7.6)
	setBool(L, "human", p->getPlayerType() == PLAYER_HUMAN);
	setBool(L, "observer", p->isPlayerObserver() != FALSE);
	if (RA3Player::pausePersonalityOn())
	{
		// (0xAA0CF0 + 0xAA6540 vs pure Uprising 0xAB2DF0, E1 + E2) pause menu display name & random-faction scouting gate
		const Int slot = RA3Player::slotOf(p);
		const GameSlot *gs = (TheGameInfo && slot >= 0 && slot < MAX_SLOTS) ? TheGameInfo->getConstSlot(slot) : nullptr;
		const Player *viewer = rts::getObservedOrLocalPlayer();
		const RA3Player *vp = viewer ? RA3Player::of(viewer) : nullptr;
		const Bool origRandom = gs != nullptr &&
			((gs->hasSavedOriginalSetup() ? gs->getOriginalPlayerTemplate() : gs->getPlayerTemplate()) == PLAYERTEMPLATE_RANDOM);
		const Bool scouted = vp != nullptr && vp->hasRA3ScoutedPlayer(p->getPlayerIndex());
		const Bool pureUprising = !Sage::isDualRauMode() &&
			((TheSageAssetManager ? TheSageAssetManager->game() : Sage::currentGame()) == Sage::Game::Uprising);
		const Bool known = pureUprising || (viewer != nullptr && (!origRandom || scouted));
		const Bool humanSlot = gs != nullptr ? (gs->isHuman() != FALSE) : (p->getPlayerType() == PLAYER_HUMAN);
		if (humanSlot || known)
			setUtf8(L, "pauseName", RA3Player::ra3SlotDisplayName(p));
		else
			setString(L, "pauseName", "???????");
		setString(L, "pauseSide", known ? p->getSide().str() : "Random");
		const UnicodeString hero = RA3Player::ra3PersonalityUIName(p);
		if (!hero.isEmpty())
			setUtf8(L, "personality", hero);
		setBool(L, "scouted", scouted != FALSE);
		setBool(L, "randomFaction", origRandom != FALSE);
	}
}

/// CustomSageEngine (rules 4, E273 12-18, CLOCK_RUNNING: R52-78 = R52C-19, A86DB0 / 6EBAF0 / 6D4AF0, E2 + E3)
bool clockRunningOn()
{
	static const bool old = getenv("CSE_RA3_CLOCK_RUNNING_OLD") && getenv("CSE_RA3_CLOCK_RUNNING_OLD")[0] == '1';
	return !old && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game();
}

void uiPowerState(const Object *o, const RA3SpecialPowerModule *sp, Real &outReady, bool &outPaused, bool &outRunning)
{
	outReady = sp ? sp->getPercentReady() : 0.0f;
	outPaused = false;
	outRunning = false;
	if (!o || !sp || !clockRunningOn())
		return;
	outPaused = sp->isCountdownPaused() != FALSE;
	const RA3SpecialPowerTemplate *tpl = sp->getSpecialPowerTemplate();
	for (BehaviorModule **m = o->getBehaviorModules(); tpl && m && *m; ++m)
	{
		const RA3SpecialPowerUpdateInterface *spu = dynamic_cast<const RA3SpecialPowerUpdateInterface *>(*m);
		const RA3SpecialAbilityUpdate *ra3sa = dynamic_cast<const RA3SpecialAbilityUpdate *>(*m);
		if (dynamic_cast<const RA3ToggleAbilityUpdate *>(*m) != nullptr)		// (it may be pressed while it packs up)
			continue;
		if (spu && RA3SpecialPowerModule::isUpdateForPower(*m, tpl) && spu->isActive() && !(ra3sa && ra3sa->ra3CanRetriggerReplace()))
		{
			outRunning = true;
			break;
		}
	}
	if (outRunning)
		outReady = 0.0f;
}

/// an object's powers (its special power modules): name, how ready, how long until it is
void pushPowers(lua_State *L, Object *o)
{
	lua_newtable(L);
	lua_Integer n = 0;
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	for (BehaviorModule **m = o->getBehaviorModules(); m && *m; ++m)
	{
		RA3SpecialPowerModule *sp = RA3SpecialPowerModule::fromBehavior(*m);
		if (!sp || !sp->getSpecialPowerTemplate())
			continue;
		Real pctReady = 0.0f;
		bool isPaused = false, isRunning = false;
		uiPowerState(o, sp, pctReady, isPaused, isRunning);
		lua_createtable(L, 0, 6);
		setString(L, "name", sp->getSpecialPowerTemplate()->getName().str());
		setNumber(L, "ready", pctReady);
		setBool(L, "paused", isPaused);
		setBool(L, "running", isRunning);
		// (R7.6) whether its player may use it (its protocol bought, not a higher rank, what it needs there)
		setBool(L, "usable", TheRA3SpecialPowerStore && TheRA3SpecialPowerStore->canUseSpecialPower(o, sp->getSpecialPowerTemplate()));
		const UnsignedInt ready = sp->getReadyFrame();
		setInteger(L, "readyIn", ready > now ? static_cast<lua_Integer>(ready - now) : 0);
		lua_rawseti(L, -2, ++n);
	}
}

// --- state ----------------------------------------------------------------------------------------

int gInGame(lua_State *L)
{
	lua_pushboolean(L, TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame());
	return 1;
}

int gFrame(lua_State *L)
{
	lua_pushinteger(L, TheGameLogic ? TheGameLogic->getFrame() : 0);
	return 1;
}

int gLocalPlayer(lua_State *L)
{
	Player *p = localPlayer();
	if (p)
		lua_pushinteger(L, p->getPlayerIndex());
	else
		lua_pushnil(L);
	return 1;
}

int gPlayer(lua_State *L)
{
	pushPlayer(L, playerArg(L, 1));
	return 1;
}

int gPlayers(lua_State *L)
{
	lua_newtable(L);
	lua_Integer n = 0;
	for (Int i = 0; ThePlayerList && i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!p || !p->isPlayableSide() || !TheGameLogic->getExtension()->countsForVictory(p))
			continue;
		pushPlayer(L, p);
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

/// (A8E160, A87130, E1) its commands have an attack move: without one the attack move's button and key do nothing. CSE_RA3_ATTACK_MOVE_KEY_OLD=1: TRUE
Bool attackMoves(const Object *o)
{
	if (!RA3ObjectExtension::isNew(getenv("CSE_RA3_ATTACK_MOVE_KEY_OLD")))
		return TRUE;
	const RA3LogicCommandSet *set = TheRA3LogicCommandSetStore ? TheRA3LogicCommandSetStore->findForObject(o) : nullptr;
	if (!set)
		return FALSE;
	for (const RA3LogicCommand *command : set->getCommands())
		if (command && command->getCommandType() == RA3_LOGIC_COMMAND_ATTACK_MOVE)
			return TRUE;
	return FALSE;
}

/// (B0E5C0, A81E50, E1) the repair mode's click does something to it: the local player's, or an ally's
Bool isRepairable(const Object *o)
{
	const RA3RepairUpdate *repair = RA3RepairUpdate::of(o);
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	return repair && me && repair->canToggle() && (o->isLocallyControlled() ||
		(RA3Commands::repairsAllies() && o->getTeam() && me->getRelationship(o->getTeam()) == ALLIES));
}

void objectHealthForUI(const Object *o, Real &outCur, Real &outMax)
{
	outCur = outMax = 0.0f;
	if (!o)
		return;
	if (Sage::cc3ExitContainerUIOn())
	{
		if (const RA3HordeContain *hc = RA3HordeContain::of(o))
		{
			Real memberMax = 0.0f;
			for (Int i = 0; i < hc->getMemberCount(); ++i)
			{
				if (const Object *m = TheGameLogic ? TheGameLogic->findObjectByID(hc->getMember(i)) : nullptr)
				{
					if (const BodyModuleInterface *mb = m->getBodyModule())
					{
						outCur += mb->getHealth();
						if (mb->getMaxHealth() > memberMax)
							memberMax = mb->getMaxHealth();
						outMax += mb->getMaxHealth();
					}
				}
			}
			if (const RA3HordeContainModuleData *md = hc->getCC3HordeContainModuleData())
			{
				Int fullSlots = 0;
				for (const RA3HordeContainModuleData::Member &ms : md->m_members)
					fullSlots += ms.count;
				if (hc->isBannerCarrierGranted())
					fullSlots += 1;
				if (fullSlots > hc->getMemberCount() && memberMax > 0.0f)
					outMax += static_cast<Real>(fullSlots - hc->getMemberCount()) * memberMax;
			}
			return;
		}
	}
	BodyModuleInterface *body = o->getBodyModule();
	outCur = body ? body->getHealth() : 0.0f;
	outMax = body ? body->getMaxHealth() : 0.0f;
}

int gObject(lua_State *L)
{
	Object *o = objectArg(L, 1);
	if (!o)
	{
		lua_pushnil(L);
		return 1;
	}
	lua_createtable(L, 0, 25);
	setInteger(L, "id", static_cast<lua_Integer>(o->getID()));
	setString(L, "template", o->getTemplate()->getName().str());
	if (o->getName().isNotEmpty())
		setString(L, "scriptName", o->getName().str());
	setBool(L, "selectable", o->isSelectable() != FALSE);
	setInteger(L, "owner", o->getControllingPlayer() ? o->getControllingPlayer()->getPlayerIndex() : -1);
	const Coord3D *at = o->getPosition();
	setNumber(L, "x", at->x);
	setNumber(L, "y", at->y);
	setNumber(L, "z", at->z);
	setNumber(L, "angle", o->getOrientation() * DEGREES);
	Real curHealth = 0.0f, maxHealth = 0.0f;
	objectHealthForUI(o, curHealth, maxHealth);
	setNumber(L, "health", curHealth);
	setNumber(L, "maxHealth", maxHealth);
	setBool(L, "structure", o->isKindOf(KINDOF_STRUCTURE) != FALSE);
	setBool(L, "infantry", o->isKindOf(KINDOF_INFANTRY) != FALSE);
	setBool(L, "vehicle", o->isKindOf(KINDOF_VEHICLE) != FALSE);
	setBool(L, "aircraft", o->isKindOf(KINDOF_AIRCRAFT) != FALSE);
	setBool(L, "ship", RA3GameObjectTemplate::isNamedKindOf(o->getTemplate(), "SHIP") != FALSE);
	// (R10.16) its main turret's angle to the hull and pitch (degrees; none: no turret), the weapon it uses now
	if (AIUpdateInterface *ai = o->getAI())
	{
		setBool(L, "idle", ai->isIdle() != FALSE);
		Real turn = 0, pitch = 0;
		if (ai->getTurretRotAndPitch(TURRET_MAIN, &turn, &pitch))
		{
			setNumber(L, "turretAngle", turn * DEGREES);
			setNumber(L, "turretPitch", pitch * DEGREES);
		}
	}
	if (const Weapon *w = o->getCurrentWeapon())
	{
		setString(L, "weapon", w->getName().str());
		setInteger(L, "weaponSlot", static_cast<lua_Integer>(w->getWeaponSlot()));
	}
	// (R10.11) a refinery (the game's KindOf REFINERY): its ore collector is made from its own panel, not the build bar
	setBool(L, "refinery", gameKindOf(o->getTemplate(), "REFINERY"));
	// (R10.11) what the local player sees of it: "clear", "fogged" (seen once, or never: drawn darkened) or "shrouded"
	if (const Player *me = localPlayer())
	{
		const Relationship rel = (me->getDefaultTeam() && o->getTeam())
		    ? me->getDefaultTeam()->getRelationship(o->getTeam())
		    : me->getRelationship(o->getTeam());
		setString(L, "relationship", rel == ENEMIES ? "enemies" : rel == ALLIES ? "allies" : "neutral");
		const ObjectShroudStatus ss = o->getShroudedStatus(me->getPlayerIndex());
		setString(L, "shroud", ss <= OBJECTSHROUD_PARTIAL_CLEAR ? "clear" : ss == OBJECTSHROUD_SHROUDED ? "shrouded" : "fogged");
		// (R11.4) the picture the local player last saw of it, drawn in the fog instead of it: whether it was neutral
		// then, its colour then (0xRRGGBB), its player then (index; -1 none), its health and how far it was built then
		const GhostObject *ghost = o->friend_getPartitionData() ? o->friend_getPartitionData()->getGhostObject() : nullptr;
		GhostClientInfo seen;
		if (ghost && ghost->getClientSnapshot(me->getPlayerIndex(), seen))
		{
			lua_createtable(L, 0, 7);
			setBool(L, "neutral", seen.neutral != FALSE);
			setInteger(L, "color", (lua_Integer)(seen.color & 0xFFFFFF));
			setInteger(L, "owner", seen.owner);
			setNumber(L, "health", seen.health);
			setNumber(L, "maxHealth", seen.maxHealth);
			setBool(L, "underConstruction", seen.underConstruction != FALSE);
			setNumber(L, "constructed", seen.constructed);
			lua_setfield(L, -2, "ghost");
		}
	}
	const Bool building = o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION);
	setBool(L, "underConstruction", building != FALSE);
	setNumber(L, "constructed", building ? o->getConstructionPercent() : 100);
	const RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of(o);
	setBool(L, "unpacking", (unpack && unpack->isActive()) || RA3WeaponStatuses::isOn(o, "UNPACKING") != FALSE);
	const RA3StructureSellUpdate *sell = RA3StructureSellUpdate::of(o);
	setBool(L, "selling", sell && sell->isSelling());
	// (R10.14) whether it can be sold at all: not what the game marks NOT_SELLABLE (its tech buildings, civilian
	// buildings...: BuildAssistant::isSellable)
	setBool(L, "sellable", TheBuildAssistant->isSellable(o) != FALSE);
	setBool(L, "attackMoves", attackMoves(o) != FALSE);
	setBool(L, "repairable", isRepairable(o) != FALSE);
	// (R7.8 (2)) on water (a building floating on the sea, a ship): its OVER_WATER condition
	setBool(L, "onWater", o->getDrawable() && o->getDrawable()->getModelConditionFlags().test(MODELCONDITION_OVER_WATER));
	setInteger(L, "veterancy", static_cast<lua_Integer>(o->getVeterancyLevel()));
	setInteger(L, "contained", o->getContain() ? o->getContain()->getContainCount() : 0);
	if (Sage::cc3ExitContainerUIOn())
	{
		ContainModuleInterface *contain = o->getContain();
		const ContainedItemsList *inside = (contain && RA3HordeContain::of(o) == nullptr) ? contain->getContainedItemsList() : nullptr;
		if (inside && !inside->empty())
		{
			const Player *me = localPlayer();
			const bool filterOwn = (me != nullptr && me->isPlayableSide() && !me->isPlayerObserver());
			lua_newtable(L);
			lua_Integer pIdx = 0;
			for (const Object *rider : *inside)
			{
				if (!rider || rider->isEffectivelyDead() || !rider->getTemplate() || RA3HordeTransportContain::isSquadMember(rider))
					continue;
				if (filterOwn && rider->getControllingPlayer() != me)
					continue;
				Real rCur = 0.0f, rMax = 0.0f;
				objectHealthForUI(rider, rCur, rMax);
				lua_createtable(L, 0, 5);
				setInteger(L, "id", static_cast<lua_Integer>(rider->getID()));
				setString(L, "template", rider->getTemplate()->getName().str());
				setInteger(L, "owner", rider->getControllingPlayer() ? rider->getControllingPlayer()->getPlayerIndex() : -1);
				setNumber(L, "health", rCur);
				setNumber(L, "maxHealth", rMax);
				lua_rawseti(L, -2, ++pIdx);
			}
			lua_setfield(L, -2, "passengers");
		}
	}
	// CustomSageEngine (E121 11-30, the interface package) what made it (Object::getProducerID: what it unpacked or packed from too,
	// RA3SpecialAbilityUpdate::replaceSelf; 8-4, the build bar's sub-pages: a yard and its MCV keep their number); in a garrison
	// (INSIDE_GARRISON; 8-1, BTN-1: the original's AD4500 does not place for one)
	setInteger(L, "producer", static_cast<lua_Integer>(o->getProducerID()));
	setBool(L, "insideGarrison", RA3WeaponStatuses::isOn(o, "INSIDE_GARRISON") != FALSE);
	// (R11.3) a building's rally point (where what it makes goes); whether it can have one (a building that lets out
	// what it makes: Red Alert 3's PlaceRallyPoint key)
	if (ExitInterface *exit = o->getObjectExitInterface())
	{
		setBool(L, "rallies", o->isKindOf(KINDOF_STRUCTURE) != FALSE);
		if (const Coord3D *rally = exit->getRallyPoint())
		{
			setNumber(L, "rallyX", rally->x);
			setNumber(L, "rallyY", rally->y);
		}
	}
	// (R7.6) its stance (a unit's), the name the game shows
	if (const AIUpdateInterface *ai = o->getAI())
	{
		setString(L, "stance", RA3AIUpdateInterface::ra3StanceName(RA3AIUpdateInterface::fromAI(ai)->getRA3Stance()));
		if (const RA3StancesBehavior *sb = RA3StancesBehavior::of(o))
		{
			lua_createtable(L, 0, 4);
			for (Int st = 0; st < RA3AIUpdateInterface::RA3_STANCE_COUNT; ++st)
				if (sb->allows(st))
					setBool(L, RA3AIUpdateInterface::ra3StanceName(st), true);
			lua_setfield(L, -2, "stances");
		}
		// (R11.3) whether its locomotor now drives backwards for the reverse move order; whether it is doing so
		const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai);
		const RA3Locomotor *ra3Loco = ra3Ai ? ra3Ai->getRA3CurLocomotor() : nullptr;
		setBool(L, "canReverse", ra3Loco && ra3Loco->ra3CanReverseMove());
		setBool(L, "reversing", ra3Ai && ra3Ai->isRA3ReverseMove() != FALSE);
	}
	const Bool transformed = RA3WeaponStatuses::isOn(o, "TRANSFORMATION_TOGGLE_STATE");
	setBool(L, "transformed", transformed != FALSE);
	RA3UIData::ObjectHelp objHelp;
	const bool hasObjHelp = RA3UIData::objectHelp(o->getTemplate()->getName().str(), objHelp);
	AsciiString shown;
	shown.translate(o->getTemplate()->getDisplayName());
	if (transformed && hasObjHelp && !objHelp.displayNameTransformed.empty() && TheGameText)
	{
		Bool exists = FALSE;
		const UnicodeString u = TheGameText->fetch(objHelp.displayNameTransformed.c_str(), &exists);
		if (exists)
			shown.translate(u);
	}
	setString(L, "displayName", shown.str());
	{
		const char *cc3HudOld = getenv("CSE_CC3_TACTICAL_HUD_OLD");
		const bool cc3Hud = Sage::tiberiumGame() && !(cc3HudOld && cc3HudOld[0] == '1');
		std::string img = (transformed && hasObjHelp && !objHelp.buttonImageTransformed.empty())
			? objHelp.buttonImageTransformed : std::string(RA3GameObjectTemplate::of(o->getTemplate()).getButtonImageName().str());
		if (cc3Hud && img.empty() && hasObjHelp)
			img = !objHelp.buttonImage.empty() ? objHelp.buttonImage : objHelp.selectPortrait;
		if (!img.empty())
			setString(L, "image", img.c_str());
		std::string port = (transformed && hasObjHelp && !objHelp.selectPortraitTransformed.empty())
			? objHelp.selectPortraitTransformed : std::string(RA3GameObjectTemplate::of(o->getTemplate()).getPortraitName().str());
		if (cc3Hud && port.empty() && hasObjHelp)
			port = !objHelp.selectPortrait.empty() ? objHelp.selectPortrait : objHelp.buttonImage;
		if (!port.empty())
			setString(L, "portrait", port.c_str());
		if (hasObjHelp)
		{
			const std::string &td = (transformed && !objHelp.typeDescriptionTransformed.empty())
				? objHelp.typeDescriptionTransformed : objHelp.typeDescription;
			if (!td.empty())
				setString(L, "typeDescription", td.c_str());
			const std::string &desc = (transformed && !objHelp.descriptionTransformed.empty())
				? objHelp.descriptionTransformed : objHelp.description;
			if (!desc.empty())
				setString(L, "description", desc.c_str());
			if (!objHelp.unitTypeIcon.empty())
				setString(L, "unitTypeIcon", objHelp.unitTypeIcon.c_str());
			if (!objHelp.unitTypeIconImage.empty())
				setString(L, "unitTypeIconImage", objHelp.unitTypeIconImage.c_str());
		}
	}
	// CustomSageEngine (E182 12-07, the interface package no. 6: claude_docs/pkg_ui_1206.md) the rows Red Alert 3 draws under its health bar,
	// as the local player sees them ("bars": { kind ("production", "cargo", "ammoBar", "ammoPips"), queue, ratio, clip, left }:
	// RA3UIData::overheadRows, 5282A0 / 528500 / 528680, E2); an ore node's ore left ("ore": { left, max }, money: the selection
	// panel's, B207C0); a miner's load ("load": { now, max }); the panel's ammo ("ammo": { clip, left }: B20C90)
	{
		std::vector<RA3UIData::BarRow> rows;
		RA3UIData::overheadRows(o, rows);
		static const char *const KINDS[] = {"production", "cargo", "ammoBar", "ammoPips", "unpack"};
		lua_createtable(L, static_cast<int>(rows.size()), 0);
		for (size_t k = 0; k < rows.size(); ++k)
		{
			const RA3UIData::BarRow &r = rows[k];
			lua_createtable(L, 0, 5);
			setString(L, "kind", KINDS[r.kind]);
			if (const char *q = RA3UIData::queueTypeName(r.queue))
				setString(L, "queue", q);
			setNumber(L, "ratio", r.ratio);
			if (r.kind == RA3UIData::BarRow::AMMO_BAR || r.kind == RA3UIData::BarRow::AMMO_PIPS)
			{
				setInteger(L, "clip", r.clip);
				setInteger(L, "left", r.left);
			}
			lua_rawseti(L, -2, static_cast<lua_Integer>(k + 1));
		}
		lua_setfield(L, -2, "bars");
		int a = 0, b = 0;
		if (RA3UIData::oreLeft(o, a, b))
		{
			lua_createtable(L, 0, 2);
			setInteger(L, "left", a);
			setInteger(L, "max", b);
			lua_setfield(L, -2, "ore");
		}
		if (RA3UIData::minerLoad(o, a, b))
		{
			lua_createtable(L, 0, 2);
			setInteger(L, "now", a);
			setInteger(L, "max", b);
			lua_setfield(L, -2, "load");
		}
		if (RA3UIData::panelAmmo(o, a, b))
		{
			lua_createtable(L, 0, 2);
			setInteger(L, "clip", a);
			setInteger(L, "left", b);
			lua_setfield(L, -2, "ammo");
		}
	}
	// CustomSageEngine (E231 12-12, UI-4: the playtest 12-09 issues 36, 3, 4) its HealthBarTemplate's Length ("healthBar": 0 none), whether a
	// hover with no order's cursor outlines it white ("hoverWhite"), its selection flash now ("flash": 0 none, the peak 0.25), as the
	// drawing takes them (the switches' answers: RA3UIData)
	setInteger(L, "healthBar", RA3UIData::healthBarLength(o));
	setBool(L, "hoverWhite", RA3UIData::hoverOutlined(o));
	{
		float flash[3] = {0.0f, 0.0f, 0.0f};
		setNumber(L, "flash", o->getDrawable() && RA3UIData::selectionFlash(o->getDrawable(), flash) ? flash[0] : 0.0f);
	}
	// CustomSageEngine (E243 12-13, V1 CREATE_FX) its onCreate effects ("createFx": 0 not looked at yet, 1 none played, 2 played; -1 no drawable)
	setInteger(L, "createFx", o->getDrawable() ? RA3DrawableExtension::createFXState(o->getDrawable()) : -1);
	setBool(L, "locomotorTaxiing", o->getDrawable() && RA3DrawableExtension::getDrawConditions(o->getDrawable()).test(MODELCONDITION_LOCOMOTOR_TAXIING));
	{
		Real droneShieldRatio = 0.0f;
		if (RA3AttachUpdate::activeAbsorbDroneRatioOf(o, droneShieldRatio))
			setNumber(L, "droneShieldRatio", droneShieldRatio);
		Real shieldRatio = 0.0f;
		if (RA3ShieldSphereUpdate::activeShieldRatioOf(o, shieldRatio))
			setNumber(L, "shieldRatio", shieldRatio);
		const char *tbOld = CSE_LOGIC_ENV("CSE_RA3_TIMEBOMB_BAR_OLD");
		const Int tbBit = RA3GameObjectTemplate::kindOfBit("TIME_BOMB");
		if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		    !(tbOld != nullptr && tbOld[0] == '1') && o->getTemplate() && RA3GameObjectTemplate::of(o->getTemplate()).hasKindOf() &&
		    tbBit >= 0 && RA3GameObjectTemplate::of(o->getTemplate()).hasKindOfBit(tbBit))
		{
			if (const RA3LifetimeUpdate *lu = RA3LifetimeUpdate::of(o))
				setNumber(L, "timeBombRatio", lu->getLifetimeProgress());
		}
	}
	pushPowers(L, o);
	lua_setfield(L, -2, "powers");
	// (multi-game 1.3.4) a Command & Conquer 3 squad: its members (IDs); a member: its squad
	if (const RA3HordeContain *horde = RA3HordeContain::of(o))
	{
		lua_createtable(L, horde->getMemberCount(), 0);
		for (Int i = 0; i < horde->getMemberCount(); ++i)
		{
			lua_pushinteger(L, static_cast<lua_Integer>(horde->getMember(i)));
			lua_rawseti(L, -2, i + 1);
		}
		lua_setfield(L, -2, "members");
	}
	if (const Object *squad = RA3HordeMemberUpdate::squadOf(o))
		setInteger(L, "squad", static_cast<lua_Integer>(squad->getID()));
	return 1;
}

/// (multi-game 1.3.4) game.mousedOver(): the object the interface takes to be under the mouse (a squad's member's: the
/// squad), nil for none
int gMousedOver(lua_State *L)
{
	const Drawable *d = TheInGameUI && TheGameClient ? TheGameClient->findDrawableByID(TheInGameUI->getMousedOverDrawableID()) : nullptr;
	if (d && d->getObject())
		lua_pushinteger(L, static_cast<lua_Integer>(d->getObject()->getID()));
	else
		lua_pushnil(L);
	return 1;
}

/// (R11.4) game.cursor(): the mouse cursor shown now, by its INI name ("AttackObj", "Move", "CaptureBuilding"...), nil
/// for none
int gCursor(lua_State *L)
{
	const char *name = TheMouse ? Mouse::getCursorName(TheMouse->getMouseCursor()) : nullptr;
	if (name)
		lua_pushstring(L, name);
	else
		lua_pushnil(L);
	return 1;
}

int gObjects(lua_State *L)
{
	const char *tname = nullptr;
	lua_Integer owner = -1;
	bool nearby = false;
	lua_Number x = 0, y = 0, radius = 0;
	if (lua_istable(L, 1))
	{
		if (lua_getfield(L, 1, "template") == LUA_TSTRING)
			tname = lua_tostring(L, -1);
		lua_pop(L, 1);
		if (lua_getfield(L, 1, "owner") == LUA_TNUMBER)
			owner = lua_tointeger(L, -1);
		lua_pop(L, 1);
		const int tx = lua_getfield(L, 1, "x");
		const int ty = lua_getfield(L, 1, "y");
		const int tr = lua_getfield(L, 1, "radius");
		if (tx == LUA_TNUMBER && ty == LUA_TNUMBER && tr == LUA_TNUMBER)
		{
			nearby = true;
			x = lua_tonumber(L, -3);
			y = lua_tonumber(L, -2);
			radius = lua_tonumber(L, -1);
		}
		lua_pop(L, 3);
	}
	const AsciiString wanted(tname ? tname : "");
	lua_newtable(L);
	lua_Integer n = 0;
	for (Object *o = TheGameLogic ? TheGameLogic->getFirstObject() : nullptr; o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead())
			continue;
		if (tname && o->getTemplate()->getName().compareNoCase(wanted) != 0)
			continue;
		if (owner >= 0 && (!o->getControllingPlayer() || o->getControllingPlayer()->getPlayerIndex() != owner))
			continue;
		if (nearby)
		{
			const lua_Number dx = o->getPosition()->x - x, dy = o->getPosition()->y - y;
			if (dx * dx + dy * dy > radius * radius)
				continue;
		}
		lua_pushinteger(L, static_cast<lua_Integer>(o->getID()));
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

/// (R10.11) game.canEnter(unit, target) -> whether the unit may get into it now as the player orders it (an engineer:
/// a tech building to take, a building to repair; infantry: a house to garrison; a transport)
int gCanEnter(lua_State *L)
{
	Object *unit = objectArg(L, 1);
	Object *target = objectArg(L, 2);
	lua_pushboolean(L, unit && target && TheActionManager &&
	                   TheActionManager->canEnterObject(unit, target, CMD_FROM_PLAYER, CHECK_CAPACITY));
	return 1;
}

int gSelection(lua_State *L)
{
	lua_newtable(L);
	lua_Integer n = 0;
	const DrawableList *list = TheInGameUI ? TheInGameUI->getAllSelectedDrawables() : nullptr;
	if (list)
		for (DrawableList::const_iterator it = list->begin(); it != list->end(); ++it)
			if (*it && (*it)->getObject())
			{
				lua_pushinteger(L, static_cast<lua_Integer>((*it)->getObject()->getID()));
				lua_rawseti(L, -2, ++n);
			}
	return 1;
}

int gCommands(lua_State *L)
{
	Object *o = objectArg(L, 1);
	lua_newtable(L);
	if (!o || !TheRA3LogicCommandSetStore)
		return 1;
	const RA3LogicCommandSet *set = TheRA3LogicCommandSetStore->findForObject(o);
	if (!set)
		return 1;
	Sage::ScopedGame sg(SageAssetManager::gameForEngineName(o->getTemplate()->getName().str()));
	Player *owner = o->getControllingPlayer();
	lua_Integer n = 0;
	// (AB7070, AD4740, 83EA70, E1) what a map's scripts do not allow stays in its place, a lock on its button (UICommandButton's LockedImage of its
	// owner's faction), and cannot be pressed. CSE_RA3_LOCKED_BUTTONS_OLD=1: it is not there, as before
	const Bool showsLocked = RA3ObjectExtension::isNew( getenv("CSE_RA3_LOCKED_BUTTONS_OLD") );
	for (Int i = 0; i < set->getCommandCount(); ++i)
	{
		const RA3LogicCommand *cmd = set->getCommand(i);
		if (!cmd)
			continue;
		const RA3LogicCommandType type = cmd->getCommandType();
		const ThingTemplate *t = cmd->isUnitOrStructureBuild() ? cmd->getThingTemplate() : nullptr;
		const RA3UpgradeTemplate *u = cmd->isUpgradeResearch() ? cmd->getUpgradeTemplate() : nullptr;
		const char *kind = nullptr;
		const char *why = nullptr;
		Bool locked = FALSE;
		Int cost = 0;
		std::string name;
		if ((type == RA3_LOGIC_COMMAND_CONSTRUCTION_YARD_CONSTRUCT || type == RA3_LOGIC_COMMAND_DOZER_CONSTRUCT) && t)
		{
			locked = owner && RA3Scripts::hasRA3Scripts() && !RA3Scripts::isBuildingAllowedForPlayer(owner, t);
			if (locked && !showsLocked)
				continue;
			// a construction yard's building: as RA3ConstructionQueue::start would take it now
			kind = "building";
			name = t->getName().str();
			cost = owner ? t->calcCostToBuild(owner) : 0;
			const RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o);
			why = cq ? cq->whyNot(t) : "not a construction yard";
			const char *eggUiOld = getenv("CSE_RA3_EGG_QUEUE_UI_OLD");
			if (!why && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(eggUiOld && eggUiOld[0] == '1'))
			{
				const AsciiString &qt = RA3GameObjectTemplate::of(t).getQueueType();
				if (qt == "MAIN_STRUCTURE" || qt == "OTHER_STRUCTURE")
					for (const RA3ProductionUpdate *pu : RA3ProductionUpdate::queuesOf(o))
						for (const ProductionEntry *pe = pu->firstProduction(); pe; pe = pu->nextProduction(pe))
							if ((pe->getProductionType() == PRODUCTION_UNIT && pe->getProductionObject() && RA3GameObjectTemplate::of(pe->getProductionObject()).getQueueType() == qt) ||
							    (pe->getProductionType() == PRODUCTION_UPGRADE && qt == "MAIN_STRUCTURE"))
							{
								why = "its queue is busy";
								break;
							}
			}
		}
		else if (type == RA3_LOGIC_COMMAND_UNIT_BUILD && t)
		{
			locked = owner && RA3Scripts::hasRA3Scripts() && !RA3Scripts::isBuildingAllowedForPlayer(owner, t);
			if (locked && !showsLocked)
				continue;
			kind = "unit";
			name = t->getName().str();
			cost = owner ? t->calcCostToBuild(owner) : 0;
			static const char *const CAN[] = {nullptr, "no command or prerequisite", "no money", "factory disabled",
			                                  "queue full", "no parking place", "as many as allowed"};
			const CanMakeType can = TheBuildAssistant->canMakeUnit(o, t);
			why = static_cast<unsigned>(can) < 7 ? CAN[can] : "it cannot";
			const char *eggUiOld = getenv("CSE_RA3_EGG_QUEUE_UI_OLD");
			if (!why && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(eggUiOld && eggUiOld[0] == '1'))
			{
				const AsciiString &qt = RA3GameObjectTemplate::of(t).getQueueType();
				if (qt == "MAIN_STRUCTURE" || qt == "OTHER_STRUCTURE")
				{
					if (const RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o))
						for (Int qi = 0; qi < cq->queueCount(); ++qi)
							if (cq->queueName(qi) == qt && cq->queueWhat(qi, nullptr, nullptr, TRUE) != nullptr)
							{
								why = "its queue is busy";
								break;
							}
					if (!why)
						for (const RA3ProductionUpdate *pu : RA3ProductionUpdate::queuesOf(o))
							for (const ProductionEntry *pe = pu->firstProduction(); pe; pe = pu->nextProduction(pe))
								if ((pe->getProductionType() == PRODUCTION_UNIT && pe->getProductionObject() && RA3GameObjectTemplate::of(pe->getProductionObject()).getQueueType() == qt) ||
								    (pe->getProductionType() == PRODUCTION_UPGRADE && qt == "MAIN_STRUCTURE"))
								{
									why = "its queue is busy";
									break;
								}
				}
			}
		}
		else if (cmd->isUpgradeResearch() && u)
		{
			locked = owner && RA3Scripts::hasRA3Scripts() && !RA3Scripts::isUpgradeAllowedForPlayer(owner, u);
			if (locked && !showsLocked)
				continue;
			kind = "upgrade";
			name = u->getUpgradeName().str();
			cost = owner ? u->calcCostToBuild(owner) : 0;
			const Bool had = u->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER ? (owner && RA3Player::of(owner)->hasRA3UpgradeComplete(u)) : RA3ObjectExtension::hasUpgrade(o, u);
			// (2026-10-30, the user's Advanced Clearance) an object upgrade is being researched while this one's queue has
			// it: the player's mark of it stays after a cancel (ProductionUpdate::cancelUpgrade clears a player
			// upgrade's only), and the button was grey for the rest of the game; and what it needs (allows: a
			// refinery), grey before. CSE_RA3_UPGRADE_BUTTON_OLD=1: as before
			static const bool buttonOld = getenv("CSE_RA3_UPGRADE_BUTTON_OLD") && getenv("CSE_RA3_UPGRADE_BUTTON_OLD")[0] == '1';
			const RA3ProductionUpdate *ra3Pu = RA3ProductionUpdate::upgradeQueueOf(o);
			const Bool researching = buttonOld || u->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER ? (owner && RA3Player::of(owner)->hasRA3UpgradeInProduction(u))
			                                                                                     : (ra3Pu && ra3Pu->isRA3UpgradeInQueue(u));
			why = had ? "already had" : !RA3ObjectExtension::canProduceUpgrade(o, u) ? "no button for it"
			    : researching ? "being researched"
			    : !buttonOld && !u->allows(o) ? "no prerequisite"
			    // (rules 4, E83 11-29, UG-1) not grey for the money when it is paid for as it is made (ABB360, E1: a unit's button looks
			    // at the money only for what takes no BuildTime; the upgrades' own button was not found: not ABB6F0, not ABBA10)
			    : owner && !RA3ProductionUpdate::upgradePaysAsBuilt(o) && cost > static_cast<Int>(owner->getMoney()->countMoney()) ? "no money" : nullptr;
			// CustomSageEngine (E227 12-11, UI-2: the playtest 12-09 issues 13 / 15, Q13 E3: the yard's upgrade grey while it builds) not
			// while its producer cannot take it now: a construction yard's main queue busy (building, held or built and waiting:
			// RA3ConstructionQueue::mainBusy, which MSG_RA3_RESEARCH refuses, RA3Commands.cpp, E2), its production queue full
			// (RA3ProductionUpdate::canQueueRA3Upgrade). CSE_RA3_UPGRADE_BUTTON_BUSY_OLD=1: not looked at, as before
			static const bool busyOld = getenv("CSE_RA3_UPGRADE_BUTTON_BUSY_OLD") && getenv("CSE_RA3_UPGRADE_BUTTON_BUSY_OLD")[0] == '1';
			const char *gateOld = getenv("CSE_RA3_UNPACK_PROD_GATE_OLD");
			if (!why && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(gateOld && gateOld[0] == '1'))
			{
				const RA3StructureUnpackUpdate *upk = RA3StructureUnpackUpdate::of(o);
				const RA3StructureSellUpdate *sl = RA3StructureSellUpdate::of(o);
				if (o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || o->testStatus(OBJECT_STATUS_SOLD) ||
				    (upk && upk->isActive()) || (sl && sl->isSelling()))
					why = "factory disabled";
			}
			if (!why && !busyOld)
			{
				const RA3ConstructionQueue *ucq = RA3ConstructionQueue::of(o);
				if (ucq && ucq->mainBusy())
					why = "its queue is busy";
				else if (ra3Pu && ra3Pu->canQueueRA3Upgrade(u) != CANMAKE_OK)
					why = "queue full";
			}
		}
		if (!kind)
			continue;
		if (locked)
			why = "locked";
		lua_createtable(L, 0, 7);
		setString(L, "kind", kind);
		setString(L, "name", name.c_str());
		if (t && strcmp(kind, "upgrade") != 0)	// (a building or a unit: its page, its button's image; R7.6)
		{
			if (!RA3GameObjectTemplate::of(t).getQueueType().isEmpty())
				setString(L, "queue", RA3GameObjectTemplate::of(t).getQueueType().str());
			if (!RA3GameObjectTemplate::of(t).getButtonImageName().isEmpty())
				setString(L, "image", RA3GameObjectTemplate::of(t).getButtonImageName().str());
			else
			{
				const char *cc3HudOld = getenv("CSE_CC3_TACTICAL_HUD_OLD");
				if (Sage::tiberiumGame() && !(cc3HudOld && cc3HudOld[0] == '1'))
				{
					RA3UIData::ObjectHelp th;
					if (RA3UIData::objectHelp(t->getName().str(), th))
					{
						const std::string &bimg = !th.buttonImage.empty() ? th.buttonImage : th.selectPortrait;
						if (!bimg.empty())
							setString(L, "image", bimg.c_str());
					}
				}
			}
		}
		else
		{
			const char *cbCmd = cmd->getRawName().str();
			if (cbCmd && *cbCmd)
			{
				// (an upgrade: its button's image, from its LogicCommand's button)
				RA3UIData::Command rc;
				bool setUpgImg = false;
				if (RA3UIData::command(cbCmd, rc) && !rc.states.empty() && !rc.states[0].image.empty())
				{
					setString(L, "image", rc.states[0].image.c_str());
					setUpgImg = true;
				}
				if (!setUpgImg && u)
				{
					const char *cc3HudOld = getenv("CSE_CC3_TACTICAL_HUD_OLD");
					if (Sage::tiberiumGame() && !(cc3HudOld && cc3HudOld[0] == '1'))
					{
						RA3UIData::UpgradeHelp uh;
						if (RA3UIData::upgradeHelp(u->getUpgradeName().str(), uh) && !uh.iconImage.empty())
							setString(L, "image", uh.iconImage.c_str());
					}
				}
				// CustomSageEngine (E182 12-07, the interface package: PT6-C1) its tooltip's texts (its button's state: string keys) and research
				// time (seconds)
				if (!rc.states.empty())
				{
					setString(L, "title", rc.states[0].title.c_str());
					setString(L, "description", rc.states[0].description.c_str());
					setString(L, "typeDescription", rc.states[0].typeDescription.c_str());
				}
				if (u && owner)
					setNumber(L, "buildTime", u->calcTimeToBuild(owner) / static_cast<lua_Number>(LOGICFRAMES_PER_SECOND));
			}
			const char *upgUiOld = getenv("CSE_RA3_UPGRADE_UI_EVA_BAR_OLD");
			if (u && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(upgUiOld && upgUiOld[0] == '1'))
			{
				// 0x00AD8B50 -> 0x00AD8BC0 -> 0x00ACE630 -> 0x00AC81B0 (E1 + E2): NeededUpgrade first, RequiredObject second
				const std::vector<AsciiString> &needUpg = u->getGameDependency().getNeededUpgrades();
				const std::vector<AsciiString> &reqObj = u->getGameDependency().getRequiredObjects();
				if (!needUpg.empty() || !reqObj.empty())
				{
					Sage::ScopedGame sg(gameForPlayerOrName(owner, u->getUpgradeName().str()));
					lua_createtable(L, static_cast<int>(needUpg.size() + reqObj.size()), 0);
					lua_Integer pn = 0;
					Bool allMet = TRUE;
					for (const AsciiString &nuAsc : needUpg)
					{
						const RA3UpgradeTemplate *nu = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(nuAsc) : nullptr;
						Bool met = FALSE;
						if (nu)
						{
							if (nu->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER)
								met = owner && RA3Player::of(owner)->hasRA3UpgradeComplete(nu);
							else
								met = RA3ObjectExtension::hasUpgrade(o, nu);
						}
						if (!met)
							allMet = FALSE;
						RA3UIData::UpgradeHelp nuh;
						lua_createtable(L, 0, 3);
						setString(L, "name", nuAsc.str());
						if (RA3UIData::upgradeHelp(nuAsc.str(), nuh) && !nuh.displayName.empty())
							setString(L, "key", nuh.displayName.c_str());
						else if (nu && nu->getDisplayName().isNotEmpty())
							setString(L, "key", nu->getDisplayName().str());
						setBool(L, "met", met != FALSE);
						lua_rawseti(L, -2, ++pn);
					}
					for (const AsciiString &roAsc : reqObj)
					{
						const ThingTemplate *pt = TheThingFactory ? TheThingFactory->findTemplate(roAsc, FALSE) : nullptr;
						Int count = 0;
						if (owner && pt)
							RA3Player::of(owner)->ra3DepCountObjects(1, &pt, &count, TRUE, TRUE);
						const Bool met = count >= 1;
						if (!met)
							allMet = FALSE;
						RA3UIData::ObjectHelp roh;
						AsciiString shownName;
						if (pt)
							shownName.translate(pt->getDisplayName());
						lua_createtable(L, 0, 4);
						setString(L, "name", roAsc.str());
						if (RA3UIData::objectHelp(roAsc.str(), roh) && !roh.displayName.empty())
							setString(L, "key", roh.displayName.c_str());
						setString(L, "displayName", pt && shownName.isNotEmpty() ? shownName.str() : roAsc.str());
						setBool(L, "met", met != FALSE);
						lua_rawseti(L, -2, ++pn);
					}
					lua_setfield(L, -2, "prerequisites");
					setBool(L, "prereqMet", allMet != FALSE);
				}
			}
		}
		setInteger(L, "cost", cost);
		setBool(L, "available", why == nullptr);
		if (why)
			setString(L, "why", why);
		if (locked)
		{
			setBool(L, "locked", true);
			const std::string image = RA3TacticalUIData::lockedImageOf(Sage::baseSideName(owner->getSide().str()));
			if (!image.empty())
				setString(L, "image", image.c_str());
		}
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

int gQueue(lua_State *L)
{
	Object *o = objectArg(L, 1);
	lua_newtable(L);
	ProductionUpdateInterface *pu = o ? o->getProductionUpdateInterface() : nullptr;
	if (!pu)
		return 1;
	lua_Integer n = 0;
	for (const RA3ProductionUpdate *each : RA3ProductionUpdate::queuesOf(o))
	for (const ProductionEntry *e = each->firstProduction(); e; e = each->nextProduction(e))
	{
		const bool unit = e->getProductionType() == PRODUCTION_UNIT;
		const RA3UpgradeTemplate *ra3Upg = unit ? nullptr : RA3ProductionUpdate::getEntryRA3Upgrade(e);
		lua_createtable(L, 0, 5);
		setString(L, "kind", unit ? "unit" : "upgrade");
		setString(L, "name", unit ? (e->getProductionObject() ? e->getProductionObject()->getName().str() : "?")
		                          : (ra3Upg ? ra3Upg->getUpgradeName().str() : "?"));
		if (unit && e->getProductionObject() && !RA3GameObjectTemplate::of(e->getProductionObject()).getQueueType().isEmpty())
			setString(L, "queue", RA3GameObjectTemplate::of(e->getProductionObject()).getQueueType().str());
		setNumber(L, "progress", e->getPercentComplete() / 100.0);
		setBool(L, "held", RA3ProductionUpdate::isEntryOnHold(e) != FALSE);
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

/// (rules 4, E90 11-29, R42C-9b) game.holdByType() -> true when a unit's button holds and goes on by its type, the game deciding
/// (the right click: every one of them not done on hold, or, none left to hold, the last taken off; the left click: those on
/// hold go on first, none queued then: RA3ProductionUpdate::holdByType); false under CSE_RA3_PROD_HOLD_SKIP_OLD=1
int gHoldByType(lua_State *L)
{
	lua_pushboolean(L, RA3ProductionUpdate::holdByType() ? 1 : 0);
	return 1;
}
int gConstruction(lua_State *L)
{
	Object *o = objectArg(L, 1);
	lua_newtable(L);
	const RA3ConstructionQueue *cq = o ? RA3ConstructionQueue::of(o) : nullptr;
	if (!cq)
		return 1;
	for (Int i = 0; i < cq->queueCount(); ++i)
	{
		Real progress = 0;
		Bool held = FALSE;
		const ThingTemplate *what = cq->queueWhat(i, &progress, &held, TRUE);	// (rules 4, E134: one unpacking, its entry kept)
		lua_createtable(L, 0, 5);
		setString(L, "queue", cq->queueName(i).str());
		if (what)
			setString(L, "name", what->getName().str());
		setNumber(L, "progress", progress);
		setBool(L, "ready", what && progress >= 1.0f);
		setBool(L, "held", what && held);
		lua_rawseti(L, -2, i + 1);
	}
	return 1;
}

/// (R7.8 (2)) the height of what is seen there: the sea where it is over the ground, else the ground
Real surface(Real x, Real y)
{
	if (!TheTerrainLogic)
		return 0.0f;
	const Real g = TheTerrainLogic->getGroundHeight(x, y);
	Real seaZ = 0;
	return TheTerrainLogic->isUnderwater(x, y, &seaZ) && seaZ > g ? seaZ : g;
}

int gPick(lua_State *L)
{
	// a point of the window: the ground there, and what selectable is there
	ICoord2D p;
	p.x = static_cast<Int>(luaL_checknumber(L, 1));
	p.y = static_cast<Int>(luaL_checknumber(L, 2));
	lua_createtable(L, 0, 5);
	Coord3D w;
	if (TheTacticalView && TheTacticalView->screenToTerrain(&p, &w))
	{
		// (R7.8 (2)) where the sea is over the ground the point is on the sea, as the player sees it: where the view's
		// ray crosses it
		Real seaZ = 0;
		Bool sea = FALSE;
		if (TheTerrainLogic && TheTerrainLogic->isUnderwater(w.x, w.y, &seaZ))
		{
			if (seaZ > w.z)
			{
				Coord3D s;
				Real there = 0;
				if (TheTacticalView->screenToWorldAtZ(&p, &s, seaZ) != PlaneClass::NO_INTERSECTION &&
				    TheTerrainLogic->isUnderwater(s.x, s.y, &there) && there > TheTerrainLogic->getGroundHeight(s.x, s.y))
				{
					w = s;
					w.z = there;
					sea = TRUE;
				}
			}
			else
			{
				const char *waterOld = CSE_LOGIC_ENV("CSE_RA3_SCREEN_TO_TERRAIN_WATER_OLD");
				if (RA3Pathfinder::ra3Rules4Game() && !(waterOld != nullptr && waterOld[0] == '1') &&
				    fabsf(w.z - seaZ) <= 0.05f)
				{
					sea = TRUE;
				}
			}
		}
		setNumber(L, "x", w.x);
		setNumber(L, "y", w.y);
		setNumber(L, "z", w.z);
		setBool(L, "water", sea != FALSE);
	}
	Drawable *d = TheTacticalView ? TheTacticalView->pickDrawable(&p, FALSE, PICK_TYPE_SELECTABLE) : nullptr;
	if (d && d->getObject())
		setInteger(L, "object", static_cast<lua_Integer>(d->getObject()->getID()));
	return 1;
}

/// CustomSageEngine (E229 12-11, UI-3: the playtest 12-09 issue 49) CSE_RA3_WALL_DRAG_OLD=1: game.template's wallLine false (the build bar
/// puts a wall piece down alone, as before)
bool wallDragOn()
{
	if (RA3WallPiece::wallBuilderConnectOn())
		return false;
	const char *v = getenv("CSE_RA3_WALL_DRAG_OLD");
	return !(v && v[0] == '1');
}

int gTemplate(lua_State *L)
{
	const ThingTemplate *t = templateArg(L, 1);
	if (!t)
	{
		lua_pushnil(L);
		return 1;
	}
	Sage::ScopedGame sg(SageAssetManager::gameForEngineName(t->getName().str()));
	Player *me = localPlayer();
	lua_createtable(L, 0, 12);
	setString(L, "name", t->getName().str());
	AsciiString shown;
	shown.translate(t->getDisplayName());
	setString(L, "displayName", shown.str());
	setInteger(L, "cost", me ? t->calcCostToBuild(me) : 0);
	setNumber(L, "buildTime", me ? t->calcTimeToBuild(me) / static_cast<lua_Number>(LOGICFRAMES_PER_SECOND) : 0);
	if (!RA3GameObjectTemplate::of(t).getQueueType().isEmpty())
		setString(L, "queue", RA3GameObjectTemplate::of(t).getQueueType().str());
	if (!RA3GameObjectTemplate::of(t).getButtonImageName().isEmpty())
		setString(L, "image", RA3GameObjectTemplate::of(t).getButtonImageName().str());
	if (!RA3GameObjectTemplate::of(t).getPortraitName().isEmpty())
		setString(L, "portrait", RA3GameObjectTemplate::of(t).getPortraitName().str());
	setBool(L, "structure", t->isKindOf(KINDOF_STRUCTURE) != FALSE);
	setBool(L, "infantry", t->isKindOf(KINDOF_INFANTRY) != FALSE);
	setBool(L, "vehicle", t->isKindOf(KINDOF_VEHICLE) != FALSE);
	setBool(L, "aircraft", t->isKindOf(KINDOF_AIRCRAFT) != FALSE);
	setBool(L, "ship", RA3GameObjectTemplate::isNamedKindOf(t, "SHIP") != FALSE);
	setNumber(L, "placementAngle", t->getPlacementViewAngle() * DEGREES);	// (R10.12)
	setInteger(L, "subGroupPriority", RA3GameObjectTemplate::of(t).getSubGroupPriority());	// (R11.3)
	// CustomSageEngine (E229 12-11, UI-3: the playtest 12-09 issue 49) a wall piece (RA3WallPiece): the build bar puts it down along a line
	// (pressed, dragged, released: game.wallGhost, game.placeWall); false under CSE_RA3_WALL_DRAG_OLD=1
	setBool(L, "wallLine", wallDragOn() && RA3WallPiece::dataOf(t) != nullptr);
	// (R11.3) its unit profile: the movie and its narration
	if (!RA3GameObjectTemplate::of(t).getUnitIntroVideo().isEmpty())
		setString(L, "unitIntro", RA3GameObjectTemplate::of(t).getUnitIntroVideo().str());
	if (!RA3GameObjectTemplate::of(t).getUnitIntroAudio().isEmpty())
		setString(L, "unitIntroAudio", RA3GameObjectTemplate::of(t).getUnitIntroAudio().str());
	// CustomSageEngine (E182 12-07, the interface package: PT6-C1, R47D-12) what its tooltip shows (RA3UIData::objectHelp, read from the
	// asset: string keys, the interface looks them up): typeDescription, description, energy (EnergyProduction); prerequisites
	// (GameDependency: { name, displayName (an object's) or key (an upgrade's string key), met: the local player has it now });
	// prereqMet: every ProductionPrerequisite of the template is met for the local player (isSatisfied)
	{
		RA3UIData::ObjectHelp help;
		if (RA3UIData::objectHelp(t->getName().str(), help))
		{
			const char *cc3HudOld = getenv("CSE_CC3_TACTICAL_HUD_OLD");
			if (Sage::tiberiumGame() && !(cc3HudOld && cc3HudOld[0] == '1'))
			{
				if (RA3GameObjectTemplate::of(t).getButtonImageName().isEmpty())
				{
					const std::string &bimg = !help.buttonImage.empty() ? help.buttonImage : help.selectPortrait;
					if (!bimg.empty())
						setString(L, "image", bimg.c_str());
				}
				if (RA3GameObjectTemplate::of(t).getPortraitName().isEmpty())
				{
					const std::string &pimg = !help.selectPortrait.empty() ? help.selectPortrait : help.buttonImage;
					if (!pimg.empty())
						setString(L, "portrait", pimg.c_str());
				}
			}
			if (!help.typeDescription.empty())
				setString(L, "typeDescription", help.typeDescription.c_str());
			if (!help.description.empty())
				setString(L, "description", help.description.c_str());
			if (!help.displayNameTransformed.empty())
			{
				if (TheGameText)
				{
					Bool ex = FALSE;
					const UnicodeString ut = TheGameText->fetch(help.displayNameTransformed.c_str(), &ex);
					if (ex)
					{
						AsciiString tr;
						tr.translate(ut);
						setString(L, "displayNameTransformed", tr.str());
					}
					else
						setString(L, "displayNameTransformed", help.displayNameTransformed.c_str());
				}
				else
					setString(L, "displayNameTransformed", help.displayNameTransformed.c_str());
			}
			if (!help.typeDescriptionTransformed.empty())
				setString(L, "typeDescriptionTransformed", help.typeDescriptionTransformed.c_str());
			if (!help.descriptionTransformed.empty())
				setString(L, "descriptionTransformed", help.descriptionTransformed.c_str());
			if (!help.buttonImageTransformed.empty())
				setString(L, "imageTransformed", help.buttonImageTransformed.c_str());
			if (!help.selectPortraitTransformed.empty())
				setString(L, "portraitTransformed", help.selectPortraitTransformed.c_str());
			if (!help.unitTypeIcon.empty())
				setString(L, "unitTypeIcon", help.unitTypeIcon.c_str());
			if (!help.unitTypeIconImage.empty())
				setString(L, "unitTypeIconImage", help.unitTypeIconImage.c_str());
			if (!help.displayUpgrades.empty())
			{
				lua_createtable(L, static_cast<int>(help.displayUpgrades.size()), 0);
				lua_Integer dn = 0;
				for (const std::string &uname : help.displayUpgrades)
				{
					const std::string engine = Sage::definitionPrefix() + uname;
					const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(engine.c_str()) : nullptr;
					RA3UIData::UpgradeHelp uh;
					lua_createtable(L, 0, 3);
					setString(L, "name", engine.c_str());
					if (RA3UIData::upgradeHelp(uname.c_str(), uh))
					{
						if (!uh.displayName.empty())
							setString(L, "key", uh.displayName.c_str());
						const char *cc3HudOld = getenv("CSE_CC3_TACTICAL_HUD_OLD");
						if (Sage::tiberiumGame() && !(cc3HudOld && cc3HudOld[0] == '1') && !uh.iconImage.empty())
							setString(L, "image", uh.iconImage.c_str());
					}
					setBool(L, "met", me && u && RA3Player::of(me)->hasRA3UpgradeComplete(u));
					lua_rawseti(L, -2, ++dn);
				}
				lua_setfield(L, -2, "displayUpgrades");
			}
			setInteger(L, "energy", help.energy);
			lua_newtable(L);
			lua_Integer n = 0;
			auto object = [&](const std::string &name)
			{
				const std::string engine = Sage::objectName(name);
				const ThingTemplate *pt = TheThingFactory ? TheThingFactory->findTemplate(AsciiString(engine.c_str()), FALSE) : nullptr;
				Int count = 0;
				if (me && pt)
					me->countObjectsByThingTemplate(1, &pt, TRUE, &count, TRUE);
				AsciiString shownName;
				if (pt)
					shownName.translate(pt->getDisplayName());
				lua_createtable(L, 0, 3);
				setString(L, "name", engine.c_str());
				setString(L, "displayName", pt ? shownName.str() : engine.c_str());
				setBool(L, "met", count > 0);
				lua_rawseti(L, -2, ++n);
			};
			for (const std::string &name : help.requiredObjects)
				object(name);
			for (const std::string &name : help.anyOfObjects)
				object(name);
			for (const std::string &name : help.neededUpgrades)
			{
				const std::string engine = Sage::definitionPrefix() + name;
				const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(engine.c_str()) : nullptr;
				RA3UIData::UpgradeHelp uh;
				lua_createtable(L, 0, 3);
				setString(L, "name", engine.c_str());
				if (RA3UIData::upgradeHelp(name.c_str(), uh) && !uh.displayName.empty())
					setString(L, "key", uh.displayName.c_str());
				setBool(L, "met", me && u && RA3Player::of(me)->hasRA3UpgradeComplete(u));
				lua_rawseti(L, -2, ++n);
			}
			lua_setfield(L, -2, "prerequisites");
		}
		Bool met = TRUE;
		if (me)
		{
			if (const RA3GameDependency *dep = RA3GameDependency::findForTemplate(t))
				met = dep->evaluateForPlayer(me);
		}
		setBool(L, "prereqMet", met != FALSE);
	}
	return 1;
}

/// CustomSageEngine (E182 12-07, the interface package: PT6-C4 / R47D-11) game.overlayIcons() -> UnitOverlayIconSettings' ammo pips (the
/// selection panel draws them as the heads-up rows do): { range (AmmoPipRange), scale (AmmoPipScale), pip, frame (the
/// PackedTextureImages' names), pipWidth, pipHeight, frameWidth, frameHeight (their pixels) }; nil without it
int gOverlayIcons(lua_State *L)
{
	const RA3UIData::OverlayIcons &icons = RA3UIData::overlayIcons();
	if (!icons.valid)
	{
		lua_pushnil(L);
		return 1;
	}
	lua_createtable(L, 0, 8);
	setInteger(L, "range", icons.ammoPipRange);
	setNumber(L, "scale", icons.ammoPipScale);
	const Sage::Asset *texture = nullptr;
	float r[4];
	if (RA3UIData::packedImage(icons.ammoPip, texture, r))
	{
		setString(L, "pip", icons.ammoPip->instanceName());
		setNumber(L, "pipWidth", r[2]);
		setNumber(L, "pipHeight", r[3]);
	}
	if (RA3UIData::packedImage(icons.ammoPipFrame, texture, r))
	{
		setString(L, "frame", icons.ammoPipFrame->instanceName());
		setNumber(L, "frameWidth", r[2]);
		setNumber(L, "frameHeight", r[3]);
	}
	return 1;
}

int gToScreen(lua_State *L)
{
	// a point of the world: where it is in the window (nil if it is not in the view)
	Coord3D w;
	w.x = static_cast<Real>(luaL_checknumber(L, 1));
	w.y = static_cast<Real>(luaL_checknumber(L, 2));
	w.z = lua_isnoneornil(L, 3) ? surface(w.x, w.y) : static_cast<Real>(luaL_checknumber(L, 3));
	ICoord2D p;
	if (!TheTacticalView || !TheTacticalView->worldToScreen(&w, &p))
	{
		lua_pushnil(L);
		return 1;
	}
	lua_pushinteger(L, p.x);
	lua_pushinteger(L, p.y);
	return 2;
}

int gLookAt(lua_State *L)
{
	// (R7.6) the camera over a place (the interface's: the radar, the scripts' clicks, Spacebar/Home jumps)
	if (!TheTacticalView)
		return fail(L, "no view");
	Coord3D at;
	at.x = static_cast<Real>(luaL_checknumber(L, 1));
	at.y = static_cast<Real>(luaL_checknumber(L, 2));
	at.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(at.x, at.y) : 0.0f;
	TheTacticalView->lookAt(&at);
	lua_pushboolean(L, 1);
	return 1;
}

int gCamera(lua_State *L)
{
	if (!TheTacticalView)
		return fail(L, "no view");
	if (lua_istable(L, 1))
	{
		lua_getfield(L, 1, "scrollBy");
		if (lua_istable(L, -1))
		{
			lua_rawgeti(L, -1, 1);
			lua_rawgeti(L, -2, 2);
			Coord2D delta;
			delta.x = static_cast<Real>(lua_tonumber(L, -2));
			delta.y = static_cast<Real>(lua_tonumber(L, -1));
			lua_pop(L, 2);
			TheTacticalView->userScrollBy(&delta);
		}
		lua_pop(L, 1);

		lua_getfield(L, 1, "angle");
		if (lua_isnumber(L, -1))
			TheTacticalView->userSetAngle(static_cast<Real>(lua_tonumber(L, -1)));
		lua_pop(L, 1);

		lua_getfield(L, 1, "zoom");
		if (lua_isnumber(L, -1))
			TheTacticalView->userZoom(static_cast<Real>(lua_tonumber(L, -1)));
		lua_pop(L, 1);

		lua_getfield(L, 1, "setZoom");
		if (lua_isnumber(L, -1))
			TheTacticalView->userSetZoom(static_cast<Real>(lua_tonumber(L, -1)));
		lua_pop(L, 1);
	}
	const Coord3D pos = TheTacticalView->getPosition();
	lua_createtable(L, 0, 7);
	setNumber(L, "x", pos.x);
	setNumber(L, "y", pos.y);
	setNumber(L, "z", pos.z);
	setNumber(L, "angle", TheTacticalView->getAngle());
	setNumber(L, "zoom", TheTacticalView->getZoom());
	setNumber(L, "height", TheTacticalView->getCurrentHeightAboveGround());
	setBool(L, "scrollLocked", RA3Scripts::isCameraScrollLocked() != FALSE);
	return 1;
}

int gResult(lua_State *L)
{
	// (R7.6) how the game has ended for the local player: "victory" (his alliance won), "defeat" (he is out), "gameover"
	// (an observer's, once one alliance is left); nil while it goes on
	const char *result = nullptr;
	if (RAUChallenge::active())
		result = RAUChallenge::result();
	else if (TheGameLogic && TheGameLogic->isInGame() && (RA3Scripts::decideVictoryAlone() || RA3Scripts::scriptVictoryResult()))
	{
		result = RA3Scripts::scriptVictoryResult();
	}
	else if (TheVictoryConditions && TheGameLogic && TheGameLogic->isInGame())
	{
		if (TheVictoryConditions->amIObserver())
			result = TheVictoryConditions->getEndFrame() > 0 ? "gameover" : nullptr;
		else if (TheVictoryConditions->isLocalAlliedVictory())
			result = "victory";
		else if (TheVictoryConditions->isLocalDefeat() || TheVictoryConditions->isLocalAlliedDefeat())
			result = "defeat";
	}
	if (result)
		lua_pushstring(L, result);
	else
		lua_pushnil(L);
	return 1;
}

/// the announcer or a computer commander is still speaking of the result: the end screen waits (RA3Commander.h)
int gEndScreenWaits(lua_State *L)
{
	lua_pushboolean(L, RA3Commander::holdsEndScreen() != FALSE);
	return 1;
}

int gPause(lua_State *L)
{
	// (R7.6) the game stopped while the interface shows its pause menu: only against the computer (not a game on the
	// network, nor a replay); the sound and the music stop, the input does not (the interface takes it)
	const Bool on = lua_toboolean(L, 1) != 0;
	if (!TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInMultiplayerGame() ||
	    (TheRecorder && TheRecorder->isPlaybackMode()))
		return fail(L, "not a game against the computer");
	TheGameLogic->setGamePaused(on, TRUE, FALSE);
	lua_pushboolean(L, 1);
	return 1;
}

int gPaused(lua_State *L)
{
	lua_pushboolean(L, TheGameLogic && TheGameLogic->isGamePaused());
	return 1;
}

int gMode(lua_State *L)
{
	// (R7.7) "shell" (no game: the front end), "loading" (a map being loaded), "game"
	const char *mode = "shell";
	if (TheGameLogic && (TheGameLogic->isLoadingMap() || TheGameLogic->isLoadingSave()))
		mode = "loading";
	else if (TheGameLogic && TheGameLogic->isInGame())
		mode = "game";
	// (E263 12-14, the tester's reports 2 and 3) "loading" too while a game is about to start and for the first drawn
	// frames after a load (RA3Game::uiMode; CSE_RA3_START_PENDING_OLD=1, CSE_RA3_LOAD_HOLD_OLD=1: the answer above)
	mode = RA3Game::uiMode();
	lua_pushstring(L, mode);
	return 1;
}

static const char *currentSageGameCode()
{
	const Sage::Game g = TheSageAssetManager ? TheSageAssetManager->game() : Sage::currentGame();
	switch (g)
	{
		case Sage::Game::Uprising: return "uprising";
		case Sage::Game::TiberiumWars: return "cc3";
		case Sage::Game::KanesWrath: return "kw";
		case Sage::Game::TiberianTwilight: return "cc4";
		default: return "ra3";
	}
}

int gSageGame(lua_State *L)
{
	lua_pushstring(L, currentSageGameCode());
	return 1;
}

int gLaunch(lua_State *L)
{
	// (R7.7) how the game was started (its command line): what the front end leaves alone
	lua_createtable(L, 0, 8);
	setString(L, "sageGame", currentSageGameCode());
	const GlobalData *g = TheGlobalData;
	lua_pushboolean(L, g && g->m_ra3Scenario.isNotEmpty());
	lua_setfield(L, -2, "scenario");
	if (g && g->m_ra3Skirmish.isNotEmpty())
		setString(L, "skirmish", g->m_ra3Skirmish.str());
	lua_pushboolean(L, g && (g->m_loadReplayGame.isNotEmpty() || !g->m_simulateReplays.empty()));
	lua_setfield(L, -2, "replay");
	lua_pushboolean(L, g && g->m_initialFile.isNotEmpty());
	lua_setfield(L, -2, "map");
	lua_pushboolean(L, g && g->m_headless);
	lua_setfield(L, -2, "headless");
	if (g && g->m_ra3UI.isNotEmpty())
		setString(L, "ui", g->m_ra3UI.str());
	// (E263 12-14) for the scripts: Esc as before (hud/pausemenu.lua), the mode changes logged and the in-game interface
	// hidden when a load follows a game (main.lua)
	{
		const char *escOld = getenv("CSE_RA3_ESC_PAUSE_OLD");
		const char *pausePersOld = getenv("CSE_RA3_PAUSE_PERSONALITY_OLD");
		const char *pendingOld = getenv("CSE_RA3_START_PENDING_OLD");
		lua_pushboolean(L, escOld && escOld[0] == '1');
		lua_setfield(L, -2, "escPauseOld");
		lua_pushboolean(L, pausePersOld && pausePersOld[0] == '1');
		lua_setfield(L, -2, "pausePersonalityOld");
		lua_pushboolean(L, !(pendingOld && pendingOld[0] == '1'));
		lua_setfield(L, -2, "startPending");
		lua_pushboolean(L, getenv("CSE_RA3_UI_MODE_LOG") != nullptr);
		lua_setfield(L, -2, "modeLog");
		// (tests/campaign/one.lua) which campaign mission to test, and for how many frames
		if (const char *mission = getenv("CAMPAIGN_MISSION"))
			setInteger(L, "testMission", atoi(mission));
		if (const char *frames = getenv("CAMPAIGN_FRAMES"))
			setInteger(L, "testFrames", atoi(frames));
		setBool(L, "testPictures", getenv("VK8_DUMP_DIR") != nullptr);
	}
	return 1;
}

int gExitGame(lua_State *L)
{
	// (R7.7) the game ends for the local player and everyone goes back to the front end (the pause menu's "quit"); the
	// front end then shows how it went
	if (!TheGameLogic || !TheGameLogic->isInGame())
		return fail(L, "not in a game");
	// (R9.3) a network game: the others see the local player give up (its things destroyed), as Zero Hour's quit menu
	// did (GameLogic::quit, without its menu); its replay ends here
	if (TheNetwork && TheGameLogic->isInInteractiveGame() && TheGameLogic->isInMultiplayerGame()
		&& !TheGameLogic->isInSkirmishGame() && TheGameInfo && !TheGameInfo->isSandbox())
	{
		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_SELF_DESTRUCT);
		msg->appendBooleanArgument(TRUE);
		if (TheRecorder && TheRecorder->getMode() == RECORDERMODETYPE_RECORD)
			TheRecorder->stopRecording();
	}
	TheGameLogic->exitGame();
	lua_pushboolean(L, 1);
	return 1;
}

void setUtf8(lua_State *L, const char *key, const UnicodeString &text);

// (R9.3) a network game: who is not heard from (Zero Hour's disconnect screen's data, DisconnectMenu)
int gNetwork(lua_State *L)
{
	if (!TheNetwork || !TheGameLogic || !TheGameLogic->isInGame())
	{
		lua_pushnil(L);
		return 1;
	}
	lua_createtable(L, 0, 3);
	setBool(L, "disconnect", TheDisconnectMenu && TheDisconnectMenu->isScreenVisible());
	lua_newtable(L);
	lua_Integer n = 0;
	for (Int i = 0; TheDisconnectMenu && i < MAX_SLOTS; ++i)
	{
		const DisconnectMenu::Row &r = TheDisconnectMenu->row(i);
		if (!r.shown || r.name.isEmpty())
			continue;
		lua_createtable(L, 0, 4);
		setInteger(L, "row", i + 1);
		setUtf8(L, "name", r.name);
		setInteger(L, "seconds", r.seconds < 0 ? -1 : (r.seconds + 999) / 1000);
		setInteger(L, "votes", r.votes);
		lua_rawseti(L, -2, ++n);
	}
	lua_setfield(L, -2, "players");
	if (TheDisconnectMenu && TheDisconnectMenu->packetRouterSeconds() >= 0)
		setInteger(L, "router", (TheDisconnectMenu->packetRouterSeconds() + 999) / 1000);
	return 1;
}

// (R9.3) game.messages(): the game's messages shown now, newest first (the chat's lines, what the game says)
int gMessages(lua_State *L)
{
	lua_newtable(L);
	if (!TheInGameUI)
		return 1;
	lua_Integer n = 0;
	for (Int i = 0; i < InGameUI::getUIMessageCount(); ++i)
	{
		const UnicodeString &t = TheInGameUI->getUIMessageText(i);
		if (t.isEmpty())
			continue;
		lua_createtable(L, 0, 3);
		setUtf8(L, "text", t);
		setInteger(L, "color", TheInGameUI->getUIMessageColor(i) & 0xFFFFFF);
		setInteger(L, "frame", TheInGameUI->getUIMessageFrame(i));
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

// (R9.3) the disconnect screen's quit: out of the network game (the others go on)
int gNetworkQuit(lua_State *L)
{
	if (!TheNetwork || !TheDisconnectMenu)
		return fail(L, "not a network game");
	TheDisconnectMenu->quitGame();
	return posted(L);
}

// (R9.3) game.chat(text [, allies]): said to everyone in the network game (or to the allies only), as Zero Hour's in-game
// chat (InGameChat.cpp); the lines come back as the game's messages
int gChat(lua_State *L)
{
	if (!TheNetwork || !TheGameLogic || !TheGameLogic->isInGame() || !ThePlayerList || !TheGameInfo)
		return fail(L, "not a network game");
	const char *text = luaL_checkstring(L, 1);
	const bool allies = lua_toboolean(L, 2) != 0;
	const int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
	if (n <= 1)
		return fail(L, "nothing to say");
	std::vector<wchar_t> w(static_cast<size_t>(n));
	MultiByteToWideChar(CP_UTF8, 0, text, -1, w.data(), n);
	UnicodeString line;
	line.set(w.data());
	line.trim();
	if (line.isEmpty())
		return fail(L, "nothing to say");
	const Player *me = ThePlayerList->getLocalPlayer();
	Int mask = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const Player *p = ThePlayerList->getPlayerFromSlotIndex(i);
		if (!p || !me)
			continue;
		if (!allies)
		{
			if (!TheGameInfo->getConstSlot(i)->isMuted())
				mask |= (1 << i);
		}
		else if ((p->getRelationship(me->getDefaultTeam()) == ALLIES && me->getRelationship(p->getDefaultTeam()) == ALLIES)
			|| p == me)
			mask |= (1 << i);
	}
	TheLanguageFilter->filterLine(line);
	TheNetwork->sendChat(line, mask);
	return posted(L);
}

int gTestDefeatEnemies(lua_State *L)
{
	// (R7.7, tests only: a script given with -ra3ui) what keeps the local player's enemies in the game
	// (MP_COUNT_FOR_VICTORY) dies at once, so a test can end a game it has played (the computer players do not play
	// yet): not through the logic's messages, so never in a real game
	if (!TheGlobalData || TheGlobalData->m_ra3UI.isEmpty())
		return fail(L, "only for tests (-ra3ui)");
	if (!TheGameLogic || !TheGameLogic->isInGame() || !ThePlayerList)
		return fail(L, "not in a game");
	Player *me = ThePlayerList->getLocalPlayer();
	std::vector<Object *> list;
	for (Object *o = TheGameLogic->getFirstObject(); o && me; o = o->getNextObject())
	{
		Player *p = o->getControllingPlayer();
		if (p && p != me && p->isPlayableSide() && me->getRelationship(p->getDefaultTeam()) == ENEMIES &&
		    !o->isEffectivelyDead() && o->isKindOf(KINDOF_MP_COUNT_FOR_VICTORY))
			list.push_back(o);
	}
	for (Object *o : list)
		o->kill();
	lua_pushinteger(L, static_cast<lua_Integer>(list.size()));
	return 1;
}

int gTestDestroy(lua_State *L)
{
	// (tests only, as testDefeatEnemies) game.testDestroy(whose, by): what keeps player whose in the game is destroyed by one of
	// by's objects
	Player *whose = TheGameLogic && TheGameLogic->isInGame() && ThePlayerList ? ThePlayerList->getNthPlayer(static_cast<Int>(luaL_checkinteger(L, 1))) : nullptr;
	Player *by = whose ? ThePlayerList->getNthPlayer(static_cast<Int>(luaL_checkinteger(L, 2))) : nullptr;
	if (!TheGlobalData || TheGlobalData->m_ra3UI.isEmpty() || !by)
		return fail(L, "only for tests (-ra3ui), in a game");
	const Object *source = nullptr;
	std::vector<Object *> list;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead())
			continue;
		if (o->getControllingPlayer() == by && !source)
			source = o;
		if (o->getControllingPlayer() == whose && o->isKindOf(KINDOF_MP_COUNT_FOR_VICTORY))
			list.push_back(o);
	}
	for (Object *o : list)
	{
		DamageInfo damage;
		damage.in.m_damageType = DAMAGE_UNRESISTABLE;
		damage.in.m_deathType = DEATH_NORMAL;
		damage.in.m_sourceID = source ? source->getID() : INVALID_ID;
		damage.in.m_amount = HUGE_DAMAGE_AMOUNT;
		o->attemptDamage(&damage);
	}
	lua_pushinteger(L, static_cast<lua_Integer>(list.size()));
	return 1;
}

int gTestThreat(lua_State *L)
{
	// (tests only, as testDefeatEnemies) the local player's threat
	Player *me = TheGameLogic && TheGameLogic->isInGame() && ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!TheGlobalData || TheGlobalData->m_ra3UI.isEmpty() || !RA3Player::of(me))
		return fail(L, "only for tests (-ra3ui)");
	RA3Player::of(me)->setRA3Threat(static_cast<Real>(luaL_checknumber(L, 1)));
	lua_pushnumber(L, RA3Player::of(me)->getRA3Threat());
	return 1;
}

int gCanMake(lua_State *L)
{
	// game.canMake(player, name): FALSE if a script or a challenge took the object off the player's list
	Player *p = ThePlayerList ? ThePlayerList->getNthPlayer(static_cast<Int>(luaL_checkinteger(L, 1))) : nullptr;
	const ThingTemplate *t = TheThingFactory ? TheThingFactory->findTemplate(Sage::objectName(luaL_checkstring(L, 2)).c_str(), FALSE) : nullptr;
	if (!p || !t)
		return fail(L, "no such player or object");
	lua_pushboolean(L, p->allowedToBuild(t) != FALSE);
	return 1;
}

// --- (R7.7) the front end: what a skirmish can be set up with, and starting one -----------------------

/// a string of an asset ({length, pointer} at off); "" if none
std::string assetString(const Sage::Asset *a, uint32_t off)
{
	if (!a || !a->data || off + 8 > a->size)
		return std::string();
	const uint32_t len = a->u32(off);
	const char *p = static_cast<const char *>(a->pointer(off + 4));
	if (!p || a->u32(off + 4) + len > a->size)
		return std::string();
	return std::string(p, len);
}

/// the newest version of an asset that has data
const Sage::Asset *assetNamed(const char *type, const char *name)
{
	SageAssetManager *mgr = SageAssetManager::active();
	const Sage::Asset *a = mgr ? mgr->find(type, name) : nullptr;
	return a ? a : SageAssetManager::findAny(type, name);
}

/// (R10.11) whether an object's GameObject has a KindOf by the game's name (one the engine has not got: REFINERY;
/// R10.14: SageAssetManager::gameObjectKindOf)
bool gameKindOf(const ThingTemplate *t, const char *kind)
{
	return t && TheSageAssetManager && TheSageAssetManager->gameObjectKindOf(t->getName().str(), kind);
}

/// the image a faction shows in the skirmish screen (Red Alert 3's PlayerTemplate: +16 FactionIconImageName); "Faction"
/// before the engine's names of them
std::string factionImage(const char *ra3Name)
{
	std::string image = assetString(assetNamed("PlayerTemplate", Sage::baseSideName(ra3Name)), 16);
	if (image == "INVALID")
		image.clear();
	if (!image.empty() && Sage::isDualRauSide(ra3Name))
		image = "rauflag:" + image;
	return image;
}

UnicodeString rauFactionLabel(const UnicodeString &baseLabel, bool isDualRau)
{
	if (!isDualRau)
		return baseLabel;
	UnicodeString out = baseLabel;
	bool cjk = false;
	for (const WideChar *p = baseLabel.str(); p && *p; ++p)
		if (*p >= 0x4E00 && *p <= 0x9FFF)
		{
			cjk = true;
			break;
		}
	out.concat(cjk ? L" (\x8D77\x4E49)" : L" (RAU)");
	return out;
}

int gUprisingMode(lua_State *L)
{
	if (Sage::isDualRauMode() && TheRauAssetManager != nullptr)
		lua_pushstring(L, "dual");
	else if (!Sage::isDualRauMode() && TheSageAssetManager != nullptr && TheSageAssetManager->game() == Sage::Game::Uprising)
		lua_pushstring(L, "pure");
	else
		lua_pushstring(L, "none");
	return 1;
}

int gMainMenuPersonalities(lua_State *L)
{
	lua_createtable(L, 0, 3);
	lua_newtable(L);
	SageAssetManager *mgr = TheSageAssetManager;
	const Sage::XmlLayout *layout = mgr ? Sage::structLayout(mgr->game()) : nullptr;
	if (!mgr || !layout)
	{
		lua_setfield(L, -2, "items");
		return 1;
	}
	Sage::AssetDatabase &db = mgr->database();
	auto resolveImage = [&](uint32_t id) -> std::string
	{
		if (!id)
			return std::string();
		const Sage::Asset *img = db.find(Sage::hash("OnDemandTextureImage"), id);
		if (!img)
			img = db.find(Sage::hash("PackedTextureImage"), id);
		return img ? std::string(img->instanceName()) : std::string();
	};
	lua_Integer n = 0;
	std::string defImage, defMusic;
	for (const Sage::Asset *listed : db.all(Sage::hash("MainMenuPersonalityGroup")))
	{
		const Sage::Asset *group = db.find(listed->typeId, listed->instanceId);
		if (!group || !db.ensureData(group))
			continue;
		const Sage::XmlView gv = Sage::XmlView::of(group, *layout);
		if (!gv.valid())
			continue;
		if (const Sage::Asset *defRef = gv.ref("DefaultPersonality"))
		{
			const Sage::Asset *defAsset = db.find(defRef->typeId, defRef->instanceId);
			if (defAsset && db.ensureData(defAsset))
			{
				const Sage::XmlView dv = Sage::XmlView::of(defAsset, *layout);
				if (dv.valid())
				{
					defImage = resolveImage(dv.id("MainMenuPersonalityImage"));
					defMusic = dv.string("MainMenuPersonalityMusic");
				}
			}
		}
		for (uint32_t off : gv.itemOffsets("MainMenuPersonality"))
		{
			const Sage::Asset *ref = group->reference(off);
			const Sage::Asset *tmpl = ref ? db.find(ref->typeId, ref->instanceId) : nullptr;
			if (!tmpl || !db.ensureData(tmpl))
				continue;
			const Sage::XmlView tv = Sage::XmlView::of(tmpl, *layout);
			if (!tv.valid())
				continue;
			const std::string img = resolveImage(tv.id("MainMenuPersonalityImage"));
			const std::string mus = tv.string("MainMenuPersonalityMusic");
			if (img.empty() && mus.empty())
				continue;
			lua_createtable(L, 0, 3);
			setString(L, "name", tmpl->instanceName());
			if (!img.empty())
				setString(L, "image", img.c_str());
			if (!mus.empty())
				setString(L, "music", mus.c_str());
			lua_rawseti(L, -2, ++n);
		}
		break;
	}
	lua_setfield(L, -2, "items");
	if (!defImage.empty())
		setString(L, "defaultImage", defImage.c_str());
	if (!defMusic.empty())
		setString(L, "defaultMusic", defMusic.c_str());
	return 1;
}

void setUtf8(lua_State *L, const char *key, const UnicodeString &text)
{
	AsciiString a;
	a.translate(text);
	setString(L, key, a.str());
}

/// a map's short name (its file's, without .map)
std::string mapShortName(const AsciiString &file)
{
	const std::string path = file.str();
	const size_t slash = path.find_last_of("\\/");
	std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
	if (name.size() > 4 && _stricmp(name.c_str() + name.size() - 4, ".map") == 0)
		name.resize(name.size() - 4);
	return name;
}

/// a map's picture: <map>_art.tga (Red Alert 3's), else <map>.tga (its radar's)
std::string mapPreview(const AsciiString &file)
{
	const std::string path = file.str();
	const size_t slash = path.find_last_of("\\/");
	const std::string dir = slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
	const std::string name = mapShortName(file);
	std::string preview = dir + name + "_art.tga";
	if (TheFileSystem && !TheFileSystem->doesFileExist(preview.c_str()))
		preview = dir + name + ".tga";
	return preview;
}

/// a map's name as the game shows it: its name tag, else Red Alert 3's MAP:<short name>, else its file's name
UnicodeString mapTitle(const AsciiString &file, const MapMetaData *md)
{
	Bool exists = FALSE;
	if (TheGameText)
	{
		if (md && md->m_nameLookupTag.isNotEmpty())
		{
			const UnicodeString t = TheGameText->fetch(md->m_nameLookupTag, &exists);
			if (exists)
				return t;
		}
		AsciiString key;
		key.format("MAP:%s", mapShortName(file).c_str());
		const UnicodeString t = TheGameText->fetch(key, &exists);
		if (exists)
			return t;
	}
	UnicodeString t;
	t.translate(AsciiString(mapShortName(file).c_str()));
	return t;
}

UnicodeString mapTitle(const AsciiString &file, const MapMetaData &md)
{
	return mapTitle(file, &md);
}

int gMaps(lua_State *L)
{
	// the multiplayer maps of the map cache: { file, name, title, players, official, preview, starts = { { x, y }, ...
	// } } (starts: the start positions on the preview, 0..1 from its top left), fewer players first, then by title.
	// (Red Alert 3's own campaign and tutorial maps have start positions too: of its official maps only the
	// multiplayer ones, map_mp_*)
	lua_newtable(L);
	if (!TheMapCache)
		return 1;
	TheMapCache->updateCache();
	std::vector<std::pair<const MapCache::value_type *, UnicodeString>> maps;
	for (MapCache::const_iterator it = TheMapCache->begin(); it != TheMapCache->end(); ++it)
	{
		const MapMetaData &md = it->second;
		if (!md.m_isMultiplayer || md.m_numPlayers < 1 || !md.m_doesExist)	// (2026-10-28: a map for one too)
			continue;
		const std::string shortName = mapShortName(it->first);
		if (TheGlobalData->m_ra3Only && md.m_isOfficial)
		{
			const bool okPrefix = _strnicmp(shortName.c_str(), "map_mp", 6) == 0 ||
			                      (Sage::tiberiumGame() && _strnicmp(shortName.c_str(), "bamap_", 6) == 0);
			if (!okPrefix)
				continue;
		}
		maps.push_back(std::make_pair(&*it, mapTitle(it->first, md)));
	}
	std::stable_sort(maps.begin(), maps.end(), [](const std::pair<const MapCache::value_type *, UnicodeString> &a,
	                                               const std::pair<const MapCache::value_type *, UnicodeString> &b)
	{
		if (a.first->second.m_numPlayers != b.first->second.m_numPlayers)
			return a.first->second.m_numPlayers < b.first->second.m_numPlayers;
		return _wcsicmp(a.second.str(), b.second.str()) < 0;
	});
	lua_Integer n = 0;
	for (const auto &entry : maps)
	{
		const MapCache::value_type *kv = entry.first;
		const MapMetaData &md = kv->second;
		lua_createtable(L, 0, 8);
		setString(L, "file", kv->first.str());
		const std::string shortName = mapShortName(kv->first);
		setString(L, "name", shortName.c_str());
		setUtf8(L, "title", entry.second);
		setInteger(L, "players", md.m_numPlayers);
		setBool(L, "official", md.m_isOfficial != FALSE);
		setString(L, "preview", mapPreview(kv->first).c_str());
		if (TheGameText)
		{
			Bool descExists = FALSE;
			AsciiString descKey;
			descKey.format("Map:%s/Desc", shortName.c_str());
			const UnicodeString fetched = TheGameText->fetch(descKey, &descExists);
			if (descExists && !fetched.isEmpty())
				setUtf8(L, "description", fetched);
		}
		// the start positions (Player_1_Start ..): on the map's extent, y down
		lua_createtable(L, md.m_numPlayers, 0);
		const float w = md.m_extent.hi.x - md.m_extent.lo.x, h = md.m_extent.hi.y - md.m_extent.lo.y;
		for (Int i = 1; i <= md.m_numPlayers; ++i)
		{
			AsciiString wp;
			wp.format("Player_%d_Start", i);
			WaypointMap::const_iterator at = md.m_waypoints.find(wp);
			lua_createtable(L, 0, 2);
			if (at != md.m_waypoints.end() && w > 0 && h > 0)
			{
				setNumber(L, "x", (at->second.x - md.m_extent.lo.x) / w);
				setNumber(L, "y", 1.0 - (at->second.y - md.m_extent.lo.y) / h);
			}
			lua_rawseti(L, -2, i);
		}
		lua_setfield(L, -2, "starts");
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

int gFactions(lua_State *L)
{
	// the factions a player can play: { template (the index for startSkirmish), name, side, label, image }; then the
	// random one (template -1) and the observer (template -2), when there are images for them
	lua_newtable(L);
	if (!ThePlayerTemplateStore)
		return 1;
	lua_Integer n = 0;
	for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
	{
		const PlayerTemplate *pt = ThePlayerTemplateStore->getNthPlayerTemplate(i);
		if (!pt || !pt->isPlayableSide() || pt->isObserver())
			continue;
		const AsciiString name = pt->getName();
		const char *rawSide = name.startsWith("Faction") ? name.str() + 7 : name.str();
		const bool isDualRau = Sage::isDualRauSide(pt->getSide().str());
		const bool isRau = isDualRau || (!Sage::isDualRauMode() && TheSageAssetManager && TheSageAssetManager->game() == Sage::Game::Uprising);
		lua_createtable(L, 0, 7);
		setInteger(L, "template", i);
		setString(L, "name", name.str());
		setString(L, "side", pt->getSide().str());
		setString(L, "baseSide", Sage::baseSideName(pt->getSide().str()));
		setString(L, "origin", isRau ? "rau" : "ra3");
		setUtf8(L, "label", rauFactionLabel(pt->getDisplayName(), isDualRau));
		const std::string image = factionImage(rawSide);
		if (!image.empty())
			setString(L, "image", image.c_str());
		lua_rawseti(L, -2, ++n);
	}
	struct Special
	{
		Int index;
		const char *name;
		const char *label;
	};
	const Special specials[] = {{PLAYERTEMPLATE_RANDOM, "Random", "GUI:RandomSide"},
	                            {PLAYERTEMPLATE_OBSERVER, "Observer", "INI:FactionObserver"}};
	for (const Special &sp : specials)
	{
		lua_createtable(L, 0, 5);
		setInteger(L, "template", sp.index);
		setString(L, "name", sp.name);
		Bool exists = FALSE;
		const UnicodeString label = TheGameText ? TheGameText->fetch(sp.label, &exists) : UnicodeString();
		if (exists)
			setUtf8(L, "label", label);
		const std::string image = factionImage(sp.name);
		if (!image.empty())
			setString(L, "image", image.c_str());
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

int gColors(lua_State *L)
{
	// the players' colours: { color (0xRRGGBB), label }, in their order (the index for startSkirmish: from 0)
	lua_newtable(L);
	if (!TheMultiplayerSettings)
		return 1;
	for (Int i = 0; i < TheMultiplayerSettings->getNumColors(); ++i)
	{
		const MultiplayerColorDefinition *c = TheMultiplayerSettings->getColor(i);
		if (!c)
			continue;
		lua_createtable(L, 0, 2);
		setInteger(L, "color", static_cast<lua_Integer>(c->getColor() & 0x00ffffffu));
		setUtf8(L, "label", c->getDisplayName());
		lua_rawseti(L, -2, i + 1);
	}
	return 1;
}

int gPersonalities(lua_State *L)
{
	// Red Alert 3's skirmish AI personalities (AIPersonalityDefinition: +12 PersonalityUIName, +236 Side, a list of
	// PlayerTemplate references, +508 SkirmishPersonality): { name, label (a string key), sides = { "Allies", ... } (none:
	// any faction, the random ones) }, by name
	lua_newtable(L);
	if (!TheSageAssetManager)
		return 1;
	const uint32_t type = Sage::hash("AIPersonalityDefinition");
	struct Entry
	{
		std::string name;
		std::string label;
		std::vector<std::string> sides;
	};
	std::map<std::string, Entry> entries;
	auto collectFrom = [&](SageAssetManager *mgr, const char *sidePrefix)
	{
		if (!mgr)
			return;
		const Sage::XmlLayout *layout = Sage::structLayout(mgr->game());
		if (!layout)
			return;
		Sage::AssetDatabase &mdb = mgr->database();
		for (const Sage::Asset *listed : mdb.all(type))
		{
			const Sage::Asset *a = mdb.find(listed->typeId, listed->instanceId);
			if (!a || !mdb.ensureData(a))
				continue;
			const Sage::XmlView v = Sage::XmlView::of(a, *layout);
			if (!v.valid() || !v.boolean("SkirmishPersonality"))
				continue;
			Entry &e = entries[a->instanceName()];
			if (e.name.empty())
			{
				e.name = a->instanceName();
				e.label = v.string("PersonalityUIName");
			}
			for (uint32_t off : v.itemOffsets("Side"))
			{
				std::string rawSide;
				if (const Sage::Asset *side = a->reference(off))
				{
					if (side->instanceName() && strcmp(side->instanceName(), "Null") != 0)
						rawSide = side->instanceName();
				}
				else
				{
					rawSide = assetString(a, off);
					if (_stricmp(rawSide.c_str(), "Null") == 0)
						rawSide.clear();
				}
				if (!rawSide.empty())
				{
					const std::string sname = std::string(sidePrefix) + rawSide;
					if (std::find(e.sides.begin(), e.sides.end(), sname) == e.sides.end())
						e.sides.push_back(sname);
				}
			}
		}
	};
	collectFrom(TheSageAssetManager, "");
	if (Sage::isDualRauMode() && TheRauAssetManager)
		collectFrom(TheRauAssetManager, "RAU");
	lua_Integer n = 0;
	for (const auto &kv : entries)
	{
		const Entry &e = kv.second;
		lua_createtable(L, 0, 3);
		setString(L, "name", e.name.c_str());
		setString(L, "label", e.label.c_str());
		lua_newtable(L);
		for (size_t i = 0; i < e.sides.size(); ++i)
		{
			lua_pushstring(L, e.sides[i].c_str());
			lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
		}
		lua_setfield(L, -2, "sides");
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

int gSkirmishRules(lua_State *L)
{
	// the starting money a skirmish can have (Red Alert 3's MpGameRules SkirmishStartCash: +8 LoCash, +12 HiCash, +16
	// ChoiceStepAmount, +20 DefaultChoiceIndex, from 1): { money = { amount, ... }, defaultMoney }
	lua_createtable(L, 0, 2);
	lua_newtable(L);
	Int chosen = 0;
	lua_Integer n = 0;
	for (Int v : RA3Game::skirmishMoney(chosen))
	{
		lua_pushinteger(L, v);
		lua_rawseti(L, -2, ++n);
	}
	lua_setfield(L, -2, "money");
	setInteger(L, "defaultMoney", chosen);
	return 1;
}

int gStartSkirmish(lua_State *L)
{
	// game.startSkirmish{ map, money, slots = { { state = "player"|"easy"|"medium"|"hard"|"brutal"|"closed", faction,
	// color, team, position, personality }, ... }, scenario = "Scenario_08" (a Commander's Challenge) } -> true, or false and why
	luaL_checktype(L, 1, LUA_TTABLE);
	lua_getfield(L, 1, "map");
	const std::string map = luaL_optstring(L, -1, "");
	lua_pop(L, 1);
	lua_getfield(L, 1, "money");
	const lua_Integer money = luaL_optinteger(L, -1, 10000);
	lua_pop(L, 1);
	std::vector<RA3Game::SkirmishSlot> slots;
	lua_getfield(L, 1, "slots");
	if (lua_istable(L, -1))
		for (lua_Integer i = 1; i <= MAX_SLOTS; ++i)
		{
			if (lua_rawgeti(L, -1, i) != LUA_TTABLE)
			{
				lua_pop(L, 1);
				break;
			}
			RA3Game::SkirmishSlot s;
			lua_getfield(L, -1, "state");
			const std::string state = luaL_optstring(L, -1, "closed");
			lua_pop(L, 1);
			if (state == "player")
				s.state = SLOT_PLAYER;
			else if (state == "easy")
				s.state = SLOT_EASY_AI;
			else if (state == "medium")
				s.state = SLOT_MED_AI;
			else if (state == "hard" || state == "brutal")
				s.state = SLOT_BRUTAL_AI;
			else
				s.state = SLOT_CLOSED;
			if (s.state != SLOT_PLAYER && s.state != SLOT_CLOSED)
				strncpy(s.difficulty, state.c_str(), sizeof(s.difficulty) - 1);
			auto integer = [L](const char *key, int fallback)
			{
				lua_getfield(L, -1, key);
				const int v = static_cast<int>(luaL_optinteger(L, -1, fallback));
				lua_pop(L, 1);
				return v;
			};
			s.faction = integer("faction", PLAYERTEMPLATE_RANDOM);
			s.color = integer("color", -1);
			s.team = integer("team", -1);
			s.position = integer("position", -1);
			s.handicap = integer("handicap", 0);
			lua_getfield(L, -1, "personality");
			if (const char *p = lua_tostring(L, -1))
				strncpy(s.personality, p, sizeof(s.personality) - 1);
			lua_pop(L, 1);
			slots.push_back(s);
			lua_pop(L, 1);
		}
	lua_pop(L, 1);
	lua_getfield(L, 1, "scenario");
	const std::string challenge = luaL_optstring(L, -1, "");
	lua_pop(L, 1);
	lua_getfield(L, 1, "randomCrates");
	const bool randomCrates = lua_toboolean(L, -1) != 0;
	lua_pop(L, 1);
	AsciiString why;
	if (!RA3Game::startSkirmish(map.c_str(), static_cast<unsigned>(money > 0 ? money : 0), slots.data(),
	                            static_cast<int>(slots.size()), why, challenge.c_str(), randomCrates))
		return fail(L, why.str());
	lua_pushboolean(L, 1);
	return 1;
}

// --- CustomSageEngine (E243 12-13, the third cycle's group 2 no. 16 V1 SKIRMISH_REMEMBER: the playtest 12-09 issue 1) the last skirmish's setup ------
// kept between games in the user's data folder (TheGlobalData->getPath_UserData() + RA3Skirmish.ini, UserPreferences "key = value" lines:
// map, money, slot1 .. "<state> <faction> <color> <team> <position> <personality, - for none>"); the installation's folders are never
// written. Not with CSE_RA3_SKIRMISH_REMEMBER_OLD=1 (nil / false: the default setup each time, as before), nor while a -ra3ui test script
// (tests/...) runs unless the call asks for the tests' own file (RA3SkirmishTest.ini). The front end only: no game's logic reads it.

/// the file game.skirmishSaved / game.saveSkirmish use (argument arg true: the tests' own); false: not kept
static bool skirmishFile(lua_State *L, int arg, AsciiString &file)
{
	static const bool old = getenv("CSE_RA3_SKIRMISH_REMEMBER_OLD") && getenv("CSE_RA3_SKIRMISH_REMEMBER_OLD")[0] == '1';
	const bool test = lua_toboolean(L, arg) != 0;
	if (old || !TheGlobalData || (!test && TheGlobalData->m_ra3UI.startsWithNoCase("tests")))
		return false;
	if (test)
	{
		if (TheSageAssetManager && TheSageAssetManager->game() == Sage::Game::KanesWrath)
			file = "KWSkirmishTest.ini";
		else if (TheSageAssetManager && TheSageAssetManager->game() == Sage::Game::TiberiumWars)
			file = "CC3SkirmishTest.ini";
		else
			file = "RA3SkirmishTest.ini";
	}
	else if (Sage::isDualRauMode() && TheRauAssetManager != nullptr)
		file = "RA3DualSkirmish.ini";
	else if (TheSageAssetManager != nullptr && TheSageAssetManager->game() == Sage::Game::Uprising)
		file = "RAUSkirmish.ini";
	else if (TheSageAssetManager != nullptr && TheSageAssetManager->game() == Sage::Game::KanesWrath)
		file = "KWSkirmish.ini";
	else if (TheSageAssetManager != nullptr && TheSageAssetManager->game() == Sage::Game::TiberiumWars)
		file = "CC3Skirmish.ini";
	else
		file = "RA3Skirmish.ini";
	return true;
}

/// a value's words (split at spaces)
static std::vector<std::string> skirmishWords(const char *s)
{
	std::vector<std::string> out;
	std::string w;
	for (const char *p = s; ; ++p)
	{
		if (*p == '\0' || *p == ' ' || *p == '\t')
		{
			if (!w.empty())
				out.push_back(w);
			w.clear();
			if (*p == '\0')
				break;
		}
		else
			w += *p;
	}
	return out;
}

int gSkirmishSaved(lua_State *L)
{
	// game.skirmishSaved([test]) -> { map, money, slots = { { state, faction, color, team, position, personality }, ... } }, or nil
	AsciiString file;
	UserPreferences p;
	if (!skirmishFile(L, 1, file) || !p.load(file) || p.getAsciiString("map", AsciiString::TheEmptyString).isEmpty())
	{
		lua_pushnil(L);
		return 1;
	}
	lua_createtable(L, 0, 3);
	lua_pushstring(L, p.getAsciiString("map", AsciiString::TheEmptyString).str());
	lua_setfield(L, -2, "map");
	setInteger(L, "money", p.getInt("money", 0));
	setBool(L, "randomCrates", p.getInt("randomCrates", 0) != 0);
	lua_newtable(L);
	for (Int i = 1; i <= MAX_SLOTS; ++i)
	{
		AsciiString key;
		key.format("slot%d", i);
		const std::vector<std::string> w = skirmishWords(p.getAsciiString(key, AsciiString::TheEmptyString).str());
		if (w.size() < 6)
			break;
		lua_createtable(L, 0, 6);
		lua_pushstring(L, w[0].c_str());
		lua_setfield(L, -2, "state");
		setInteger(L, "faction", atoi(w[1].c_str()));
		setInteger(L, "color", atoi(w[2].c_str()));
		setInteger(L, "team", atoi(w[3].c_str()));
		setInteger(L, "position", atoi(w[4].c_str()));
		lua_pushstring(L, w[5] == "-" ? "" : w[5].c_str());
		lua_setfield(L, -2, "personality");
		setInteger(L, "handicap", w.size() > 6 ? atoi(w[6].c_str()) : 0);
		lua_rawseti(L, -2, i);
	}
	lua_setfield(L, -2, "slots");
	return 1;
}

int gSaveSkirmish(lua_State *L)
{
	// game.saveSkirmish(setup [, test]) (setup: skirmish.setup()'s { map, money, slots }) -> true when written, false when not kept
	luaL_checktype(L, 1, LUA_TTABLE);
	AsciiString file;
	UserPreferences p;
	if (!skirmishFile(L, 2, file))
	{
		lua_pushboolean(L, 0);
		return 1;
	}
	p.load(file);	// (the file's name; what it had is written over)
	p.clear();
	// one word each (a name with a space or "=" in it is not kept)
	auto word = [](const char *s, const char *none)
	{
		const std::string v = s ? s : "";
		return v.empty() || v.find_first_of(" \t=") != std::string::npos ? std::string(none) : v;
	};
	lua_getfield(L, 1, "map");
	p.setAsciiString("map", word(lua_tostring(L, -1), "").c_str());
	lua_pop(L, 1);
	lua_getfield(L, 1, "money");
	p.setInt("money", lua_type(L, -1) == LUA_TNUMBER ? static_cast<Int>(lua_tonumber(L, -1)) : 0);
	lua_pop(L, 1);
	lua_getfield(L, 1, "randomCrates");
	p.setInt("randomCrates", lua_toboolean(L, -1) ? 1 : 0);
	lua_pop(L, 1);
	lua_getfield(L, 1, "slots");
	if (lua_istable(L, -1))
		for (lua_Integer i = 1; i <= MAX_SLOTS; ++i)
		{
			if (lua_rawgeti(L, -1, i) != LUA_TTABLE)
			{
				lua_pop(L, 1);
				break;
			}
			auto integer = [L](const char *key, int fallback)
			{
				lua_getfield(L, -1, key);
				const int v = lua_type(L, -1) == LUA_TNUMBER ? static_cast<int>(lua_tonumber(L, -1)) : fallback;
				lua_pop(L, 1);
				return v;
			};
			lua_getfield(L, -1, "state");
			const std::string state = word(lua_tostring(L, -1), "closed");
			lua_pop(L, 1);
			lua_getfield(L, -1, "personality");
			const std::string person = word(lua_tostring(L, -1), "-");
			lua_pop(L, 1);
			AsciiString key, value;
			key.format("slot%d", static_cast<int>(i));
			value.format("%s %d %d %d %d %s %d", state.c_str(), integer("faction", -1), integer("color", -1), integer("team", 0),
						 integer("position", -1), person.c_str(), integer("handicap", 0));
			p.setAsciiString(key, value);
			lua_pop(L, 1);
		}
	lua_pop(L, 1);
	lua_pushboolean(L, p.write() ? 1 : 0);
	return 1;
}

// --- (R7.8 (3)) replays ---------------------------------------------------------------------------------------------

AsciiString replayFileOf(const char *name)
{
	AsciiString f = name ? name : "";
	f.concat(TheRecorder->getReplayExtention());
	return f;
}

/// a replay's name is a file name of the Replays folder: no folders, nothing Windows does not take
bool replayNameOK(const char *name)
{
	if (!name || !*name || strlen(name) > 120)
		return false;
	for (const char *c = name; *c; ++c)
		if (strchr("\\/:*?\"<>|", *c) || static_cast<unsigned char>(*c) < 32)
			return false;
	return strcmp(name, ".") != 0 && strcmp(name, "..") != 0;
}

int gReplays(lua_State *L)
{
	// the replays in the user's Replays folder: { { file (without .rep), last (the last game's), name, map, mapName,
	// date ("YYYY-MM-DD"), time ("HH:MM"), seconds, players, playable (its map is here) }, ... }
	lua_newtable(L);
	if (!TheRecorder || !TheFileSystem)
		return 1;
	const AsciiString ext = TheRecorder->getReplayExtention();
	AsciiString search = "*";
	search.concat(ext);
	FilenameList files;
	TheFileSystem->getFileListInDirectory(TheRecorder->getReplayDir(), search, files, FALSE);
	AsciiString last = TheRecorder->getLastReplayFileName();
	last.concat(ext);
	lua_Integer n = 0;
	for (FilenameListIter it = files.begin(); it != files.end(); ++it)
	{
		const char *slash = (*it).reverseFind('\\');
		AsciiString file = slash ? slash + 1 : (*it).str();
		RecorderClass::ReplayHeader header;
		ReplayGameInfo info;
		if (!TheRecorder->readReplayHeader(header, file, FALSE) || !ParseAsciiStringToGameInfo(&info, header.gameOptions))
			continue;
		const MapMetaData *md = TheMapCache ? TheMapCache->findMap(info.getMap()) : nullptr;
		lua_createtable(L, 0, 10);
		AsciiString bare = file;
		bare.truncateBy(ext.getLength());
		setString(L, "file", bare.str());
		setBool(L, "last", file.compareNoCase(last) == 0);
		setUtf8(L, "name", header.replayName);
		setString(L, "map", info.getMap().str());
		if (md)
			setUtf8(L, "mapName", mapTitle(info.getMap(), *md));
		char text[32];
		snprintf(text, sizeof(text), "%04u-%02u-%02u", header.timeVal.wYear, header.timeVal.wMonth, header.timeVal.wDay);
		setString(L, "date", text);
		snprintf(text, sizeof(text), "%02u:%02u", header.timeVal.wHour, header.timeVal.wMinute);
		setString(L, "time", text);
		setNumber(L, "seconds", header.frameCount / static_cast<lua_Number>(LOGICFRAMES_PER_SECOND));
		Int players = 0;
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const GameSlot *slot = info.getConstSlot(i);
			if (slot && slot->isOccupied() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
				++players;
		}
		setInteger(L, "players", players);
		setBool(L, "playable", md != nullptr);
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

AsciiString s_savedGameToLoad;		///< game.loadSavedGame

/// the saved games this one makes (RA3_*.sav): Zero Hour keeps its own in the same folder
bool savedGameNameOK(const char *name)
{
	const AsciiString file = name;
	return replayNameOK(name) && file.startsWithNoCase("RA3_") && file.endsWithNoCase(".sav");
}

int gSavedGames(lua_State *L)
{
	// { { file, name, mapName, date ("YYYY-MM-DD"), time ("HH:MM") }, ... }, the newest first; one that cannot be read is left out
	lua_newtable(L);
	if (!TheGameState || !TheFileSystem)
		return 1;
	FilenameList files;
	TheFileSystem->getFileListInDirectory(TheGameState->getSaveDirectory(), "RA3_*.sav", files, FALSE);
	std::vector<std::pair<AsciiString, SaveGameInfo>> found;
	for (FilenameListIter it = files.begin(); it != files.end(); ++it)
	{
		const char *slash = (*it).reverseFind('\\');
		const AsciiString file = slash ? slash + 1 : (*it).str();
		try
		{
			SaveGameInfo info;
			TheGameState->getSaveGameInfoFromFile(file, &info);
			found.emplace_back(file, info);
		}
		catch (...)
		{
		}
	}
	std::stable_sort(found.begin(), found.end(), [](const std::pair<AsciiString, SaveGameInfo> &a, const std::pair<AsciiString, SaveGameInfo> &b)
	{
		SaveDate other = b.second.date;
		SaveDate mine = a.second.date;
		return mine.isNewerThan(&other) != 0;
	});
	const std::vector<RA3Profile::CampaignFaction> missions = RA3Profile::campaigns();
	lua_Integer n = 0;
	for (const std::pair<AsciiString, SaveGameInfo> &one : found)
	{
		const SaveGameInfo &info = one.second;
		lua_createtable(L, 0, 5);
		setString(L, "file", one.first.str());
		setUtf8(L, "name", info.description);
		// (its label is the map's file name: a mission's own name by it)
		std::string title = info.mapLabel.str();
		const std::string leaf = title.substr(0, title.find_last_of('.'));
		for (const RA3Profile::CampaignFaction &side : missions)
			for (const RA3Profile::CampaignMission &mission : side.missions)
			{
				const size_t cut = mission.mapName.find_last_of("\\/");
				std::string its = cut == std::string::npos ? mission.mapName : mission.mapName.substr(cut + 1);
				its = its.substr(0, its.find_last_of('.'));
				if (_stricmp(its.c_str(), leaf.c_str()) == 0 && !mission.displayName.empty())
					title = mission.displayName;
			}
		setString(L, "mapName", title.c_str());
		char text[32];
		snprintf(text, sizeof(text), "%04u-%02u-%02u", info.date.year, info.date.month, info.date.day);
		setString(L, "date", text);
		snprintf(text, sizeof(text), "%02u:%02u", info.date.hour, info.date.minute);
		setString(L, "time", text);
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

int gLoadSavedGame(lua_State *L)
{
	// game.loadSavedGame(file) -> true, or false and why: goes on with a saved game (from the front end), when this frame is done
	const char *name = luaL_checkstring(L, 1);
	if (!TheGameState || !TheGameLogic)
		return fail(L, "no saved games");
	if (TheGameLogic->isInGame() || TheGameLogic->isLoadingMap())
		return fail(L, "a game is going on");
	if (!savedGameNameOK(name) || !TheGameState->doesSaveGameExist(name))
		return fail(L, "there is no such saved game");
	s_savedGameToLoad = name;
	lua_pushboolean(L, 1);
	return 1;
}

int gDeleteSavedGame(lua_State *L)
{
	// game.deleteSavedGame(file) -> true, or false and why
	const char *name = luaL_checkstring(L, 1);
	if (!TheGameState || !savedGameNameOK(name) || !TheGameState->doesSaveGameExist(name))
		return fail(L, "there is no such saved game");
	if (!DeleteFileA(TheGameState->getFilePathInSaveDirectory(name).str()))
		return fail(L, "it cannot be deleted");
	lua_pushboolean(L, 1);
	return 1;
}

int gPlayReplay(lua_State *L)
{
	// game.playReplay(file) -> true, or false and why: plays a replay back (from the front end)
	const char *name = luaL_checkstring(L, 1);
	if (!TheRecorder || !TheGameLogic)
		return fail(L, "no recorder");
	if (TheGameLogic->isInGame() || TheGameLogic->isLoadingMap())
		return fail(L, "a game is going on");
	if (!replayNameOK(name))
		return fail(L, "not a replay's name");
	const AsciiString file = replayFileOf(name);
	RecorderClass::ReplayHeader header;
	ReplayGameInfo info;
	if (!TheRecorder->readReplayHeader(header, file, FALSE) || !ParseAsciiStringToGameInfo(&info, header.gameOptions))
		return fail(L, "it cannot be read");
	if (!TheMapCache || !TheMapCache->findMap(info.getMap()))
		return fail(L, "its map is not here");
	if (!TheRecorder->playbackFile(file))
		return fail(L, "it cannot be played");
	lua_pushboolean(L, 1);
	return 1;
}

int gSaveReplay(lua_State *L)
{
	// game.saveReplay(name) -> true, or false and why: the last game's replay kept as <name>.rep (an existing one of
	// that name replaced, as the original asks first)
	const char *name = luaL_checkstring(L, 1);
	if (!TheRecorder)
		return fail(L, "no recorder");
	if (!replayNameOK(name))
		return fail(L, "not a name a replay can have");
	if (TheGameLogic && TheGameLogic->isInGame() && TheRecorder->getMode() == RECORDERMODETYPE_RECORD)
		return fail(L, "the game is still being recorded");
	AsciiString from = TheRecorder->getReplayDir();
	from.concat(TheRecorder->getLastReplayFileName());
	from.concat(TheRecorder->getReplayExtention());
	AsciiString to = TheRecorder->getReplayDir();
	to.concat(replayFileOf(name));
	if (from.compareNoCase(to) == 0)
		return fail(L, "that is the last game's replay");
	if (!CopyFileA(from.str(), to.str(), FALSE))
		return fail(L, "it cannot be written");
	lua_pushboolean(L, 1);
	return 1;
}

int gDeleteReplay(lua_State *L)
{
	// game.deleteReplay(file) -> true, or false and why (the Replay Theater's DELETE)
	const char *name = luaL_checkstring(L, 1);
	if (!TheRecorder)
		return fail(L, "no recorder");
	if (!replayNameOK(name))
		return fail(L, "not a replay's name");
	if (TheRecorder->isPlaybackInProgress() && TheRecorder->getCurrentReplayFilename().compareNoCase(replayFileOf(name)) == 0)
		return fail(L, "it is being played");
	AsciiString path = TheRecorder->getReplayDir();
	path.concat(replayFileOf(name));
	if (!DeleteFileA(path.str()))
		return fail(L, "it cannot be deleted");
	lua_pushboolean(L, 1);
	return 1;
}

int gReplay(lua_State *L)
{
	// game.replay() -> { file, frame, frames } while a replay is played back, else nil
	if (!TheRecorder || !TheRecorder->isPlaybackMode() || !TheGameLogic || !TheGameLogic->isInGame())
	{
		lua_pushnil(L);
		return 1;
	}
	lua_createtable(L, 0, 3);
	AsciiString file = TheRecorder->getCurrentReplayFilename();
	const AsciiString ext = TheRecorder->getReplayExtention();
	if (file.getLength() > ext.getLength())
		file.truncateBy(ext.getLength());
	setString(L, "file", file.str());
	setInteger(L, "frame", TheGameLogic->getFrame());
	setInteger(L, "frames", TheRecorder->getPlaybackFrameCount());
	setBool(L, "fastForward", TheGlobalData->m_TiVOFastMode != FALSE);
	return 1;
}

int gFastForward(lua_State *L)
{
	// game.fastForward(on) -> true, or false and why: a replay played back as fast as the machine can (the replay
	// control panel's button; Zero Hour's TiVO mode), or an automated -ra3ui test script
	const bool inReplay = TheRecorder && TheRecorder->isPlaybackMode();
	const bool inScriptUI = TheGlobalData && TheGlobalData->m_ra3UI.isNotEmpty();
	if ((!inReplay && !inScriptUI) || !TheGameLogic || !TheGameLogic->isInGame())
		return fail(L, "no replay or -ra3ui script is running");
	TheWritableGlobalData->m_TiVOFastMode = lua_toboolean(L, 1) ? TRUE : FALSE;
	lua_pushboolean(L, 1);
	return 1;
}

int gResources(lua_State *L)
{
	// (R7.8 (5)) game.resources() -> { privateMB, handles, gdi, user, textures, buffers, gpuUsedMB, gpuMB, pipelines }
	Real privateMB = 0;
	Int handles = 0, gdi = 0, user = 0;
	PerfStats::processStats(privateMB, handles, gdi, user);
	lua_createtable(L, 0, 9);
	lua_pushnumber(L, privateMB);
	lua_setfield(L, -2, "privateMB");
	lua_pushinteger(L, handles);
	lua_setfield(L, -2, "handles");
	lua_pushinteger(L, gdi);
	lua_setfield(L, -2, "gdi");
	lua_pushinteger(L, user);
	lua_setfield(L, -2, "user");
	PerfStats::DeviceStats dev;
	if (PerfStats::deviceStats(dev))
	{
		lua_pushinteger(L, dev.textures);
		lua_setfield(L, -2, "textures");
		lua_pushinteger(L, dev.buffers);
		lua_setfield(L, -2, "buffers");
		lua_pushnumber(L, dev.gpuUsedMB);
		lua_setfield(L, -2, "gpuUsedMB");
		lua_pushnumber(L, dev.gpuMB);
		lua_setfield(L, -2, "gpuMB");
		lua_pushinteger(L, dev.pipelines);
		lua_setfield(L, -2, "pipelines");
	}
	return 1;
}

int gSnapshot(lua_State *L)
{
	// (R7.8 (6)) game.snapshot(name): the next frame shown, saved as <VK8_DUMP_DIR>\<name>.bmp (a test's picture)
	const char *name = luaL_checkstring(L, 1);
	if (TheDisplay)
		TheDisplay->dumpNextFrame(name);
	lua_pushboolean(L, TheDisplay != nullptr);
	return 1;
}

// --- (R10.13) the debug mode (GameClient/DebugMode.h) ------------------------------------------------------------------

int gDebugMode(lua_State *L)
{
	if (!lua_isnoneornil(L, 1))
		DebugMode::setEnabled(lua_toboolean(L, 1) != 0);
	lua_pushboolean(L, DebugMode::enabled());
	return 1;
}

int gDebugOptions(lua_State *L)
{
	DebugMode::Options o = DebugMode::options();
	if (lua_istable(L, 1))
	{
		lua_getfield(L, 1, "cells");
		if (!lua_isnil(L, -1))
			o.cells = lua_toboolean(L, -1) != 0;
		lua_getfield(L, 1, "paths");
		if (!lua_isnil(L, -1))
			o.paths = lua_toboolean(L, -1) != 0;
		lua_getfield(L, 1, "buildings");
		if (!lua_isnil(L, -1))
			o.buildings = lua_toboolean(L, -1) != 0;
		lua_getfield(L, 1, "selectedOnly");
		if (!lua_isnil(L, -1))
			o.selectedOnly = lua_toboolean(L, -1) != 0;
		lua_pop(L, 4);
		DebugMode::setOptions(o);
	}
	lua_createtable(L, 0, 4);
	setBool(L, "cells", o.cells);
	setBool(L, "paths", o.paths);
	setBool(L, "buildings", o.buildings);
	setBool(L, "selectedOnly", o.selectedOnly);
	return 1;
}

int gDebugPause(lua_State *L)
{
	const char *why = nullptr;
	if (!DebugMode::pause(lua_toboolean(L, 1) != 0, &why))
		return fail(L, why ? why : "it cannot");
	lua_pushboolean(L, 1);
	return 1;
}

int gDebugStep(lua_State *L)
{
	const char *why = nullptr;
	if (!DebugMode::step(static_cast<int>(luaL_optinteger(L, 1, 1)), &why))
		return fail(L, why ? why : "it cannot");
	lua_pushboolean(L, 1);
	return 1;
}

int gDebugText(lua_State *L)
{
	const std::string text = DebugMode::text();
	lua_pushlstring(L, text.data(), text.size());
	return 1;
}

int gDebugDrawn(lua_State *L)
{
	const DebugMode::Drawn d = DebugMode::lastDrawn();
	lua_createtable(L, 0, 5);
	setNumber(L, "objects", d.objects);
	setNumber(L, "cells", d.cells);
	setNumber(L, "goalCells", d.goalCells);
	setNumber(L, "pathPoints", d.pathPoints);
	setNumber(L, "buildingCells", d.buildingCells);
	return 1;
}

int gDebugWindowShot(lua_State *L)
{
	// <VK8_DUMP_DIR>\<name>.bmp, as game.snapshot's
	const char *name = luaL_checkstring(L, 1);
	const char *dir = getenv("VK8_DUMP_DIR");
	const std::string path = std::string(dir && *dir ? dir : ".") + "\\" + name + ".bmp";
	lua_pushboolean(L, DebugMode::saveWindow(path.c_str()));
	return 1;
}

int gLoadInfo(lua_State *L)
{
	// (R7.7) the game being loaded (its load screen): { map, players = { { slot, name, team (0: none), faction, side,
	// color, progress (0..100), human, observer, local }, ... } } (the occupied slots); nil when there is none
	if (!TheGameInfo)
	{
		if (RA3CampaignData5::isMissionActive())
		{
			const RA3CampaignData5::ActiveCampaignMission &cm = RA3CampaignData5::activeMission();
			lua_createtable(L, 0, 10);
			setBool(L, "campaign", true);
			setBool(L, "network", false);
			setString(L, "faction", cm.faction.c_str());
			setInteger(L, "mission", cm.mission);
			setString(L, "difficulty", cm.difficulty.c_str());
			setString(L, "mapFile", cm.mapName.c_str());
			if (!cm.displayName.empty())
				setString(L, "map", cm.displayName.c_str());
			else
				setString(L, "map", cm.mapName.c_str());
			if (!cm.commanderPortrait.empty())
				setString(L, "commander", cm.commanderPortrait.c_str());
			if (!cm.loadScreenImage.empty())
				setString(L, "loadScreenImage", cm.loadScreenImage.c_str());
			if (!cm.loadScreenText.empty())
				setString(L, "loadScreenText", cm.loadScreenText.c_str());
			lua_createtable(L, 1, 0);
			lua_createtable(L, 0, 9);
			setInteger(L, "slot", 1);
			setString(L, "name", "Commander");
			setInteger(L, "team", 1);
			const std::string facKey = "INI:Faction" + cm.faction;
			Bool exists = FALSE;
			const UnicodeString facLabel = TheGameText ? TheGameText->fetch(facKey.c_str(), &exists) : UnicodeString();
			if (exists)
				setUtf8(L, "faction", facLabel);
			else
				setString(L, "faction", cm.faction.c_str());
			setString(L, "side", cm.faction.c_str());
			setInteger(L, "progress", TheGameLogic ? TheGameLogic->getLoadProgress(0) : 0);
			setBool(L, "human", true);
			setBool(L, "observer", false);
			setBool(L, "local", true);
			lua_rawseti(L, -2, 1);
			lua_setfield(L, -2, "players");
			return 1;
		}
		if (RA3Tutorial::isActive())
		{
			const RA3Tutorial::State &st = RA3Tutorial::state();
			const std::vector<RA3Tutorial::Lesson> all = RA3Tutorial::lessons(false);
			lua_createtable(L, 0, 8);
			setBool(L, "tutorial", true);
			setBool(L, "network", false);
			setInteger(L, "lesson", st.lesson);
			if (st.lesson >= 1 && st.lesson <= static_cast<int>(all.size()))
			{
				const RA3Tutorial::Lesson &l = all[static_cast<size_t>(st.lesson - 1)];
				setString(L, "mapFile", l.map.c_str());
				Bool exists = FALSE;
				if (TheGameText)
				{
					const UnicodeString title = TheGameText->fetch(l.titleKey.c_str(), &exists);
					if (exists)
						setUtf8(L, "map", title);
					else
						setString(L, "map", l.titleKey.c_str());
					exists = FALSE;
					const UnicodeString sum = TheGameText->fetch(l.summaryKey.c_str(), &exists);
					if (exists)
						setUtf8(L, "summary", sum);
				}
				setString(L, "image", l.image.c_str());
			}
			lua_createtable(L, 1, 0);
			lua_createtable(L, 0, 9);
			setInteger(L, "slot", 1);
			Bool exists = FALSE;
			const UnicodeString allied = TheGameText ? TheGameText->fetch("INI:FactionAllies", &exists) : UnicodeString();
			setString(L, "name", "Commander");
			setInteger(L, "team", 1);
			if (exists)
				setUtf8(L, "faction", allied);
			else
				setString(L, "faction", "Allies");
			setString(L, "side", "Allies");
			setInteger(L, "progress", TheGameLogic ? TheGameLogic->getLoadProgress(0) : 0);
			setBool(L, "human", true);
			setBool(L, "observer", false);
			setBool(L, "local", true);
			lua_rawseti(L, -2, 1);
			lua_setfield(L, -2, "players");
			return 1;
		}
		if (TheGlobalData && TheGlobalData->m_mapName.isNotEmpty())
		{
			const AsciiString mapFile = RA3Game::originalMap(TheGlobalData->m_mapName);
			const MapMetaData *md = TheMapCache ? TheMapCache->findMap(mapFile) : nullptr;
			lua_createtable(L, 0, 3);
			setString(L, "mapFile", mapFile.str());
			setUtf8(L, "map", mapTitle(mapFile, md));
			if (md)
				setString(L, "preview", mapPreview(mapFile).c_str());
			return 1;
		}
		lua_pushnil(L);
		return 1;
	}
	lua_createtable(L, 0, 6);
	const AsciiString mapFile = TheGameInfo->getMap();
	setString(L, "mapFile", mapFile.str());
	setBool(L, "network", TheNetwork != nullptr || RA3Lan::isOpen());
	setBool(L, "replay", TheRecorder != nullptr && TheRecorder->isPlaybackMode());
	const MapMetaData *md = TheMapCache ? TheMapCache->findMap(mapFile) : nullptr;
	if (mapFile.isNotEmpty())
	{
		setUtf8(L, "map", mapTitle(mapFile, md));
		if (md)
			setString(L, "preview", mapPreview(mapFile).c_str());
	}
	lua_newtable(L);
	lua_Integer n = 0;
	const Int local = TheGameInfo->getLocalSlotNum();
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = TheGameInfo->getConstSlot(i);
		if (!slot || !slot->isOccupied())
			continue;
		lua_createtable(L, 0, 10);
		setInteger(L, "slot", i + 1);
		setUtf8(L, "name", slot->getName());
		setInteger(L, "team", slot->getTeamNumber() >= 0 ? slot->getTeamNumber() + 1 : 0);
		const Int t = slot->getPlayerTemplate();
		const PlayerTemplate *pt = t >= 0 && ThePlayerTemplateStore ? ThePlayerTemplateStore->getNthPlayerTemplate(t) : nullptr;
		const bool observer = t == PLAYERTEMPLATE_OBSERVER || (pt && pt->isObserver());
		if (pt)
		{
			const bool isDualRau = Sage::isDualRauSide(pt->getSide().str());
			setUtf8(L, "faction", rauFactionLabel(pt->getDisplayName(), isDualRau));
			setString(L, "side", pt->getSide().str());
			setString(L, "origin", isDualRau ? "rau" : "ra3");
		}
		else if (observer && TheGameText)
			setUtf8(L, "faction", TheGameText->fetch("INI:FactionObserver"));
		const MultiplayerColorDefinition *c = TheMultiplayerSettings && slot->getColor() >= 0
		                                      ? TheMultiplayerSettings->getColor(slot->getColor()) : nullptr;
		if (c)
			setInteger(L, "color", static_cast<lua_Integer>(c->getColor() & 0x00ffffffu));
		// (the computers do not load: theirs is the local machine's)
		const Int progress = TheGameLogic ? TheGameLogic->getLoadProgress(slot->isHuman() ? i : local) : 0;
		setInteger(L, "progress", progress);
		setBool(L, "human", slot->isHuman() != FALSE);
		setBool(L, "observer", observer);
		setBool(L, "local", i == local);
		lua_rawseti(L, -2, ++n);
	}
	lua_setfield(L, -2, "players");
	return 1;
}

// --- EngagingContent.xml & EngagingContentCommon.xml (feg_m_load) ----------------------------------------

struct EngagingSlideDef
{
	std::string id;
	std::string titleId;
	std::string descId;
	std::string imageId;
};

struct EngagingSequenceDef
{
	std::string id;
	std::string mapName;
	std::string mapStem;
	std::string requiredGroup;
	std::string randomGroup;
	std::vector<EngagingSlideDef> requiredItems;
	std::vector<EngagingSlideDef> randomItems;
};

std::string assetInstanceShortName(const Sage::Asset *a)
{
	if (!a || !a->name)
		return std::string();
	const char *colon = strchr(a->name, ':');
	return colon ? std::string(colon + 1) : std::string(a->name);
}

std::string normalizeEngagingMapStem(const std::string &raw)
{
	size_t b = 0, e = raw.size();
	while (b < e && (raw[b] == ' ' || raw[b] == '\t' || raw[b] == '\r' || raw[b] == '\n'))
		++b;
	while (e > b && (raw[e - 1] == ' ' || raw[e - 1] == '\t' || raw[e - 1] == '\r' || raw[e - 1] == '\n'))
		--e;
	std::string s = raw.substr(b, e - b);
	const size_t slash = s.find_last_of("\\/");
	if (slash != std::string::npos)
		s = s.substr(slash + 1);
	for (char &c : s)
		c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
	if (s.size() > 4 && s.compare(s.size() - 4, 4, ".map") == 0)
		s.resize(s.size() - 4);
	return s;
}

std::string trimLocalizedText(const std::string &in)
{
	size_t b = 0, e = in.size();
	while (b < e)
	{
		const unsigned char ch = static_cast<unsigned char>(in[b]);
		if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n')
			++b;
		else if (b + 3 <= e && static_cast<unsigned char>(in[b]) == 0xE3 &&
		         static_cast<unsigned char>(in[b + 1]) == 0x80 && static_cast<unsigned char>(in[b + 2]) == 0x80)
			b += 3;
		else
			break;
	}
	while (e > b)
	{
		const unsigned char ch = static_cast<unsigned char>(in[e - 1]);
		if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n')
			--e;
		else if (e >= b + 3 && static_cast<unsigned char>(in[e - 3]) == 0xE3 &&
		         static_cast<unsigned char>(in[e - 2]) == 0x80 && static_cast<unsigned char>(in[e - 1]) == 0x80)
			e -= 3;
		else
			break;
	}
	return in.substr(b, e - b);
}

std::string fetchEngagingString(const std::string &rawId, std::string &outKey)
{
	if (rawId.empty())
	{
		outKey.clear();
		return std::string();
	}
	outKey = rawId.find(':') != std::string::npos ? rawId : ("ECS:" + rawId);
	if (TheGameText)
	{
		Bool exists = FALSE;
		UnicodeString ws = TheGameText->fetch(outKey.c_str(), &exists);
		if (!exists)
		{
			std::string upper = outKey;
			for (char &c : upper)
				c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
			ws = TheGameText->fetch(upper.c_str(), &exists);
		}
		if (exists)
		{
			AsciiString utf8;
			utf8.translate(ws);
			return trimLocalizedText(utf8.str());
		}
	}
	return rawId;
}

const std::vector<EngagingSequenceDef> &engagingSequencesCatalog()
{
	static std::vector<EngagingSequenceDef> s_sequences;
	static const SageAssetManager *s_builtFor = nullptr;
	static size_t s_builtStreams = 0;

	SageAssetManager *mgr = SageAssetManager::mapManager();
	if (!mgr)
		mgr = SageAssetManager::active();
	if (!mgr)
	{
		s_sequences.clear();
		s_builtFor = nullptr;
		s_builtStreams = 0;
		return s_sequences;
	}
	Sage::ScopedGame sg(mgr->game());

	Sage::AssetDatabase &db = mgr->database();
	if (s_builtFor == mgr && s_builtStreams == db.streamCount() && !s_sequences.empty())
		return s_sequences;

	s_sequences.clear();
	s_builtFor = mgr;
	s_builtStreams = db.streamCount();

	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!layout)
		return s_sequences;

	const Sage::XmlType *ecType = layout->type("EngagingContent");
	const Sage::XmlType *grpType = layout->type("EngagingContentGroup");
	const Sage::XmlType *seqType = layout->type("EngagingContentSequence");
	if (!ecType || !grpType || !seqType)
		return s_sequences;

	auto readSlide = [&](uint32_t instanceId, EngagingSlideDef &out) -> bool
	{
		if (!instanceId)
			return false;
		const Sage::Asset *a = db.find(ecType->hash, instanceId);
		if (!a || !db.ensureData(a))
			return false;
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (!v.valid())
			return false;
		out.id = assetInstanceShortName(a);
		out.titleId = v.string("TitleId");
		out.descId = v.string("DescId");
		out.imageId = v.string("ImageId");
		return !out.imageId.empty() || !out.descId.empty() || !out.titleId.empty();
	};

	auto readGroup = [&](uint32_t groupInstanceId, std::string &groupName, std::vector<EngagingSlideDef> &outItems)
	{
		groupName.clear();
		outItems.clear();
		if (!groupInstanceId)
			return;
		const Sage::Asset *ga = db.find(grpType->hash, groupInstanceId);
		if (!ga || !db.ensureData(ga))
			return;
		const Sage::XmlView gv = Sage::XmlView::of(ga, *layout);
		if (!gv.valid())
			return;
		groupName = assetInstanceShortName(ga);
		const std::vector<uint32_t> refs = gv.ids("EngagingContent");
		for (uint32_t ecId : refs)
		{
			EngagingSlideDef slide;
			if (readSlide(ecId, slide))
				outItems.push_back(std::move(slide));
		}
	};

	const std::vector<const Sage::Asset *> allSeqs = db.all(seqType->hash);
	for (const Sage::Asset *sa : allSeqs)
	{
		if (!sa || !db.ensureData(sa))
			continue;
		const Sage::XmlView sv = Sage::XmlView::of(sa, *layout);
		if (!sv.valid())
			continue;
		EngagingSequenceDef def;
		def.id = assetInstanceShortName(sa);
		def.mapName = sv.string("MapName");
		def.mapStem = normalizeEngagingMapStem(def.mapName);
		readGroup(sv.id("RequiredContent"), def.requiredGroup, def.requiredItems);
		readGroup(sv.id("RandomContent"), def.randomGroup, def.randomItems);
		s_sequences.push_back(std::move(def));
	}

	std::sort(s_sequences.begin(), s_sequences.end(), [](const EngagingSequenceDef &a, const EngagingSequenceDef &b)
	{
		return _stricmp(a.id.c_str(), b.id.c_str()) < 0;
	});
	return s_sequences;
}

int gEngagingContent(lua_State *L)
{
	// game.engagingContent([mapName [, deterministic]]) -> {
	//   sequence, sequenceMapName, requestedMap, matchedByMap, requiredGroup, randomGroup, requiredCount,
	//   items = { { id, titleId, titleKey, title, descId, descKey, description, image, required }, ... }
	// }
	std::string requested;
	if (!lua_isnoneornil(L, 1))
	{
		requested = luaL_checkstring(L, 1);
	}
	else if (TheGameInfo && TheGameInfo->getMap().isNotEmpty())
	{
		requested = TheGameInfo->getMap().str();
	}
	else if (RA3CampaignData5::isMissionActive())
	{
		requested = RA3CampaignData5::activeMission().mapName;
	}
	else if (RA3Tutorial::isActive())
	{
		const RA3Tutorial::State &st = RA3Tutorial::state();
		const std::vector<RA3Tutorial::Lesson> all = RA3Tutorial::lessons(false);
		if (st.lesson >= 1 && st.lesson <= static_cast<int>(all.size()))
			requested = all[static_cast<size_t>(st.lesson - 1)].map;
	}
	const bool deterministic = lua_toboolean(L, 2) != 0;

	const std::vector<EngagingSequenceDef> &catalog = engagingSequencesCatalog();
	const std::string stem = normalizeEngagingMapStem(requested);

	const EngagingSequenceDef *matched = nullptr;
	const EngagingSequenceDef *fallback = nullptr;
	bool matchedByMap = false;

	for (const EngagingSequenceDef &seq : catalog)
	{
		if (_stricmp(seq.id.c_str(), "DefaultEngagingContentSequence") == 0 ||
		    seq.mapStem == "defaultengagingcontentsequence")
		{
			fallback = &seq;
		}
		if (!stem.empty() && !matched)
		{
			if (seq.mapStem == stem || _stricmp(seq.id.c_str(), stem.c_str()) == 0)
			{
				matched = &seq;
				matchedByMap = (_stricmp(seq.id.c_str(), "DefaultEngagingContentSequence") != 0);
			}
		}
	}
	if (!matched)
		matched = fallback ? fallback : (!catalog.empty() ? &catalog.front() : nullptr);

	lua_createtable(L, 0, 8);
	setString(L, "requestedMap", requested.c_str());
	if (!matched)
	{
		setString(L, "sequence", "");
		setString(L, "sequenceMapName", "");
		setBool(L, "matchedByMap", false);
		setString(L, "requiredGroup", "");
		setString(L, "randomGroup", "");
		setInteger(L, "requiredCount", 0);
		lua_newtable(L);
		lua_setfield(L, -2, "items");
		return 1;
	}

	setString(L, "sequence", matched->id.c_str());
	setString(L, "sequenceMapName", matched->mapName.c_str());
	setBool(L, "matchedByMap", matchedByMap);
	setString(L, "requiredGroup", matched->requiredGroup.c_str());
	setString(L, "randomGroup", matched->randomGroup.c_str());

	std::vector<std::pair<EngagingSlideDef, bool>> ordered;
	std::set<std::string> seenIds;
	for (const EngagingSlideDef &s : matched->requiredItems)
	{
		ordered.push_back(std::make_pair(s, true));
		if (!s.id.empty())
			seenIds.insert(s.id);
	}
	const size_t requiredCount = ordered.size();

	std::vector<EngagingSlideDef> pool;
	pool.reserve(matched->randomItems.size());
	for (const EngagingSlideDef &s : matched->randomItems)
	{
		if (!s.id.empty() && seenIds.count(s.id) != 0)
			continue;
		pool.push_back(s);
	}
	if (!deterministic && pool.size() > 1)
	{
		static std::mt19937 s_rng(static_cast<unsigned>(std::random_device{}() ^ GetTickCount()));
		std::shuffle(pool.begin(), pool.end(), s_rng);
	}
	for (EngagingSlideDef &s : pool)
		ordered.push_back(std::make_pair(std::move(s), false));

	setInteger(L, "requiredCount", static_cast<lua_Integer>(requiredCount));
	lua_createtable(L, static_cast<int>(ordered.size()), 0);
	for (size_t i = 0; i < ordered.size(); ++i)
	{
		const EngagingSlideDef &s = ordered[i].first;
		const bool isReq = ordered[i].second;
		std::string titleKey, descKey;
		const std::string title = fetchEngagingString(s.titleId, titleKey);
		const std::string desc = fetchEngagingString(s.descId, descKey);

		lua_createtable(L, 0, 9);
		setString(L, "id", s.id.c_str());
		setString(L, "titleId", s.titleId.c_str());
		setString(L, "titleKey", titleKey.c_str());
		setString(L, "title", title.c_str());
		setString(L, "descId", s.descId.c_str());
		setString(L, "descKey", descKey.c_str());
		setString(L, "description", desc.c_str());
		setString(L, "image", s.imageId.c_str());
		setBool(L, "required", isReq);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, "items");
	return 1;
}

void setSeries(lua_State *L, const char *key, const std::vector<int> &values)
{
	lua_createtable(L, static_cast<int>(values.size()), 0);
	for (size_t i = 0; i < values.size(); ++i)
	{
		lua_pushinteger(L, values[i]);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, key);
}

int gPostGame(lua_State *L)
{
	// (R7.7) how the last game went (the statistics after it): nil before the first; { over (it has ended), map (its
	// title), length (seconds), every (seconds between the samples), times (when each was taken), players = { { slot, name, faction, side, template,
	// image (its faction's picture), color, team (0: none), local, human, won, defeated, defeatedAt (seconds),
	// stats = { unitsBuilt, unitsLost, unitsKilled, structuresBuilt, structuresLost, structuresKilled,
	// structuresCaptured, moneyEarned, moneySpent, ... }, units, structures, money (the samples) }, ... } }
	const RA3Game::PostGame &pg = RA3Game::postGame();
	if (!pg.recorded)
	{
		lua_pushnil(L);
		return 1;
	}
	const Bool ra3Stats = ScoreKeeper::ra3PostGameStatsOn();
	const RA3Profile::PostGameUIConfig uiCfg = ra3Stats ? RA3Profile::postGameUIConfig() : RA3Profile::PostGameUIConfig();
	const lua_Number second = static_cast<lua_Number>(LOGICFRAMES_PER_SECOND);
	lua_createtable(L, 0, ra3Stats ? 8 : 5);
	setBool(L, "over", pg.over);
	const AsciiString mapFile(pg.map.c_str());
	const MapMetaData *md = TheMapCache && !pg.map.empty() ? TheMapCache->findMap(mapFile) : nullptr;
	if (md)
		setUtf8(L, "map", mapTitle(mapFile, *md));
	else if (!pg.map.empty())
		setString(L, "map", mapShortName(mapFile).c_str());
	setNumber(L, "length", pg.frames / second);
	setNumber(L, "every", pg.every / second);
	if (ra3Stats)
	{
		setBool(L, "isUprising", Sage::isUprisingData() != FALSE);
		std::string sep = ":";
		if (TheGameText)
		{
			Bool exists = FALSE;
			const UnicodeString u = TheGameText->fetch("GUI:ElapsedTimeSeparator", &exists);
			if (exists && !u.isEmpty())
			{
				AsciiString utf8;
				utf8.translate(u);
				if (!utf8.isEmpty())
					sep = utf8.str();
			}
		}
		setString(L, "elapsedTimeSeparator", sep.c_str());
		lua_createtable(L, static_cast<int>(uiCfg.stats.size()), 0);
		for (size_t i = 0; i < uiCfg.stats.size(); ++i)
		{
			lua_createtable(L, 0, 2);
			setString(L, "type", uiCfg.stats[i].type.c_str());
			setString(L, "label", uiCfg.stats[i].label.c_str());
			lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
		}
		lua_setfield(L, -2, "statDefs");
	}
	lua_createtable(L, static_cast<int>(pg.sampleFrames.size()), 0);
	for (size_t i = 0; i < pg.sampleFrames.size(); ++i)
	{
		lua_pushnumber(L, pg.sampleFrames[i] / second);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, "times");
	lua_createtable(L, static_cast<int>(pg.players.size()), 0);
	for (size_t i = 0; i < pg.players.size(); ++i)
	{
		const RA3Game::PostGamePlayer &r = pg.players[i];
		lua_createtable(L, 0, ra3Stats ? 24 : 20);
		setInteger(L, "slot", r.slot + 1);
		setString(L, "name", r.name.c_str());
		if (Sage::isDualRauSide(r.side.c_str()))
		{
			UnicodeString u;
			u.translate(AsciiString(r.faction.c_str()));
			setUtf8(L, "faction", rauFactionLabel(u, true));
			setString(L, "origin", "rau");
		}
		else
		{
			setString(L, "faction", r.faction.c_str());
			setString(L, "origin", "ra3");
		}
		setString(L, "side", r.side.c_str());
		setString(L, "template", r.templateName.c_str());
		const std::string &t = r.templateName;
		std::string image;
		if (ra3Stats)
		{
			// (RA3 1.12 0x00A97250 & Uprising 1.0 0x00AA8550, E1) faction icon from UIComponentPostGame
			const char *baseSide = Sage::baseSideName(r.side.c_str());
			if (_stricmp(baseSide, "Allies") == 0)
				image = uiCfg.alliesImage;
			else if (_stricmp(baseSide, "Soviet") == 0)
				image = uiCfg.sovietImage;
			else if (_stricmp(baseSide, "Japan") == 0)
				image = uiCfg.japanImage;
			else if (_stricmp(baseSide, "Yuriko") == 0 && (Sage::isUprisingData() || Sage::isDualRauSide(r.side.c_str())))
				image = uiCfg.yurikoImage;
			else
				image = factionImage(t.compare(0, 7, "Faction") == 0 ? t.c_str() + 7 : t.c_str());
			if (image.empty())
				image = uiCfg.defaultImage;
			if (!image.empty() && image.compare(0, 8, "rauflag:") != 0 && Sage::isDualRauSide(r.side.c_str()))
				image = "rauflag:" + image;
		}
		else
		{
			image = factionImage(t.compare(0, 7, "Faction") == 0 ? t.c_str() + 7 : t.c_str());
		}
		if (!image.empty())
			setString(L, "image", image.c_str());
		setInteger(L, "color", r.color);
		setInteger(L, "team", r.team);
		setBool(L, "local", r.local);
		setBool(L, "human", r.human);
		setBool(L, "won", r.won);
		setBool(L, "defeated", r.defeated);
		if (r.defeated)
			setNumber(L, "defeatedAt", r.defeatedAt / second);
		if (ra3Stats)
		{
			setInteger(L, "length", static_cast<lua_Integer>(r.sessionFrames / LOGICFRAMES_PER_SECOND));
			setInteger(L, "outcome", r.outcome);
			const unsigned stepFrames = pg.every > 0 ? pg.every : 45u;
			lua_createtable(L, static_cast<int>(r.superweaponFrames.size()), 0);
			for (size_t k = 0; k < r.superweaponFrames.size(); ++k)
			{
				lua_pushinteger(L, static_cast<lua_Integer>(r.superweaponFrames[k] / stepFrames));
				lua_rawseti(L, -2, static_cast<lua_Integer>(k + 1));
			}
			lua_setfield(L, -2, "superweaponSamples");
		}
		lua_createtable(L, 0, ra3Stats ? 17 : 9);
		setInteger(L, "unitsBuilt", r.unitsBuilt);
		setInteger(L, "unitsLost", r.unitsLost);
		setInteger(L, "unitsKilled", r.unitsKilled);
		setInteger(L, "structuresBuilt", r.structuresBuilt);
		setInteger(L, "structuresLost", r.structuresLost);
		setInteger(L, "structuresKilled", r.structuresKilled);
		setInteger(L, "structuresCaptured", r.structuresCaptured);
		setInteger(L, "moneyEarned", r.moneyEarned);
		setInteger(L, "moneySpent", r.moneySpent);
		if (ra3Stats)
		{
			setInteger(L, "structuresSold", r.structuresSold);
			setInteger(L, "structuresCapturedByEnemy", r.structuresCapturedByEnemy);
			setInteger(L, "enemyStructuresInfiltrated", r.enemyStructuresInfiltrated);
			setInteger(L, "unitAbilitiesUsed", r.unitAbilitiesUsed);
			setInteger(L, "commanderPowersUsed", r.commanderPowersUsed);
			setInteger(L, "valueOfUnitsKilled", r.valueOfUnitsKilled);
			setInteger(L, "valueOfUnitsLost", r.valueOfUnitsLost);
			setInteger(L, "superWeaponsBuilt", r.superWeaponsBuilt);
		}
		lua_setfield(L, -2, "stats");
		setSeries(L, "units", r.units);
		setSeries(L, "structures", r.structures);
		setSeries(L, "money", r.money);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, "players");
	return 1;
}

// --- (R7.7) the options screen: Red Alert 3's settings on the engine's (GameClient/RA3Options.h) -----------------------

void pushSetting(lua_State *L, const RA3Options::Setting &st)
{
	lua_createtable(L, 0, 12);
	setString(L, "id", st.id.c_str());
	setString(L, "group", st.group.c_str());
	setString(L, "kind", st.kind == RA3Options::KIND_LIST ? "list" : st.kind == RA3Options::KIND_SLIDER ? "slider" :
	                     st.kind == RA3Options::KIND_TEXT ? "text" : "check");
	if (st.kind == RA3Options::KIND_TEXT)
	{
		setString(L, "text", st.text.c_str());
		setString(L, "savedText", st.savedText.c_str());
	}
	if (st.kind == RA3Options::KIND_LIST)
	{
		lua_createtable(L, static_cast<int>(st.labels.size()), 0);
		for (size_t i = 0; i < st.labels.size(); ++i)
		{
			lua_pushstring(L, st.labels[i].c_str());
			lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
		}
		lua_setfield(L, -2, "labels");
		setInteger(L, "value", st.value + 1);
		setInteger(L, "saved", st.saved + 1);
	}
	else
	{
		setInteger(L, "value", st.value);
		setInteger(L, "saved", st.saved);
	}
	setInteger(L, "min", st.min);
	setInteger(L, "max", st.max);
	setInteger(L, "step", st.step);
	setBool(L, "enabled", st.enabled);
	setBool(L, "afterRestart", st.afterRestart);
}

int gOptions(lua_State *L)
{
	// game.options([begin]) -> { [id] = { id, group, kind ("list", "slider", "check", (R11.3) "text": text, savedText),
	// labels (a list's: string keys or
	// texts), value (a list's entry from 1, a slider's, a check box's 0 / 1), saved, min, max, step, enabled,
	// afterRestart }, ... }; begin: the settings as saved again (the options screen opens)
	if (lua_toboolean(L, 1))
		RA3Options::begin();
	const std::vector<RA3Options::Setting> &all = RA3Options::settings();
	lua_createtable(L, 0, static_cast<int>(all.size()));
	for (const RA3Options::Setting &st : all)
	{
		pushSetting(L, st);
		lua_setfield(L, -2, st.id.c_str());
	}
	return 1;
}

int gSetOption(lua_State *L)
{
	// game.setOption(id, value): a list's entry (from 1), a slider's value, a check box's (true / false or 1 / 0);
	// (R11.3) a text field's text
	const std::string id = luaL_checkstring(L, 1);
	for (const RA3Options::Setting &st : RA3Options::settings())
		if (st.id == id && st.kind == RA3Options::KIND_TEXT)
		{
			lua_pushboolean(L, RA3Options::setText(id, luaL_checkstring(L, 2)));
			return 1;
		}
	int value = 0;
	if (lua_isboolean(L, 2))
		value = lua_toboolean(L, 2) ? 1 : 0;
	else
		value = static_cast<int>(luaL_checkinteger(L, 2));
	for (const RA3Options::Setting &st : RA3Options::settings())
		if (st.id == id && st.kind == RA3Options::KIND_LIST)
			--value;
	lua_pushboolean(L, RA3Options::set(id, value));
	return 1;
}

int gSaveOptions(lua_State *L)
{
	RA3Options::save();
	lua_pushboolean(L, 1);
	return 1;
}

int gCancelOptions(lua_State *L)
{
	RA3Options::cancel();
	lua_pushboolean(L, 1);
	return 1;
}

int gDefaultOptions(lua_State *L)
{
	RA3Options::defaults(luaL_checkstring(L, 1));
	lua_pushboolean(L, 1);
	return 1;
}

int gVersion(lua_State *L)
{
	lua_pushstring(L, RA3Options::version().c_str());
	return 1;
}

int gMusic(lua_State *L)
{
	lua_pushboolean(L, RA3Music::play(luaL_optstring(L, 1, "")));
	return 1;
}

int gMusicEvent(lua_State *L)
{
	lua_pushboolean(L, RA3Music::event(luaL_checkstring(L, 1)));
	return 1;
}

int gMusicState(lua_State *L)
{
	const RA3Music::Status s = RA3Music::status();
	lua_newtable(L);
	setString(L, "event", s.event.c_str());
	setInteger(L, "node", s.node);
	setInteger(L, "sample", s.sample);
	setNumber(L, "seconds", s.seconds);
	setInteger(L, "queued", s.queued);
	setInteger(L, "played", s.played);
	setBool(L, "output", s.output);
	return 1;
}

int gTimers(lua_State *L)
{
	// (R7.6) the countdowns shown to all (the interface's timers): the powers of every built object that have one
	// (their SpecialPowerTemplate's RA3PublicTimer: the superweapons)
	lua_newtable(L);
	lua_Integer n = 0;
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	for (Object *o = TheGameLogic ? TheGameLogic->getFirstObject() : nullptr; o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || !o->getControllingPlayer())
			continue;
		for (BehaviorModule **m = o->getBehaviorModules(); m && *m; ++m)
		{
			RA3SpecialPowerModule *sp = RA3SpecialPowerModule::fromBehavior(*m);
			const RA3SpecialPowerTemplate *t = sp ? sp->getSpecialPowerTemplate() : nullptr;
			if (!t || !t->hasRA3PublicTimer())
				continue;
			lua_createtable(L, 0, 7);
			setInteger(L, "object", static_cast<lua_Integer>(o->getID()));
			setInteger(L, "owner", o->getControllingPlayer()->getPlayerIndex());
			setString(L, "power", t->getName().str());
			if (!t->getRA3TimerImage().isEmpty())
				setString(L, "image", t->getRA3TimerImage().str());
			if (!t->getDisplayName().isEmpty())
				setString(L, "displayName", t->getDisplayName().str());
			if (!t->getDescription().isEmpty())
				setString(L, "description", t->getDescription().str());
			Real pctReady = 0.0f;
			bool isPaused = false, isRunning = false;
			uiPowerState(o, sp, pctReady, isPaused, isRunning);
			setNumber(L, "ready", pctReady);
			setBool(L, "paused", isPaused);
			const UnsignedInt ready = sp->getReadyFrame();
			const UnsignedInt left = ready > now ? ready - now : 0;
			setInteger(L, "readyIn", static_cast<lua_Integer>(left));
			setNumber(L, "seconds", left / static_cast<lua_Number>(LOGICFRAMES_PER_SECOND));
			lua_rawseti(L, -2, ++n);
		}
	}
	return 1;
}

int gRadarToWorld(lua_State *L)
{
	// (R7.6) as the radar draws the map in a rectangle (Radar::findDrawPositions: the map's proportions, in the
	// middle; its top is the map's far edge)
	const lua_Number px = luaL_checknumber(L, 1), py = luaL_checknumber(L, 2);
	const lua_Number x0 = luaL_checknumber(L, 3), y0 = luaL_checknumber(L, 4);
	const lua_Number x1 = luaL_checknumber(L, 5), y1 = luaL_checknumber(L, 6);
	Region3D extent;
	if (!TheRadar || !TheTerrainLogic || x1 - x0 < 1 || y1 - y0 < 1)
	{
		lua_pushnil(L);
		return 1;
	}
	TheTerrainLogic->getExtent(&extent);
	ICoord2D ul, lr;
	TheRadar->findDrawPositions(static_cast<Int>(x0), static_cast<Int>(y0), static_cast<Int>(x1 - x0),
	                            static_cast<Int>(y1 - y0), &ul, &lr);
	if (px < ul.x || px > lr.x || py < ul.y || py > lr.y || lr.x <= ul.x || lr.y <= ul.y)
	{
		lua_pushnil(L);
		return 1;
	}
	const lua_Number fx = (px - ul.x) / (lr.x - ul.x), fy = (py - ul.y) / (lr.y - ul.y);
	lua_pushnumber(L, extent.lo.x + fx * extent.width());
	lua_pushnumber(L, extent.lo.y + (1 - fy) * extent.height());
	return 2;
}

void pushButton(lua_State *L, const RA3UIData::Button &b)
{
	lua_createtable(L, 0, 5);
	if (!b.image.empty())
		setString(L, "image", b.image.c_str());
	setString(L, "title", b.title.c_str());
	setString(L, "description", b.description.c_str());
	setString(L, "typeDescription", b.typeDescription.c_str());
}

int gPowerButton(lua_State *L)
{
	// (R7.6) a player power's button: its picture and texts, how many places it needs
	RA3UIData::Button b;
	int targets = 0;
	std::vector<std::string> steps;
	if (!RA3UIData::powerButton(luaL_checkstring(L, 1), b, &targets, &steps))
	{
		lua_pushnil(L);
		return 1;
	}
	pushButton(L, b);
	setInteger(L, "targets", targets);
	// CustomSageEngine (E121 11-30, the interface package BTN-3; r43_result_A-cont 8-2, R43A-13: B0F7C0 aims by the power's TargetType, E1)
	// what a pick is aimed at: its power's TargetType (0 LOCATION, 1 LOCATION_AND_ANGLE, 2 OBJECT, 3 OBJECT_OR_LOCATION, 4 NONE);
	// a button aimed once for each of its powers: stepTypes, each step's
	setInteger(L, "targetType", RA3UIData::powerTargetType(luaL_checkstring(L, 1)));
	// (the user's superweapon fix) a button aimed once for each of its powers in turn (the Chronosphere: its pick, then
	// where it goes): their names
	if (!steps.empty())
	{
		lua_createtable(L, static_cast<int>(steps.size()), 0);
		for (size_t k = 0; k < steps.size(); ++k)
		{
			lua_pushstring(L, steps[k].c_str());
			lua_rawseti(L, -2, static_cast<lua_Integer>(k + 1));
		}
		lua_setfield(L, -2, "steps");
		lua_createtable(L, static_cast<int>(steps.size()), 0);
		for (size_t k = 0; k < steps.size(); ++k)
		{
			lua_pushinteger(L, RA3UIData::powerTargetType(steps[k].c_str()));
			lua_rawseti(L, -2, static_cast<lua_Integer>(k + 1));
		}
		lua_setfield(L, -2, "stepTypes");
	}
	return 1;
}

namespace
{
struct PowerSourceFind
{
	const RA3SpecialPowerTemplate *sp = nullptr;
	Object *best = nullptr;
	UnsignedInt bestReady = ~0u;
};

void findPowerSource(Object *obj, void *userData)
{
	PowerSourceFind *f = static_cast<PowerSourceFind *>(userData);
	if (!obj || obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD))
		return;
	RA3SpecialPowerModule *spm = RA3ObjectExtension::specialPowerModule(obj, f->sp);
	if (!spm)
		return;
	const UnsignedInt ready = spm->getReadyFrame();
	if (!f->best || ready < f->bestReady)
	{
		f->best = obj;
		f->bestReady = ready;
	}
}
}

/// (the user's superweapon fix) game.playerPowers() -> the local player's powers in its spell book's order
/// (PlayerPowerManager): { { name, source, ready, readyIn, usable }, ... }; each with the object that has it ready
/// soonest: the spell book itself (the protocols), else one of the player's buildings, built and not being sold (the
/// superweapons: the Proton Collider's, the Chronosphere's); one no object has is left out
int gPlayerPowers(lua_State *L)
{
	lua_newtable(L);
	Player *p = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	Object *book = p && TheGameLogic ? TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook()) : nullptr;
	if (!book || !TheRA3SpecialPowerStore)
		return 1;
	Sage::ScopedGame sg(SageAssetManager::gameForEngineName(book->getTemplate()->getName().str()));
	const UnsignedInt now = TheGameLogic->getFrame();
	lua_Integer n = 0;
	for (const std::string &name : RA3UIData::playerPowers(book->getTemplate()->getName().str()))
	{
		const std::string engine = Sage::definitionPrefix() + name;
		const Int scriptAvail = RA3Scripts::hasRA3Scripts()
			? RA3Scripts::specialPowerAvailabilityForPlayer(p, engine.c_str())
			: RA3Scripts::POWER_AVAIL_AVAILABLE;
		if (scriptAvail == RA3Scripts::POWER_AVAIL_HIDDEN)
			continue;
		const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore->findSpecialPowerTemplate(AsciiString(engine.c_str()));
		if (!sp)
			continue;
		Object *source = RA3ObjectExtension::specialPowerModule(book, sp) ? book : nullptr;
		if (!source)
		{
			PowerSourceFind f;
			f.sp = sp;
			p->iterateObjects(findPowerSource, &f);
			source = f.best;
		}
		RA3SpecialPowerModule *spm = source ? RA3ObjectExtension::specialPowerModule(source, sp) : nullptr;
		if (!spm)
			continue;
		lua_createtable(L, 0, 6);
		setString(L, "name", engine.c_str());
		setInteger(L, "source", static_cast<lua_Integer>(source->getID()));
		Real pctReady = 0.0f;
		bool isPaused = false, isRunning = false;
		uiPowerState(source, spm, pctReady, isPaused, isRunning);
		setNumber(L, "ready", pctReady);
		setBool(L, "paused", isPaused);
		const UnsignedInt ready = spm->getReadyFrame();
		setInteger(L, "readyIn", ready > now ? static_cast<lua_Integer>(ready - now) : 0);
		const bool usable = scriptAvail == RA3Scripts::POWER_AVAIL_AVAILABLE && TheRA3SpecialPowerStore->canUseSpecialPower(source, sp) != FALSE;
		setBool(L, "usable", usable);
		const char *packGreyOld = CSE_LOGIC_ENV("CSE_RA3_POWERS_MCV_PACK_GREY_OLD");
		const bool packGreyOn = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!(packGreyOld != nullptr && packGreyOld[0] == '1');
		bool visible = usable;
		if (packGreyOn)
		{
			visible = sp->playerTechAllows(p) != FALSE;
		}
		setBool(L, "visible", visible);
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

int gProtocolButton(lua_State *L)
{
	const char *tech = luaL_checkstring(L, 1);
	Sage::ScopedGame sg(gameForPlayerOrName(localPlayer(), tech));
	RA3UIData::Button b;
	if (!RA3UIData::protocolButton(tech, b))
	{
		lua_pushnil(L);
		return 1;
	}
	pushButton(L, b);
	return 1;
}

int gProtocolStore(lua_State *L)
{
	const char *fac = luaL_checkstring(L, 1);
	const Player *me = localPlayer();
	const bool rau = Sage::isDualRauSide(fac) ||
		(me && Sage::isDualRauSide(me->getSide().str()) && _stricmp(Sage::baseSideName(me->getSide().str()), Sage::baseSideName(fac)) == 0);
	Sage::ScopedGame sg(rau ? Sage::Game::Uprising : (TheSageAssetManager ? TheSageAssetManager->game() : Sage::currentGame()));
	const std::vector<std::vector<std::string> > rows = RA3UIData::protocolStore(fac);
	lua_createtable(L, static_cast<int>(rows.size()), 0);
	for (size_t r = 0; r < rows.size(); ++r)
	{
		lua_createtable(L, static_cast<int>(rows[r].size()), 0);
		for (size_t i = 0; i < rows[r].size(); ++i)
		{
			lua_pushstring(L, rows[r][i].c_str());
			lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
		}
		lua_rawseti(L, -2, static_cast<lua_Integer>(r + 1));
	}
	return 1;
}

int gAbilities(lua_State *L)
{
	// (R7.6) an object's abilities and other commands of its own (its Red Alert 3 command set: SPECIAL_POWER, EVACUATE,
	// ...): their buttons, and how its special powers are
	Object *o = objectArg(L, 1);
	lua_newtable(L);
	if (!o)
		return 1;
	Sage::ScopedGame sg(SageAssetManager::gameForEngineName(o->getTemplate()->getName().str()));
	lua_Integer n = 0;
	for (const RA3UIData::Command &c : RA3UIData::commandSetByName(o->getCommandSetString().str(), o->getTemplate()->getName().str()))
	{
		lua_createtable(L, 0, 12);
		setString(L, "command", c.name.c_str());
		setString(L, "type", c.type.c_str());
		// the place or object it is aimed at (LogicCommandOptions: NEED_TARGET_POS 8; ENEMY, NEUTRAL, ALLY_OBJECT 0..2);
		// (the user's ability fix) without them its special power's TargetType: LOCATION (and LOCATION_AND_ANGLE: the
		// MCVs' unpack) a place, OBJECT an object, OBJECT_OR_LOCATION ("either": the carrier's EMP missile) one of them
		if (c.options & (1u << 8))
			setString(L, "target", "position");
		else if (c.options & 7u)
			setString(L, "target", "object");
		else if (c.targetType == 0 || c.targetType == 1)
			setString(L, "target", "position");
		else if (c.targetType == 2)
			setString(L, "target", "object");
		else if (c.targetType == 3)
			setString(L, "target", "either");
		if (c.targetType == 1)
			setBool(L, "angle", true);
		// (2026-10-29) who an object it is aimed at may be (NEED_TARGET_ENEMY/NEUTRAL/ALLY_OBJECT: 1, 2, 4; 0 any)
		if (c.options & 7u)
			setInteger(L, "relations", static_cast<lua_Integer>(c.options & 7u));
		if (!c.upgrade.empty())
			setString(L, "upgrade", (Sage::definitionPrefix() + c.upgrade).c_str());
		if (!c.object.empty())
			setString(L, "object", c.object.c_str());
		setBool(L, "toggle", c.toggle);
		// CustomSageEngine (E121 11-30, BTN-1) its button's kind (RA3UIData::Command::kind: "Unpack", "AssembleStructure", ...)
		if (!c.kind.empty())
			setString(L, "kind", c.kind.c_str());
		lua_createtable(L, static_cast<int>(c.states.size()), 0);
		for (size_t k = 0; k < c.states.size(); ++k)
		{
			pushButton(L, c.states[k]);
			lua_rawseti(L, -2, static_cast<lua_Integer>(k + 1));
		}
		lua_setfield(L, -2, "buttons");
		if (!c.states.empty() && !c.states[0].image.empty())
			setString(L, "image", c.states[0].image.c_str());
		if (!c.power.empty())
		{
			const std::string engine = Sage::definitionPrefix() + c.power;
			const Int scriptAvail = (RA3Scripts::hasRA3Scripts() && o->getControllingPlayer())
				? RA3Scripts::specialPowerAvailabilityForPlayer(o->getControllingPlayer(), engine.c_str())
				: RA3Scripts::POWER_AVAIL_AVAILABLE;
			if (scriptAvail == RA3Scripts::POWER_AVAIL_HIDDEN)
			{
				lua_pop(L, 1);
				continue;
			}
			setString(L, "power", engine.c_str());
			setInteger(L, "source", static_cast<lua_Integer>(o->getID()));
			const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore ? TheRA3SpecialPowerStore->findSpecialPowerTemplate(AsciiString(engine.c_str())) : nullptr;
			RA3SpecialPowerModule *spm = sp ? RA3ObjectExtension::specialPowerModule(o, sp) : nullptr;
			if (spm)
			{
				const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
				Real pctReady = 0.0f;
				bool isPaused = false, isRunning = false;
				uiPowerState(o, spm, pctReady, isPaused, isRunning);
				setNumber(L, "ready", pctReady);
				setBool(L, "paused", isPaused);
				setBool(L, "running", isRunning);
				const UnsignedInt ready = spm->getReadyFrame();
				setInteger(L, "readyIn", ready > now ? static_cast<lua_Integer>(ready - now) : 0);
				const bool canUse = TheRA3SpecialPowerStore->canUseSpecialPower(o, sp) != FALSE &&
					(!Sage::cc3UnitAbilityGateOn() || (spm->ra3CanUse(nullptr) != FALSE && spm->ra3UpdateAllows(nullptr, INVALID_ANGLE) != FALSE));
				setBool(L, "usable", scriptAvail == RA3Scripts::POWER_AVAIL_AVAILABLE && canUse);
				// CustomSageEngine (E227 12-11, UI-2: the playtest 12-09 issue 45) the object throws its passengers out by its power
				// (RA3EjectPassengersUpdate: Red Alert 3's EjectPassengersSpecialAbilityUpdate, the Century bomber's paratroopers,
				// the Bullfrog's man-cannon): hud/selection.lua greys its button while none of the selected ones carries anyone.
				if (RA3SpecialPowerModule::isUpdateForPower(o->findUpdateModule(NAMEKEY("RA3EjectPassengersUpdate")), sp))
					setBool(L, "ejects", true);
			}
			// CustomSageEngine (E121 11-30, BTN-1; r43_result_A-cont 8-1, R43A-12, E1) an Unpack / AssembleStructure button places a building:
			// which (RA3SpecialAbilityUpdate::placedBuilding: the first STRUCTURE it becomes / puts up)
			const char *cc3HudOld = getenv("CSE_CC3_TACTICAL_HUD_OLD");
			const bool cc3UnpackCheck = Sage::tiberiumGame() && !(cc3HudOld && cc3HudOld[0] == '1');
			if (sp && (c.kind == "Unpack" || c.kind == "AssembleStructure" || cc3UnpackCheck))
				if (const ThingTemplate *tt = RA3SpecialAbilityUpdate::placedBuilding(o, sp))
				{
					setString(L, "place", tt->getName().str());
					if (cc3UnpackCheck && c.kind != "Unpack" && c.kind != "AssembleStructure")
						setString(L, "kind", "Unpack");
				}
			const Int state = RA3ToggleAbilityUpdate::stateOf(o, sp);
			if (state >= 0)
				setInteger(L, "state", state + 1);
		}
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

int gHasUpgrade(lua_State *L)
{
	Object *o = objectArg(L, 1);
	const RA3UpgradeTemplate *u = upgradeArg(L, 2);
	Player *owner = o ? o->getControllingPlayer() : nullptr;
	const char *techFixOld = CSE_LOGIC_ENV("CSE_RA3_TECH_ROTATED_RANGE_LINES_OLD");
	const bool checkSourceBroken = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(techFixOld != nullptr && techFixOld[0] == '1');
	lua_pushboolean(L, o && u && (u->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER
		? (owner && RA3Player::of(owner)->hasRA3UpgradeComplete(u))
		: (RA3ObjectExtension::hasUpgrade(o, u) && !(checkSourceBroken && RA3TechUpgradeReceiver::ra3SourceBrokenFor(o, u)))));
	return 1;
}

namespace
{
bool isFactionDefaultTech(const RA3PlayerTech *tech)
{
	if (!tech)
		return false;
	if (TheRA3PlayerTemplateStore)
	{
		for (const RA3PlayerTemplate *pt : TheRA3PlayerTemplateStore->getAllTemplates())
			if (pt && pt->getDefaultTech() == tech)
				return true;
	}
	return tech->getTechDependencies().empty() && tech->getTechPointsRequired() == 0;
}

bool playerHasRootPrereqsForTech(const RA3PlayerTechManager *tm, const RA3PlayerTech *tech, int depth = 0)
{
	if (!tm || !tech || depth > 16)
		return false;
	const std::vector<const RA3PlayerTech *> &deps = tech->getTechDependencies();
	if (deps.empty())
		return tm->hasTech(tech) != FALSE;
	for (const RA3PlayerTech *dep : deps)
		if (!playerHasRootPrereqsForTech(tm, dep, depth + 1))
			return false;
	return true;
}
}

int gProtocols(lua_State *L)
{
	Player *p = playerArg(L, 1);
	lua_newtable(L);
	const RA3PlayerTechManager *tm = p ? RA3Player::techManagerOf(p) : nullptr;
	if (!p || !tm || !TheRA3PlayerTechStore)
		return 1;
	const Sage::Game wantGame = gameForPlayerOrName(p);
	Sage::ScopedGame sg(wantGame);
	lua_Integer n = 0;
	for (const RA3PlayerTech *tech : TheRA3PlayerTechStore->getAllTechs())
	{
		if (!tech || tech->getGame() != wantGame)
			continue;
		if (!tech->getRawName().startsWith("PlayerTech_") || isFactionDefaultTech(tech))
			continue;
		const Bool bought = tm->hasTech(tech);
		const Bool disabled = tm->isTechDisabled(tech);
		const Bool canBuy = !bought && !disabled && tm->canPurchaseTech(tech);
		if (!bought && !canBuy && !playerHasRootPrereqsForTech(tm, tech))
			continue;	// (another faction's)
		lua_createtable(L, 0, 6);
		setString(L, "name", tech->getRawName().str());
		setBool(L, "bought", bought != FALSE);
		setBool(L, "canBuy", canBuy != FALSE);
		setInteger(L, "cost", static_cast<lua_Integer>(tech->getTechPointsRequired()));
		// (R7.6) the protocols it needs first, and whether the player has them all (the store's "locked")
		setBool(L, "unlocked", !disabled && tm->hasPrerequisites(tech) != FALSE);
		lua_newtable(L);
		lua_Integer k = 0;
		for (const RA3PlayerTech *need : tech->getTechDependencies())
		{
			if (need && !need->getRawName().isEmpty())
			{
				lua_pushstring(L, need->getRawName().str());
				lua_rawseti(L, -2, ++k);
			}
		}
		lua_setfield(L, -2, "needs");
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

// --- commands -------------------------------------------------------------------------------------

#define NEED_OBJECT(o, idx) \
	Object *o = objectArg(L, idx); \
	if (!o) \
		return fail(L, "no such object")

int cBuild(lua_State *L)
{
	NEED_OBJECT(yard, 1);
	const ThingTemplate *t = templateArg(L, 2);
	if (!t)
		return fail(L, "no such building");
	RA3Commands::postConstruct(yard, t);
	return posted(L);
}

int cCancelBuild(lua_State *L)
{
	NEED_OBJECT(yard, 1);
	const ThingTemplate *t = templateArg(L, 2);
	if (!t)
		return fail(L, "no such building");
	RA3Commands::postCancelConstruct(yard, t);
	return posted(L);
}

Coord3D ground(lua_Number x, lua_Number y)
{
	Coord3D c;
	c.x = static_cast<Real>(x);
	c.y = static_cast<Real>(y);
	c.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(c.x, c.y) : 0.0f;
	return c;
}

/// where an order goes to: on a bridge's deck, when one is over the place (the original's orders on a deck carry its height, t38d, E3). (Only the
/// place on the map comes from the pointer: one that points at the ground under a deck gets the deck.) CSE_RA3_UI_DECK_OLD=1: always the ground
Coord3D orderPlace(lua_Number x, lua_Number y)
{
	Coord3D c = ground(x, y);
	const char *old = CSE_LOGIC_ENV("CSE_RA3_UI_DECK_OLD");
	if (TheTerrainLogic == nullptr || Sage::tiberiumGame() || !RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1'))
		return c;
	for (Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr; b = b->getNext())
		if (RA3Bridge::of(b) != nullptr && b->peekBridgeInfo()->curDamageState != BODY_RUBBLE && b->isPointOnBridge(&c))
			c.z = std::max(c.z, b->getBridgeHeight(&c, nullptr));
	return c;
}


int cPlace(lua_State *L)
{
	NEED_OBJECT(yard, 1);
	const ThingTemplate *t = templateArg(L, 2);
	if (!t)
		return fail(L, "no such building");
	const Coord3D at = ground(luaL_checknumber(L, 3), luaL_checknumber(L, 4));
	RA3Commands::postPlace(yard, t, at, static_cast<Real>(luaL_optnumber(L, 5, 0) / DEGREES));
	return posted(L);
}

int gGround(lua_State *L)
{
	// (R7.8 (2)) the ground's height at a place, and the sea's when there is water over it
	if (!TheTerrainLogic)
		return fail(L, "no map");
	const Real x = static_cast<Real>(luaL_checknumber(L, 1)), y = static_cast<Real>(luaL_checknumber(L, 2));
	const Real ground = TheTerrainLogic->getGroundHeight(x, y);
	lua_pushnumber(L, ground);
	Real waterZ = 0;
	if (TheTerrainLogic->isUnderwater(x, y, &waterZ) && waterZ > ground)
		lua_pushnumber(L, waterZ);
	else
		lua_pushnil(L);
	return 2;
}

/// CustomSageEngine (E121 11-30, the interface package BTN-1; r43_result_A-cont 8-1, R43A-12: B15000 / B14C70 -> A94B00 -> 5535F0 -> 4F6940 -> 4E7590, E1 + E2)
/// game.canUnpack(unit, building, x, y, degrees) -> true, or nil and why: whether the unit's Unpack / AssembleStructure ability
/// would put that building down there, turned so (RA3SpecialAbilityUpdate::unpackCode: the build assistant, the unit the
/// builder). Where the unit's player does not see now (A94B00: shroud != CLEAR -> code != 5 && code != 9, where 4E7590 code 5 is
/// slope LBC_NOT_FLAT_ENOUGH and code 9 is black shroud CELLSHROUD_SHROUDED / out of ground control), explored fog hides hidden
/// blockers while black shroud, steep terrain, and off-map extent still fail (CSE_RA3_UI_PLACE_QUEUE_R3_OLD=1: as before)
int gCanUnpack(lua_State *L)
{
	Object *unit = objectArg(L, 1);
	if (!unit)
		return fail(L, "no such object");
	const ThingTemplate *t = templateArg(L, 2);
	if (!t)
		return fail(L, "no such building");
	const Coord3D at = ground(luaL_checknumber(L, 3), luaL_checknumber(L, 4));
	const Real angle = static_cast<Real>(luaL_optnumber(L, 5, 0) / DEGREES);
	const Int code = RA3SpecialAbilityUpdate::unpackCode(unit, t, at, angle);
	if (code < 0)
		return fail(L, "it puts no such building down");
	const Player *p = unit->getControllingPlayer();
	const CellShroudStatus shroud = (p && ThePartitionManager)
		? ThePartitionManager->getShroudStatusForPlayer(p->getPlayerIndex(), &at)
		: CELLSHROUD_CLEAR;
	const Bool seen = (shroud == CELLSHROUD_CLEAR);
	const char *uiR3Env = CSE_LOGIC_ENV("CSE_RA3_UI_PLACE_QUEUE_R3_OLD");
	const bool uiR3On = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(uiR3Env && uiR3Env[0] == '1');
	bool ok = false;
	if (CC3BuildAssistant::freePlacementOn())
	{
		Region3D mapExtent;
		const bool inMap = !TheTerrainLogic || (TheTerrainLogic->getExtent(&mapExtent), mapExtent.containsWithin(at.asCoord2D()));
		if (seen)
			ok = (code == LBC_OK);
		else
			ok = inMap && shroud != CELLSHROUD_SHROUDED && code != LBC_SHROUD && code != LBC_RESTRICTED_TERRAIN &&
				code != LBC_NOT_FLAT_ENOUGH && code != LBC_TOO_CLOSE_TO_SUPPLIES;
	}
	else if (uiR3On)
	{
		Region3D mapExtent;
		const bool inMap = !TheTerrainLogic || (TheTerrainLogic->getMaximumPathfindExtent(&mapExtent), mapExtent.containsWithin(at.asCoord2D()));
		if (seen)
			ok = (code == LBC_OK);
		else
			ok = inMap && shroud != CELLSHROUD_SHROUDED && code != LBC_SHROUD && code != LBC_NOT_FLAT_ENOUGH;
	}
	else
	{
		ok = (code == LBC_OK || (!seen && code != LBC_SHROUD));
	}
	if (ok)
	{
		lua_pushboolean(L, 1);
		return 1;
	}
	static char why[64];
	snprintf(why, sizeof(why), "legal build code %d", (int)code);
	return fail(L, why);
}

/// CustomSageEngine (E121 11-30, BTN-3; r43_result_A-cont 8-2, R43A-13: the original's A86C20, the power's check of an object, E1)
/// game.powerTakes(power, target [, source]) -> true, or nil and why: whether the power may be aimed at that object: its
/// ObjectFilter (when it has one; from the source, by default the local player's spell book) and its target's statuses
/// (SpecialPowerTemplate::ra3TargetAllows), and all else the logic asks (838500: the power's module, ra3TargetValid; not with
/// CSE_RA3_AIM_STEPS_OLD=1)
int gPowerTakes(lua_State *L)
{
	const char *name = luaL_checkstring(L, 1);
	const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore ? TheRA3SpecialPowerStore->findSpecialPowerTemplate(AsciiString(name)) : nullptr;
	if (!sp)
		return fail(L, "no such power");
	Object *target = objectArg(L, 2);
	if (!target)
		return fail(L, "no such target");
	Object *source = objectArg(L, 3);
	if (!source)
	{
		Player *p = localPlayer();
		source = p && TheGameLogic ? TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook()) : nullptr;
	}
	if (sp->getRA3ObjectFilter() && !sp->getRA3ObjectFilter()->matches(target, source))
		return fail(L, "its ObjectFilter does not take it");
	if (!sp->ra3TargetAllows(target))
		return fail(L, "not on its target's state");
	static const bool stepsOld = getenv("CSE_RA3_AIM_STEPS_OLD") && getenv("CSE_RA3_AIM_STEPS_OLD")[0] == '1';
	const char *why = nullptr;
	if (!stepsOld && source && !Sage::tiberiumGame() && !RA3SpecialPowerModule::ra3TargetValid(source, sp, nullptr, target, &why))
		return fail(L, why ? why : "not on that");
	lua_pushboolean(L, 1);
	return 1;
}

int gCanPlace(lua_State *L)
{
	// (R7.6) whether the yard would put the building down there (once it is built): the interface's placing
	Object *yard = objectArg(L, 1);
	const RA3ConstructionQueue *cq = yard ? RA3ConstructionQueue::of(yard) : nullptr;
	if (!cq)
		return fail(L, yard ? "not a construction yard" : "no such object");
	const ThingTemplate *t = templateArg(L, 2);
	if (!t)
		return fail(L, "no such building");
	const Coord3D at = ground(luaL_checknumber(L, 3), luaL_checknumber(L, 4));
	if (const char *why = cq->whyNotHere(t, at, static_cast<Real>(luaL_optnumber(L, 5, 0) / DEGREES)))
		return fail(L, why);
	lua_pushboolean(L, 1);
	return 1;
}

// (R7.8) what is being placed, under the mouse, as Zero Hour's InGameUI draws it: a drawable of no object (the game's
// logic does not know of it), see-through, red where it cannot be put down
DrawableID gGhostId = INVALID_DRAWABLE_ID;
const Drawable *gGhostDrawable = nullptr;
const ThingTemplate *gGhostOf = nullptr;
DrawableID gGhostRallyId = INVALID_DRAWABLE_ID;
const Drawable *gGhostRallyDrawable = nullptr;
Coord3D gGhostRallyLocal = {0.0f, 0.0f, 0.0f};

bool ghostRallyRefinementGridOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_GHOST_RALLY_REFINEMENT_GRID_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Drawable *ghost()
{
	Drawable *d = TheGameClient && gGhostId != INVALID_DRAWABLE_ID ? TheGameClient->findDrawableByID(gGhostId) : nullptr;
	// (the drawables go with the game: one of the same number in the next is not it)
	return d && d == gGhostDrawable && !d->getObject() && d->getTemplate() == gGhostOf ? d : nullptr;
}

Drawable *ghostRally()
{
	Drawable *d = TheGameClient && gGhostRallyId != INVALID_DRAWABLE_ID ? TheGameClient->findDrawableByID(gGhostRallyId) : nullptr;
	return d && d == gGhostRallyDrawable && !d->getObject() ? d : nullptr;
}

void dropGrid();

void dropGhost()
{
	if (Drawable *d = ghost())
		TheGameClient->destroyDrawable(d);
	if (Drawable *rd = ghostRally())
		TheGameClient->destroyDrawable(rd);
	gGhostId = INVALID_DRAWABLE_ID;
	gGhostDrawable = nullptr;
	gGhostOf = nullptr;
	gGhostRallyId = INVALID_DRAWABLE_ID;
	gGhostRallyDrawable = nullptr;
	gGhostRallyLocal.zero();
	dropGrid();
}

// --- (R11.3) the flags at the selected buildings' rally points: Red Alert 3's RallyPointMarker (the local player's
// colour, a drawable of no object; its dashed line: W3DWaypointBuffer) ------------------------------------------------

std::vector<DrawableID> gRallyIds;
std::vector<Drawable *> gRallyDrawables;

void dropRallyMarkers(size_t keep = 0)
{
	while (gRallyIds.size() > keep)
	{
		Drawable *d = TheGameClient ? TheGameClient->findDrawableByID(gRallyIds.back()) : nullptr;
		if (d && d == gRallyDrawables.back() && !d->getObject())
			TheGameClient->destroyDrawable(d);
		gRallyIds.pop_back();
		gRallyDrawables.pop_back();
	}
}

/// game.rallyMarkers({ {x, y}, ... }): a flag at each; game.rallyMarkers(): none -> how many are shown
int gRallyMarkers(lua_State *L)
{
	// (imported with the map's objects, RA3Game::prepareMap: looked up each time, a game's templates go with it)
	Sage::ScopedGame sg(gameForPlayerOrName(localPlayer()));
	const ThingTemplate *marker = TheThingFactory ? TheThingFactory->findTemplate(Sage::objectName("RallyPointMarker").c_str(), FALSE) : nullptr;
	if (!marker && TheThingFactory)
		marker = TheThingFactory->findTemplate("RallyPointMarker", FALSE);
	std::vector<Coord3D> at;
	if (lua_istable(L, 1))
		for (lua_Integer i = 1; ; ++i)
		{
			lua_rawgeti(L, 1, i);
			if (!lua_istable(L, -1))
			{
				lua_pop(L, 1);
				break;
			}
			lua_rawgeti(L, -1, 1);
			lua_rawgeti(L, -2, 2);
			Coord3D c = ground(lua_tonumber(L, -2), lua_tonumber(L, -1));
			c.z = surface(c.x, c.y);
			at.push_back(c);
			lua_pop(L, 3);
		}
	if (!marker || !TheGameClient || !TheGameLogic || !TheGameLogic->isInGame())
		at.clear();
	// (the drawables go with the game: ones of the same numbers in the next are not these)
	for (size_t i = 0; i < gRallyIds.size(); ++i)
	{
		Drawable *d = TheGameClient ? TheGameClient->findDrawableByID(gRallyIds[i]) : nullptr;
		if (!d || d != gRallyDrawables[i] || d->getObject() || d->getTemplate() != marker)
		{
			gRallyIds.clear();
			gRallyDrawables.clear();
			break;
		}
	}
	dropRallyMarkers(at.size());
	for (size_t i = 0; i < at.size(); ++i)
	{
		if (i >= gRallyIds.size())
		{
			Drawable *d = TheThingFactory->newDrawable(marker, DRAWABLE_STATUS_NO_STATE_PARTICLES);
			if (!d)
				break;
			gRallyIds.push_back(d->getID());
			gRallyDrawables.push_back(d);
		}
		gRallyDrawables[i]->setPosition(&at[i]);
	}
	lua_pushinteger(L, static_cast<lua_Integer>(gRallyIds.size()));
	return 1;
}

// --- CustomSageEngine (E121 11-30, the interface package BTN-2; r43_result_A-cont 8-3, R43A-14: B149B0, E1) the markers of a power picked
// more than once (the Surveillance Sweep): at each pick but the last its TargetMarkerTemplate (PlayerPowerTargetMarker:
// DRAWABLE_ONLY, a drawable of no object here) and its TargetMarkerFXList played there --------------------------------------

std::vector<DrawableID> gMarkerIds;
std::vector<Drawable *> gMarkerDrawables;
const ThingTemplate *gMarkerOf = nullptr;
size_t gMarkerPlayed = 0;   // (the points whose FXList has been played)

void dropMarkers(size_t keep = 0)
{
	while (gMarkerIds.size() > keep)
	{
		Drawable *d = TheGameClient ? TheGameClient->findDrawableByID(gMarkerIds.back()) : nullptr;
		if (d && d == gMarkerDrawables.back() && !d->getObject())
			TheGameClient->destroyDrawable(d);
		gMarkerIds.pop_back();
		gMarkerDrawables.pop_back();
	}
}

/// game.powerMarkers(power, { {x, y}, ... }): the power's marker at each (its FXList played at each new one); game.powerMarkers():
/// none -> how many are shown. The marker is the button's own TargetMarkerTemplate (RA3Game::prepareMap reads it in, last)
int gPowerMarkers(lua_State *L)
{
	std::vector<Coord3D> at;
	const ThingTemplate *marker = nullptr;
	uint32_t fx = 0;
	if (!lua_isnoneornil(L, 1) && lua_istable(L, 2))
	{
		const char *power = luaL_checkstring(L, 1);
		Sage::ScopedGame sg(gameForPlayerOrName(localPlayer(), power));
		std::string object;
		RA3UIData::powerTargetMarker(power, object, fx);
		if (!object.empty() && TheThingFactory)
		{
			marker = TheThingFactory->findTemplate(Sage::objectName(object).c_str(), FALSE);
			if (!marker)
				marker = TheThingFactory->findTemplate(Sage::objectName("RallyPointMarker").c_str(), FALSE);
			if (!marker)
				marker = TheThingFactory->findTemplate("RallyPointMarker", FALSE);
		}
		static std::set<std::string> told;
		if (told.insert(power).second)
			fprintf(stderr, "[ra3ui] target marker of %s: %s (drawn: %s), FXList %08x\n", power, object.empty() ? "none" : object.c_str(),
					marker ? marker->getName().str() : "none", (unsigned)fx);
		for (lua_Integer i = 1; ; ++i)
		{
			lua_rawgeti(L, 2, i);
			if (!lua_istable(L, -1))
			{
				lua_pop(L, 1);
				break;
			}
			lua_rawgeti(L, -1, 1);
			lua_rawgeti(L, -2, 2);
			Coord3D c = ground(lua_tonumber(L, -2), lua_tonumber(L, -1));
			c.z = surface(c.x, c.y);
			at.push_back(c);
			lua_pop(L, 3);
		}
	}
	if (!TheGameClient || !TheGameLogic || !TheGameLogic->isInGame())
		at.clear();
	// (the drawables go with the game: ones of the same numbers in the next are not these)
	for (size_t i = 0; i < gMarkerIds.size(); ++i)
	{
		Drawable *d = TheGameClient ? TheGameClient->findDrawableByID(gMarkerIds[i]) : nullptr;
		if (!d || d != gMarkerDrawables[i] || d->getObject() || d->getTemplate() != gMarkerOf)
		{
			gMarkerIds.clear();
			gMarkerDrawables.clear();
			break;
		}
	}
	if (marker != gMarkerOf)
		dropMarkers();
	gMarkerOf = marker;
	dropMarkers(marker ? at.size() : 0);
	for (size_t i = 0; marker && i < at.size(); ++i)
	{
		if (i >= gMarkerIds.size())
		{
			Drawable *d = TheThingFactory->newDrawable(marker, DRAWABLE_STATUS_NO_STATE_PARTICLES);
			if (!d)
				break;
			gMarkerIds.push_back(d->getID());
			gMarkerDrawables.push_back(d);
		}
		gMarkerDrawables[i]->setPosition(&at[i]);
	}
	if (gMarkerPlayed > at.size())
		gMarkerPlayed = at.size();
	for (; gMarkerPlayed < at.size(); ++gMarkerPlayed)
		if (fx)
			SageFXListStore::playFXListById(fx, &at[gMarkerPlayed], nullptr, nullptr, nullptr, nullptr);
	lua_pushinteger(L, static_cast<lua_Integer>(at.size()));
	return 1;
}

/// (rules 4, base package 1 / M-43; the original's AA31C0) game.placementHints(name) -> how many: the hints for placing that
/// building shown while it is placed (RA3PlacementAssist::show: each HintDisplayObject see-through at its place, facing its
/// ore node; game.snap snaps to them); game.placementHints(): none shown (placing over). Nothing under CSE_RA3_ASSIST_PLACE_OLD=1
/// or not under rules 4
int gPlacementHints(lua_State *L)
{
	const ThingTemplate *t = lua_isnoneornil(L, 1) ? nullptr : templateArg(L, 1);
	lua_pushinteger(L, static_cast<lua_Integer>(RA3PlacementAssist::show(t)));
	return 1;
}

/// (rules 4, base package 1, BASE1-6; the original's B129E0) game.dragRotate() -> whether a drag turns the building being placed
/// (RA3PlacementAssist::dragOn); game.snapRotate(name, x, y, toX, toY) -> x, y, degrees, on a hint: the building at x, y turned
/// toward the ground point toX, toY (RA3PlacementAssist::rotate: 544E30, 544E40 again, A867A0); nil when a drag does not turn it
int gDragRotate(lua_State *L)
{
	lua_pushboolean(L, (CC3BuildAssistant::freePlacementOn() || RA3PlacementAssist::dragOn()) ? 1 : 0);
	return 1;
}

/// (rules 4, terrain package, BASE1-6) game.dragStarts(dx, dy) -> whether a move of dx, dy pixels from where the building being
/// placed was pressed turns it, and whether the release turns it once more (RA3PlacementAssist::dragStarts)
int gDragStarts(lua_State *L)
{
	bool atOnce = false;
	const bool starts = RA3PlacementAssist::dragStarts(luaL_checknumber(L, 1), luaL_checknumber(L, 2), &atOnce);
	lua_pushboolean(L, starts ? 1 : 0);
	lua_pushboolean(L, atOnce ? 1 : 0);
	return 2;
}
/// CustomSageEngine (E262 12-14: the tester's report 1) game.barYardMain() -> whether a building with a MAIN_STRUCTURE queue has that page for
/// its own in the build bar (hud/commandbar.lua queuesOf). CSE_RA3_BAR_FOLLOW_MAIN_OLD=1: false, its first command's queue, as before
int gBarYardMain(lua_State *L)
{
	static const bool old = getenv("CSE_RA3_BAR_FOLLOW_MAIN_OLD") && getenv("CSE_RA3_BAR_FOLLOW_MAIN_OLD")[0] == '1';
	lua_pushboolean(L, old ? 0 : 1);
	return 1;
}

/// CustomSageEngine (E262 12-14: the tester's report 4) game.hudFrameSkin() -> whether the upper sidebar's frame and the radar cover's pictures
/// go to the player's faction's frame (hud/tactical.lua, hud/radar.lua). CSE_RA3_HUD_FRAME_SKIN_OLD=1: false, as before
int gHudFrameSkin(lua_State *L)
{
	static const bool old = getenv("CSE_RA3_HUD_FRAME_SKIN_OLD") && getenv("CSE_RA3_HUD_FRAME_SKIN_OLD")[0] == '1';
	lua_pushboolean(L, old ? 0 : 1);
	return 1;
}
int gSnapRotate(lua_State *L)
{
	const ThingTemplate *t = templateArg(L, 1);
	if (!t)
		return fail(L, "no such building");
	if (CC3BuildAssistant::freePlacementOn())
	{
		// CC3 1.9 0x7DE2AD + 0x7DE739 -> 0x568B23: fixed anchor (at.x, at.y), continuous 360-degree atan2(dy, dx).
		const Real ax = static_cast<Real>(luaL_checknumber(L, 2));
		const Real ay = static_cast<Real>(luaL_checknumber(L, 3));
		const Real tx = static_cast<Real>(luaL_checknumber(L, 4));
		const Real ty = static_cast<Real>(luaL_checknumber(L, 5));
		const Real dx = tx - ax, dy = ty - ay;
		const Real angle = (dx * dx + dy * dy > 0.0f) ? atan2f(dy, dx) : 0.0f;
		lua_pushnumber(L, ax);
		lua_pushnumber(L, ay);
		lua_pushnumber(L, angle * DEGREES);
		lua_pushboolean(L, 0);
		return 4;
	}
	if (!RA3PlacementAssist::dragOn())
	{
		lua_pushnil(L);
		return 1;
	}
	Coord3D at, to;
	at.x = static_cast<Real>(luaL_checknumber(L, 2));
	at.y = static_cast<Real>(luaL_checknumber(L, 3));
	at.z = 0;
	to.x = static_cast<Real>(luaL_checknumber(L, 4));
	to.y = static_cast<Real>(luaL_checknumber(L, 5));
	to.z = 0;
	float angle = 0;
	const bool hinted = RA3PlacementAssist::rotate(t, localPlayer(), at, to, angle);
	lua_pushnumber(L, at.x);
	lua_pushnumber(L, at.y);
	lua_pushnumber(L, angle * DEGREES);
	lua_pushboolean(L, hinted ? 1 : 0);
	return 4;
}

/// CustomSageEngine (E229 12-11, UI-3: the playtest 12-09 issue 2) CSE_RA3_GHOST_WATER_OLD=1: the ghost never takes OVER_WATER, as before
bool ghostWaterOn()
{
	static const bool old = getenv("CSE_RA3_GHOST_WATER_OLD") && getenv("CSE_RA3_GHOST_WATER_OLD")[0] == '1';
	return !old;
}

/// CustomSageEngine (rules 4, E273 12-18, GHOST_STATE: R52-51 = R52C-21, A8D3F0 / B126E0, E2)
bool ghostStateOn()
{
	static const bool old = getenv("CSE_RA3_GHOST_STATE_OLD") && getenv("CSE_RA3_GHOST_STATE_OLD")[0] == '1';
	return !old && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game();
}

const Sage::Asset *ghostPlacementShader()
{
	if (!TheSageAssetManager)
		return nullptr;
	if (RA3GlobalSettings1C::globalSettings1COn())
		return RA3GlobalSettings1C::buildPlacementShaderAsset();
	Sage::ScopedGame sg(TheSageAssetManager->game());
	Sage::AssetDatabase &db = TheSageAssetManager->database();
	if (const Sage::Asset *oms = TheSageAssetManager->find("OrdersManagerSettings", "OrdersManagerSettings"))
		if (const Sage::Asset *full = db.find(oms->typeId, oms->instanceId))
			if (db.ensureData(full))
			{
				const Sage::TokenObject root = Sage::TokenObject::root(*full);
				const uint32_t off = root.offset("BuildPlacementShader");
				if (off)
				{
					if (const Sage::Asset *ref = full->reference(off))
						return ref;
				}
			}
	return TheSageAssetManager->find("ShaderOverride", "ShaderOverride_BuildPlacementCursor");
}

int gGhost(lua_State *L)
{
	if (lua_isnoneornil(L, 1))
	{
		dropGhost();
		return 0;
	}
	const ThingTemplate *t = templateArg(L, 1);
	if (!t)
		return fail(L, "no such building");
	if (!TheGameClient || !TheThingFactory || !TheGameLogic || !TheGameLogic->isInGame())
		return fail(L, "not in a game");
	Drawable *d = ghost();
	if (d && gGhostOf != t)
	{
		dropGhost();
		d = nullptr;
	}
	if (!d)
	{
		d = TheThingFactory->newDrawable(t, DRAWABLE_STATUS_NO_STATE_PARTICLES);
		if (!d)
			return fail(L, "it cannot be drawn");
		if (ghostStateOn())
		{
			d->setDrawableOpacity(0.45f);	// (A8D3F0 -> C7DB40: 0.45)
			d->setModelConditionState(MODELCONDITION_BUILD_PLACEMENT_CURSOR);
			RA3DrawableExtension::setRiftShader(d, ghostPlacementShader());
		}
		else
		{
			d->setDrawableOpacity(TheGlobalData->m_objectPlacementOpacity);
		}
		gGhostId = d->getID();
		gGhostDrawable = d;
		gGhostOf = t;
		if (ghostRallyRefinementGridOn())
		{
			// Retail 0x00A94DA0 -> 0x00A8D5F0: spawn companion RallyPointMarker preview ghost when
			// QueueProductionExitUpdate::NaturalRallyPoint has |NaturalRallyPoint|^2 > 0.0001f, offset by +20 along normalize(NaturalRallyPoint).
			const ModuleInfo &mi = t->getBehaviorModuleInfo();
			Coord3D natRally;
			Bool hasRallyExit = FALSE;
			for (Int i = 0; i < mi.getCount(); ++i)
			{
				if (const RA3QueueProductionExitUpdateModuleData *rqmd = dynamic_cast<const RA3QueueProductionExitUpdateModuleData *>(mi.getNthData(i)))
				{
					natRally = rqmd->m_naturalRallyPoint;
					hasRallyExit = TRUE;
					break;
				}
				if (const QueueProductionExitUpdateModuleData *qmd = dynamic_cast<const QueueProductionExitUpdateModuleData *>(mi.getNthData(i)))
				{
					natRally = qmd->m_naturalRallyPoint;
					hasRallyExit = TRUE;
					break;
				}
			}
			if (hasRallyExit)
			{
				const Real nx = natRally.x;
				const Real ny = natRally.y;
				const Real nz = natRally.z;
				const Real lenSq = nx * nx + ny * ny + nz * nz;
				if (lenSq > 0.0001f)
				{
					const Real invLen = 1.0f / sqrtf(lenSq);
					gGhostRallyLocal.x = nx + nx * invLen * 20.0f;
					gGhostRallyLocal.y = ny + ny * invLen * 20.0f;
					gGhostRallyLocal.z = nz + nz * invLen * 20.0f;
					Sage::ScopedGame sg(gameForPlayerOrName(localPlayer()));
					const ThingTemplate *marker = TheThingFactory->findTemplate(Sage::objectName("RallyPointMarker").c_str(), FALSE);
					if (!marker)
						marker = TheThingFactory->findTemplate("RallyPointMarker", FALSE);
					if (marker)
					{
						if (Drawable *rd = TheThingFactory->newDrawable(marker, DRAWABLE_STATUS_NO_STATE_PARTICLES))
						{
							rd->setDrawableOpacity(ghostStateOn() ? 0.45f : TheGlobalData->m_objectPlacementOpacity);
							gGhostRallyId = rd->getID();
							gGhostRallyDrawable = rd;
						}
					}
				}
			}
		}
	}
	Coord3D at = ground(luaL_checknumber(L, 2), luaL_checknumber(L, 3));
	at.z = surface(at.x, at.y);   // (on the sea: on it, as it will float there)
	d->setPosition(&at);
	// CustomSageEngine (E229 12-11, UI-3: the playtest 12-09 issue 2; the user's Q2 sea / land screenshots, E3: on the sea the power plant's
	// ghost floats on its platform, on land it has none; the data, E2: AlliedPowerPlant's ModuleTag_Draw_Platform shows its Platform
	// for OVER_WATER, which RA3BuildabilityGrid::settleOnWater sets on the building itself) the ghost on the sea takes OVER_WATER, on land
	// not. BUILD_PLACEMENT_CURSOR (the placement states of 37 buildings' data) not set: the engine has no such condition, and who sets
	// it in the original is E0 (IDA). CSE_RA3_GHOST_WATER_OLD=1: never, as before
	if (ghostStateOn())
		d->setModelConditionState(MODELCONDITION_BUILD_PLACEMENT_CURSOR);
	if (ghostWaterOn())
	{
		Real seaZ = 0;
		if (TheTerrainLogic && TheTerrainLogic->isUnderwater(at.x, at.y, &seaZ) && seaZ > TheTerrainLogic->getGroundHeight(at.x, at.y))
			d->setModelConditionState(MODELCONDITION_OVER_WATER);
		else
			d->clearModelConditionState(MODELCONDITION_OVER_WATER);
	}
	const Real angleRad = static_cast<Real>(luaL_optnumber(L, 4, 0) / DEGREES);
	const bool placeOk = lua_isnoneornil(L, 5) || lua_toboolean(L, 5);
	d->setOrientation(angleRad);
	RA3DrawableExtension::tintPlaced(d, !placeOk);
	Drawable *rd = ghostRally();
	Coord3D rallyAt = at;
	if (rd)
	{
		const Real cs = cosf(angleRad), sn = sinf(angleRad);
		rallyAt.x = at.x + gGhostRallyLocal.x * cs - gGhostRallyLocal.y * sn;
		rallyAt.y = at.y + gGhostRallyLocal.x * sn + gGhostRallyLocal.y * cs;
		rallyAt.z = surface(rallyAt.x, rallyAt.y);
		rd->setPosition(&rallyAt);
		const char *refRallyOld = CSE_LOGIC_ENV("CSE_RA3_REFINERY_RALLY_OLD");
		const bool keepFlagUnrotated = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!(refRallyOld != nullptr && refRallyOld[0] == '1');
		rd->setOrientation(keepFlagUnrotated ? 0.0f : angleRad);
		RA3DrawableExtension::tintPlaced(rd, !placeOk);
	}
	lua_pushboolean(L, 1);
	// (E229 12-11) and whether it floats (its OVER_WATER: the tests')
	lua_pushboolean(L, d->getModelConditionFlags().test(MODELCONDITION_OVER_WATER) ? 1 : 0);
	lua_pushboolean(L, rd != nullptr ? 1 : 0);
	lua_pushnumber(L, rallyAt.x);
	lua_pushnumber(L, rallyAt.y);
	return 5;
}

// --- (R10.12) Red Alert 3's placement grid (RA3PlacementGrid, RA3GameAPI.h) -------------------------------------------

const Real GRID = RA3PlacementGrid::CELL;
const Real QUARTER_TURN = static_cast<Real>(3.14159265358979323846 / 2);
const Real GRID_COS = cosf(RA3PlacementGrid::ANGLE), GRID_SIN = sinf(RA3PlacementGrid::ANGLE);

/// (IDA round 12) the logic's placement grid is fixed on the map, translated by the map's playable height times sin 45
/// along one of its axes (RA3BuildabilityGrid::gridTranslation): the grid shown here is that one. CSE_RA3_BUILDGRID_OLD=1:
/// through the map's corner, as before
Real gridShift()
{
	return RA3BuildabilityGrid::gridRule() ? RA3BuildabilityGrid::gridTranslation() : 0.0f;
}

/// a place of the map along the grid's axes (u, v), and back
void toGrid(Real x, Real y, Real &u, Real &v)
{
	u = x * GRID_COS + y * GRID_SIN;
	v = -x * GRID_SIN + y * GRID_COS - gridShift();
}
void fromGrid(Real u, Real v, Real &x, Real &y)
{
	v += gridShift();
	x = u * GRID_COS - v * GRID_SIN;
	y = u * GRID_SIN + v * GRID_COS;
}

/// a coordinate on the grid for a side of a footprint half this long: on a line of the grid when the side is an even
/// number of cells long (rounded), in the middle of a cell when it is an odd one
Real snapAxis(Real v, Real half)
{
	const Int cells = std::max(1, static_cast<Int>(floorf(2 * half / GRID + 0.5f)));
	return cells % 2 == 0 ? floorf(v / GRID + 0.5f) * GRID : (floorf(v / GRID) + 0.5f) * GRID;
}

/// where a building put down at (x, y) goes: its footprint over whole cells; turned other than by quarters against the
/// grid (its footprint then does not lie along it), its middle in the middle of a cell. CSE_RA3_GRIDSNAP=0: where it is
void snapToGrid(const ThingTemplate *t, Real angle, Real &x, Real &y)
{
	static const bool snap = !getenv("CSE_RA3_GRIDSNAP") || getenv("CSE_RA3_GRIDSNAP")[0] != '0';
	if (!snap)
		return;
	const GeometryInfo &g = t->getTemplateGeometryInfo();
	Real hu = g.getMajorRadius();
	Real hv = g.getGeomType() == GEOMETRY_BOX ? g.getMinorRadius() : g.getMajorRadius();
	const Real quarters = (angle - RA3PlacementGrid::ANGLE) / QUARTER_TURN;
	const Real nearest = floorf(quarters + 0.5f);
	if (fabsf(quarters - nearest) > 0.01f)
		hu = hv = 0;
	else if (static_cast<Int>(nearest) & 1)
		std::swap(hu, hv);	// (a quarter turn: its sides the other way)
	Real u, v;
	toGrid(x, y, u, v);
	fromGrid(snapAxis(u, hu), snapAxis(v, hv), x, y);
}

/// game.snap(name, x, y, degrees): where and how turned a building put down there goes: x, y, degrees. (IDA round 12)
/// As the original's interface: on the nearest point of the logic's grid, turned to the nearest of 45 + 90 n degrees
/// (RA3BuildabilityGrid::snapToGrid); CSE_RA3_BUILDGRID_OLD=1: its footprint over whole cells, turned as asked
int gSnap(lua_State *L)
{
	const ThingTemplate *t = templateArg(L, 1);
	if (!t)
		return fail(L, "no such building");
	Real x = static_cast<Real>(luaL_checknumber(L, 2)), y = static_cast<Real>(luaL_checknumber(L, 3));
	Real angle = static_cast<Real>(luaL_optnumber(L, 4, 0) / DEGREES);
	if (CC3BuildAssistant::freePlacementOn())
	{
		// CC3 1.9 0x7DE5F5 + 0xA1036D: arbitrary continuous ground coordinates and unquantized angle.
		lua_pushnumber(L, x);
		lua_pushnumber(L, y);
		lua_pushnumber(L, angle * DEGREES);
		lua_pushboolean(L, 0);
		return 4;
	}
	static const bool snap = !getenv("CSE_RA3_GRIDSNAP") || getenv("CSE_RA3_GRIDSNAP")[0] != '0';
	bool hinted = false;
	if (snap && RA3BuildabilityGrid::gridRule())
	{
		Coord3D at;
		at.x = x;
		at.y = y;
		at.z = 0;
		// CustomSageEngine (rules 4, base package 1 / M-43) as the original's B126E0: the footprint's corner on the grid (544E40), then the
		// placement hints (A867A0): RA3PlacementAssist::cursor (CSE_RA3_PLACE_CORNER_OLD=1 / CSE_RA3_ASSIST_PLACE_OLD=1: that part as
		// before: RA3BuildabilityGrid::snapToGrid(at, angle), no hints; not under rules 4: as before). A fourth answer: on a hint
		hinted = RA3PlacementAssist::cursor(t, localPlayer(), at, angle);
		x = at.x;
		y = at.y;
	}
	else
		snapToGrid(t, angle, x, y);
	lua_pushnumber(L, x);
	lua_pushnumber(L, y);
	lua_pushnumber(L, angle * DEGREES);
	lua_pushboolean(L, hinted ? 1 : 0);
	return 4;
}

/// whether the ground at a point takes a building that may stand where BuildOn says, as BuildAssistant's samples of a
/// footprint (Red Alert 3 mode): land (not cliffs, not impassable), the sea over the ground, deep water; not the edge
bool groundTakes(Real x, Real y, UnsignedInt buildOn, const Region3D &extent)
{
	const Real edge = TheGlobalData->m_MinDistFromEdgeOfMapForBuild;
	if (x < extent.lo.x + edge || x > extent.hi.x - edge || y < extent.lo.y + edge || y > extent.hi.y - edge)
		return false;
	if (RA3Pathfinder::get() != nullptr && !RA3Pathfinder::get()->ra3Map10())
	{
		Coord3D p;
		p.x = x;
		p.y = y;
		p.z = 0.0f;
		const Int on = RA3Pathfinder::get()->ra3TypeAt(1, p);
		Real level = 0;
		if (on < 0)
			return false;
		if (TheTerrainLogic->isUnderwater(x, y, &level) && level > TheTerrainLogic->getGroundHeight(x, y))
			return (buildOn & (on == 7 ? RA3ProjectedBuildabilityInfo::BUILD_ON_DEEP_WATER : RA3ProjectedBuildabilityInfo::BUILD_ON_WATER)) != 0;
		return (buildOn & RA3ProjectedBuildabilityInfo::BUILD_ON_LAND) && on != 1 && on != 2 && on != 5 && on != 6 && on != 7;
	}
	PathfindCell *cell = TheAI->pathfinder()->getCell(LAYER_GROUND, REAL_TO_INT_FLOOR(x / PATHFIND_CELL_SIZE_F),
	                                                  REAL_TO_INT_FLOOR(y / PATHFIND_CELL_SIZE_F));
	if (!cell)
		return false;
	const PathfindCell::CellType type = cell->getType();
	Real waterZ = 0;
	if (TheTerrainLogic->isUnderwater(x, y, &waterZ) && waterZ > TheTerrainLogic->getGroundHeight(x, y))
		return (buildOn & (type == PathfindCell::CELL_WATER ? RA3ProjectedBuildabilityInfo::BUILD_ON_DEEP_WATER
		                                                    : RA3ProjectedBuildabilityInfo::BUILD_ON_WATER)) != 0;
	return (buildOn & RA3ProjectedBuildabilityInfo::BUILD_ON_LAND) && type != PathfindCell::CELL_WATER &&
	       type != PathfindCell::CELL_CLIFF && type != PathfindCell::CELL_IMPASSABLE;
}

/// what is in the way of building near a place, as BuildAssistant::isLocationClearOfObjects has it: what does not move
/// or cannot (but what building clears away: shrubs, the dead, mines, inert things), the enemy's (not the stealthed
/// that are not seen); on the ground
void blockersNear(const Coord3D &center, Real radius, const Player *player, std::vector<const Object *> &out)
{
	out.clear();
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&center, radius, FROM_BOUNDINGSPHERE_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		// (in the air: not in the way; its height over the ground or the sea worked out here, not the object's cached one)
		const Coord3D *p = o->getPosition();
		if (o->isEffectivelyDead() || o->isKindOf(KINDOF_SHRUBBERY) || o->isKindOf(KINDOF_CLEARED_BY_BUILD) ||
		    o->isKindOf(KINDOF_MINE) || o->isKindOf(KINDOF_INERT) || p->z - surface(p->x, p->y) > 10.0f)
			continue;
		const Relationship rel = player ? player->getRelationship(o->getTeam()) : NEUTRAL;
		if (rel != ALLIES && o->testStatus(OBJECT_STATUS_STEALTHED) && !o->testStatus(OBJECT_STATUS_DETECTED) &&
		    !o->testStatus(OBJECT_STATUS_DISGUISED))
			continue;
		if (o->isKindOf(KINDOF_IMMOBILE) || o->isDisabled() || rel == ENEMIES)
			out.push_back(o);
	}
}

/// whether a cell (its corner u0, v0 along the grid) may be built on: the ground under it all, nothing in the way
bool cellFree(Real u0, Real v0, UnsignedInt buildOn, const Region3D &extent, const std::vector<const Object *> &blockers)
{
	for (int i = 0; i < 3; ++i)
		for (int j = 0; j < 3; ++j)
		{
			Real x, y;
			fromGrid(u0 + GRID * (2 * i + 1) / 6, v0 + GRID * (2 * j + 1) / 6, x, y);
			if (!groundTakes(x, y, buildOn, extent))
				return false;
		}
	static const GeometryInfo cellGeometry(GEOMETRY_BOX, FALSE, 1.0f, GRID / 2 - 1, GRID / 2 - 1);
	Coord3D c;
	fromGrid(u0 + GRID / 2, v0 + GRID / 2, c.x, c.y);
	for (const Object *o : blockers)
	{
		c.z = o->getPosition()->z;
		if (ThePartitionManager->geomCollidesWithGeom(&c, cellGeometry, RA3PlacementGrid::ANGLE, o->getPosition(),
		                                              o->getGeometryInfo(), o->getOrientation()))
			return false;
	}
	return true;
}

struct GridKey
{
	const ThingTemplate *what = nullptr;
	ObjectID yard = INVALID_ID;
	Real x = 0, y = 0, angle = 0;
	bool ok = false;
	UnsignedInt frame = 0;
};
GridKey gGridKey;
Int gGridCounts[4] = {0, 0, 0, 0};	// cells, footprint, blocked, footprint blocked

void dropGrid()
{
	if (!RA3PlacementGrid::s_cells.empty())
	{
		RA3PlacementGrid::s_cells.clear();
		++RA3PlacementGrid::s_version;
	}
	gGridKey = GridKey();
	for (Int &n : gGridCounts)
		n = 0;
}

/// (rules 4, base package 1, BASE1-5) the grid drawn where it is: a cell's v kept with the logic grid's translation added back
/// (makeGrid works in the shifted grid, toGrid; RA3ModelDraw::renderPlacementGrid turns u, v by ANGLE alone, as the header says:
/// since IDA round 12 the grid was drawn gridShift() away, about 3394 on map_mp_2_feasel1, and not seen), and a cell another
/// building's StructurePlacementBehavior area takes shown as one the player may not build on (RA3BuildabilityGrid::restrictedCellAt:
/// whyNotHere's test). CSE_RA3_GRID_DRAW_OLD=1: as before
bool gridDrawOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_GRID_DRAW_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v && v[0] == '1');
}

/// CustomSageEngine (rules 4, terrain package R40C-1; IDA round 40 AA8B40 / 4F6940 / 4EFEC0 / A90830, E1 + E2; the user's original
/// recording of 11-27 21:56, E3) the original's grid: every cell judged on its own. The footprint's cells (the logic's, its
/// PlacementShape under rules 4) and round them the display cells (the circle of the building's bounding radius + 90:
/// RA3BuildabilityGrid::displayCells), by j then i, each through RA3BuildabilityGrid::cellVerdicts (4E7590: out of range 3, kept out 1,
/// a corner off the map 1, the slope 2, the 30 -> 20 ground 1), then the units that stand in the cell (4D9550:
/// RA3BuildAssistant::isKeptOutByUnits, as when it is built; CSE_RA3_GRID_UNITS_OLD=1: what blockersNear finds, and under
/// CSE_RA3_BUILD_CELL20_OLD=1 the ground's 3 x 3 samples too, as cellFree). A cell is drawn bad when
/// not 0 (the slope, out of range, refused: the same red), not drawn when its centre is off the map, drawn good when only
/// refused (1) and the player does not see it now (its shroud not clear). CSE_RA3_GRID_CELLCHECK_OLD=1: makeGrid as before
bool gridCellCheckOn()
{
	static const bool old = getenv("CSE_RA3_GRID_CELLCHECK_OLD") && getenv("CSE_RA3_GRID_CELLCHECK_OLD")[0] == '1';
	return !old && gridDrawOn() && RA3BuildabilityGrid::gridRule();
}

/// nothing in the way of building (blockersNear's) stands in a cell (its corner u0, v0 along the grid): cellFree's second half
bool cellClearOf(Real u0, Real v0, const std::vector<const Object *> &blockers)
{
	static const GeometryInfo cellGeometry(GEOMETRY_BOX, FALSE, 1.0f, GRID / 2 - 1, GRID / 2 - 1);
	Coord3D c;
	fromGrid(u0 + GRID / 2, v0 + GRID / 2, c.x, c.y);
	for (const Object *o : blockers)
	{
		c.z = o->getPosition()->z;
		if (ThePartitionManager->geomCollidesWithGeom(&c, cellGeometry, RA3PlacementGrid::ANGLE, o->getPosition(),
		                                              o->getGeometryInfo(), o->getOrientation()))
			return false;
	}
	return true;
}

/// CustomSageEngine (E229 12-11, UI-3: the playtest 12-09 issue 21; the user's Q21 screenshot, E3: the original's grid for a prospector
/// unpacking its outpost outside the yard's build area: every cell grey (may build), its footprint green; our unpack itself never
/// looked at the build areas: RA3SpecialAbilityUpdate::unpackCode, E2) anyRange: a unit placing what it unpacks into (game.grid with
/// its ok given, no construction queue): the cells not judged against the player's build areas (RA3BuildabilityGrid::cellVerdicts'
/// anyRange; the old grid: no coversCell); a yard's building, the scenarios' placegrid (RA3PlacementGrid::judge) as before.
/// CSE_RA3_GRID_UNPACK_RANGE_OLD=1: judged as a yard's building, as before
bool gridUnpackAnyRangeOn()
{
	static const bool old = getenv("CSE_RA3_GRID_UNPACK_RANGE_OLD") && getenv("CSE_RA3_GRID_UNPACK_RANGE_OLD")[0] == '1';
	return !old;
}

void makeGridCells(const ThingTemplate *t, const Coord3D &at, Real angle, Player *player, std::vector<RA3PlacementGrid::Judged> *judged,
				   bool anyRange = false)
{
	std::vector<std::pair<Int, Int> > foot, exitFoot, around, wallAuto, all;
	RA3BuildabilityGrid::footprintCells(t, at, angle, foot);
	RA3BuildabilityGrid::exitCells(t, at, angle, exitFoot);
	RA3BuildabilityGrid::displayCells(t, at, angle, around);
	if (RA3WallPiece::wallBuilderConnectOn() && RA3WallPiece::dataOf(t))
		RA3WallPiece::previewAutoConnectCells(t, at, player, wallAuto);
	all = foot;
	all.insert(all.end(), exitFoot.begin(), exitFoot.end());
	all.insert(all.end(), around.begin(), around.end());
	for (const std::pair<Int, Int> &wc : wallAuto)
		all.push_back(wc);
	std::sort(all.begin(), all.end(), [](const std::pair<Int, Int> &a, const std::pair<Int, Int> &b)
	          { return a.second != b.second ? a.second < b.second : a.first < b.first; });
	all.erase(std::unique(all.begin(), all.end()), all.end());
	std::sort(foot.begin(), foot.end());
	std::sort(exitFoot.begin(), exitFoot.end());
	std::vector<UnsignedByte> codes, exitCodes;
	RA3BuildabilityGrid::cellVerdicts(t, player, at, angle, all, codes, anyRange ? TRUE : FALSE);	// (E229 12-11: anyRange, issue 21)
	if (!exitFoot.empty())
		RA3BuildabilityGrid::exitCellVerdicts(t, at, angle, exitFoot, exitCodes);
	const UnsignedInt buildOn = RA3BuildabilityGrid::buildOnOf(t);
	const bool cell20 = RA3BuildabilityGrid::cell20On() != FALSE;
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	static std::vector<const Object *> blockers;
	Real blockerReach = t->getTemplateGeometryInfo().getBoundingCircleRadius() + 90.0f + 3 * GRID;
	if (!exitFoot.empty())
		blockerReach += 120.0f;
	static const bool unitsOld = getenv("CSE_RA3_GRID_UNITS_OLD") && getenv("CSE_RA3_GRID_UNITS_OLD")[0] == '1';
	const bool byUnits = !unitsOld && RA3BuildAssistant::placesByCells() != FALSE;
	if (!byUnits)
		blockersNear(at, blockerReach, player, blockers);
	const Real tx = RA3BuildabilityGrid::gridTranslation(), S = 0.70710677f;
	const Int me = player ? player->getPlayerIndex() : -1;
	std::vector<RA3PlacementGrid::Cell> &cells = RA3PlacementGrid::s_cells;
	cells.clear();
	for (Int &n : gGridCounts)
		n = 0;
	if (judged)
		judged->clear();
	for (size_t k = 0; k < all.size(); ++k)
	{
		const Int i = all[k].first, j = all[k].second;
		const bool primaryUnder = std::binary_search(foot.begin(), foot.end(), all[k]);
		const auto exitIt = std::lower_bound(exitFoot.begin(), exitFoot.end(), all[k]);
		const bool exitUnder = !primaryUnder && exitIt != exitFoot.end() && *exitIt == all[k];
		const bool under = primaryUnder || exitUnder;
		const bool isWallAuto = !under && std::binary_search(wallAuto.begin(), wallAuto.end(), all[k]);
		// (its centre on the map: the logic's grid, qx = 30 i + 15, qy = 30 j + 15; this grid's u along qy, v against qx)
		const Real du = 30.0f * i + 15.0f - tx, qy = 30.0f * j + 15.0f;
		const Real x = S * (du + qy), y = S * (qy - du);
		const Real u0 = GRID * j, v0 = -GRID * (i + 1);
		int code = exitUnder ? exitCodes[static_cast<size_t>(exitIt - exitFoot.begin())] : codes[k];
		if (isWallAuto)
			code = 0;
		else if (code == 0 && byUnits)
			code = RA3BuildAssistant::isKeptOutByUnits(all[k], player, RA3BuildAssistant::PLACE_BY_YARD) ? 1 : 0;
		else if (code == 0 && !(cell20 ? cellClearOf(u0, v0, blockers) : cellFree(u0, v0, buildOn, extent, blockers)))
			code = 1;
		int kind = -1;
		if (!(x < extent.lo.x || x > extent.hi.x || y < extent.lo.y || y > extent.hi.y))
		{
			bool bad = code != 0;
			if (code == 1 && me >= 0 && ThePartitionManager)
			{
				Int cx, cy;
				ThePartitionManager->worldToCell(x, y, &cx, &cy);
				if (ThePartitionManager->getShroudStatusForPlayer(me, cx, cy) != CELLSHROUD_CLEAR)
					bad = false;
			}
			if (isWallAuto)
				kind = RA3PlacementGrid::WALL;
			else
				kind = under ? (bad ? RA3PlacementGrid::FOOT_BLOCKED : RA3PlacementGrid::FOOT_FREE)
				             : (bad ? RA3PlacementGrid::NEAR_BLOCKED : RA3PlacementGrid::NEAR_FREE);
			RA3PlacementGrid::Cell cell;
			cell.u = u0;
			cell.v = v0 + gridShift();
			cell.gi = static_cast<short>(i);
			cell.gj = static_cast<short>(j);
			cell.kind = static_cast<unsigned char>(kind);
			cells.push_back(cell);
			++gGridCounts[0];
			if (under)
				++gGridCounts[1];
			if (bad)
				++gGridCounts[under ? 3 : 2];
		}
		if (judged)
		{
			RA3PlacementGrid::Judged one;
			one.i = i;
			one.j = j;
			one.code = code;
			one.kind = kind;
			one.foot = under;
			judged->push_back(one);
		}
	}
	++RA3PlacementGrid::s_version;
}
/// the cells around a building there: those whose middles are under its footprint, or no further from it than
/// CSE_RA3_GRID_MARGIN cells (5: as the original's, a power plant's grid twelve cells across)
void makeGrid(const ThingTemplate *t, const Coord3D &at, Real angle, bool ok, Player *player, bool anyRange = false)	// (E229 12-11: anyRange)
{
	// (rules 4, terrain package R40C-1) the original's grid, every cell judged (CSE_RA3_GRID_CELLCHECK_OLD=1: as below)
	if (gridCellCheckOn())
	{
		makeGridCells(t, at, angle, player, nullptr, anyRange);
		return;
	}
	static const Real margin = (getenv("CSE_RA3_GRID_MARGIN") ? static_cast<Real>(atof(getenv("CSE_RA3_GRID_MARGIN"))) : 5.0f) * GRID;
	const GeometryInfo &g = t->getTemplateGeometryInfo();
	const bool box = g.getGeomType() == GEOMETRY_BOX;
	const Real hx = g.getMajorRadius(), hy = box ? g.getMinorRadius() : g.getMajorRadius();
	const Real reach = sqrtf(hx * hx + hy * hy) + margin + GRID;
	const UnsignedInt buildOn = RA3BuildabilityGrid::buildOnOf(t);
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	static std::vector<const Object *> blockers;
	blockersNear(at, reach + GRID, player, blockers);
	const Real c = cosf(-angle), s = sinf(-angle);
	std::vector<RA3PlacementGrid::Cell> &cells = RA3PlacementGrid::s_cells;
	cells.clear();
	for (Int &n : gGridCounts)
		n = 0;
	Real au, av;
	toGrid(at.x, at.y, au, av);
	const Int i0 = static_cast<Int>(floorf((au - reach) / GRID)), i1 = static_cast<Int>(floorf((au + reach) / GRID));
	const Int j0 = static_cast<Int>(floorf((av - reach) / GRID)), j1 = static_cast<Int>(floorf((av + reach) / GRID));
	for (Int j = j0; j <= j1; ++j)
		for (Int i = i0; i <= i1; ++i)
		{
			const Real u0 = i * GRID, v0 = j * GRID;
			// the middle of the cell in the building's own frame (its major radius along x)
			Real mx, my;
			fromGrid(u0 + GRID / 2, v0 + GRID / 2, mx, my);
			const Real dx = mx - at.x, dy = my - at.y;
			const Real lx = dx * c - dy * s, ly = dx * s + dy * c;
			bool under;
			Real away;
			if (box)
			{
				under = fabsf(lx) <= hx + 0.01f && fabsf(ly) <= hy + 0.01f;
				const Real ox = std::max(fabsf(lx) - hx, 0.0f), oy = std::max(fabsf(ly) - hy, 0.0f);
				away = sqrtf(ox * ox + oy * oy);
			}
			else
			{
				const Real r = sqrtf(lx * lx + ly * ly);
				under = r <= hx + 0.01f;
				away = std::max(r - hx, 0.0f);
			}
			if (!under && away > margin)
				continue;
			bool free = cellFree(u0, v0, buildOn, extent, blockers);
			if (free && !under && !anyRange)	// (E229 12-11, issue 21: a unit's unpacking, not)
				free = RA3BuildabilityGrid::coversCell(t, ground(mx, my), player) == TRUE;	// (where the player may build)
			// (BASE1-5) another building keeps it free (its StructurePlacementBehavior area: the refineries' door)
			if (free && !under && gridDrawOn() && RA3BuildabilityGrid::restrictedCellAt(ground(mx, my)))
				free = false;
			RA3PlacementGrid::Cell cell;
			cell.u = u0;
			cell.v = gridDrawOn() ? v0 + gridShift() : v0;	// (BASE1-5: in the map turned by ANGLE, as the drawing takes it)
			cell.gi = static_cast<short>(-j - 1);
			cell.gj = static_cast<short>(i);
			cell.kind = static_cast<unsigned char>(under ? (ok ? RA3PlacementGrid::FOOT_FREE : RA3PlacementGrid::FOOT_BLOCKED)
			                                             : (free ? RA3PlacementGrid::NEAR_FREE : RA3PlacementGrid::NEAR_BLOCKED));
			cells.push_back(cell);
			++gGridCounts[0];
			if (under)
				++gGridCounts[1];
			if (!free)
				++gGridCounts[under ? 3 : 2];
		}
	++RA3PlacementGrid::s_version;
}

/// (R10.15) game.aimCursor(power) -> whether it has one: its radius cursor under the mouse (RA3AimCursor); game.aimCursor():
/// none
int gAimCursor(lua_State *L)
{
	std::vector<RA3UIData::DecalComponent> c;
	float radius = 0;
	if (!lua_isnoneornil(L, 1))
	{
		const char *power = luaL_checkstring(L, 1);
		Sage::ScopedGame sg(gameForPlayerOrName(localPlayer(), power));
		const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore ? TheRA3SpecialPowerStore->findSpecialPowerTemplate(power) : nullptr;
		if (!sp && TheRA3SpecialPowerStore)
			sp = TheRA3SpecialPowerStore->findSpecialPowerTemplate((Sage::definitionPrefix() + power).c_str());
		radius = sp ? sp->getRadiusCursorRadius() : 0.0f;
		// (the user's superweapon fix) game.aimCursor(power, step): a button aimed more than once, that pick's cursor and
		// the radius of the power it uses
		const int step = lua_isnumber(L, 2) ? static_cast<int>(lua_tointeger(L, 2)) - 1 : -1;
		const RA3SpecialPowerTemplate *aimed = sp;
		if (step >= 0 && TheRA3SpecialPowerStore)
		{
			RA3UIData::Button b;
			std::vector<std::string> steps;
			if (RA3UIData::powerButton(power, b, nullptr, &steps) && step < static_cast<int>(steps.size()))
				if (const RA3SpecialPowerTemplate *s = TheRA3SpecialPowerStore->findSpecialPowerTemplate(steps[step].c_str()))
				{
					radius = s->getRadiusCursorRadius();
					aimed = s;
				}
		}
		const bool has = RA3UIData::powerRadiusCursor(power, c, step);
		static std::set<std::string> told;
		if (told.insert(power).second)
			fprintf(stderr, "[ra3ui] radius cursor of %s: %s, radius %.0f, %u parts\n", power, sp ? "a power" : "no such power",
			        radius, (unsigned)c.size());
		if (radius <= 0 || !has)
			c.clear();
		// (2026-10-29) the mouse cursor meanwhile (the button's ValidTargetCursor / InvalidTargetCursor); what it is aimed
		// at: game.aimCursor(power, step, target ("position", "object", "either"), relations (the LogicCommand's
		// NEED_TARGET_ENEMY/NEUTRAL/ALLY_OBJECT bits)), else its power's TargetType. CSE_RA3_AIM_POINTER_OLD=1: the cursor
		// as before (the selection's hints)
		static const bool pointerOld = getenv("CSE_RA3_AIM_POINTER_OLD") && getenv("CSE_RA3_AIM_POINTER_OLD")[0] == '1';
		std::string valid, invalid;
		RA3UIData::powerAimCursors(power, step, valid, invalid);
		{
			const char *hudResetOld = CSE_LOGIC_ENV("CSE_RA3_HUD_CURSOR_RESET_OLD");
			if (!strcmp(power, "rallyPoint") && TheGlobalData && TheGlobalData->m_ra3Only &&
			    RA3Pathfinder::ra3Rules4Game() && !(hudResetOld != nullptr && hudResetOld[0] == '1'))
			{
				valid = "SetRallyPoint";
			}
		}
		int target = RA3AimCursor::TARGET_POSITION;
		const char *kind = lua_isstring(L, 3) ? lua_tostring(L, 3) : nullptr;
		if (kind)
			target = !strcmp(kind, "object") ? RA3AimCursor::TARGET_OBJECT : !strcmp(kind, "either") ? RA3AimCursor::TARGET_EITHER
			                                                                                           : RA3AimCursor::TARGET_POSITION;
		else
		{
			SageAssetManager *mgr = SageAssetManager::active();
			const char *targetPowerName = (RA3InGameUI::cursorChainOn() && aimed) ? aimed->getName().str() : power;
			const std::string stripped = Sage::stripDefinitionPrefix(targetPowerName);
			const Sage::Asset *spa = mgr ? mgr->find("SpecialPowerTemplate", stripped.c_str()) : nullptr;
			const int tt = spa && spa->data ? Sage::TokenObject::root(*spa).getInt("TargetType", 0) : 0;
			target = tt == 2 ? RA3AimCursor::TARGET_OBJECT : tt == 3 ? RA3AimCursor::TARGET_EITHER : RA3AimCursor::TARGET_POSITION;
		}
		const unsigned relations = lua_isinteger(L, 4) ? static_cast<unsigned>(lua_tointeger(L, 4)) & 7u : 0u;
		const ObjectID sourceID = (RA3InGameUI::cursorChainOn() && lua_isinteger(L, 5))
		                              ? static_cast<ObjectID>(lua_tointeger(L, 5))
		                              : INVALID_ID;
		// (2026-10-30, test6) the power's ObjectFilter, when it has one, decides over an object. CSE_RA3_AIM_FILTER_OLD=1:
		// the relationships only, as before
		static const bool filterOld = getenv("CSE_RA3_AIM_FILTER_OLD") && getenv("CSE_RA3_AIM_FILTER_OLD")[0] == '1';
		if (!pointerOld)
			RA3AimCursor::setPointer(engineCursor(valid), engineCursor(invalid), target, relations,
			                         aimed && !filterOld ? aimed->getRA3ObjectFilter() : nullptr,
			                         RA3InGameUI::cursorChainOn() ? aimed : nullptr,
			                         sourceID);
		static std::set<std::string> toldPointer;
		if (toldPointer.insert(power).second)
			fprintf(stderr, "[ra3ui] aim cursors of %s: %s over a target, %s elsewhere, aimed at %s\n", power, valid.c_str(),
			        invalid.c_str(), target == RA3AimCursor::TARGET_OBJECT ? "an object" : target == RA3AimCursor::TARGET_EITHER ? "either" : "a place");
	}
	else
		RA3AimCursor::setPointer(-1, -1, RA3AimCursor::TARGET_POSITION, 0, nullptr, nullptr, INVALID_ID);
	RA3AimCursor::set(c, c.empty() ? 0.0f : radius);
	// CustomSageEngine (E229 12-11, UI-3: issue 35) nothing aimed now: a cursor hidden for the radius cursor comes back (nothing else sets
	// one until the mouse moves); CSE_RA3_AIM_HIDE_POINTER_OLD=1: never hidden, nothing to do
	if (RA3AimCursor::hidePointerOn() && !RA3AimCursor::aiming() && TheMouse && TheMouse->getMouseCursor() == Mouse::NONE)
		TheMouse->setCursor(Mouse::ARROW);
	if (RA3InGameUI::cursorChainOn() && TheInGameUI)
		RA3InGameUI::get()->refreshWorldCursor();
	lua_pushboolean(L, !c.empty());
	return 1;
}

/// game.aimBeacon("assault" | "holdPosition" | "holdObject" | nil): the cursors and the circle of a co-commander's order while it is
/// aimed; game.beaconTakes([object]) -> whether it goes there
int gAimBeacon(lua_State *L)
{
	const char *order = luaL_optstring(L, 1, "");
	const int type = !strcmp(order, "assault") ? 0 : !strcmp(order, "holdPosition") ? 1 : !strcmp(order, "holdObject") ? 2 : -1;
	const RA3AIPlayer *partner = RA3Scripts::coopPartnerOf(localPlayer());
	const RA3AI::Personality *p = partner ? partner->getPersonality() : nullptr;
	RA3AimCursor::setBeacon(type, !p ? 0.0f : type == 0 ? p->assaultBeaconRadius : type == 1 ? p->holdPositionBeaconRadius : p->holdObjectBeaconRadius);
	if (TheInGameUI && RA3InGameUI::cursorChainOn())
		RA3InGameUI::get()->refreshWorldCursor();
	return 0;
}

/// the marks for one's allies (GameLogic/RA3AllySignals.h). game.allySignals() -> whether the player may set them; game.signalTakes(object)
/// -> whether one goes on it (B10C10, B13140: what the data's filter lets through); game.signal(x, y [, object]); game.dropSignals(): the
/// selected ones of his go (ABEA70). Not in a tutorial (ABAD50). game.signalText(number, text); game.allySignalMarks() -> those he sees:
/// { { number, player, mine, color, text, x, y, z }, ... }
int gAllySignals(lua_State *L)
{
	lua_pushboolean(L, RA3AllySignals::mayUse(localPlayer()) && TheGameLogic && !TheGameLogic->isInReplayGame() && RA3Tutorial::state().lesson == 0);
	return 1;
}

int gAllySignalMarks(lua_State *L)
{
	lua_newtable(L);
	const Player *me = localPlayer();
	if (!RA3AllySignals::isOn() || !me || !ThePlayerList || !TheGameLogic)
		return 1;
	int n = 0;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *owner = ThePlayerList->getNthPlayer(i);
		if (!owner || !RA3AllySignals::sees(me, owner))
			continue;
		for (const RA3Player::AllySignal &signal : RA3Player::of(owner)->m_allySignals)
		{
			const Object *marker = TheGameLogic->findObjectByID(signal.marker);
			if (!marker || marker->isEffectivelyDead())
				continue;
			lua_createtable(L, 0, 8);
			setInteger(L, "number", signal.number);
			setInteger(L, "player", i);
			setBool(L, "mine", owner == me);
			setInteger(L, "color", owner->getPlayerColor() & 0xffffff);
			setUtf8(L, "text", signal.text);
			setNumber(L, "x", marker->getPosition()->x);
			setNumber(L, "y", marker->getPosition()->y);
			setNumber(L, "z", marker->getPosition()->z);
			lua_rawseti(L, -2, ++n);
		}
	}
	return 1;
}

/// game.worldToRadar(x, y, x0, y0, x1, y1): radarToWorld's other way
int gWorldToRadar(lua_State *L)
{
	const lua_Number x0 = luaL_checknumber(L, 3), y0 = luaL_checknumber(L, 4), x1 = luaL_checknumber(L, 5), y1 = luaL_checknumber(L, 6);
	Region3D map;
	if (!TheRadar || !TheTerrainLogic || x1 - x0 < 1 || y1 - y0 < 1)
		return 0;
	TheTerrainLogic->getExtent(&map);
	ICoord2D ul, lr;
	TheRadar->findDrawPositions(static_cast<Int>(x0), static_cast<Int>(y0), static_cast<Int>(x1 - x0), static_cast<Int>(y1 - y0), &ul, &lr);
	if (map.width() <= 0 || map.height() <= 0)
		return 0;
	lua_pushnumber(L, ul.x + (luaL_checknumber(L, 1) - map.lo.x) / map.width() * (lr.x - ul.x));
	lua_pushnumber(L, ul.y + (1 - (luaL_checknumber(L, 2) - map.lo.y) / map.height()) * (lr.y - ul.y));
	return 2;
}

int cSignalText(lua_State *L)
{
	UnicodeString text;
	text.translate(AsciiString(luaL_checkstring(L, 2)));		// (the box takes letters of the keyboard only, as the chat's)
	RA3AllySignals::postText(static_cast<Int>(luaL_checkinteger(L, 1)), text);
	return posted(L);
}

int gSignalTakes(lua_State *L)
{
	static RA3AI::ObjectFilter s_filter;
	static bool s_known = false;
	const Object *o = objectArg(L, 1);
	const RA3TacticalUIData::BeaconTypeCursorSpec &spec = RA3TacticalUIData::allySignal();
	if (!s_known && spec.attachable.valid())
	{
		s_filter.compile(spec.attachable);
		s_known = true;
	}
	lua_pushboolean(L, o && !o->isEffectivelyDead() && (!s_filter.isSet() || s_filter.matches(o, localPlayer())));
	return 1;
}

int cSignal(lua_State *L)
{
	const Coord3D at = ground(luaL_checknumber(L, 1), luaL_checknumber(L, 2));
	RA3AllySignals::post(lua_isnoneornil(L, 3) ? nullptr : objectArg(L, 3), at);
	return posted(L);
}

int cDropSignals(lua_State *L)
{
	Int dropped = 0;
	const DrawableList *selected = TheInGameUI ? TheInGameUI->getAllSelectedDrawables() : nullptr;
	if (selected)
		for (DrawableListCIt it = selected->begin(); it != selected->end(); ++it)
		{
			const Object *o = (*it)->getObject();
			const Int number = o ? RA3AllySignals::numberOf(localPlayer(), o->getID()) : -1;
			if (number < 0)
				continue;
			RA3AllySignals::postRemove(number);
			++dropped;
		}
	lua_pushinteger(L, dropped);
	return 1;
}

int gBeaconTakes(lua_State *L)
{
	const Object *o = lua_isinteger(L, 1) && TheGameLogic ? TheGameLogic->findObjectByID(static_cast<ObjectID>(lua_tointeger(L, 1))) : nullptr;
	lua_pushboolean(L, (o || lua_isnoneornil(L, 1)) && RA3AimCursor::beaconTakes(o));
	return 1;
}

/// (R11.3) Red Alert 3's keys (its DefaultHotKeys: GameClient/RA3HotKeys.h). game.hotKey(name, ctrl, alt, shift) -> the
/// slot of a key ("A", "F1", "LCTRL"...: ui.input.key's names) with those modifiers held ("AttackMove"), or nil;
/// game.hotKeys() -> { { slot, key ("KEY_A"), ctrl, alt, shift, group, index, engine }, ... } in DefaultHotKeys' order
/// (engine: the engine's key map does it, not the interface)
int gHotKey(lua_State *L)
{
	const char *slot = RA3HotKeys::slotFor(luaL_checkstring(L, 1), lua_toboolean(L, 2) != 0, lua_toboolean(L, 3) != 0,
	                                       lua_toboolean(L, 4) != 0);
	if (slot)
		lua_pushstring(L, slot);
	else
		lua_pushnil(L);
	return 1;
}

void pushBinding(lua_State *L, const RA3HotKeys::Binding &b)
{
	lua_createtable(L, 0, 9);
	setString(L, "slot", b.slot.str());
	setString(L, "key", b.keyName.str());
	setBool(L, "ctrl", (b.mods & RA3HotKeys::HOTKEY_CTRL) != 0);
	setBool(L, "alt", (b.mods & RA3HotKeys::HOTKEY_ALT) != 0);
	setBool(L, "shift", (b.mods & RA3HotKeys::HOTKEY_SHIFT) != 0);
	setBool(L, "assigned", b.key != KEY_NONE || b.mods != 0);
	setInteger(L, "group", b.group);
	setInteger(L, "index", b.index);
	setBool(L, "engine", b.engine != FALSE);
}

/// (R11.3) the options' hotkeys tab: game.hotKeySlots(group) -> the slots of a group (Camera 0, SideBar 1, UnitCommands
/// 2, Bookmarks 3, PlayerPowersBar 4, Misc 5) in their order: { slot, key, ctrl, alt, shift, assigned, ... };
/// game.hotKeyEdit("begin" | "save" | "cancel" | "defaults" | "clearAll") -> true; game.setHotKey(slot, name, ctrl,
/// alt, shift) -> true and the slots that lost that key, or nil (name: "A", "F1"; "LCTRL": the modifier held alone)
int gHotKeySlots(lua_State *L)
{
	const std::vector<const RA3HotKeys::Binding *> list = RA3HotKeys::group(static_cast<Int>(luaL_checkinteger(L, 1)));
	lua_createtable(L, static_cast<int>(list.size()), 0);
	for (size_t i = 0; i < list.size(); ++i)
	{
		pushBinding(L, *list[i]);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

int gHotKeyEdit(lua_State *L)
{
	const std::string what = luaL_checkstring(L, 1);
	Bool ok = TRUE;
	if (what == "begin")
		RA3HotKeys::beginEdit();
	else if (what == "save")
		ok = RA3HotKeys::endEdit(TRUE);
	else if (what == "cancel")
		ok = RA3HotKeys::endEdit(FALSE);
	else if (what == "defaults")
		RA3HotKeys::defaults();
	else if (what == "clearAll")
		RA3HotKeys::clearAll();
	else
		return fail(L, "no such thing to do with the keys");
	lua_pushboolean(L, ok ? 1 : 0);
	return 1;
}

int gSetHotKey(lua_State *L)
{
	const char *slot = luaL_checkstring(L, 1);
	Int mods = 0;
	const Int key = RA3HotKeys::keyOf(luaL_checkstring(L, 2), mods);
	if (key != KEY_NONE)
		mods = (lua_toboolean(L, 3) ? RA3HotKeys::HOTKEY_CTRL : 0) | (lua_toboolean(L, 4) ? RA3HotKeys::HOTKEY_ALT : 0) |
		       (lua_toboolean(L, 5) ? RA3HotKeys::HOTKEY_SHIFT : 0);
	std::vector<AsciiString> lost;
	if (key < 0 || !RA3HotKeys::assign(slot, key, mods, &lost))
		return fail(L, "that slot cannot have that key");
	lua_pushboolean(L, 1);
	lua_createtable(L, static_cast<int>(lost.size()), 0);
	for (size_t i = 0; i < lost.size(); ++i)
	{
		lua_pushstring(L, lost[i].str());
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 2;
}

/// (R11.3) the planning mode (GameClient/RA3Plan.h): game.planning() -> whether it is on; game.planning(on) (off: the
/// plan carried out); game.planning("cancel"): the plan dropped
int gPlanning(lua_State *L)
{
	if (lua_type(L, 1) == LUA_TSTRING)
	{
		if (std::string(lua_tostring(L, 1)) != "cancel")
			return fail(L, "no such thing to do with the plan");
		RA3Plan::cancel();
	}
	else if (!lua_isnoneornil(L, 1))
		RA3Plan::setPlanning(lua_toboolean(L, 1) ? TRUE : FALSE);
	lua_pushboolean(L, RA3Plan::planning() ? 1 : 0);
	return 1;
}

/// (R11.3) game.plan() -> { planning, executing, steps, step (being carried out, from 1; 0 none), units }
int gPlan(lua_State *L)
{
	lua_createtable(L, 0, 5);
	setBool(L, "planning", RA3Plan::planning() != FALSE);
	setBool(L, "executing", RA3Plan::executing() != FALSE);
	setInteger(L, "steps", RA3Plan::stepCount());
	setInteger(L, "step", RA3Plan::currentStep());
	setInteger(L, "units", RA3Plan::unitCount());
	return 1;
}

/// (R11.3) a movie in the interface's box (GameClient/RA3Movie.h): game.playMovie(name [, sound]) -> whether it plays;
/// game.playMovie() -> its sound again; game.stopMovie(); game.movie() -> { name, ended } or nil
int gPlayMovie(lua_State *L)
{
	if (lua_isnoneornil(L, 1))
	{
		RA3Movie::replaySound();
		lua_pushboolean(L, RA3Movie::shown() ? 1 : 0);
		return 1;
	}
	const char *name = luaL_checkstring(L, 1);
	const char *sound = lua_isnoneornil(L, 2) ? nullptr : luaL_checkstring(L, 2);
	lua_pushboolean(L, RA3Movie::play(name, sound) ? 1 : 0);
	return 1;
}

int gStopMovie(lua_State *L)
{
	RA3Movie::stop();
	return 0;
}

int gMovie(lua_State *L)
{
	if (!RA3Movie::shown())
	{
		lua_pushnil(L);
		return 1;
	}
	const bool ended = RA3Movie::ended() != FALSE;
	lua_createtable(L, 0, 7);
	setString(L, "name", RA3Movie::name());
	setBool(L, "ended", ended);
	setBool(L, "playing", !ended);
	setInteger(L, "frame", static_cast<int>(RA3Movie::frame()));
	setInteger(L, "frames", static_cast<int>(RA3Movie::frameCount()));
	setNumber(L, "seconds", RA3Movie::seconds());
	setBool(L, "showSubtitles", RA3Options::showSubtitles());
	return 1;
}

int gMovieSubtitles(lua_State *L)
{
	const char *name = luaL_optstring(L, 1, "");
	const std::vector<RA3Profile::MovieSubtitle> subs = RA3Profile::movieSubtitles(name);
	lua_createtable(L, static_cast<int>(subs.size()), 0);
	for (size_t i = 0; i < subs.size(); ++i)
	{
		const RA3Profile::MovieSubtitle &s = subs[i];
		lua_createtable(L, 0, 3);
		setNumber(L, "startTime", s.startTime);
		setNumber(L, "endTime", s.endTime);
		setString(L, "text", s.text.c_str());
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

int gShowSubtitles(lua_State *L)
{
	lua_pushboolean(L, RA3Options::showSubtitles() ? 1 : 0);
	return 1;
}

/// (R11.3) game.hotKeyState() -> { allHealthBars }: what the keys the engine does here have turned on
int gHotKeyState(lua_State *L)
{
	lua_createtable(L, 0, 1);
	setBool(L, "allHealthBars", RA3HotKeys::allHealthBars() != FALSE);
	return 1;
}

int gHotKeys(lua_State *L)
{
	const std::vector<RA3HotKeys::Binding> &all = RA3HotKeys::bindings();
	lua_createtable(L, static_cast<int>(all.size()), 0);
	for (size_t i = 0; i < all.size(); ++i)
	{
		pushBinding(L, all[i]);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

/// (R11.3) the click modes of Generals' command translator (InGameUI), which turn the right click on the world into another
/// order: "forceAttack" (Red Alert 3's CTRL held), "waypoint" (ALT held, the waypoint mode button), "forceMove".
/// game.commandMode(name, on); game.commandMode() -> { forceAttack = .., waypoint = .., forceMove = .. }
int gCommandMode(lua_State *L)
{
	if (!TheInGameUI)
	{
		lua_pushnil(L);
		return 1;
	}
	const char *tactModesOld = CSE_LOGIC_ENV("CSE_RA3_TACTICAL_CMD_MODES_OLD");
	const bool tactModes = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(tactModesOld != nullptr && tactModesOld[0] == '1');
	if (!lua_isnoneornil(L, 1))
	{
		const char *name = luaL_checkstring(L, 1);
		const Bool on = lua_toboolean(L, 2) != 0;
		if (!strcmp(name, "forceAttack"))
		{
			TheInGameUI->setForceAttackMode(on);
			if (tactModes && RA3InGameUI::get())
				RA3InGameUI::get()->setModalForceAttackMode((on && lua_toboolean(L, 3) != 0) ? TRUE : FALSE);
		}
		else if (!strcmp(name, "waypoint"))
		{
			// (S3-1) Red Alert 3's waypoint mode is its queue mode (the order chain); the old way: Generals' waypoints
			if (!RA3Plan::setQueue(on))
				TheInGameUI->setWaypointMode(on);
		}
		else if (!strcmp(name, "forceMove"))
			TheInGameUI->setForceMoveMode(on);
		else if (!strcmp(name, "attackMove"))
		{
			if (RA3InGameUI::cursorChainOn())
				TheInGameUI->setAttackMoveToMode(on);
		}
		else if (!strcmp(name, "reverseMove"))
		{
			if (RA3InGameUI::cursorChainOn())
				RA3InGameUI::get()->setReverseMoveMode(on);
		}
		else if (tactModes && !strcmp(name, "rallyPoint"))
		{
			if (RA3InGameUI::cursorChainOn())
				RA3InGameUI::get()->setPlaceRallyPointMode(on);
		}
		else
			return luaL_error(L, "no such command mode: %s", name);
		if (RA3InGameUI::cursorChainOn())
			RA3InGameUI::get()->refreshWorldCursor();
	}
	lua_createtable(L, 0, 6);
	setBool(L, "forceAttack", TheInGameUI->isInForceAttackMode() != FALSE);
	setBool(L, "waypoint", (RA3Plan::chainMode() ? RA3Plan::queueing() : TheInGameUI->isInWaypointMode()) != FALSE);
	setBool(L, "forceMove", TheInGameUI->isInForceMoveToMode() != FALSE);
	if (RA3InGameUI::cursorChainOn())
	{
		setBool(L, "attackMove", TheInGameUI->isInAttackMoveToMode() != FALSE);
		setBool(L, "reverseMove", RA3InGameUI::get()->isInReverseMoveMode() != FALSE);
		if (tactModes)
			setBool(L, "rallyPoint", RA3InGameUI::get()->isInPlaceRallyPointMode() != FALSE);
	}
	return 1;
}

int gGrid(lua_State *L)
{
	if (lua_isnoneornil(L, 1))
	{
		dropGrid();
		return 0;
	}
	Object *yard = objectArg(L, 1);
	const RA3ConstructionQueue *cq = yard ? RA3ConstructionQueue::of(yard) : nullptr;
	// CustomSageEngine (E121 11-30, BTN-1) a unit placing what it unpacks into: its ok given (game.canUnpack's)
	if (!cq && (!yard || lua_isnoneornil(L, 6)))
		return fail(L, yard ? "not a construction yard" : "no such object");
	const ThingTemplate *t = templateArg(L, 2);
	if (!t)
		return fail(L, "no such building");
	Player *player = yard->getControllingPlayer();
	if (!player || !TheTerrainLogic || !ThePartitionManager || !TheAI || !TheAI->pathfinder() || !TheGameLogic)
		return fail(L, "not in a game");
	const Coord3D at = ground(luaL_checknumber(L, 3), luaL_checknumber(L, 4));
	const Real angle = static_cast<Real>(luaL_optnumber(L, 5, 0) / DEGREES);
	const bool ok = lua_isnoneornil(L, 6) ? cq->whyNotHere(t, at, angle) == nullptr : lua_toboolean(L, 6) != 0;
	if (CC3BuildAssistant::freePlacementOn())
	{
		// CC3 1.9 0x7DEFEC: no 30x30 placement grid cells; track ghost source so rangeCircles knows yard vs unit unpack.
		if (!RA3PlacementGrid::s_cells.empty())
		{
			RA3PlacementGrid::s_cells.clear();
			++RA3PlacementGrid::s_version;
		}
		for (Int &n : gGridCounts)
			n = 0;
		gGridKey.what = t;
		gGridKey.yard = cq ? yard->getID() : INVALID_ID;
		gGridKey.x = at.x;
		gGridKey.y = at.y;
		gGridKey.angle = angle;
		gGridKey.ok = ok;
		gGridKey.frame = TheGameLogic->getFrame();
		lua_newtable(L);
		setNumber(L, "cells", 0);
		setNumber(L, "footprint", 0);
		setNumber(L, "blocked", 0);
		setNumber(L, "footprintBlocked", 0);
		return 1;
	}
	// (the same building at the same place, less than a quarter of a second since: the cells as they were)
	const UnsignedInt frame = TheGameLogic->getFrame();
	const GridKey &k = gGridKey;
	if (!(k.what == t && k.yard == yard->getID() && k.x == at.x && k.y == at.y && k.angle == angle && k.ok == ok &&
	      frame >= k.frame && frame - k.frame < LOGICFRAMES_PER_SECOND / 4))
	{
		// (E229 12-11, UI-3: issue 21) a unit placing what it unpacks into (no construction queue): not against the build areas
		makeGrid(t, at, angle, ok, player, !cq && gridUnpackAnyRangeOn());
		gGridKey.what = t;
		gGridKey.yard = yard->getID();
		gGridKey.x = at.x;
		gGridKey.y = at.y;
		gGridKey.angle = angle;
		gGridKey.ok = ok;
		gGridKey.frame = frame;
	}
	lua_newtable(L);
	setNumber(L, "cells", gGridCounts[0]);
	setNumber(L, "footprint", gGridCounts[1]);
	setNumber(L, "blocked", gGridCounts[2]);
	setNumber(L, "footprintBlocked", gGridCounts[3]);
	return 1;
}

// --- CustomSageEngine (E229 12-11, UI-3: the playtest 12-09 issue 49; the user 12-11: "what is missing is drawing a line to put walls down")
// the wall pieces a line would put down, drawn see-through while it is dragged (drawables of no object, as the ghost; the logic
// hears only the line: game.placeWall -> RA3ConstructionQueue::placeLine) ----------------------------------------------------------

std::vector<DrawableID> gWallIds;
std::vector<Drawable *> gWallDrawables;
const ThingTemplate *gWallOf = nullptr;

void dropWallGhosts(size_t keep = 0)
{
	while (gWallIds.size() > keep)
	{
		Drawable *d = TheGameClient ? TheGameClient->findDrawableByID(gWallIds.back()) : nullptr;
		if (d && d == gWallDrawables.back() && !d->getObject())
			TheGameClient->destroyDrawable(d);
		gWallIds.pop_back();
		gWallDrawables.pop_back();
	}
}

/// game.wallGhost(yard, piece, x0, y0, x1, y1) -> how many pieces, how many of them would stand: the pieces placeLine would put down
/// from x0, y0 towards x1, y1 (one every RA3WallPiece::spacingOf, at most its MaxSegments, turned along the line; each where
/// RA3BuildabilityGrid::canPlace and the build assistant take it, the money for each after the first), drawn see-through, red where
/// one would not stand, one between two that stand drawn as a segment (WALL_SEGMENT, as RA3WallPiece::refresh makes them);
/// game.wallGhost(): none. The spacing, the cap and the angle are placeLine's, what is built is what is shown. (Not found: where
/// the original shows a line. 546500 makes its table of MaxLineBuildObjects places; 7A3130 only gives the money back); the money as the
/// player has it now; at most 64 drawn
int gWallGhost(lua_State *L)
{
	Object *yard = lua_isnoneornil(L, 1) ? nullptr : objectArg(L, 1);
	const ThingTemplate *t = yard ? templateArg(L, 2) : nullptr;
	const RA3WallPieceModuleData *wall = t ? RA3WallPiece::dataOf(t) : nullptr;
	Player *player = yard ? yard->getControllingPlayer() : nullptr;
	// (the drawables go with the game: ones of the same numbers in the next are not these)
	for (size_t i = 0; i < gWallIds.size(); ++i)
	{
		Drawable *d = TheGameClient ? TheGameClient->findDrawableByID(gWallIds[i]) : nullptr;
		if (!d || d != gWallDrawables[i] || d->getObject() || d->getTemplate() != gWallOf)
		{
			gWallIds.clear();
			gWallDrawables.clear();
			break;
		}
	}
	if (!wall || !player || !TheGameClient || !TheThingFactory || !TheTerrainLogic || !TheBuildAssistant || !TheGameLogic ||
		!TheGameLogic->isInGame())
	{
		dropWallGhosts();
		gWallOf = nullptr;
		lua_pushinteger(L, 0);
		lua_pushinteger(L, 0);
		return 2;
	}
	if (t != gWallOf)
		dropWallGhosts();
	gWallOf = t;
	const Coord3D from = ground(luaL_checknumber(L, 3), luaL_checknumber(L, 4));
	const Coord3D to = ground(luaL_checknumber(L, 5), luaL_checknumber(L, 6));
	const Real spacing = RA3WallPiece::spacingOf(t);
	const Real dx = to.x - from.x, dy = to.y - from.y;
	const Real length = sqrtf(dx * dx + dy * dy);
	const Real angle = length > 0 ? atan2f(dy, dx) : 0.0f;
	Int pieces = static_cast<Int>(floorf(length / spacing)) + 1;
	if (wall->m_maxSegments > 0 && pieces > wall->m_maxSegments)
		pieces = wall->m_maxSegments;
	if (pieces > 64)
		pieces = 64;
	std::vector<Coord3D> at(pieces);
	std::vector<char> stands(pieces, 0);
	const UnsignedInt cost = t->calcCostToBuild(player);
	UnsignedInt money = player->getMoney() ? player->getMoney()->countMoney() : 0;
	Int placed = 0;
	bool broke = false;
	for (Int i = 0; i < pieces; ++i)
	{
		Coord3D &p = at[i];
		p = from;
		if (length > 0)
		{
			p.x += dx / length * spacing * i;
			p.y += dy / length * spacing * i;
		}
		p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
		if (broke || !RA3BuildabilityGrid::canPlace(t, p, player, angle) ||
			TheBuildAssistant->isLocationLegalToBuild(&p, t, angle, BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP,
													  yard, player) != LBC_OK)
			continue;
		// (placeLine: the first piece is the one the yard built; each after it paid then, the line stops when it cannot be)
		if (placed > 0)
		{
			if (cost > money)
			{
				broke = true;
				continue;
			}
			money -= cost;
		}
		stands[i] = 1;
		++placed;
	}
	dropWallGhosts(static_cast<size_t>(pieces));
	for (Int i = 0; i < pieces; ++i)
	{
		if (static_cast<size_t>(i) >= gWallIds.size())
		{
			Drawable *d = TheThingFactory->newDrawable(t, DRAWABLE_STATUS_NO_STATE_PARTICLES);
			if (!d)
				break;
			d->setDrawableOpacity(TheGlobalData->m_objectPlacementOpacity);
			gWallIds.push_back(d->getID());
			gWallDrawables.push_back(d);
		}
		Drawable *d = gWallDrawables[i];
		d->setPosition(&at[i]);
		d->setOrientation(angle);
		RA3DrawableExtension::tintPlaced(d, !stands[i]);
		if (stands[i] && i > 0 && i + 1 < pieces && stands[i - 1] && stands[i + 1])
			d->setModelConditionState(MODELCONDITION_WALL_SEGMENT);
		else
			d->clearModelConditionState(MODELCONDITION_WALL_SEGMENT);
	}
	lua_pushinteger(L, pieces);
	lua_pushinteger(L, placed);
	return 2;
}

int cPlaceWall(lua_State *L)
{
	NEED_OBJECT(yard, 1);
	const ThingTemplate *t = templateArg(L, 2);
	if (!t)
		return fail(L, "no such wall");
	RA3Commands::postPlaceLine(yard, t, ground(luaL_checknumber(L, 3), luaL_checknumber(L, 4)),
	                           ground(luaL_checknumber(L, 5), luaL_checknumber(L, 6)));
	return posted(L);
}

int cHold(lua_State *L)
{
	NEED_OBJECT(o, 1);
	const ThingTemplate *t = templateArg(L, 2);
	const RA3UpgradeTemplate *u = t ? nullptr : upgradeArg(L, 2);
	if (!t && !u)
		return fail(L, "no such object or upgrade");
	RA3Commands::postHold(o, t, u, lua_isnoneornil(L, 3) || lua_toboolean(L, 3));
	return posted(L);
}

/// game.tabPlace(id, page [, place]) -> its place among that page's producers as its ProductionUpdateInfo keeps it (AA9A90), nil: it has no
/// such module, or no place yet. CSE_RA3_TAB_PLACE_OLD=1: nil, nothing kept, as before
int cTabPlace(lua_State *L)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_TAB_PLACE_OLD");
	const Object *o = objectArg(L, 1);
	RA3ProductionUpdateInfo *info = o && !(old && old[0] == '1') ? RA3ProductionUpdateInfo::of(o) : nullptr;
	const Int page = static_cast<Int>(luaL_checkinteger(L, 2));
	if (info && !lua_isnoneornil(L, 3))
		info->setPlace(page, static_cast<Int>(luaL_checkinteger(L, 3)));
	if (info && info->getPlace(page) >= 0)
		lua_pushinteger(L, info->getPlace(page));
	else
		lua_pushnil(L);
	return 1;
}

int cProduce(lua_State *L)
{
	NEED_OBJECT(factory, 1);
	const ThingTemplate *t = templateArg(L, 2);
	if (!t)
		return fail(L, "no such unit");
	RA3Commands::postProduce(factory, t, static_cast<Int>(luaL_optinteger(L, 3, 1)));
	return posted(L);
}

int cCancelProduce(lua_State *L)
{
	NEED_OBJECT(factory, 1);
	const ThingTemplate *t = templateArg(L, 2);
	if (!t)
		return fail(L, "no such unit");
	RA3Commands::postCancelProduce(factory, t, static_cast<Int>(luaL_optinteger(L, 3, 1)));
	return posted(L);
}

int cResearch(lua_State *L)
{
	NEED_OBJECT(o, 1);
	const RA3UpgradeTemplate *u = upgradeArg(L, 2);
	if (!u)
		return fail(L, "no such upgrade");
	RA3Commands::postResearch(o, u);
	return posted(L);
}

int cCancelResearch(lua_State *L)
{
	NEED_OBJECT(o, 1);
	const RA3UpgradeTemplate *u = upgradeArg(L, 2);
	if (!u)
		return fail(L, "no such upgrade");
	RA3Commands::postCancelResearch(o, u);
	return posted(L);
}

int cSell(lua_State *L)
{
	NEED_OBJECT(o, 1);
	RA3Commands::postSell(o);
	return posted(L);
}

int cRepair(lua_State *L)
{
	NEED_OBJECT(o, 1);
	RA3Commands::postRepair(o);
	return posted(L);
}

/// an object, or a table of them
std::vector<const Object *> objectsArg(lua_State *L, int idx)
{
	std::vector<const Object *> out;
	if (lua_istable(L, idx))
	{
		const lua_Integer n = luaL_len(L, idx);
		for (lua_Integer i = 1; i <= n; ++i)
		{
			lua_rawgeti(L, idx, i);
			if (Object *o = objectArg(L, -1))
				out.push_back(o);
			lua_pop(L, 1);
		}
	}
	else if (Object *o = objectArg(L, idx))
		out.push_back(o);
	return out;
}

int cStance(lua_State *L)
{
	const std::vector<const Object *> objects = objectsArg(L, 1);
	const Int stance = RA3AIUpdateInterface::ra3StanceByName(luaL_checkstring(L, 2));
	if (objects.empty())
		return fail(L, "no such object");
	if (stance < 0)
		return fail(L, "no such stance");
	RA3Commands::postStance(objects, stance);
	return posted(L);
}

/// the selected ones that have the power answer once for the order (the interface gives it to each of them in turn, in one frame)
void answerPower(Object *source, const RA3SpecialPowerTemplate *sp)
{
	if (!RA3SpecialPowerModule::ra3ClickVoiceOn() || !TheInGameUI || !TheGameClient || TheGlobalData->m_headless)
		return;
	static UnsignedInt s_frame = ~0u;
	static const RA3SpecialPowerTemplate *s_power = nullptr;
	const UnsignedInt frame = TheGameClient->getFrame();
	Drawable *draw = source->getDrawable();
	if (!draw || (frame == s_frame && sp == s_power))
		return;
	s_frame = frame;
	s_power = sp;
	DrawableList users;
	if (draw->isSelected())
	{
		const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
		for (DrawableListCIt it = selected->begin(); it != selected->end(); ++it)
		{
			const Object *one = (*it)->getObject();
			if (one && one->isLocallyControlled() && RA3ObjectExtension::specialPowerModule(one, sp))
				users.push_back(*it);
		}
	}
	else if (source->isLocallyControlled())
		users.push_back(draw);
	RA3PickAndPlayInfo info;
	info.m_ra3SpecialPowerTemplate = sp;
	pickAndPlayUnitVoiceResponse(&users, GameMessage::MSG_DO_SPECIAL_POWER, &info);
}

int cPower(lua_State *L)
{
	NEED_OBJECT(source, 1);
	const char *name = luaL_checkstring(L, 2);
	const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore ? TheRA3SpecialPowerStore->findSpecialPowerTemplate(AsciiString(name)) : nullptr;
	if (!sp)
		return fail(L, "no such power");
	if (lua_type(L, 3) == LUA_TNUMBER && lua_type(L, 4) == LUA_TNUMBER)
	{
		const Coord3D at = orderPlace(lua_tonumber(L, 3), lua_tonumber(L, 4));
		const Real angle = lua_isnoneornil(L, 5) ? INVALID_ANGLE : static_cast<Real>(luaL_checknumber(L, 5) / DEGREES);
		// CustomSageEngine (E121 11-30, the interface package BTN-2; r43_result_A-cont 8-3, R43A-14 / T24-9, E1 + E3: one command with every
		// point) game.power(source, power, x, y, degrees | nil, { {x, y}, ... }): the places picked after the first
		std::vector<Coord3D> more;
		if (lua_istable(L, 6))
			for (lua_Integer i = 1; ; ++i)
			{
				lua_rawgeti(L, 6, i);
				if (!lua_istable(L, -1))
				{
					lua_pop(L, 1);
					break;
				}
				lua_rawgeti(L, -1, 1);
				lua_rawgeti(L, -2, 2);
				more.push_back(orderPlace(lua_tonumber(L, -2), lua_tonumber(L, -1)));
				lua_pop(L, 3);
			}
		RA3Commands::postPower(source, sp, &at, nullptr, angle, more.empty() ? nullptr : &more);
	}
	else if (!lua_isnoneornil(L, 3))
	{
		Object *target = objectArg(L, 3);
		if (!target)
			return fail(L, "no such target");
		const ThingTemplate *tt = target->getTemplate();
		const Bool isBridge = target->isKindOf(KINDOF_BRIDGE) ||
			(tt && RA3GameObjectTemplate::of(tt).hasKindOf() && (RA3GameObjectTemplate::of(tt).hasKindOfBit(RA3GameObjectTemplate::kindOfBit("BRIDGE")) ||
										  RA3GameObjectTemplate::of(tt).hasKindOfBit(RA3GameObjectTemplate::kindOfBit("BRIDGE_SEGMENT")) ||
										  RA3GameObjectTemplate::of(tt).hasKindOfBit(RA3GameObjectTemplate::kindOfBit("BRIDGE_ENDCAP"))));
		if (sp->ra3TreatBridgesAsLocations() && isBridge)
		{
			const Coord3D at = *target->getPosition();
			RA3Commands::postPower(source, sp, &at, nullptr, INVALID_ANGLE);
		}
		else
			RA3Commands::postPower(source, sp, nullptr, target, INVALID_ANGLE);
	}
	else
		RA3Commands::postPower(source, sp, nullptr, nullptr, INVALID_ANGLE);
	answerPower(source, sp);
	return posted(L);
}

int cCancelPower(lua_State *L)
{
	NEED_OBJECT(source, 1);
	const char *name = luaL_checkstring(L, 2);
	const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore ? TheRA3SpecialPowerStore->findSpecialPowerTemplate(AsciiString(name)) : nullptr;
	if (!sp)
		return fail(L, "no such power");
	RA3Commands::postCancelPower(source, sp);
	return posted(L);
}

int cRally(lua_State *L)
{
	NEED_OBJECT(o, 1);
	const char *tactModesOld = CSE_LOGIC_ENV("CSE_RA3_TACTICAL_CMD_MODES_OLD");
	const bool tactModes = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(tactModesOld != nullptr && tactModesOld[0] == '1');
	const Object *under = (tactModes && !lua_isnoneornil(L, 4)) ? objectArg(L, 4) : nullptr;
	RA3Commands::postRallyPoint(o, orderPlace(luaL_checknumber(L, 2), luaL_checknumber(L, 3)), under);
	return posted(L);
}

int cBuyProtocol(lua_State *L)
{
	std::string name = luaL_checkstring(L, 1);
	const Sage::Game wantGame = gameForPlayerOrName(localPlayer(), name.c_str());
	Sage::ScopedGame sg(wantGame);
	const RA3PlayerTech *tech = TheRA3PlayerTechStore ? TheRA3PlayerTechStore->findPlayerTech(name.c_str(), wantGame) : nullptr;
	if (!tech)
		return fail(L, "no such protocol");
	RA3Commands::postPurchaseProtocol(tech);
	return posted(L);
}

int cSelect(lua_State *L)
{
	const std::vector<const Object *> objects = objectsArg(L, 1);
	const bool clientOnly = lua_toboolean(L, 2) != 0;
	const char *selCurOld = CSE_LOGIC_ENV("CSE_RA3_UI_SEL_CURSOR_OVERLAY_OLD");
	const bool syncClientUI = clientOnly || (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(selCurOld != nullptr && selCurOld[0] == '1'));
	if (syncClientUI && TheInGameUI)
	{
		TheInGameUI->deselectAllDrawables();
		for (const Object *o : objects)
			if (o && o->getDrawable())
				TheInGameUI->selectDrawable(o->getDrawable());
		if (RA3InGameUI::cursorChainOn())
			RA3InGameUI::get()->refreshWorldCursor();
	}
	if (clientOnly)
	{
		lua_pushboolean(L, 1);
		return 1;
	}
	RA3Commands::postSelect(objects);
	return posted(L);
}

int cMove(lua_State *L)
{
	RA3Commands::postMoveTo(orderPlace(luaL_checknumber(L, 1), luaL_checknumber(L, 2)));
	return posted(L);
}

int cAttackMove(lua_State *L)
{
	const Coord3D dest = orderPlace(luaL_checknumber(L, 1), luaL_checknumber(L, 2));
	RA3Commands::postAttackMoveTo(dest);
	if (RA3InGameUI::cursorChainOn() && TheInGameUI && TheGlobalData && !TheGlobalData->m_headless)
	{
		PickAndPlayInfo info;
		info.m_destination = &dest;
		pickAndPlayUnitVoiceResponse(TheInGameUI->getAllSelectedDrawables(), GameMessage::MSG_DO_ATTACKMOVETO, &info);
	}
	return posted(L);
}

int cAttack(lua_State *L)
{
	NEED_OBJECT(target, 1);
	RA3Commands::postAttack(target);
	return posted(L);
}

// (R11.3) the selection panel's orders: force attack (an object; the ground at x, y), force move, a waypoint, reverse move
int cForceAttack(lua_State *L)
{
	NEED_OBJECT(target, 1);
	RA3Commands::postForceAttack(target);
	if (RA3InGameUI::cursorChainOn() && TheInGameUI && TheGlobalData && !TheGlobalData->m_headless)
	{
		PickAndPlayInfo info;
		info.m_air = target->isAirborneTarget();
		info.m_drawTarget = target->getDrawable();
		pickAndPlayUnitVoiceResponse(TheInGameUI->getAllSelectedDrawables(), GameMessage::MSG_DO_FORCE_ATTACK_OBJECT, &info);
	}
	return posted(L);
}

int cForceAttackGround(lua_State *L)
{
	const Coord3D dest = orderPlace(luaL_checknumber(L, 1), luaL_checknumber(L, 2));
	RA3Commands::postForceAttackGround(dest);
	if (RA3InGameUI::cursorChainOn() && TheInGameUI && TheGlobalData && !TheGlobalData->m_headless)
		pickAndPlayUnitVoiceResponse(TheInGameUI->getAllSelectedDrawables(), GameMessage::MSG_DO_FORCE_ATTACK_GROUND);
	return posted(L);
}

int cForceMove(lua_State *L)
{
	const Coord3D dest = orderPlace(luaL_checknumber(L, 1), luaL_checknumber(L, 2));
	RA3Commands::postForceMoveTo(dest);
	if (RA3InGameUI::cursorChainOn() && TheInGameUI && TheGlobalData && !TheGlobalData->m_headless)
	{
		PickAndPlayInfo info;
		info.m_destination = &dest;
		pickAndPlayUnitVoiceResponse(TheInGameUI->getAllSelectedDrawables(), GameMessage::MSG_DO_FORCEMOVETO, &info);
	}
	return posted(L);
}

int cAddWaypoint(lua_State *L)
{
	RA3Commands::postAddWaypoint(orderPlace(luaL_checknumber(L, 1), luaL_checknumber(L, 2)));
	return posted(L);
}

int cReverseMove(lua_State *L)
{
	const Coord3D dest = orderPlace(luaL_checknumber(L, 1), luaL_checknumber(L, 2));
	RA3Commands::postReverseMoveTo(dest);
	if (RA3InGameUI::cursorChainOn() && TheInGameUI && TheGlobalData && !TheGlobalData->m_headless)
	{
		PickAndPlayInfo info;
		info.m_destination = &dest;
		pickAndPlayUnitVoiceResponse(TheInGameUI->getAllSelectedDrawables(), GameMessage::MSG_RA3_REVERSE_MOVE, &info);
	}
	return posted(L);
}

int cStop(lua_State *L)
{
	RA3Commands::postStop();
	return posted(L);
}

int cEnter(lua_State *L)
{
	NEED_OBJECT(target, 1);
	RA3Commands::postEnter(target);
	return posted(L);
}

int cEvacuate(lua_State *L)
{
	RA3Commands::postEvacuate();
	return posted(L);
}

int cExitContainer(lua_State *L)
{
	const ObjectID passengerId = static_cast<ObjectID>(luaL_checkinteger(L, 1));
	const ObjectID containerId = lua_isnoneornil(L, 2) ? INVALID_ID : static_cast<ObjectID>(luaL_checkinteger(L, 2));
	RA3Commands::postExit(passengerId, containerId);
	return posted(L);
}

#undef NEED_OBJECT

// --- (R9.2) game.lan: the local network's lobby and a game's setup (GameClient/RA3Lan.h) -----------------------------

int lanResult(lua_State *L, bool ok, const AsciiString &why)
{
	if (!ok)
		return fail(L, why.str());
	return posted(L);
}

std::string ipText(unsigned ip)
{
	char buf[32];
	snprintf(buf, sizeof(buf), "%u.%u.%u.%u", (ip >> 24) & 0xff, (ip >> 16) & 0xff, (ip >> 8) & 0xff, ip & 0xff);
	return buf;
}

int lOpen(lua_State *L)
{
	AsciiString why;
	const bool ok = RA3Lan::open(why);
	return lanResult(L, ok, why);
}

int lClose(lua_State *L)
{
	RA3Lan::close();
	return posted(L);
}

int lIsOpen(lua_State *L)
{
	lua_pushboolean(L, RA3Lan::isOpen());
	return 1;
}

int lName(lua_State *L)
{
	lua_pushstring(L, RA3Lan::localName().c_str());
	return 1;
}

int lSetName(lua_State *L)
{
	AsciiString why;
	const bool ok = RA3Lan::setName(luaL_checkstring(L, 1), why);
	return lanResult(L, ok, why);
}

int lPlayers(lua_State *L)
{
	const std::vector<RA3Lan::Player> players = RA3Lan::lobbyPlayers();
	lua_createtable(L, static_cast<int>(players.size()), 0);
	for (size_t i = 0; i < players.size(); ++i)
	{
		lua_createtable(L, 0, 2);
		setString(L, "name", players[i].name.c_str());
		setString(L, "ip", ipText(players[i].ip).c_str());
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

int lGames(lua_State *L)
{
	const std::vector<RA3Lan::Game> games = RA3Lan::games();
	lua_createtable(L, static_cast<int>(games.size()), 0);
	for (size_t i = 0; i < games.size(); ++i)
	{
		const RA3Lan::Game &g = games[i];
		lua_createtable(L, 0, 6);
		setString(L, "name", g.name.c_str());
		setString(L, "map", g.map.c_str());
		setString(L, "ip", ipText(g.ip).c_str());
		setInteger(L, "players", g.players);
		setInteger(L, "open", g.open);
		setBool(L, "inProgress", g.inProgress);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

int lHost(lua_State *L)
{
	AsciiString why;
	const bool ok = RA3Lan::host(why);
	return lanResult(L, ok, why);
}

int lJoin(lua_State *L)
{
	AsciiString why;
	const bool ok = RA3Lan::join(static_cast<int>(luaL_checkinteger(L, 1)) - 1, why);
	return lanResult(L, ok, why);
}

int lChat(lua_State *L)
{
	AsciiString why;
	const bool ok = RA3Lan::chat(luaL_checkstring(L, 1), why);
	return lanResult(L, ok, why);
}

int lSetup(lua_State *L)
{
	RA3Lan::Setup setup;
	if (!RA3Lan::setup(setup))
	{
		lua_pushnil(L);
		return 1;
	}
	lua_createtable(L, 0, 7);
	setString(L, "name", setup.name.c_str());
	setString(L, "map", setup.map.c_str());
	setInteger(L, "money", setup.money);
	setBool(L, "randomCrates", setup.randomCrates);
	setBool(L, "host", setup.host);
	setInteger(L, "localSlot", setup.localSlot + 1);
	setBool(L, "starting", setup.starting);
	lua_createtable(L, static_cast<int>(setup.slots.size()), 0);
	for (size_t i = 0; i < setup.slots.size(); ++i)
	{
		const RA3Lan::Slot &sl = setup.slots[i];
		lua_createtable(L, 0, 11);
		setString(L, "state", sl.state.c_str());
		setString(L, "name", sl.name.c_str());
		setString(L, "personality", sl.personality.c_str());
		setInteger(L, "faction", sl.faction);
		setInteger(L, "color", sl.color);
		setInteger(L, "team", sl.team);
		setInteger(L, "position", sl.position);
		setInteger(L, "handicap", sl.handicap);
		setBool(L, "local", sl.local);
		setBool(L, "accepted", sl.accepted);
		setBool(L, "hasMap", sl.hasMap);
		setString(L, "ip", ipText(sl.ip).c_str());
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, "slots");
	return 1;
}

int lLeave(lua_State *L)
{
	AsciiString why;
	const bool ok = RA3Lan::leave(why);
	return lanResult(L, ok, why);
}

int lSetMap(lua_State *L)
{
	AsciiString why;
	const bool ok = RA3Lan::setMap(luaL_checkstring(L, 1), why);
	return lanResult(L, ok, why);
}

int lSetMoney(lua_State *L)
{
	AsciiString why;
	const bool ok = RA3Lan::setMoney(static_cast<unsigned>(luaL_checkinteger(L, 1)), why);
	return lanResult(L, ok, why);
}

int lSetHandicap(lua_State *L)
{
	AsciiString why;
	const bool ok = RA3Lan::setHandicap(static_cast<int>(luaL_checkinteger(L, 1)) - 1, static_cast<int>(luaL_checkinteger(L, 2)), why);
	return lanResult(L, ok, why);
}

int lSetRandomCrates(lua_State *L)
{
	AsciiString why;
	const bool ok = RA3Lan::setRandomCrates(lua_toboolean(L, 1) != 0, why);
	return lanResult(L, ok, why);
}

int lSetSlot(lua_State *L)
{
	AsciiString why;
	const bool ok = RA3Lan::setSlot(static_cast<int>(luaL_checkinteger(L, 1)) - 1, luaL_checkstring(L, 2),
		luaL_optstring(L, 3, ""), why);
	return lanResult(L, ok, why);
}

/// a table's faction, color, team, position (-3: not there: unchanged)
void slotOptionsArg(lua_State *L, int idx, int &faction, int &color, int &team, int &position)
{
	luaL_checktype(L, idx, LUA_TTABLE);
	auto field = [&](const char *key) -> int
	{
		lua_getfield(L, idx, key);
		const int v = lua_isinteger(L, -1) ? static_cast<int>(lua_tointeger(L, -1)) : -3;
		lua_pop(L, 1);
		return v;
	};
	faction = field("faction");
	color = field("color");
	team = field("team");
	position = field("position");
}

int lSetSlotOptions(lua_State *L)
{
	int faction, color, team, position;
	slotOptionsArg(L, 2, faction, color, team, position);
	AsciiString why;
	const bool ok = RA3Lan::setSlotOptions(static_cast<int>(luaL_checkinteger(L, 1)) - 1, faction, color, team,
		position, why);
	return lanResult(L, ok, why);
}

int lSetMine(lua_State *L)
{
	int faction, color, team, position;
	slotOptionsArg(L, 1, faction, color, team, position);
	AsciiString why;
	const bool ok = RA3Lan::setMine(faction, color, team, position, why);
	return lanResult(L, ok, why);
}

int lSetSeed(lua_State *L)
{
	AsciiString why;
	const bool ok = RA3Lan::setSeed(static_cast<int>(luaL_checkinteger(L, 1)), why);
	return lanResult(L, ok, why);
}

int lAccept(lua_State *L)
{
	AsciiString why;
	const bool ok = RA3Lan::accept(why);
	return lanResult(L, ok, why);
}

int lStart(lua_State *L)
{
	AsciiString why;
	const bool ok = RA3Lan::start(why);
	return lanResult(L, ok, why);
}

int lEvents(lua_State *L)
{
	const std::vector<RA3Lan::Event> events = RA3Lan::events();
	lua_createtable(L, static_cast<int>(events.size()), 0);
	for (size_t i = 0; i < events.size(); ++i)
	{
		const RA3Lan::Event &e = events[i];
		lua_createtable(L, 0, 5);
		setString(L, "kind", e.kind.c_str());
		if (!e.player.empty())
			setString(L, "player", e.player.c_str());
		if (!e.text.empty())
			setString(L, "text", e.text.c_str());
		if (!e.chatType.empty())
			setString(L, "chatType", e.chatType.c_str());
		if (e.kind == "timer")
			setInteger(L, "seconds", e.seconds);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

// --- Tutorial (Common/RA3Tutorial.h) ------------------------------------------------------------------------------

static void pushResolvedCoord(lua_State *L, ObjectID objectId, bool hasPos, const Coord3D &pos)
{
	if (objectId != INVALID_ID && TheGameLogic)
	{
		if (const Object *o = TheGameLogic->findObjectByID(objectId))
		{
			if (!o->isEffectivelyDead())
			{
				const Coord3D *p = o->getPosition();
				float topZ = p->z;
				const GeometryInfo &geom = o->getGeometryInfo();
				if (geom.getMaxHeightAbovePosition() > 0.0f)
					topZ += geom.getMaxHeightAbovePosition();
				else
					topZ += 20.0f;
				setInteger(L, "objectId", static_cast<lua_Integer>(objectId));
				setNumber(L, "x", p->x);
				setNumber(L, "y", p->y);
				setNumber(L, "z", p->z);
				setNumber(L, "topZ", topZ);
				setBool(L, "hasPos", true);
				return;
			}
		}
		setInteger(L, "objectId", static_cast<lua_Integer>(objectId));
		setBool(L, "hasPos", false);
		return;
	}
	if (hasPos)
	{
		const float z = (pos.z != 0.0f || !TheTerrainLogic) ? pos.z : TheTerrainLogic->getGroundHeight(pos.x, pos.y);
		setNumber(L, "x", pos.x);
		setNumber(L, "y", pos.y);
		setNumber(L, "z", z);
		setNumber(L, "topZ", z + 20.0f);
		setBool(L, "hasPos", true);
	}
	else
	{
		setBool(L, "hasPos", false);
	}
}

/// links: every place of an objective or a hot spot (x, y, z, topZ, hasPos)
static void pushMissionLinks(lua_State *L, const std::vector<RA3Tutorial::MissionLink> &links)
{
	lua_createtable(L, static_cast<int>(links.size()), 0);
	for (size_t i = 0; i < links.size(); ++i)
	{
		lua_createtable(L, 0, 6);
		pushResolvedCoord(L, links[i].objectId, links[i].hasPos, links[i].pos);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, "links");
}

static void pushStringSet(lua_State *L, const char *field, const std::set<std::string> &items)
{
	lua_createtable(L, 0, static_cast<int>(items.size()));
	for (const std::string &s : items)
	{
		lua_pushboolean(L, 1);
		lua_setfield(L, -2, s.c_str());
	}
	lua_setfield(L, -2, field);
}

static void pushAbilityList(lua_State *L, const char *field, const std::vector<RA3Tutorial::AbilityRef> &items)
{
	lua_createtable(L, static_cast<int>(items.size()), 0);
	for (size_t i = 0; i < items.size(); ++i)
	{
		lua_createtable(L, 0, 3);
		setString(L, "unit", items[i].unitName.c_str());
		if (items[i].objectId != INVALID_ID)
			setInteger(L, "objectId", static_cast<lua_Integer>(items[i].objectId));
		setString(L, "command", items[i].command.c_str());
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, field);
}

static const char *objectiveStatusName(RA3Tutorial::ObjectiveStatus st)
{
	switch (st)
	{
		case RA3Tutorial::OBJECTIVE_ACTIVE: return "active";
		case RA3Tutorial::OBJECTIVE_COMPLETED: return "completed";
		case RA3Tutorial::OBJECTIVE_FAILED: return "failed";
		default: return "hidden";
	}
}

static RA3Tutorial::ObjectiveStatus parseObjectiveStatus(const char *s)
{
	if (!s)
		return RA3Tutorial::OBJECTIVE_ACTIVE;
	if (_stricmp(s, "completed") == 0 || strcmp(s, "2") == 0)
		return RA3Tutorial::OBJECTIVE_COMPLETED;
	if (_stricmp(s, "failed") == 0 || strcmp(s, "3") == 0)
		return RA3Tutorial::OBJECTIVE_FAILED;
	if (_stricmp(s, "hidden") == 0 || strcmp(s, "0") == 0)
		return RA3Tutorial::OBJECTIVE_HIDDEN;
	return RA3Tutorial::OBJECTIVE_ACTIVE;
}

int gTutorials(lua_State *L)
{
	const bool testFile = lua_toboolean(L, 1) != 0;
	const std::vector<RA3Tutorial::Lesson> all = RA3Tutorial::lessons(testFile);
	lua_createtable(L, static_cast<int>(all.size()), 0);
	for (size_t i = 0; i < all.size(); ++i)
	{
		const RA3Tutorial::Lesson &l = all[i];
		lua_createtable(L, 0, 8);
		setInteger(L, "index", l.index);
		setString(L, "map", l.map.c_str());
		setString(L, "titleKey", l.titleKey.c_str());
		setString(L, "summaryKey", l.summaryKey.c_str());
		setString(L, "image", l.image.c_str());
		setBool(L, "completed", l.completed);
		Bool exists = FALSE;
		if (TheGameText)
		{
			const UnicodeString title = TheGameText->fetch(l.titleKey.c_str(), &exists);
			if (exists)
				setUtf8(L, "title", title);
			else
				setString(L, "title", l.titleKey.c_str());
			exists = FALSE;
			const UnicodeString summary = TheGameText->fetch(l.summaryKey.c_str(), &exists);
			if (exists)
				setUtf8(L, "summary", summary);
			else
				setString(L, "summary", l.summaryKey.c_str());
		}
		else
		{
			setString(L, "title", l.titleKey.c_str());
			setString(L, "summary", l.summaryKey.c_str());
		}
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

int gSetTutorialCompleted(lua_State *L)
{
	const int index = static_cast<int>(luaL_checkinteger(L, 1));
	const bool completed = lua_toboolean(L, 2) != 0;
	const bool testFile = lua_toboolean(L, 3) != 0;
	lua_pushboolean(L, RA3Tutorial::setLessonCompleted(index, completed, testFile) ? 1 : 0);
	return 1;
}

int gStartTutorial(lua_State *L)
{
	const int index = static_cast<int>(luaL_checkinteger(L, 1));
	AsciiString why;
	if (!RA3Tutorial::startLesson(index, why))
		return fail(L, why.str());
	lua_pushboolean(L, 1);
	return 1;
}

int gRestartTutorial(lua_State *L)
{
	AsciiString why;
	if (!RA3Tutorial::restartLesson(why))
		return fail(L, why.str());
	lua_pushboolean(L, 1);
	return 1;
}

int gClearTutorialReturn(lua_State *L)
{
	RA3Tutorial::clearReturnToMenu();
	return 0;
}

int gAckTutorialPopup(lua_State *L)
{
	RA3Tutorial::ackPopup(static_cast<unsigned>(luaL_checkinteger(L, 1)));
	return 0;
}

int gSetTutorialProposition(lua_State *L)
{
	RA3Tutorial::setProposition(luaL_checkstring(L, 1), lua_toboolean(L, 2) != 0);
	return 0;
}

int gTriggerTutorialEvent(lua_State *L)
{
	RA3Tutorial::triggerScriptEvent(luaL_checkstring(L, 1));
	return 0;
}

int gActivateHotSpot(lua_State *L)
{
	lua_pushboolean(L, RA3Tutorial::activateHotSpot(luaL_checkstring(L, 1)) ? 1 : 0);
	return 1;
}

int gSetCoopAIOrder(lua_State *L)
{
	const char *order = luaL_checkstring(L, 1);
	Coord3D pos = {0.0f, 0.0f, 0.0f};
	const bool hasPos = lua_type(L, 2) == LUA_TNUMBER && lua_type(L, 3) == LUA_TNUMBER;
	if (hasPos)
	{
		pos.x = static_cast<Real>(lua_tonumber(L, 2));
		pos.y = static_cast<Real>(lua_tonumber(L, 3));
		pos.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(pos.x, pos.y) : 0.0f;
	}
	const ObjectID objId = lua_type(L, 4) == LUA_TNUMBER ? static_cast<ObjectID>(lua_tointeger(L, 4)) : INVALID_ID;
	RA3Tutorial::setCoopAIOrder(order, hasPos ? &pos : nullptr, objId);
	lua_pushboolean(L, 1);
	return 1;
}

int gTutorial(lua_State *L)
{
	const RA3Tutorial::State &st = RA3Tutorial::state();
	lua_createtable(L, 0, 26);
	setBool(L, "active", st.active);
	setInteger(L, "lesson", st.lesson);
	setBool(L, "wasTutorial", st.wasTutorial);
	setInteger(L, "lastLesson", st.lastLesson);
	auto pushSubtitleValue = [&](const std::string &rawStr) -> bool
	{
		if (rawStr.empty())
			return false;
		std::string part;
		if (RA3Tutorial::movieSubtitleText(rawStr, part))
		{
			lua_pushstring(L, part.c_str());
			return true;
		}
		const char *k = rawStr.c_str();
		if (*k == '$')
			++k;
		Bool exists = FALSE;
		const UnicodeString raw = TheGameText ? TheGameText->fetch(k, &exists) : UnicodeString();
		if (exists && !raw.isEmpty())
		{
			const WideChar *ws = raw.str();
			while (*ws == L'*' || *ws == L' ' || *ws == L'\t')
				++ws;
			if (*ws == 0)
				return false;
			if (Sage::tiberiumCampaignMissionsOn())
			{
				const int len = WideCharToMultiByte(CP_UTF8, 0, ws, -1, nullptr, 0, nullptr, nullptr);
				if (len > 1)
				{
					std::string utf8(static_cast<size_t>(len - 1), '\0');
					WideCharToMultiByte(CP_UTF8, 0, ws, -1, &utf8[0], len, nullptr, nullptr);
					lua_pushstring(L, utf8.c_str());
					return true;
				}
			}
			AsciiString a;
			a.translate(UnicodeString(ws));
			lua_pushstring(L, a.str());
			return true;
		}
		const char *colon = strchr(k, ':');
		if (colon && colon > k)
		{
			bool catKey = true;
			for (const char *p = k; p < colon; ++p)
				if (!std::isalnum(static_cast<unsigned char>(*p)) && *p != '_')
					catKey = false;
			if (catKey)
				return false;
		}
		const char *cs = k;
		while (*cs == '*' || *cs == ' ' || *cs == '\t')
			++cs;
		if (!*cs)
			return false;
		lua_pushstring(L, cs);
		return true;
	};

	lua_newtable(L);
	int subCount = 0;
	if (RA3Options::showSubtitles())
	{
		for (size_t i = 0; i < st.subtitleLines.size(); ++i)
		{
			if (pushSubtitleValue(st.subtitleLines[i].keyOrText))
				lua_rawseti(L, -2, ++subCount);
		}
	}
	lua_setfield(L, -2, "subtitleLines");

	if (!st.subtitle.empty() && RA3Options::showSubtitles() && pushSubtitleValue(st.subtitle))
	{
		lua_setfield(L, -2, "subtitle");
	}
	else
	{
		setString(L, "subtitle", "");
	}
	const char *uiInputCamOld = CSE_LOGIC_ENV("CSE_RA3_UI_INPUT_CAM_LETTERBOX_OLD");
	const bool exportPresentationAlways = (TheGlobalData && TheGlobalData->m_ra3Only &&
		((RA3Pathfinder::ra3Rules4Game() && !(uiInputCamOld != nullptr && uiInputCamOld[0] == '1')) ||
		 Sage::tiberiumCampaignMissionsOn()));
	if (exportPresentationAlways)
	{
		setBool(L, "letterbox", st.letterbox);
		setBool(L, "letterboxRadar", st.letterboxRadar);
		setNumber(L, "fadeAlpha", RA3Tutorial::currentFadeAlpha());
		setBool(L, "inputDisabled", st.inputDisabled);
		setBool(L, "uiHidden", st.uiHidden);
		setBool(L, "uiShown", st.uiShown);
		setBool(L, "upperSidebarHidden", RA3Scripts::isUpperSidebarHidden());
		setString(L, "radarMovie", st.radarMovie.c_str());
		setBool(L, "radarMoviePlaying", st.radarMoviePlaying);
		pushStringSet(L, "finishedVideos", st.finishedVideos);
		if (Sage::tiberiumCampaignMissionsOn())
		{
			setString(L, "requestedQueueTab", st.requestedQueueTab.c_str());
			setInteger(L, "requestedQueueTabSerial", static_cast<lua_Integer>(st.requestedQueueTabSerial));
			setString(L, "lastNewIntelEntryId", st.lastNewIntelEntryId.c_str());
			setInteger(L, "newIntelPopupSerial", static_cast<lua_Integer>(st.newIntelPopupSerial));
		}
	}
	if (!st.active)
		return 1;

	setString(L, "tutorialText", st.tutorialText.c_str());
	setString(L, "caption", RA3Scripts::checkedOpsOn() ? st.militaryCaption.c_str() : "");

	// infoBoxes
	lua_createtable(L, static_cast<int>(st.infoBoxes.size()), 0);
	for (size_t i = 0; i < st.infoBoxes.size(); ++i)
	{
		const RA3Tutorial::InfoBox &b = st.infoBoxes[i];
		lua_createtable(L, 0, 8);
		setString(L, "key", b.key.c_str());
		setString(L, "message", b.message.c_str());
		if (!b.image.empty())
			setString(L, "image", b.image.c_str());
		pushResolvedCoord(L, b.objectId, b.hasPos, b.pos);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, "infoBoxes");

	// flashes
	lua_createtable(L, 0, 4);
	pushStringSet(L, "elements", st.flashElements);
	pushStringSet(L, "builds", st.flashBuilds);
	pushAbilityList(L, "abilities", st.flashAbilities);
	pushStringSet(L, "powers", st.flashPowers);
	lua_setfield(L, -2, "flashes");

	// disabled
	lua_createtable(L, 0, 4);
	pushStringSet(L, "elements", st.disabledElements);
	pushStringSet(L, "builds", st.disabledBuilds);
	pushAbilityList(L, "abilities", st.disabledAbilities);
	pushStringSet(L, "powers", st.disabledPowers);
	lua_setfield(L, -2, "disabled");

	// objectives
	lua_createtable(L, static_cast<int>(st.objectives.size()), 0);
	for (size_t i = 0; i < st.objectives.size(); ++i)
	{
		const RA3Tutorial::Objective &obj = st.objectives[i];
		lua_createtable(L, 0, 12);
		setString(L, "id", obj.id.c_str());
		setString(L, "title", obj.title.c_str());
		setString(L, "description", obj.description.c_str());
		setString(L, "category", obj.category.c_str());
		setBool(L, "bonus", obj.bonus);
		setString(L, "status", objectiveStatusName(obj.status));
		setInteger(L, "ordinal", obj.ordinal);
		pushResolvedCoord(L, obj.objectId, obj.hasPos, obj.pos);
		pushMissionLinks(L, obj.links);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, "objectives");

	// popups
	lua_createtable(L, static_cast<int>(st.popups.size()), 0);
	for (size_t i = 0; i < st.popups.size(); ++i)
	{
		const RA3Tutorial::ObjectivePopup &pop = st.popups[i];
		lua_createtable(L, 0, 6);
		setInteger(L, "serial", static_cast<lua_Integer>(pop.serial));
		setString(L, "objectiveId", pop.objectiveId.c_str());
		setString(L, "title", pop.title.c_str());
		setString(L, "text", pop.text.c_str());
		setString(L, "category", pop.category.c_str());
		setBool(L, "bonus", pop.bonus);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, "popups");

	// hotSpots
	lua_createtable(L, static_cast<int>(st.hotSpots.size()), 0);
	for (size_t i = 0; i < st.hotSpots.size(); ++i)
	{
		const RA3Tutorial::HotSpot &hs = st.hotSpots[i];
		lua_createtable(L, 0, 10);
		setString(L, "id", hs.id.c_str());
		setString(L, "title", hs.title.c_str());
		setString(L, "description", hs.description.c_str());
		setBool(L, "visible", hs.visible);
		setBool(L, "active", hs.active);
		pushResolvedCoord(L, hs.objectId, hs.hasPos, hs.pos);
		pushMissionLinks(L, hs.links);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, "hotSpots");

	setBool(L, "letterbox", st.letterbox);
	setBool(L, "letterboxRadar", st.letterboxRadar);
	setBool(L, "mouseVisible", !TheMouse || TheMouse->getVisibility() != FALSE);
	setNumber(L, "fadeAlpha", RA3Tutorial::currentFadeAlpha());
	setBool(L, "inputDisabled", st.inputDisabled);
	setBool(L, "uiHidden", st.uiHidden);
	setBool(L, "coopAIEnabled", st.coopAIEnabled);
	const char *coopOrderStr = st.coopAIOrder.c_str();
	std::string coopPortraitStr;
	const RA3AIPlayer *partner = RA3Scripts::coopPartnerOf(ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr);
	// (0xAB7DC0, 0x885E50) his partner's personality has it
	if (partner && partner->getPersonality() && TheSageAssetManager)
	{
		const uint32_t id = partner->getPersonality()->view.id("CommanderPortrait");
		const Sage::Asset *image = id ? TheSageAssetManager->find(Sage::hash("PackedTextureImage"), id) : nullptr;
		if (id && !image)
			image = TheSageAssetManager->find(Sage::hash("OnDemandTextureImage"), id);
		if (image && image->instanceName())
			coopPortraitStr = image->instanceName();
	}
	if (coopPortraitStr.empty() && RA3CampaignData5::isMissionActive() && !RA3CampaignData5::activeMission().commanderPortrait.empty())
		coopPortraitStr = RA3CampaignData5::activeMission().commanderPortrait;
	if (RA3AI::mapAIOn() && ThePlayerList && TheGameLogic && TheGameLogic->isInGame())
	{
		Player *local = ThePlayerList->getLocalPlayer();
		const RA3AIPlayer *coopAI = nullptr;
		if (RA3AI::coopPartnerOn())
		{
			// (AB7DC0, E1) the panel is there while he has a partner; the scripts only turn its buttons off
			coopAI = RA3Scripts::coopPartnerOf(local);
			setBool(L, "coopAIPresent", coopAI != nullptr);
		}
		else for (Int pi = 0; pi < ThePlayerList->getPlayerCount(); ++pi)
		{
			Player *cand = ThePlayerList->getNthPlayer(pi);
			if (!cand || cand == local || cand->getPlayerType() != PLAYER_COMPUTER)
				continue;
			if (local && local->getRelationship(cand->getDefaultTeam()) != ALLIES)
				continue;
			const RA3AIPlayer *ai = RA3AIPlayer::of(cand);
			if (!ai)
				continue;
			const AsciiString pName = TheNameKeyGenerator ? TheNameKeyGenerator->keyToName(cand->getPlayerNameKey()) : AsciiString::TheEmptyString;
			if (_stricmp(pName.str(), "Player_2") == 0 || ai->isCoopAllowed())
			{
				coopAI = ai;
				if (_stricmp(pName.str(), "Player_2") == 0)
					break;
			}
		}
		if (coopAI)
		{
			setString(L, "coopStatus", coopAI->monitorStatus());
			if (const Player *owner = coopAI->ownerPlayer())
				setInteger(L, "coopColor", owner->getPlayerColor() & 0xffffff);
			switch (coopAI->strategicDirective())
			{
				case RA3AIPlayer::DIR_ASSAULT:       coopOrderStr = "assault"; break;
				case RA3AIPlayer::DIR_HOLD_POSITION: coopOrderStr = "holdPosition"; break;
				case RA3AIPlayer::DIR_HOLD_OBJECT:   coopOrderStr = "holdObject"; break;
				default:                             coopOrderStr = "normal"; break;
			}
			if (coopPortraitStr.empty() && coopAI->getPersonality() && coopAI->getPersonality()->name && *coopAI->getPersonality()->name)
			{
				const char *pn = coopAI->getPersonality()->name;
				static const struct { const char *sub; const char *portrait; } MAP[] = {
					{"AlliedSquadronLeader", "Giles"}, {"AlliedFirstAssault", "Warren"}, {"AlliedSpecialForces", "Lissette"},
					{"SovietHeavyArmor", "Oleg"}, {"SovietShockSpecialist", "Moskvin"}, {"SovietAirMarshall", "Zhana"},
					{"JapanAmbushDivision", "Shinzo"}, {"JapanMechaWarfare", "Kenji"}, {"JapanFleetCommand", "Naomi"}
				};
				for (const auto &m : MAP)
				{
					if (strstr(pn, m.sub) != nullptr)
					{
						coopPortraitStr = m.portrait;
						break;
					}
				}
			}
		}
	}
	setString(L, "coopAIOrder", coopOrderStr);
	setString(L, "coopCommanderPortrait", coopPortraitStr.c_str());
	// (0xAB03F0, 0xC7FC9C) the beacon of the order: an assault's, or the one of both kinds of holding; one on an object at its top
	// (AIAssaultBeaconAttached, AIHoldBeaconAttached: AttachUpdate with USE_GEOMETRY)
	{
		ObjectID beaconOn = INVALID_ID;
		Coord3D beaconAt;
		beaconAt.zero();
		Bool hasBeacon = FALSE;
		if (partner)
			hasBeacon = partner->getBeaconTarget(-1, beaconOn, beaconAt);
		else if (st.coopAIHasTarget && strcmp(coopOrderStr, "normal") != 0)
		{
			hasBeacon = TRUE;
			beaconOn = st.coopAITargetObject;
			beaconAt = st.coopAITargetPos;
		}
		if (hasBeacon)
		{
			const Object *on = beaconOn != INVALID_ID && TheGameLogic ? TheGameLogic->findObjectByID(beaconOn) : nullptr;
			if (on)
			{
				beaconAt = *on->getPosition();
				beaconAt.z += on->getGeometryInfo().getMaxHeightAbovePosition();
			}
			else
				beaconAt.z = surface(beaconAt.x, beaconAt.y);
			lua_createtable(L, 0, 4);
			setBool(L, "assault", strcmp(coopOrderStr, "assault") == 0);
			setNumber(L, "x", beaconAt.x);
			setNumber(L, "y", beaconAt.y);
			setNumber(L, "z", beaconAt.z);
			lua_setfield(L, -2, "coopBeacon");
		}
	}
	if (st.coopAIHasTarget)
	{
		setNumber(L, "coopAITargetX", st.coopAITargetPos.x);
		setNumber(L, "coopAITargetY", st.coopAITargetPos.y);
	}
	if (st.coopAITargetObject != INVALID_ID)
		setInteger(L, "coopAITargetObject", static_cast<lua_Integer>(st.coopAITargetObject));
	setString(L, "radarMovie", st.radarMovie.c_str());
	setBool(L, "radarMoviePlaying", st.radarMoviePlaying);
	pushStringSet(L, "finishedVideos", st.finishedVideos);
	pushStringSet(L, "propositions", st.propositions);
	pushStringSet(L, "events", st.triggeredEvents);

	if (TheTerrainLogic)
	{
		Region3D ext;
		TheTerrainLogic->getExtent(&ext);
		setNumber(L, "mapWidth", ext.hi.x - ext.lo.x);
		setNumber(L, "mapHeight", ext.hi.y - ext.lo.y);
		setNumber(L, "mapMinX", ext.lo.x);
		setNumber(L, "mapMinY", ext.lo.y);
	}
	return 1;
}

int gTutorialConfigure(lua_State *L)
{
	// Restricted to -ra3ui scripts / UI previews (as gTestDefeatEnemies)
	if (!TheGlobalData || TheGlobalData->m_ra3UI.isEmpty())
		return fail(L, "tutorialConfigure is only available in -ra3ui scripts");
	luaL_checktype(L, 1, LUA_TTABLE);

	lua_getfield(L, 1, "reset");
	if (lua_toboolean(L, -1))
		RA3Tutorial::resetMissionState();
	lua_pop(L, 1);

	lua_getfield(L, 1, "active");
	if (!lua_isnil(L, -1))
	{
		lua_getfield(L, 1, "lesson");
		const int lesson = lua_isinteger(L, -1) ? static_cast<int>(lua_tointeger(L, -1)) : 0;
		lua_pop(L, 1);
		RA3Tutorial::setActive(lua_toboolean(L, -1) != 0, lesson);
	}
	lua_pop(L, 1);

	lua_getfield(L, 1, "tutorialText");
	if (lua_type(L, -1) == LUA_TSTRING)
		RA3Tutorial::showTutorialText(lua_tostring(L, -1));
	else if (lua_type(L, -1) == LUA_TBOOLEAN && !lua_toboolean(L, -1))
		RA3Tutorial::hideTutorialText();
	lua_pop(L, 1);

	lua_getfield(L, 1, "caption");
	if (lua_type(L, -1) == LUA_TSTRING)
		RA3Tutorial::showMilitaryCaption(lua_tostring(L, -1), 0.0f);
	lua_pop(L, 1);

	lua_getfield(L, 1, "subtitle");
	if (lua_type(L, -1) == LUA_TSTRING)
	{
		lua_getfield(L, 1, "subtitleFrames");
		const unsigned dur = lua_isinteger(L, -1) ? static_cast<unsigned>(lua_tointeger(L, -1)) : 150u;
		lua_pop(L, 1);
		RA3Tutorial::showSubtitle(lua_tostring(L, -1), dur);
	}
	else if (lua_type(L, -1) == LUA_TBOOLEAN && !lua_toboolean(L, -1))
	{
		RA3Tutorial::clearSubtitle();
	}
	lua_pop(L, 1);

	lua_getfield(L, 1, "stopFlashing");
	if (lua_toboolean(L, -1))
		RA3Tutorial::stopAllFlashing();
	lua_pop(L, 1);

	auto applyBoolMap = [&](const char *field, void (*fn)(const char *, bool))
	{
		lua_getfield(L, 1, field);
		if (lua_istable(L, -1))
		{
			lua_pushnil(L);
			while (lua_next(L, -2) != 0)
			{
				if (lua_type(L, -2) == LUA_TSTRING)
					fn(lua_tostring(L, -2), lua_toboolean(L, -1) != 0);
				lua_pop(L, 1);
			}
		}
		lua_pop(L, 1);
	};
	applyBoolMap("flashElements", &RA3Tutorial::setFlashHudElement);
	applyBoolMap("flashBuilds", &RA3Tutorial::setFlashBuildButton);
	applyBoolMap("flashPowers", &RA3Tutorial::setFlashPowerButton);
	applyBoolMap("disableElements", &RA3Tutorial::setDisableHudElement);
	applyBoolMap("disableBuilds", &RA3Tutorial::setDisableBuildButton);
	applyBoolMap("disablePowers", &RA3Tutorial::setDisablePowerButton);

	auto applyAbilityEntry = [&](const char *field, void (*fn)(const char *, ObjectID, const char *, bool))
	{
		lua_getfield(L, 1, field);
		if (lua_istable(L, -1))
		{
			lua_getfield(L, -1, "unit");
			const char *unit = lua_tostring(L, -1);
			lua_getfield(L, -2, "objectId");
			const ObjectID oid = lua_isinteger(L, -1) ? static_cast<ObjectID>(lua_tointeger(L, -1)) : INVALID_ID;
			lua_getfield(L, -3, "command");
			const char *cmd = lua_tostring(L, -1);
			lua_getfield(L, -4, "on");
			const bool on = lua_isnil(L, -1) ? true : (lua_toboolean(L, -1) != 0);
			if (cmd)
				fn(unit ? unit : "", oid, cmd, on);
			lua_pop(L, 4);
		}
		lua_pop(L, 1);
	};
	applyAbilityEntry("flashAbility", &RA3Tutorial::setFlashAbilityButton);
	applyAbilityEntry("disableAbility", &RA3Tutorial::setDisableAbilityButton);

	lua_getfield(L, 1, "infoBox");
	if (lua_istable(L, -1))
	{
		lua_getfield(L, -1, "key");
		const char *key = lua_tostring(L, -1);
		lua_getfield(L, -2, "remove");
		const bool rem = lua_toboolean(L, -1) != 0;
		lua_getfield(L, -3, "objectId");
		const ObjectID oid = lua_isinteger(L, -1) ? static_cast<ObjectID>(lua_tointeger(L, -1)) : INVALID_ID;
		if (rem)
		{
			RA3Tutorial::removeInfoBox(key, oid);
			lua_pop(L, 3);
		}
		else
		{
			lua_getfield(L, -4, "message");
			const char *msg = lua_tostring(L, -1);
			lua_getfield(L, -5, "image");
			const char *img = lua_tostring(L, -1);
			lua_getfield(L, -6, "duration");
			const float dur = lua_isnumber(L, -1) ? static_cast<float>(lua_tonumber(L, -1)) : 0.0f;
			lua_getfield(L, -7, "x");
			lua_getfield(L, -8, "y");
			Coord3D pos = {0.0f, 0.0f, 0.0f};
			const bool hasPos = lua_isnumber(L, -2) && lua_isnumber(L, -1);
			if (hasPos)
			{
				pos.x = static_cast<Real>(lua_tonumber(L, -2));
				pos.y = static_cast<Real>(lua_tonumber(L, -1));
			}
			RA3Tutorial::showInfoBox(key, oid, hasPos ? &pos : nullptr, msg, dur, img);
			lua_pop(L, 8);
		}
	}
	lua_pop(L, 1);

	lua_getfield(L, 1, "objective");
	if (lua_istable(L, -1))
	{
		lua_getfield(L, -1, "id");
		const char *id = lua_tostring(L, -1);
		if (id && *id)
		{
			lua_getfield(L, -2, "title");
			const char *title = lua_tostring(L, -1);
			lua_getfield(L, -3, "description");
			const char *desc = lua_tostring(L, -1);
			lua_getfield(L, -4, "category");
			const char *cat = lua_tostring(L, -1);
			lua_getfield(L, -5, "bonus");
			const bool bonus = lua_toboolean(L, -1) != 0;
			if (title)
				RA3Tutorial::defineObjective(id, title, desc ? desc : "", cat ? cat : "Attack", bonus);
			lua_pop(L, 4);

			lua_getfield(L, -2, "objectId");
			if (lua_isinteger(L, -1))
				RA3Tutorial::linkObjectiveObject(id, static_cast<ObjectID>(lua_tointeger(L, -1)));
			lua_pop(L, 1);

			lua_getfield(L, -2, "x");
			lua_getfield(L, -3, "y");
			if (lua_isnumber(L, -2) && lua_isnumber(L, -1))
			{
				Coord3D pos = {static_cast<Real>(lua_tonumber(L, -2)), static_cast<Real>(lua_tonumber(L, -1)), 0.0f};
				RA3Tutorial::linkObjectivePosition(id, pos);
			}
			lua_pop(L, 2);

			lua_getfield(L, -2, "status");
			if (lua_type(L, -1) == LUA_TSTRING)
			{
				lua_getfield(L, -3, "popup");
				const bool emitPopup = lua_isnil(L, -1) ? true : (lua_toboolean(L, -1) != 0);
				lua_pop(L, 1);
				RA3Tutorial::setObjectiveStatus(id, parseObjectiveStatus(lua_tostring(L, -1)), emitPopup);
			}
			lua_pop(L, 1);
		}
		lua_pop(L, 1);
	}
	lua_pop(L, 1);

	lua_getfield(L, 1, "hotSpot");
	if (lua_istable(L, -1))
	{
		lua_getfield(L, -1, "id");
		const char *id = lua_tostring(L, -1);
		if (id && *id)
		{
			lua_getfield(L, -2, "title");
			const char *title = lua_tostring(L, -1);
			lua_getfield(L, -3, "description");
			const char *desc = lua_tostring(L, -1);
			if (title)
				RA3Tutorial::defineHotSpot(id, title, desc ? desc : "");
			lua_pop(L, 2);

			lua_getfield(L, -2, "objectId");
			if (lua_isinteger(L, -1))
				RA3Tutorial::linkHotSpotObject(id, static_cast<ObjectID>(lua_tointeger(L, -1)));
			lua_pop(L, 1);

			lua_getfield(L, -2, "x");
			lua_getfield(L, -3, "y");
			if (lua_isnumber(L, -2) && lua_isnumber(L, -1))
			{
				Coord3D pos = {static_cast<Real>(lua_tonumber(L, -2)), static_cast<Real>(lua_tonumber(L, -1)), 0.0f};
				RA3Tutorial::linkHotSpotPosition(id, pos);
			}
			lua_pop(L, 2);

			lua_getfield(L, -2, "visible");
			if (!lua_isnil(L, -1))
				RA3Tutorial::setHotSpotVisible(id, lua_toboolean(L, -1) != 0);
			lua_pop(L, 1);
		}
		lua_pop(L, 1);
	}
	lua_pop(L, 1);

	lua_getfield(L, 1, "letterbox");
	if (!lua_isnil(L, -1))
	{
		lua_getfield(L, 1, "letterboxRadar");
		const bool radar = lua_toboolean(L, -1) != 0;
		lua_pop(L, 1);
		RA3Tutorial::setLetterbox(lua_toboolean(L, -1) != 0, radar);
	}
	lua_pop(L, 1);

	lua_getfield(L, 1, "fadeToBlack");
	if (lua_isnumber(L, -1))
		RA3Tutorial::fadeToBlack(static_cast<float>(lua_tonumber(L, -1)));
	lua_pop(L, 1);

	lua_getfield(L, 1, "fadeIn");
	if (lua_isnumber(L, -1))
		RA3Tutorial::fadeInFromBlack(static_cast<float>(lua_tonumber(L, -1)));
	lua_pop(L, 1);

	lua_getfield(L, 1, "fadeAlpha");
	if (lua_isnumber(L, -1))
		RA3Tutorial::setFadeImmediate(static_cast<float>(lua_tonumber(L, -1)));
	lua_pop(L, 1);

	lua_getfield(L, 1, "inputDisabled");
	if (!lua_isnil(L, -1))
		RA3Tutorial::setInputDisabled(lua_toboolean(L, -1) != 0);
	lua_pop(L, 1);

	lua_getfield(L, 1, "uiHidden");
	if (!lua_isnil(L, -1))
		RA3Tutorial::setUIHidden(lua_toboolean(L, -1) != 0);
	lua_pop(L, 1);

	lua_getfield(L, 1, "coopAIEnabled");
	if (!lua_isnil(L, -1))
		RA3Tutorial::setCoopAIEnabled(lua_toboolean(L, -1) != 0);
	lua_pop(L, 1);

	lua_getfield(L, 1, "radarMovie");
	if (lua_type(L, -1) == LUA_TSTRING)
		RA3Tutorial::playRadarMovie(lua_tostring(L, -1));
	lua_pop(L, 1);

	lua_pushboolean(L, 1);
	return 1;
}

// --- Profiles, Career Statistics, Video Archive & Credits (Common/RA3Profile.h) ---

int gProfiles(lua_State *L)
{
	const bool test = lua_toboolean(L, 1) != 0;
	const std::vector<std::string> list = RA3Profile::profiles(test);
	lua_createtable(L, static_cast<int>(list.size()), 0);
	for (size_t i = 0; i < list.size(); ++i)
	{
		lua_pushstring(L, list[i].c_str());
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

int gCurrentProfile(lua_State *L)
{
	const bool test = lua_toboolean(L, 1) != 0;
	const std::string cur = RA3Profile::currentProfile(test);
	lua_pushstring(L, cur.c_str());
	return 1;
}

int gAddProfile(lua_State *L)
{
	const char *name = luaL_checkstring(L, 1);
	const bool test = lua_toboolean(L, 2) != 0;
	AsciiString why;
	if (!RA3Profile::addProfile(name, why, test))
		return fail(L, why.str());
	lua_pushboolean(L, 1);
	return 1;
}

int gSetCurrentProfile(lua_State *L)
{
	const char *name = luaL_checkstring(L, 1);
	const bool test = lua_toboolean(L, 2) != 0;
	AsciiString why;
	if (!RA3Profile::setCurrentProfile(name, why, test))
		return fail(L, why.str());
	lua_pushboolean(L, 1);
	return 1;
}

int gDeleteProfile(lua_State *L)
{
	const char *name = luaL_checkstring(L, 1);
	const bool test = lua_toboolean(L, 2) != 0;
	AsciiString why;
	if (!RA3Profile::deleteProfile(name, why, test))
		return fail(L, why.str());
	lua_pushboolean(L, 1);
	return 1;
}

int gCareerStats(lua_State *L)
{
	const char *mode = luaL_optstring(L, 1, "overall");
	const bool test = lua_toboolean(L, 2) != 0;
	const std::vector<RA3Profile::StatRow> rows = RA3Profile::careerStats(mode, test);
	lua_createtable(L, static_cast<int>(rows.size()), 0);
	for (size_t i = 0; i < rows.size(); ++i)
	{
		const RA3Profile::StatRow &r = rows[i];
		lua_createtable(L, 0, 8);
		setString(L, "labelKey", r.labelKey.c_str());
		setString(L, "label", r.label.c_str());
		setString(L, "type", r.type.c_str());
		setString(L, "summary", r.summary.c_str());
		setString(L, "soviet", r.soviet.c_str());
		setString(L, "allies", r.allies.c_str());
		setString(L, "japan", r.japan.c_str());
		lua_createtable(L, 0, static_cast<int>(r.sides.size()));
		for (const auto &kv : r.sides)
			setString(L, kv.first.c_str(), kv.second.c_str());
		lua_setfield(L, -2, "sides");
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

int gRecordCareerMatch(lua_State *L)
{
	luaL_checktype(L, 1, LUA_TTABLE);
	const bool test = lua_toboolean(L, 2) != 0;
	if (!test && (!TheGlobalData || TheGlobalData->m_ra3UI.isEmpty()))
		return fail(L, "recordCareerMatch is only available in tests or -ra3ui scripts");

	auto optStr = [&](const char *field, const char *def) -> std::string
	{
		lua_getfield(L, 1, field);
		const char *s = lua_isstring(L, -1) ? lua_tostring(L, -1) : def;
		std::string out = s ? s : "";
		lua_pop(L, 1);
		return out;
	};
	auto optInt = [&](const char *field) -> int
	{
		lua_getfield(L, 1, field);
		const int v = lua_isnumber(L, -1) ? static_cast<int>(lua_tointeger(L, -1)) : 0;
		lua_pop(L, 1);
		return v;
	};
	auto optBool = [&](const char *field) -> bool
	{
		lua_getfield(L, 1, field);
		const bool v = lua_toboolean(L, -1) != 0;
		lua_pop(L, 1);
		return v;
	};

	RA3Profile::MatchRecord rec;
	rec.bucket = optStr("bucket", "skirmish");
	rec.side = optStr("side", "Allies");
	rec.won = optBool("won");
	rec.seconds = optInt("seconds");
	rec.structuresBuilt = optInt("structuresBuilt");
	rec.structuresLost = optInt("structuresLost");
	rec.structuresDestroyed = optInt("structuresDestroyed");
	rec.structuresCaptured = optInt("structuresCaptured");
	rec.structuresCapturedByEnemy = optInt("structuresCapturedByEnemy");
	rec.superWeaponsBuilt = optInt("superWeaponsBuilt");
	rec.bridgesDestroyed = optInt("bridgesDestroyed");
	rec.structuresSold = optInt("structuresSold");
	rec.unitsBuilt = optInt("unitsBuilt");
	rec.unitsLost = optInt("unitsLost");
	rec.unitsKilled = optInt("unitsKilled");
	rec.secondsInLowPower = optInt("secondsInLowPower");
	rec.resourcesGathered = optInt("resourcesGathered");
	rec.resourcesSpent = optInt("resourcesSpent");
	rec.formationPreviewUsed = optInt("formationPreviewUsed");
	rec.valueOfUnitsLost = optInt("valueOfUnitsLost");
	rec.valueOfUnitsKilled = optInt("valueOfUnitsKilled");
	rec.friendlyFireIncidents = optInt("friendlyFireIncidents");
	rec.activatedUnitAbilities = optInt("activatedUnitAbilities");
	rec.activatedCommanderPowers = optInt("activatedCommanderPowers");
	rec.structuresInfiltrated = optInt("structuresInfiltrated");
	rec.campaignMission = optBool("campaignMission");
	rec.disconnected = optInt("disconnected");
	rec.desynced = optInt("desynced");

	lua_pushboolean(L, RA3Profile::recordMatch(rec, test) ? 1 : 0);
	return 1;
}

int gMovieArchive(lua_State *L)
{
	const char *faction = luaL_optstring(L, 1, nullptr);
	const std::vector<RA3Profile::ArchiveMovie> list = RA3Profile::movieArchive(faction);
	lua_createtable(L, static_cast<int>(list.size()), 0);
	for (size_t i = 0; i < list.size(); ++i)
	{
		const RA3Profile::ArchiveMovie &m = list[i];
		lua_createtable(L, 0, 12);
		setString(L, "faction", m.faction.c_str());
		setInteger(L, "index", m.index);
		setInteger(L, "progressLock", m.progressLock);
		setString(L, "fileName", m.fileName.c_str());
		setString(L, "file", m.files.empty() ? m.fileName.c_str() : m.files.front().c_str());
		lua_createtable(L, static_cast<int>(m.files.size()), 0);
		for (size_t k = 0; k < m.files.size(); ++k)
		{
			lua_pushstring(L, m.files[k].c_str());
			lua_rawseti(L, -2, static_cast<lua_Integer>(k + 1));
		}
		lua_setfield(L, -2, "files");
		setString(L, "image", m.image.c_str());
		setString(L, "titleKey", m.titleKey.c_str());
		setString(L, "descriptionKey", m.descriptionKey.c_str());
		setString(L, "title", m.title.c_str());
		setString(L, "description", m.description.c_str());
		setBool(L, "unlocked", m.unlocked);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

int gStartCredits(lua_State *L)
{
	(void)L;
	RA3Profile::startCredits();
	lua_pushboolean(L, 1);
	return 1;
}

int gStopCredits(lua_State *L)
{
	(void)L;
	RA3Profile::stopCredits();
	lua_pushboolean(L, 1);
	return 1;
}

int gScrollCredits(lua_State *L)
{
	const float delta = static_cast<float>(luaL_checknumber(L, 1));
	RA3Profile::scrollCredits(delta);
	lua_pushboolean(L, 1);
	return 1;
}

int gCredits(lua_State *L)
{
	const RA3Profile::CreditsInfo c = RA3Profile::creditsState();
	lua_createtable(L, 0, 6);
	setBool(L, "active", c.active);
	setNumber(L, "offset", c.offset);
	setNumber(L, "totalHeight", c.totalHeight);
	setInteger(L, "lineCount", c.lineCount);
	setNumber(L, "speed", c.speed);
	setBool(L, "scrollDown", c.scrollDown);
	return 1;
}

void pushStringList(lua_State *L, const char *field, const std::vector<std::string> &items)
{
	lua_createtable(L, static_cast<int>(items.size()), 0);
	for (size_t i = 0; i < items.size(); ++i)
	{
		lua_pushstring(L, items[i].c_str());
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, field);
}

int gCampaigns(lua_State *L)
{
	const std::vector<RA3Profile::CampaignFaction> list = RA3Profile::campaigns();
	lua_createtable(L, static_cast<int>(list.size()), 0);
	for (size_t i = 0; i < list.size(); ++i)
	{
		const RA3Profile::CampaignFaction &cf = list[i];
		lua_createtable(L, 0, 10);
		setString(L, "faction", cf.faction.c_str());
		setString(L, "displayNameKey", cf.displayNameKey.c_str());
		setString(L, "displayName", cf.displayName.c_str());
		setString(L, "finalMovieName", cf.finalMovieName.c_str());
		setString(L, "alternateFinalMovieName", cf.alternateFinalMovieName.c_str());
		setBool(L, "forceSinglePlayer", cf.forceSinglePlayer);
		pushStringList(L, "finalMovieFiles", cf.finalMovieFiles);
		pushStringList(L, "alternateFinalMovieFiles", cf.alternateFinalMovieFiles);

		lua_createtable(L, static_cast<int>(cf.tows.size()), 0);
		for (size_t t = 0; t < cf.tows.size(); ++t)
		{
			const RA3Profile::CampaignTow &tw = cf.tows[t];
			lua_createtable(L, 0, 9);
			setString(L, "id", tw.id.c_str());
			setInteger(L, "index", tw.index);
			setString(L, "displayNameKey", tw.displayNameKey.c_str());
			setString(L, "displayName", tw.displayName.c_str());
			setString(L, "aptTow", tw.aptTow.c_str());
			setInteger(L, "autoStartMission", tw.autoStartMission);
			setString(L, "selectionMusic", tw.selectionMusic.c_str());
			setString(L, "summaryMusic", tw.summaryMusic.c_str());
			lua_createtable(L, static_cast<int>(tw.missionIndices.size()), 0);
			for (size_t mi = 0; mi < tw.missionIndices.size(); ++mi)
			{
				lua_pushinteger(L, tw.missionIndices[mi]);
				lua_rawseti(L, -2, static_cast<lua_Integer>(mi + 1));
			}
			lua_setfield(L, -2, "missionIndices");
			lua_rawseti(L, -2, static_cast<lua_Integer>(t + 1));
		}
		lua_setfield(L, -2, "tows");

		lua_createtable(L, static_cast<int>(cf.missions.size()), 0);
		for (size_t m = 0; m < cf.missions.size(); ++m)
		{
			const RA3Profile::CampaignMission &cm = cf.missions[m];
			lua_createtable(L, 0, 36);
			setString(L, "id", cm.id.c_str());
			setInteger(L, "index", cm.index);
			setString(L, "displayNameKey", cm.displayNameKey.c_str());
			setString(L, "displayName", cm.displayName.c_str());
			setString(L, "shortDisplayNameKey", cm.shortDisplayNameKey.c_str());
			setString(L, "shortDisplayName", cm.shortDisplayName.c_str());
			setString(L, "titleKey", cm.titleKey.c_str());
			setString(L, "title", cm.title.c_str());
			setString(L, "briefingTextKey", cm.briefingTextKey.c_str());
			setString(L, "briefingText", cm.briefingText.c_str());
			setString(L, "briefingMovie", cm.briefingMovie.c_str());
			pushStringList(L, "briefingMovieFiles", cm.briefingMovieFiles);
			setBool(L, "briefingMovieFullScreen", cm.briefingMovieFullScreen);
			setString(L, "victoryMovieName", cm.victoryMovieName.c_str());
			pushStringList(L, "victoryMovieFiles", cm.victoryMovieFiles);
			setString(L, "loadScreenImage", cm.loadScreenImage.c_str());
			setString(L, "loadScreenTextKey", cm.loadScreenTextKey.c_str());
			setString(L, "loadScreenText", cm.loadScreenText.c_str());
			setInteger(L, "towIndex", cm.towIndex);
			setInteger(L, "towMissionIndex", cm.towMissionIndex);
			setBool(L, "requiredToCompleteTow", cm.requiredToCompleteTow);
			lua_createtable(L, static_cast<int>(cm.prerequisites.size()), 0);
			for (size_t pi = 0; pi < cm.prerequisites.size(); ++pi)
			{
				lua_pushinteger(L, cm.prerequisites[pi]);
				lua_rawseti(L, -2, static_cast<lua_Integer>(pi + 1));
			}
			lua_setfield(L, -2, "prerequisites");
			setString(L, "overviewTalkingHead", cm.overviewTalkingHead.c_str());
			setString(L, "talkingHeadFile", cm.talkingHeadFiles.empty() ? cm.overviewTalkingHead.c_str() : cm.talkingHeadFiles.front().c_str());
			pushStringList(L, "talkingHeadFiles", cm.talkingHeadFiles);
			setString(L, "overviewBackground", cm.overviewBackground.c_str());
			setString(L, "briefingFLA", cm.briefingFLA.c_str());
			setString(L, "briefingSummaryKey", cm.briefingSummaryKey.c_str());
			setString(L, "briefingSummary", cm.briefingSummary.c_str());
			setString(L, "mapName", cm.mapName.c_str());
			setString(L, "mapPreview", cm.mapPreview.c_str());
			pushStringList(L, "objectiveKeys", cm.objectiveKeys);
			pushStringList(L, "objectives", cm.objectives);
			setString(L, "introMovieName", cm.introMovieName.c_str());
			setString(L, "introMovieFile", cm.introMovieFiles.empty() ? cm.introMovieName.c_str() : cm.introMovieFiles.front().c_str());
			pushStringList(L, "introMovieFiles", cm.introMovieFiles);

			lua_createtable(L, static_cast<int>(cm.commanders.size()), 0);
			for (size_t c = 0; c < cm.commanders.size(); ++c)
			{
				const RA3Profile::CampaignCommander &cc = cm.commanders[c];
				lua_createtable(L, 0, 7);
				setString(L, "portrait", cc.portrait.c_str());
				setString(L, "nameKey", cc.nameKey.c_str());
				setString(L, "name", cc.name.c_str());
				setString(L, "personality", cc.personality.c_str());
				setString(L, "descriptionKey", cc.descriptionKey.c_str());
				setString(L, "description", cc.description.c_str());
				setString(L, "faction", cc.faction.c_str());
				lua_rawseti(L, -2, static_cast<lua_Integer>(c + 1));
			}
			lua_setfield(L, -2, "commanders");

			lua_rawseti(L, -2, static_cast<lua_Integer>(m + 1));
		}
		lua_setfield(L, -2, "missions");

		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

int gCampaignState(lua_State *L)
{
	const bool test = lua_toboolean(L, 1) != 0;
	const RA3Profile::CampaignProgress st = RA3Profile::campaignState(test);
	lua_createtable(L, 0, 17);
	setString(L, "profile", st.profile.c_str());
	setString(L, "faction", st.faction.c_str());
	setInteger(L, "mission", st.mission);
	setString(L, "difficulty", st.difficulty.c_str());
	setInteger(L, "sovietMission", st.sovietMission);
	setInteger(L, "alliesMission", st.alliesMission);
	setInteger(L, "japanMission", st.japanMission);
	setInteger(L, "yurikoMission", st.yurikoMission);
	setInteger(L, "sovietUnlocked", st.sovietUnlocked);
	setInteger(L, "alliesUnlocked", st.alliesUnlocked);
	setInteger(L, "japanUnlocked", st.japanUnlocked);
	setInteger(L, "yurikoUnlocked", st.yurikoUnlocked);
	setInteger(L, "gdiMission", st.gdiMission);
	setInteger(L, "nodMission", st.nodMission);
	setInteger(L, "alienMission", st.alienMission);
	setInteger(L, "gdiUnlocked", st.gdiUnlocked);
	setInteger(L, "nodUnlocked", st.nodUnlocked);
	setInteger(L, "alienUnlocked", st.alienUnlocked);
	setBool(L, "hasContinue", st.hasContinue);
	setInteger(L, "launchCount", st.launchCount);
	setString(L, "lastLaunchedFaction", st.lastLaunchedFaction.c_str());
	setInteger(L, "lastLaunchedMission", st.lastLaunchedMission);
	setString(L, "lastLaunchedDifficulty", st.lastLaunchedDifficulty.c_str());
	if (RA3Profile::tiberiumCampaignUiActive())
	{
		setBool(L, "uiActive", true);
		setBool(L, "inChinaTerritory", RA3Profile::isChineseSimplifiedTerritory());

		lua_createtable(L, 0, static_cast<int>(st.completedMedals.size()));
		for (const auto &kv : st.completedMedals)
			setInteger(L, kv.first.c_str(), kv.second);
		lua_setfield(L, -2, "completedMedals");

		lua_createtable(L, 0, static_cast<int>(st.playedMissions.size()));
		for (const auto &kv : st.playedMissions)
			setBool(L, kv.first.c_str(), kv.second);
		lua_setfield(L, -2, "playedMissions");

		lua_createtable(L, 0, static_cast<int>(st.completedRibbon1.size()));
		for (const auto &kv : st.completedRibbon1)
			setBool(L, kv.first.c_str(), kv.second);
		lua_setfield(L, -2, "completedRibbon1");

		lua_createtable(L, 0, static_cast<int>(st.completedRibbon2.size()));
		for (const auto &kv : st.completedRibbon2)
			setBool(L, kv.first.c_str(), kv.second);
		lua_setfield(L, -2, "completedRibbon2");
	}
	return 1;
}

int gSetCampaignState(lua_State *L)
{
	luaL_checktype(L, 1, LUA_TTABLE);
	const bool test = lua_toboolean(L, 2) != 0;

	lua_getfield(L, 1, "faction");
	const std::string fac = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
	lua_pop(L, 1);

	lua_getfield(L, 1, "mission");
	const int mis = lua_isnumber(L, -1) ? static_cast<int>(lua_tointeger(L, -1)) : 0;
	lua_pop(L, 1);

	lua_getfield(L, 1, "difficulty");
	const std::string diff = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
	lua_pop(L, 1);

	lua_getfield(L, 1, "hasContinue");
	const int hasCont = lua_isnil(L, -1) ? -1 : (lua_toboolean(L, -1) != 0 ? 1 : 0);
	lua_pop(L, 1);

	lua_getfield(L, 1, "markLaunched");
	const bool launched = lua_toboolean(L, -1) != 0;
	lua_pop(L, 1);

	lua_getfield(L, 1, "resetProgress");
	const bool resetProg = lua_toboolean(L, -1) != 0;
	lua_pop(L, 1);
	if (resetProg && RA3Profile::tiberiumCampaignUiActive())
	{
		const bool resetAll = (fac.empty() || _stricmp(fac.c_str(), "ALL") == 0);
		const bool resetOk = RA3Profile::resetSideCampaignProgress(fac.empty() ? nullptr : fac.c_str(), test);
		if (resetAll && mis <= 0 && diff.empty() && hasCont < 0 && !launched)
		{
			lua_pushboolean(L, resetOk ? 1 : 0);
			return 1;
		}
	}

	const bool ok = RA3Profile::setCampaignState(
		fac.empty() ? nullptr : fac.c_str(),
		mis,
		diff.empty() ? nullptr : diff.c_str(),
		hasCont,
		launched,
		test);

	lua_getfield(L, 1, "completedMission");
	if (!lua_isnil(L, -1) && RA3Profile::tiberiumCampaignUiActive())
	{
		const int compIdx = lua_isnumber(L, -1) ? static_cast<int>(lua_tointeger(L, -1)) : 0;
		const std::string compId = (lua_type(L, -1) == LUA_TSTRING) ? lua_tostring(L, -1) : std::string();
		lua_pop(L, 1);
		lua_getfield(L, 1, "completedDifficulty");
		const std::string compDiff = lua_isstring(L, -1) ? lua_tostring(L, -1) : diff;
		lua_pop(L, 1);
		lua_getfield(L, 1, "completedRibbon1");
		const bool rib1 = lua_toboolean(L, -1) != 0;
		lua_pop(L, 1);
		lua_getfield(L, 1, "completedRibbon2");
		const bool rib2 = lua_toboolean(L, -1) != 0;
		lua_pop(L, 1);
		RA3Profile::recordMissionCompletion(
			fac.empty() ? nullptr : fac.c_str(),
			compIdx,
			compId.empty() ? nullptr : compId.c_str(),
			compDiff.empty() ? nullptr : compDiff.c_str(),
			test,
			rib1,
			rib2);
	}
	else
	{
		lua_pop(L, 1);
	}
	lua_pushboolean(L, ok ? 1 : 0);
	return 1;
}

int gCampaignSaves(lua_State *L)
{
	const bool test = lua_toboolean(L, 1) != 0;
	const std::vector<RA3Profile::CampaignSave> saves = RA3Profile::campaignSaves(test);
	lua_createtable(L, static_cast<int>(saves.size()), 0);
	for (size_t i = 0; i < saves.size(); ++i)
	{
		const RA3Profile::CampaignSave &s = saves[i];
		lua_createtable(L, 0, 8);
		setString(L, "id", s.id.c_str());
		setString(L, "name", s.name.c_str());
		setString(L, "faction", s.faction.c_str());
		setInteger(L, "mission", s.mission);
		setString(L, "missionName", s.missionName.c_str());
		setString(L, "difficulty", s.difficulty.c_str());
		setString(L, "time", s.time.c_str());
		setString(L, "date", s.date.c_str());
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

int gSaveCampaignSlot(lua_State *L)
{
	const char *name = luaL_checkstring(L, 1);
	const char *fac = luaL_optstring(L, 2, "Soviet");
	const int mis = static_cast<int>(luaL_optinteger(L, 3, 1));
	const char *diff = luaL_optstring(L, 4, "medium");
	const bool test = lua_toboolean(L, 5) != 0;
	lua_pushboolean(L, RA3Profile::saveCampaignSlot(name, fac, mis, diff, test) ? 1 : 0);
	return 1;
}

int gDeleteCampaignSave(lua_State *L)
{
	const char *id = luaL_checkstring(L, 1);
	const bool test = lua_toboolean(L, 2) != 0;
	lua_pushboolean(L, RA3Profile::deleteCampaignSave(id, test) ? 1 : 0);
	return 1;
}

int gStartCampaignMission(lua_State *L)
{
	const char *fac = luaL_optstring(L, 1, "Soviet");
	const int mis = static_cast<int>(luaL_optinteger(L, 2, 1));
	const char *diff = luaL_optstring(L, 3, "medium");
	const char *cmdr = luaL_optstring(L, 4, nullptr);
	AsciiString why;
	if (!RA3CampaignData5::startMission(fac, mis, diff, why, cmdr))
		return fail(L, why.str());
	lua_pushboolean(L, 1);
	return 1;
}

int gRestartCampaignMission(lua_State *L)
{
	AsciiString why;
	if (!RA3CampaignData5::restartMission(why))
		return fail(L, why.str());
	lua_pushboolean(L, 1);
	return 1;
}

int gClearCampaignReturn(lua_State *L)
{
	RA3CampaignData5::clearReturnToMenu();
	return 0;
}

int gCampaignMission(lua_State *L)
{
	const RA3CampaignData5::ActiveCampaignMission &cm = RA3CampaignData5::activeMission();
	lua_createtable(L, 0, 14);
	setBool(L, "active", cm.active);
	setBool(L, "wasCampaign", cm.wasCampaign);
	setBool(L, "lastWon", cm.lastWon);
	setString(L, "faction", cm.faction.c_str());
	setInteger(L, "mission", cm.mission);
	setInteger(L, "missionCount", cm.missionCount);
	setString(L, "difficulty", cm.difficulty.c_str());
	setString(L, "mapName", cm.mapName.c_str());
	setString(L, "displayNameKey", cm.displayNameKey.c_str());
	setString(L, "displayName", cm.displayName.c_str());
	setString(L, "missionId", cm.missionId.c_str());
	setBool(L, "useAlternateFinale", cm.useAlternateFinale);
	setString(L, "commanderPortrait", cm.commanderPortrait.c_str());
	setString(L, "commanderPersonality", cm.commanderPersonality.c_str());
	setString(L, "commanderOverridePersonality", cm.commanderOverridePersonality.c_str());
	if (RA3Profile::kwCampaignUiActive())
	{
		setBool(L, "lastDefeated", cm.lastDefeated);
		setBool(L, "wonLastAvailMission", cm.wonLastAvailMission);
		setBool(L, "justCompletedCampaign", cm.justCompletedCampaign);
		setBool(L, "lastSecondaryComplete", cm.lastSecondaryComplete);
		setBool(L, "lastNewIntelComplete", cm.lastNewIntelComplete);
		setInteger(L, "lastMissedIntelCount", cm.lastMissedIntelCount);
		pushStringList(L, "victoryMovieFiles", cm.victoryMovieFiles);

		lua_createtable(L, static_cast<int>(cm.lastObjectives.size()), 0);
		for (size_t oi = 0; oi < cm.lastObjectives.size(); ++oi)
		{
			const RA3CampaignData5::MissionObjectiveSummary &ob = cm.lastObjectives[oi];
			lua_createtable(L, 0, 6);
			setString(L, "id", ob.id.c_str());
			setString(L, "title", ob.title.c_str());
			setString(L, "description", ob.description.c_str());
			setBool(L, "bonus", ob.bonus);
			setInteger(L, "status", ob.status);
			setInteger(L, "ordinal", ob.ordinal);
			lua_rawseti(L, -2, static_cast<lua_Integer>(oi + 1));
		}
		lua_setfield(L, -2, "lastObjectives");

		lua_createtable(L, static_cast<int>(cm.lastGatheredIntel.size()), 0);
		for (size_t ii = 0; ii < cm.lastGatheredIntel.size(); ++ii)
		{
			const RA3CampaignData5::MissionIntelSummary &ie = cm.lastGatheredIntel[ii];
			lua_createtable(L, 0, 2);
			setString(L, "categoryId", ie.categoryId.c_str());
			setString(L, "entryId", ie.entryId.c_str());
			lua_rawseti(L, -2, static_cast<lua_Integer>(ii + 1));
		}
		lua_setfield(L, -2, "lastGatheredIntel");

		lua_createtable(L, static_cast<int>(cm.lastUnlockedIntel.size()), 0);
		for (size_t i = 0; i < cm.lastUnlockedIntel.size(); ++i)
		{
			lua_pushstring(L, cm.lastUnlockedIntel[i].c_str());
			lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
		}
		lua_setfield(L, -2, "lastUnlockedIntel");
	}
	else if (Sage::tiberiumCampaignMissionsOn())
	{
		lua_createtable(L, static_cast<int>(cm.lastObjectives.size()), 0);
		for (size_t i = 0; i < cm.lastObjectives.size(); ++i)
		{
			const RA3CampaignData5::MissionEndObjectiveSummary &o = cm.lastObjectives[i];
			lua_createtable(L, 0, 6);
			setString(L, "id", o.id.c_str());
			setString(L, "title", o.title.c_str());
			setString(L, "description", o.description.c_str());
			setBool(L, "bonus", o.bonus);
			setString(L, "status", o.status == 2 ? "completed" : (o.status == 3 ? "failed" : "active"));
			setInteger(L, "ordinal", o.ordinal);
			lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
		}
		lua_setfield(L, -2, "lastObjectives");

		lua_createtable(L, static_cast<int>(cm.lastUnlockedIntel.size()), 0);
		for (size_t i = 0; i < cm.lastUnlockedIntel.size(); ++i)
		{
			lua_pushstring(L, cm.lastUnlockedIntel[i].c_str());
			lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
		}
		lua_setfield(L, -2, "lastUnlockedIntel");
	}
	lua_newtable(L);
	if (ThePlayerList && TheGameLogic && TheGameLogic->isInGame())
	{
		int aiIdx = 0;
		for (Int pi = 0; pi < ThePlayerList->getPlayerCount(); ++pi)
		{
			Player *p = ThePlayerList->getNthPlayer(pi);
			const RA3AIPlayer *ai = p ? RA3AIPlayer::of(p) : nullptr;
			if (!ai)
				continue;
			lua_createtable(L, 0, 11);
			const AsciiString pName = TheNameKeyGenerator ? TheNameKeyGenerator->keyToName(p->getPlayerNameKey()) : AsciiString::TheEmptyString;
			setString(L, "name", pName.str());
			setString(L, "side", p->getSide().str());
			setString(L, "personality", (ai->getPersonality() && ai->getPersonality()->name) ? ai->getPersonality()->name : "");
			setInteger(L, "level", ai->getLevel());
			setBool(L, "active", ai->isActive() != FALSE);
			setBool(L, "campaignMode", ai->isCampaignMode() != FALSE);
			setBool(L, "coopAllowed", ai->isCoopAllowed() != FALSE);
			setBool(L, "partner", RA3Scripts::coopPartnerOf(ThePlayerList->getLocalPlayer()) == ai);
			setBool(L, "buildStarted", ai->isBuildStarted() != FALSE);
			setBool(L, "paused", ai->isSkirmishAIPaused() != FALSE);
			setInteger(L, "directive", ai->strategicDirective());
			lua_rawseti(L, -2, ++aiIdx);
		}
	}
	lua_setfield(L, -2, "aiPlayers");
	return 1;
}

void pushScenarioPostGame(lua_State *L, const RA3Profile::ScenarioPostGameResult &pg)
{
	lua_createtable(L, 0, 21);
	setBool(L, "valid", pg.valid);
	setString(L, "uiName", pg.uiName.c_str());
	setString(L, "title", pg.title.c_str());
	setString(L, "faction", pg.faction.c_str());
	setInteger(L, "completionSeconds", pg.completionSeconds);
	setString(L, "completionFormatted", pg.completionFormatted.c_str());
	setInteger(L, "parSeconds", pg.parSeconds);
	setString(L, "parFormatted", pg.parFormatted.c_str());
	setBool(L, "underPar", pg.underPar);
	setBool(L, "newBestTime", pg.newBestTime);
	setBool(L, "firstCompletion", pg.firstCompletion);
	setBool(L, "unlockedNewUnit", pg.unlockedNewUnit);
	setString(L, "unlockedUnitObject", pg.unlockedUnitObject.c_str());
	setString(L, "unlockedUnitFaction", pg.unlockedUnitFaction.c_str());
	setString(L, "unlockedUnitTitle", pg.unlockedUnitTitle.c_str());
	setBool(L, "justCompletedMainline", pg.justCompletedMainline);
	setBool(L, "justCompletedAll", pg.justCompletedAll);
	setInteger(L, "parBonus", pg.parBonus);
	setInteger(L, "difficultyBonus", pg.difficultyBonus);
	setNumber(L, "efficiency", pg.efficiency);
	setInteger(L, "totalBonus", pg.totalBonus);
	setInteger(L, "emergencyFund", pg.emergencyFund);
}

int gScenarioCatalog(lua_State *L)
{
	const RA3Profile::ScenarioCatalog &cat = RA3Profile::scenarioCatalog();
	lua_createtable(L, 0, 9);
	setString(L, "introMovie", cat.introMovie.c_str());
	setString(L, "criticalPathMovie", cat.criticalPathMovie.c_str());
	setString(L, "fullCompletionMovie", cat.fullCompletionMovie.c_str());
	setInteger(L, "maxRedAlertDeposit", cat.maxRedAlertDeposit);
	setString(L, "playerIconSoviet", cat.playerIconSoviet.c_str());
	setString(L, "playerIconAllies", cat.playerIconAllies.c_str());
	setString(L, "playerIconJapan", cat.playerIconJapan.c_str());

	lua_createtable(L, static_cast<int>(cat.scenarios.size()), 0);
	for (size_t i = 0; i < cat.scenarios.size(); ++i)
	{
		const RA3Profile::ScenarioItem &sc = cat.scenarios[i];
		lua_createtable(L, 0, 28);
		setInteger(L, "number", sc.number);
		setString(L, "uiName", sc.uiName.c_str());
		setString(L, "titleKey", sc.titleKey.c_str());
		setString(L, "title", sc.title.c_str());
		setString(L, "shortTitleKey", sc.shortTitleKey.c_str());
		setString(L, "shortTitle", sc.shortTitle.c_str());
		setString(L, "descriptionKey", sc.descriptionKey.c_str());
		setString(L, "description", sc.description.c_str());
		setString(L, "mapName", sc.mapName.c_str());
		setString(L, "mapPreview", sc.mapPreview.c_str());
		setInteger(L, "playerStartPosition", sc.playerStartPosition);
		setInteger(L, "playerTeam", sc.playerTeam);
		setNumber(L, "parTimeSeconds", sc.parTimeSeconds);
		setString(L, "parTimeFormatted", sc.parTimeFormatted.c_str());
		setInteger(L, "parTimeScoreBonus", sc.parTimeScoreBonus);
		setInteger(L, "difficultyScoreBonus", sc.difficultyScoreBonus);
		setNumber(L, "maxEfficiencyMultiplier", sc.maxEfficiencyMultiplier);
		setString(L, "unitUnlockObject", sc.unitUnlockObject.c_str());
		setString(L, "unitUnlockFaction", sc.unitUnlockFaction.c_str());
		setString(L, "unitUnlockTitle", sc.unitUnlockTitle.c_str());
		setString(L, "unitUnlockType", sc.unitUnlockType.c_str());
		setString(L, "unitUnlockDesc", sc.unitUnlockDesc.c_str());
		setString(L, "unitUnlockImage", sc.unitUnlockImage.c_str());
		setBool(L, "isStartingScenario", sc.isStartingScenario);
		setBool(L, "isCriticalPath", sc.isCriticalPath);
		setBool(L, "useRandomCrates", sc.useRandomCrates);
		pushStringList(L, "unlocksUiNames", sc.unlocksUiNames);

		lua_createtable(L, static_cast<int>(sc.enemies.size()), 0);
		for (size_t e = 0; e < sc.enemies.size(); ++e)
		{
			const RA3Profile::ScenarioEnemyInfo &ei = sc.enemies[e];
			lua_createtable(L, 0, 7);
			setString(L, "faction", ei.faction.c_str());
			setString(L, "personality", ei.personality.c_str());
			setString(L, "portrait", ei.portrait.c_str());
			setString(L, "difficulty", ei.difficulty.c_str());
			setInteger(L, "team", ei.team);
			setInteger(L, "startPosition", ei.startPosition);
			setInteger(L, "color", static_cast<lua_Integer>(ei.color));
			lua_rawseti(L, -2, static_cast<lua_Integer>(e + 1));
		}
		lua_setfield(L, -2, "enemies");

		lua_createtable(L, static_cast<int>(sc.mapStarts.size()), 0);
		for (size_t s = 0; s < sc.mapStarts.size(); ++s)
		{
			const RA3Profile::ScenarioMapStartPos &sp = sc.mapStarts[s];
			lua_createtable(L, 0, 3);
			setInteger(L, "index", sp.index);
			setNumber(L, "x", sp.x);
			setNumber(L, "y", sp.y);
			lua_rawseti(L, -2, static_cast<lua_Integer>(s + 1));
		}
		lua_setfield(L, -2, "mapStarts");

		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, "scenarios");

	lua_createtable(L, static_cast<int>(cat.units.size()), 0);
	for (size_t i = 0; i < cat.units.size(); ++i)
	{
		const RA3Profile::ScenarioUnlockUnit &u = cat.units[i];
		lua_createtable(L, 0, 13);
		setString(L, "faction", u.faction.c_str());
		setInteger(L, "index", u.index);
		setString(L, "objectName", u.objectName.c_str());
		setString(L, "titleKey", u.titleKey.c_str());
		setString(L, "title", u.title.c_str());
		setString(L, "typeKey", u.typeKey.c_str());
		setString(L, "typeDescription", u.typeDescription.c_str());
		setString(L, "descriptionKey", u.descriptionKey.c_str());
		setString(L, "description", u.description.c_str());
		setString(L, "image", u.image.c_str());
		setString(L, "unlockedByUiName", u.unlockedByUiName.c_str());
		setString(L, "unlockedByTitle", u.unlockedByTitle.c_str());
		setInteger(L, "unlockedByNumber", u.unlockedByNumber);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, "units");
	return 1;
}

int gScenarioState(lua_State *L)
{
	const bool test = lua_toboolean(L, 1) != 0;
	const RA3Profile::ScenarioProgress st = RA3Profile::scenarioState(test);
	lua_createtable(L, 0, 18);
	setString(L, "profile", st.profile.c_str());
	setString(L, "selectedUiName", st.selectedUiName.c_str());
	setString(L, "preferredFaction", st.preferredFaction.c_str());
	setInteger(L, "completedCount", st.completedCount);
	setInteger(L, "underParCount", st.underParCount);
	setInteger(L, "mainlineCompletedCount", st.mainlineCompletedCount);
	setInteger(L, "mainlineTotalCount", st.mainlineTotalCount);
	setInteger(L, "totalScenarios", st.totalScenarios);
	setInteger(L, "completionPercent", st.completionPercent);
	setInteger(L, "totalBestSeconds", st.totalBestSeconds);
	setString(L, "totalBestTimeFormatted", st.totalBestTimeFormatted.c_str());
	setInteger(L, "emergencyFund", st.emergencyFund);
	setBool(L, "introSeen", st.introSeen);
	setBool(L, "mainlineCompleteSeen", st.mainlineCompleteSeen);
	setBool(L, "allCompleteSeen", st.allCompleteSeen);

	lua_createtable(L, static_cast<int>(st.records.size()), 0);
	for (size_t i = 0; i < st.records.size(); ++i)
	{
		const RA3Profile::ScenarioRunRecord &r = st.records[i];
		lua_createtable(L, 0, 8);
		setString(L, "uiName", r.uiName.c_str());
		setBool(L, "unlocked", r.unlocked);
		setBool(L, "revealed", r.revealed);
		setBool(L, "completed", r.completed);
		setBool(L, "underPar", r.underPar);
		setInteger(L, "bestTimeSeconds", r.bestTimeSeconds);
		setString(L, "bestTimeFormatted", r.bestTimeFormatted.c_str());
		setString(L, "bestFaction", r.bestFaction.c_str());
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, "records");

	pushStringList(L, "unlockedUnits", st.unlockedUnits);
	pushScenarioPostGame(L, st.lastPostGame);
	lua_setfield(L, -2, "lastPostGame");
	return 1;
}

int gSelectScenario(lua_State *L)
{
	const char *uiName = luaL_optstring(L, 1, nullptr);
	const char *fac = luaL_optstring(L, 2, nullptr);
	const bool test = lua_toboolean(L, 3) != 0;
	lua_pushboolean(L, RA3Profile::selectScenario(uiName, fac, test) ? 1 : 0);
	return 1;
}

int gCompleteScenario(lua_State *L)
{
	const char *uiName = luaL_checkstring(L, 1);
	const int secs = static_cast<int>(luaL_optinteger(L, 2, 0));
	const char *fac = luaL_optstring(L, 3, nullptr);
	const bool test = lua_toboolean(L, 4) != 0;
	const RA3Profile::ScenarioPostGameResult res = RA3Profile::completeScenario(uiName, secs, fac, test);
	pushScenarioPostGame(L, res);
	return 1;
}

int gMarkScenarioMilestone(lua_State *L)
{
	const char *m = luaL_checkstring(L, 1);
	const bool test = lua_toboolean(L, 2) != 0;
	lua_pushboolean(L, RA3Profile::markScenarioMilestoneSeen(m, test) ? 1 : 0);
	return 1;
}

int gStartChallenge(lua_State *L)
{
	// game.startChallenge("Scenario_08", "Allies") -> true, or false and why
	AsciiString why;
	if (!RAUChallenge::start(luaL_checkstring(L, 1), luaL_optstring(L, 2, "Soviet"), why))
		return fail(L, why.str());
	lua_pushboolean(L, 1);
	return 1;
}

int gRestartChallenge(lua_State *L)
{
	AsciiString why;
	if (!RAUChallenge::restart(why))
		return fail(L, why.str());
	lua_pushboolean(L, 1);
	return 1;
}

int gClearChallengeReturn(lua_State *)
{
	RAUChallenge::clearReturn();
	return 0;
}

int gChallenge(lua_State *L)
{
	// the challenge being played ({ active = true, uiName, faction, elapsed (seconds), fundTaken, redAlertReady, redAlert,
	// efficiency }), or the one just left ({ active = false, was, won, uiName, faction })
	const bool on = RAUChallenge::active();
	const RAUChallenge::Last &last = RAUChallenge::last();
	lua_createtable(L, 0, 8);
	setBool(L, "active", on);
	setString(L, "uiName", on ? RA3Game::activeChallenge() : last.uiName.c_str());
	setString(L, "faction", on ? RAUChallenge::faction() : last.faction.c_str());
	if (!on)
	{
		setBool(L, "was", last.was);
		setBool(L, "won", last.won);
		return 1;
	}
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	const RA3Player *mine = RA3Player::of(me);
	setInteger(L, "elapsed", TheGameLogic->getFrame() / LOGICFRAMES_PER_SECOND);
	setBool(L, "fundTaken", RAUChallenge::fundTaken());
	setBool(L, "redAlertReady", RAUChallenge::redAlertReady(me) != FALSE);
	setBool(L, "redAlert", mine && mine->isRA3RedAlert());
	setNumber(L, "efficiency", mine ? mine->getRA3Efficiency() : 0.0f);
	return 1;
}

int gRedAlert(lua_State *L)
{
	// the red alert's button (0x854F10): the emergency fund's money, all the units' levels; the challenge then has no reward
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!RAUChallenge::redAlertReady(me) || (TheRecorder && TheRecorder->isPlaybackMode()))
		return fail(L, "not ready");
	const UnsignedInt money = RAUChallenge::takeFund();
	if (money == 0)
		return fail(L, "no money");
	RA3Commands::postRedAlert(money);
	lua_pushboolean(L, 1);
	return 1;
}

int gResetScenarioState(lua_State *L)
{
	const bool unlockAll = lua_toboolean(L, 1) != 0;
	const bool test = lua_toboolean(L, 2) != 0;
	lua_pushboolean(L, RA3Profile::resetScenarioState(unlockAll, test) ? 1 : 0);
	return 1;
}

int gIntelCatalog(lua_State *L)
{
	if (RA3Profile::tiberiumCampaignUiActive())
		RA3Profile::syncCc3IntelUnlocks(false);
	auto fetchIdb = [](const std::string &key) -> std::string
	{
		if (key.empty() || !TheGameText)
			return std::string();
		Bool exists = FALSE;
		const UnicodeString u = TheGameText->fetch(key.c_str(), &exists);
		if (!exists)
			return std::string();
		AsciiString a;
		a.translate(u);
		return a.str();
	};
	const std::vector<std::string> &cats = RA3CampaignData5::intelCategories();
	const std::vector<RA3CampaignData5::IntelDBEntrySpec> &entries = RA3CampaignData5::intelEntries();
	lua_createtable(L, 0, 2);

	lua_createtable(L, static_cast<int>(cats.size()), 0);
	for (size_t i = 0; i < cats.size(); ++i)
	{
		lua_createtable(L, 0, 3);
		setString(L, "id", cats[i].c_str());
		const std::string title = fetchIdb("IDB:" + cats[i]);
		setString(L, "title", title.empty() ? cats[i].c_str() : title.c_str());
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, "categories");

	lua_createtable(L, static_cast<int>(entries.size()), 0);
	for (size_t i = 0; i < entries.size(); ++i)
	{
		const RA3CampaignData5::IntelDBEntrySpec &e = entries[i];
		lua_createtable(L, 0, 9);
		setString(L, "categoryId", e.categoryId.c_str());
		setString(L, "entryId", e.entryId.c_str());
		setString(L, "textureId", e.textureId.c_str());
		const std::string fullBase = e.categoryId.empty() ? ("IDB:" + e.entryId) : ("IDB:" + e.categoryId + "_" + e.entryId);
		const std::string shortBase = "IDB:" + e.entryId;
		std::string title = fetchIdb(fullBase + "_title");
		if (title.empty()) title = fetchIdb(shortBase + "_title");
		if (title.empty()) title = fetchIdb(shortBase);
		std::string header = fetchIdb(fullBase + "_header");
		if (header.empty()) header = fetchIdb(shortBase + "_header");
		std::string body = fetchIdb(fullBase + "_body");
		if (body.empty()) body = fetchIdb(shortBase + "_body");
		std::string footer = fetchIdb(fullBase + "_footer");
		if (footer.empty()) footer = fetchIdb(shortBase + "_footer");
		setString(L, "title", title.empty() ? e.entryId.c_str() : title.c_str());
		setString(L, "header", header.c_str());
		setString(L, "body", body.c_str());
		setString(L, "footer", footer.c_str());
		setBool(L, "unlocked", RA3CampaignData5::isIntelEntryUnlocked(e.entryId.c_str()));
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, "entries");
	return 1;
}

int gUnlockIntel(lua_State *L)
{
	const char *entryId = luaL_checkstring(L, 1);
	if (RA3Profile::tiberiumCampaignUiActive())
	{
		lua_pushboolean(L, RA3Profile::persistCc3IntelUnlock(entryId, false) ? 1 : 0);
		return 1;
	}
	lua_pushboolean(L, RA3CampaignData5::unlockIntelEntry(entryId) ? 1 : 0);
	return 1;
}

const luaL_Reg LAN_FUNCTIONS[] = {
	{"open", lOpen},
	{"close", lClose},
	{"isOpen", lIsOpen},
	{"name", lName},
	{"setName", lSetName},
	{"players", lPlayers},
	{"games", lGames},
	{"host", lHost},
	{"join", lJoin},
	{"chat", lChat},
	{"setup", lSetup},
	{"leave", lLeave},
	{"setMap", lSetMap},
	{"setMoney", lSetMoney},
	{"setRandomCrates", lSetRandomCrates},
	{"setHandicap", lSetHandicap},
	{"setSlot", lSetSlot},
	{"setSlotOptions", lSetSlotOptions},
	{"setMine", lSetMine},
	{"setSeed", lSetSeed},
	{"accept", lAccept},
	{"start", lStart},
	{"events", lEvents},
	{nullptr, nullptr},
};

const luaL_Reg GAME_FUNCTIONS[] = {
	{"inGame", gInGame},
	{"frame", gFrame},
	{"localPlayer", gLocalPlayer},
	{"player", gPlayer},
	{"players", gPlayers},
	{"object", gObject},
	{"objects", gObjects},
	{"canEnter", gCanEnter},
	{"selection", gSelection},
	{"mousedOver", gMousedOver},
	{"cursor", gCursor},
	{"commands", gCommands},
	{"queue", gQueue},
	{"holdByType", gHoldByType},
	{"construction", gConstruction},
	{"protocols", gProtocols},
	{"hasUpgrade", gHasUpgrade},
	{"pick", gPick},
	{"template", gTemplate},
	{"overlayIcons", gOverlayIcons},		// (E182 12-07)
	{"toScreen", gToScreen},
	{"canPlace", gCanPlace},
	{"canUnpack", gCanUnpack},
	{"ground", gGround},
	{"ghost", gGhost},
	{"snap", gSnap},
	{"placementHints", gPlacementHints},
	{"dragRotate", gDragRotate},
	{"snapRotate", gSnapRotate},
	{"dragStarts", gDragStarts},
	{"barYardMain", gBarYardMain},	// (E262 12-14: the tester's report 1)
	{"hudFrameSkin", gHudFrameSkin},	// (E262 12-14: the tester's report 4)
	{"grid", gGrid},
	{"wallGhost", gWallGhost},	// (E229 12-11, UI-3: issue 49)
	{"aimCursor", gAimCursor},
	{"aimBeacon", gAimBeacon},
	{"beaconTakes", gBeaconTakes},
	{"allySignals", gAllySignals},
	{"allySignalMarks", gAllySignalMarks},
	/// game.radarEvents() -> what the radar tells of where the game is played: { index, type, x, y, created, fading }
	{"radarEvents", [](lua_State *L) -> int {
		lua_newtable(L);
		if (!TheRadar || !TheTerrainLogic || !TheGameLogic)
			return 1;
		Region3D map;
		TheTerrainLogic->getExtent(&map);
		Radar::ShownEvent e;
		lua_Integer n = 0;
		for (Int i = 0; i < Radar::SHOWN_EVENTS; ++i)
		{
			if (!TheRadar->getShownEvent(i, e) || e.where.x < map.lo.x || e.where.x > map.hi.x || e.where.y < map.lo.y || e.where.y > map.hi.y)
				continue;
			// (AE76D0, C849D4, E1: one without a sign of its own has the general one)
			const char *type = e.type == RADAR_EVENT_UNDER_ATTACK ? "Attack" : e.type == RADAR_EVENT_UPGRADE ? "Upgrade"
				: e.type == RADAR_EVENT_INFORMATION ? "Information" : e.type == RADAR_EVENT_BEACON_PULSE ? "Beacon" : "Generic";
			lua_createtable(L, 0, 6);
			setInteger(L, "index", i);
			setString(L, "type", type);
			setNumber(L, "x", e.where.x);
			setNumber(L, "y", e.where.y);
			setInteger(L, "created", e.created);
			setBool(L, "fading", TheGameLogic->getFrame() > e.fades);
			lua_rawseti(L, -2, ++n);
		}
		return 1;
	}},
	/// game.radarWaits() -> the map's border has changed and the radar still shows what it was; game.radarShut(): it is shut, it may change
	{"radarWaits", [](lua_State *L) -> int {
		lua_pushboolean(L, RA3Scripts::radarWaits());
		return 1;
	}},
	{"radarShut", [](lua_State *) -> int {
		RA3Scripts::remakeRadar();
		return 0;
	}},
	{"signalTakes", gSignalTakes},
	{"lookAt", gLookAt},
	{"camera", gCamera},
	{"radarToWorld", gRadarToWorld},
	{"worldToRadar", gWorldToRadar},
	{"ackNewIntelPopup", [](lua_State *L) -> int {
		RA3Tutorial::ackNewIntelPopup(static_cast<unsigned>(luaL_optinteger(L, 1, 0)));
		return 0;
	}},
	{"timers", gTimers},
	{"pause", gPause},
	{"result", gResult},
	{"paused", gPaused},
	{"mode", gMode},
	{"sageGame", gSageGame},
	{"launch", gLaunch},
	{"exitGame", gExitGame},
	{"network", gNetwork},
	{"networkQuit", gNetworkQuit},
	{"chat", gChat},
	{"messages", gMessages},
	{"maps", gMaps},
	{"factions", gFactions},
	{"colors", gColors},
	{"personalities", gPersonalities},
	{"skirmishRules", gSkirmishRules},
	{"startSkirmish", gStartSkirmish},
	{"skirmishSaved", gSkirmishSaved},	// (E243 12-13, V1 SKIRMISH_REMEMBER)
	{"saveSkirmish", gSaveSkirmish},
	{"loadInfo", gLoadInfo},
	{"uprisingMode", gUprisingMode},
	{"mainMenuPersonalities", gMainMenuPersonalities},
	{"engagingContent", gEngagingContent},
	{"postgame", gPostGame},
	{"postgameStatsOn", [](lua_State *L) -> int {
		const char *v = getenv("CSE_RA3_POSTGAME_STATS_OLD");
		const bool on = !RA3Game::postGame().recorded
			? (TheGlobalData && TheGlobalData->m_ra3Only && !Sage::tiberiumGame() && !(v && v[0] == '1'))
			: (ScoreKeeper::ra3PostGameStatsOn() != FALSE);
		lua_pushboolean(L, on ? 1 : 0);
		return 1;
	}},
	{"options", gOptions},
	{"setOption", gSetOption},
	{"saveOptions", gSaveOptions},
	{"cancelOptions", gCancelOptions},
	{"defaultOptions", gDefaultOptions},
	{"version", gVersion},
	{"music", gMusic},
	{"musicEvent", gMusicEvent},
	{"musicState", gMusicState},
	{"testDefeatEnemies", gTestDefeatEnemies},
	{"testThreat", gTestThreat},
	{"testDestroy", gTestDestroy},
	{"canMake", gCanMake},
	{"replays", gReplays},
	{"playReplay", gPlayReplay},
	{"savedGames", gSavedGames},
	{"loadSavedGame", gLoadSavedGame},
	{"deleteSavedGame", gDeleteSavedGame},
	{"saveReplay", gSaveReplay},
	{"deleteReplay", gDeleteReplay},
	{"replay", gReplay},
	{"fastForward", gFastForward},
	{"resources", gResources},
	{"snapshot", gSnapshot},
	{"debugMode", gDebugMode},
	{"debugOptions", gDebugOptions},
	{"debugPause", gDebugPause},
	{"debugStep", gDebugStep},
	{"debugText", gDebugText},
	/// game.ownSwitch(name) -> whether what the switch turns off is on, and the game Red Alert 3 or Uprising (ruleSwitch: whichever game)
	{"ownSwitch", [](lua_State *L) -> int {
		lua_pushboolean(L, RA3ObjectExtension::isNew(getenv(luaL_checkstring(L, 1))));
		return 1;
	}},
	{"ruleSwitch", [](lua_State *L) -> int {
		const char *envName = luaL_checkstring(L, 1);
		const char *v = envName ? getenv(envName) : nullptr;
		const bool on = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v && v[0] == '1');
		lua_pushboolean(L, on ? 1 : 0);
		return 1;
	}},
	{"floatingTexts", [](lua_State *L) -> int {
		lua_newtable(L);
		if (!TheInGameUI)
			return 1;
		int idx = 0;
		for (const FloatingTextData *ftd : TheInGameUI->getFloatingTextList())
		{
			if (!ftd)
				continue;
			lua_createtable(L, 0, 5);
			AsciiString utf8;
			utf8.translate(ftd->m_text);
			setString(L, "text", utf8.str());
			setNumber(L, "x", ftd->m_pos3D.x);
			setNumber(L, "y", ftd->m_pos3D.y);
			setNumber(L, "z", ftd->m_pos3D.z);
			setInteger(L, "timeout", (int)ftd->m_frameTimeOut);
			lua_rawseti(L, -2, ++idx);
		}
		return 1;
	}},
	{"rangeCircles", [](lua_State *L) -> int {
		std::vector<RA3PlacementGrid::RangeCircle> circles;
		RA3PlacementGrid::rangeCircles(circles);
		lua_createtable(L, static_cast<int>(circles.size()), 0);
		for (size_t i = 0; i < circles.size(); ++i)
		{
			lua_createtable(L, 0, 4);
			setNumber(L, "x", circles[i].x);
			setNumber(L, "y", circles[i].y);
			setNumber(L, "r", circles[i].r);
			setInteger(L, "mode", circles[i].mode);
			lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
		}
		return 1;
	}},
	{"rangeBoxes", [](lua_State *L) -> int {
		std::vector<RA3PlacementGrid::RangeBox> boxes;
		float gridTx = 0.0f;
		RA3PlacementGrid::rangeBoxes(boxes, gridTx);
		lua_createtable(L, static_cast<int>(boxes.size()), 0);
		for (size_t i = 0; i < boxes.size(); ++i)
		{
			lua_createtable(L, 0, 4);
			setInteger(L, "ilo", boxes[i].ilo);
			setInteger(L, "ihi", boxes[i].ihi);
			setInteger(L, "jlo", boxes[i].jlo);
			setInteger(L, "jhi", boxes[i].jhi);
			lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
		}
		return 1;
	}},
	{"activeTechLines", [](lua_State *L) -> int {
		std::vector<RA3TechUpgradeReceiver::TechConnectionLine> lines;
		RA3TechUpgradeReceiver::collectActiveConnectionLines(lines);
		lua_createtable(L, static_cast<int>(lines.size()), 0);
		for (size_t i = 0; i < lines.size(); ++i)
		{
			lua_createtable(L, 0, 4);
			setInteger(L, "source", static_cast<lua_Integer>(lines[i].sourceID));
			setInteger(L, "receiver", static_cast<lua_Integer>(lines[i].receiverID));
			setString(L, "sourceBone", lines[i].sourceBone.str());
			setString(L, "receiverBone", lines[i].receiverBone.str());
			lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
		}
		return 1;
	}},
	{"particleStats", [](lua_State *L) -> int {
		RA3ParticleDebugStats st;
		SageFXListStore::getParticleDebugStats(st, lua_toboolean(L, 1) != 0);
		lua_createtable(L, 0, 5);
		setInteger(L, "fxListsPlayed", static_cast<lua_Integer>(st.fxListsPlayed));
		setInteger(L, "systemsCreated", static_cast<lua_Integer>(st.systemsCreated));
		setInteger(L, "particlesEmitted", static_cast<lua_Integer>(st.particlesEmitted));
		setInteger(L, "liveSystems", static_cast<lua_Integer>(st.liveSystems));
		setInteger(L, "liveParticles", static_cast<lua_Integer>(st.liveParticles));
		return 1;
	}},
	{"pathfindCellOf", [](lua_State *L) -> int {
		const Object *o = objectArg(L, 1);
		const AIUpdateInterface *ai = o ? o->getAI() : nullptr;
		if (!ai)
		{
			lua_pushnil(L);
			return 1;
		}
		ICoord2D c, to;
		RA3PathGrid::cellsOfTen(o, c, to);
		lua_pushinteger(L, c.x);
		lua_pushinteger(L, c.y);
		lua_pushboolean(L, ai->isDoingGroundMovement() != FALSE);
		return 3;
	}},
	{"aimPointer", [](lua_State *L) -> int {
		const Object *hovered = lua_isnoneornil(L, 1) ? nullptr : objectArg(L, 1);
		Coord3D wp;
		const Coord3D *wpPtr = nullptr;
		if (lua_isnumber(L, 2) && lua_isnumber(L, 3))
		{
			wp.x = static_cast<Real>(lua_tonumber(L, 2));
			wp.y = static_cast<Real>(lua_tonumber(L, 3));
			wp.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(wp.x, wp.y) : 0.0f;
			Real waterZ = 0.0f;
			if (TheTerrainLogic && TheTerrainLogic->isUnderwater(wp.x, wp.y, &waterZ) && waterZ > wp.z)
				wp.z = waterZ;
			wpPtr = &wp;
		}
		const int p = RA3AimCursor::pointer(hovered, wpPtr);
		if (p >= 0 && p < Mouse::getCursorCount())
			lua_pushstring(L, Mouse::getCursorName(static_cast<Mouse::MouseCursor>(p)));
		else
			lua_pushnil(L);
		return 1;
	}},
	{"aimHighlightedTargets", [](lua_State *L) -> int {
		const Object *hovered = lua_isnoneornil(L, 1) ? nullptr : objectArg(L, 1);
		Coord3D wp;
		const Coord3D *wpPtr = nullptr;
		if (lua_isnumber(L, 2) && lua_isnumber(L, 3))
		{
			wp.x = static_cast<Real>(lua_tonumber(L, 2));
			wp.y = static_cast<Real>(lua_tonumber(L, 3));
			wp.z = surface(wp.x, wp.y);
			wpPtr = &wp;
		}
		lua_newtable(L);
		if (!TheGameLogic)
			return 1;
		lua_Integer idx = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			const unsigned mark = wpPtr || hovered
				? RA3AimCursor::evaluateHighlightFor(o, hovered, wpPtr)
				: RA3AimCursor::highlightOutlineFor(o);
			if (mark != 0)
			{
				lua_createtable(L, 0, 2);
				setInteger(L, "id", static_cast<lua_Integer>(o->getID()));
				setString(L, "outline", mark == 0xC0u ? "attack" : "hover");
				lua_rawseti(L, -2, ++idx);
			}
		}
		return 1;
	}},
	{"mouseOverHud", [](lua_State *L) -> int {
		lua_pushboolean(L, RA3UI::mouseOverInterface() ? 1 : 0);
		return 1;
	}},
	{"messageFontPointSize", [](lua_State *L) -> int {
		const Int h = static_cast<Int>(luaL_optinteger(L, 1, 0));
		lua_pushinteger(L, RA3TacticalUIData::scaledMessageFontPointSize(h));
		return 1;
	}},
	{"ghostRallyAngle", [](lua_State *L) -> int {
		Drawable *rd = ghostRally();
		if (!rd)
		{
			lua_pushnil(L);
			return 1;
		}
		lua_pushnumber(L, rd->getOrientation() * DEGREES);
		return 1;
	}},
	{"powerLocationValid", [](lua_State *L) -> int {
		const Object *source = objectArg(L, 1);
		const char *power = lua_isstring(L, 2) ? lua_tostring(L, 2) : nullptr;
		const RA3SpecialPowerTemplate *sp = nullptr;
		if (power && TheRA3SpecialPowerStore)
		{
			Sage::ScopedGame sg(gameForPlayerOrName(localPlayer(), power));
			sp = TheRA3SpecialPowerStore->findSpecialPowerTemplate(power);
			if (!sp)
				sp = TheRA3SpecialPowerStore->findSpecialPowerTemplate((Sage::definitionPrefix() + power).c_str());
		}
		if (!source || !sp || !lua_isnumber(L, 3) || !lua_isnumber(L, 4) || !RA3SpecialAbilityUpdate::spMinRangeCursorOn())
		{
			lua_pushboolean(L, 1);
			return 1;
		}
		Coord3D wp;
		wp.x = static_cast<Real>(lua_tonumber(L, 3));
		wp.y = static_cast<Real>(lua_tonumber(L, 4));
		wp.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(wp.x, wp.y) : 0.0f;
		Real waterZ = 0.0f;
		if (TheTerrainLogic && TheTerrainLogic->isUnderwater(wp.x, wp.y, &waterZ) && waterZ > wp.z)
			wp.z = waterZ;
		lua_pushboolean(L, RA3SpecialAbilityUpdate::isValidTargetLocation(source, sp, wp) != FALSE);
		return 1;
	}},
	{"tacticalMessagePos", [](lua_State *L) -> int {
		Int mx = 0, my = 0;
		Bool hidden = FALSE;
		if (!RA3UI::tacticalMessagePosition(mx, my, hidden))
		{
			lua_pushnil(L);
			return 1;
		}
		lua_pushinteger(L, mx);
		lua_pushinteger(L, my);
		lua_pushboolean(L, hidden != FALSE);
		return 3;
	}},
	{"debugDrawn", gDebugDrawn},
	{"debugWindowShot", gDebugWindowShot},
	{"powerButton", gPowerButton},
	{"powerTakes", gPowerTakes},
	{"powerMarkers", gPowerMarkers},
	{"playerPowers", gPlayerPowers},
	{"protocolButton", gProtocolButton},
	{"protocolStore", gProtocolStore},
	{"abilities", gAbilities},
	{"build", cBuild},
	{"cancelBuild", cCancelBuild},
	{"place", cPlace},
	{"placeWall", cPlaceWall},
	{"signal", cSignal},
	{"signalText", cSignalText},
	{"dropSignals", cDropSignals},
	{"hold", cHold},
	{"tabPlace", cTabPlace},
	{"produce", cProduce},
	{"cancelProduce", cCancelProduce},
	{"research", cResearch},
	{"cancelResearch", cCancelResearch},
	{"sell", cSell},
	{"repair", cRepair},
	{"stance", cStance},
	{"power", cPower},
	{"cancelPower", cCancelPower},
	{"rally", cRally},
	{"buyProtocol", cBuyProtocol},
	{"select", cSelect},
	{"move", cMove},
	{"attackMove", cAttackMove},
	{"attack", cAttack},
	{"stop", cStop},
	{"forceAttack", cForceAttack},
	{"forceAttackGround", cForceAttackGround},
	{"forceMove", cForceMove},
	{"addWaypoint", cAddWaypoint},
	{"reverseMove", cReverseMove},
	{"commandMode", gCommandMode},
	{"hotKey", gHotKey},
	{"hotKeys", gHotKeys},
	{"hotKeyState", gHotKeyState},
	{"hotKeySlots", gHotKeySlots},
	{"hotKeyEdit", gHotKeyEdit},
	{"setHotKey", gSetHotKey},
	{"hotKeyDisplay", [](lua_State *L) -> int {
		if (!RA3TacticalUIData::tacticalUIDataOn())
		{
			lua_pushnil(L);
			return 1;
		}
		const char *slot = luaL_optstring(L, 1, "");
		std::string out;
		if (!RA3TacticalUIData::formatHotKeySlotUtf8(slot, out))
		{
			lua_pushnil(L);
			return 1;
		}
		lua_pushlstring(L, out.data(), out.size());
		return 1;
	}},
	{"tacticalCursor", [](lua_State *L) -> int {
		const char *mode = luaL_optstring(L, 1, "");
		const char *faction = luaL_optstring(L, 2, "Allies");
		const bool valid = lua_toboolean(L, 3) != 0;
		std::string name;
		if (_stricmp(mode, "sell") == 0)
			name = RA3TacticalUIData::sellEngineCursorName(faction, valid);
		else if (_stricmp(mode, "repair") == 0)
			name = RA3TacticalUIData::repairEngineCursorName(valid);
		if (name.empty())
			lua_pushnil(L);
		else
			lua_pushlstring(L, name.data(), name.size());
		return 1;
	}},
	{"tacticalUI", [](lua_State *L) -> int {
		if (!RA3TacticalUIData::tacticalUIDataOn())
		{
			lua_pushnil(L);
			return 1;
		}
		const RA3TacticalUIData::SummaryStats st = RA3TacticalUIData::summaryStats();
		lua_createtable(L, 0, 12);
		setInteger(L, "wiredTypesLoaded", static_cast<int>(st.wiredTypesLoaded));
		setInteger(L, "quickChatCount", static_cast<int>(st.quickChatMessageCount));
		setInteger(L, "mappableKeyCount", static_cast<int>(st.mappableKeyCount));
		setInteger(L, "fontDefaultCount", static_cast<int>(st.fontDefaultCount));
		setInteger(L, "fontTranslationCount", static_cast<int>(st.fontTranslationCount));
		setInteger(L, "hudHotKeyGateCount", static_cast<int>(st.hudHotKeyGateCount));
		setInteger(L, "tacticalCommandCount", static_cast<int>(st.tacticalCommandTypeCount));
		setString(L, "techPointSound", RA3TacticalUIData::techPointAwardedSound().c_str());
		setString(L, "redAlertReadySound", RA3TacticalUIData::redAlertReadySound().c_str());
		setString(L, "redAlertSound", RA3TacticalUIData::redAlertSound().c_str());
		setString(L, "fontDirectory", RA3TacticalUIData::fontDirectory().c_str());
		setString(L, "telestratorCursor", RA3TacticalUIData::telestratorDrawCursor().c_str());
		setInteger(L, "dragBoxColor", static_cast<int>(RA3TacticalUIData::dragSelection().boxColorARGB));
		return 1;
	}},
	{"quickChat", [](lua_State *L) -> int {
		if (!RA3TacticalUIData::tacticalUIDataOn())
		{
			lua_pushnil(L);
			return 1;
		}
		if (lua_isstring(L, 1))
		{
			const RA3TacticalUIData::QuickChatMessageEntry *e = RA3TacticalUIData::findQuickChatMessage(lua_tostring(L, 1));
			if (!e)
			{
				lua_pushnil(L);
				return 1;
			}
			lua_createtable(L, 0, 3);
			setString(L, "id", e->id.c_str());
			setString(L, "messageText", e->messageText.c_str());
			setString(L, "sound", e->sound.c_str());
			return 1;
		}
		const RA3TacticalUIData::QuickChatDisplayData &qd = RA3TacticalUIData::quickChatDisplay();
		lua_createtable(L, 0, 4);
		setString(L, "closeKey", qd.closeKey.c_str());
		setNumber(L, "delayDuration", qd.delayDurationSec);
		setString(L, "closeTitle", qd.closeTitle.c_str());
		setInteger(L, "rootMenuCount", static_cast<int>(qd.items.size()));
		return 1;
	}},
	{"intelDB", [](lua_State *L) -> int {
		if (!RA3CampaignData5::campaignData5On())
		{
			lua_pushnil(L);
			return 1;
		}
		if (lua_isstring(L, 1))
		{
			const char *entryId = lua_tostring(L, 1);
			if (lua_isboolean(L, 2) && lua_toboolean(L, 2))
			{
				if (RA3Profile::tiberiumCampaignUiActive())
					RA3Profile::persistCc3IntelUnlock(entryId, false);
				else
					RA3CampaignData5::unlockIntelEntry(entryId);
			}
			const RA3CampaignData5::IntelDBEntrySpec *e = RA3CampaignData5::findIntelEntry(entryId);
			if (!e)
			{
				lua_pushnil(L);
				return 1;
			}
			lua_createtable(L, 0, 4);
			setString(L, "categoryId", e->categoryId.c_str());
			setString(L, "entryId", e->entryId.c_str());
			setString(L, "textureId", e->textureId.c_str());
			setBool(L, "unlocked", RA3CampaignData5::isIntelEntryUnlocked(entryId));
			return 1;
		}
		const RA3CampaignData5::SummaryStats st = RA3CampaignData5::summaryStats();
		lua_createtable(L, 0, 4);
		setInteger(L, "entryCount", st.intelEntries);
		setInteger(L, "categoryCount", st.intelCategories);
		setInteger(L, "unlockedCount", st.unlockedIntelEntries);
		return 1;
	}},
	{"hotSpotSettings", [](lua_State *L) -> int {
		if (!RA3CampaignData5::campaignData5On())
		{
			lua_pushnil(L);
			return 1;
		}
		const RA3CampaignData5::HotSpotSettingsSpec &hs = RA3CampaignData5::hotSpotSettings();
		lua_createtable(L, 0, 3);
		setBool(L, "loaded", hs.loaded);
		setString(L, "waypointMarker", hs.waypointMarker.c_str());
		setInteger(L, "componentCount", static_cast<int>(hs.components.size()));
		return 1;
	}},
	{"rallyMarkers", gRallyMarkers},
	{"planning", gPlanning},
	{"plan", gPlan},
	{"playMovie", gPlayMovie},
	{"endScreenWaits", gEndScreenWaits},
	{"stopMovie", gStopMovie},
	{"movie", gMovie},
	{"movieSubtitles", gMovieSubtitles},
	{"showSubtitles", gShowSubtitles},
	{"enter", cEnter},
	{"evacuate", cEvacuate},
	{"exitContainer", cExitContainer},
	{"tutorials", gTutorials},
	{"setTutorialCompleted", gSetTutorialCompleted},
	{"startTutorial", gStartTutorial},
	{"restartTutorial", gRestartTutorial},
	{"tutorial", gTutorial},
	{"uiInputCamLetterbox", [](lua_State *L) -> int {
		const char *v = CSE_LOGIC_ENV("CSE_RA3_UI_INPUT_CAM_LETTERBOX_OLD");
		const bool on = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!(v != nullptr && v[0] == '1');
		lua_pushboolean(L, on ? 1 : 0);
		return 1;
	}},
	{"uiSelCursorOverlay", [](lua_State *L) -> int {
		const char *v = CSE_LOGIC_ENV("CSE_RA3_UI_SEL_CURSOR_OVERLAY_OLD");
		const bool on = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!(v != nullptr && v[0] == '1');
		lua_pushboolean(L, on ? 1 : 0);
		return 1;
	}},
	{"tacticalCmdModes", [](lua_State *L) -> int {
		const char *v = CSE_LOGIC_ENV("CSE_RA3_TACTICAL_CMD_MODES_OLD");
		const bool on = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
			!(v != nullptr && v[0] == '1');
		lua_pushboolean(L, on ? 1 : 0);
		return 1;
	}},
	{"useAlternateMouse", [](lua_State *L) -> int {
		lua_pushboolean(L, (!TheGlobalData || TheGlobalData->m_useAlternateMouse != FALSE) ? 1 : 0);
		return 1;
	}},
	{"ghostRallyRefinementGrid", [](lua_State *L) -> int {
		lua_pushboolean(L, ghostRallyRefinementGridOn() ? 1 : 0);
		return 1;
	}},
	{"containPips", [](lua_State *L) -> int {
		const ObjectID id = static_cast<ObjectID>(luaL_checkinteger(L, 1));
		const Object *o = TheGameLogic ? TheGameLogic->findObjectByID(id) : nullptr;
		bool isGarrison = false;
		std::vector<RA3UIData::ContainPipSlot> slots;
		const bool shown = o && RA3UIData::containPipsOf(o, isGarrison, slots);
		lua_pushboolean(L, shown ? 1 : 0);
		lua_pushinteger(L, static_cast<lua_Integer>(slots.size()));
		lua_pushboolean(L, isGarrison ? 1 : 0);
		return 3;
	}},
	{"activeLaser", [](lua_State *L) -> int {
		const ObjectID id = static_cast<ObjectID>(luaL_checkinteger(L, 1));
		const Int laserId = static_cast<Int>(luaL_optinteger(L, 2, -1));
		const Object *o = TheGameLogic ? TheGameLogic->findObjectByID(id) : nullptr;
		Drawable *draw = o ? o->getDrawable() : nullptr;
		Coord3D tgt = {0.0f, 0.0f, 0.0f};
		if (draw)
		{
			for (DrawModule **dm = draw->getDrawModules(); dm && *dm; ++dm)
			{
				if (const LaserBeamDrawInterface *li = (*dm)->getLaserBeamDrawInterface())
				{
					if (li->getActiveLaserTarget(laserId, tgt))
					{
						lua_pushboolean(L, 1);
						lua_pushnumber(L, tgt.x);
						lua_pushnumber(L, tgt.y);
						lua_pushnumber(L, tgt.z);
						return 4;
					}
				}
			}
		}
		lua_pushboolean(L, 0);
		return 1;
	}},
	{"drawConditions", [](lua_State *L) -> int {
		const ObjectID id = static_cast<ObjectID>(luaL_checkinteger(L, 1));
		const Object *o = TheGameLogic ? TheGameLogic->findObjectByID(id) : nullptr;
		const Drawable *draw = o ? o->getDrawable() : nullptr;
		if (!draw)
			return 0;
		const ModelConditionFlags dc = RA3DrawableExtension::getDrawConditions(draw);
		const int n = lua_gettop(L);
		for (int i = 2; i <= n; ++i)
		{
			const char *name = luaL_checkstring(L, i);
			const Int bit = ModelConditionFlags::getSingleBitFromName(name);
			lua_pushboolean(L, (bit >= 0 && dc.test(bit)) ? 1 : 0);
		}
		return n >= 2 ? (n - 1) : 0;
	}},
	{"canAttackObject", [](lua_State *L) -> int {
		const ObjectID srcId = static_cast<ObjectID>(luaL_checkinteger(L, 1));
		const ObjectID dstId = static_cast<ObjectID>(luaL_checkinteger(L, 2));
		const bool forced = lua_toboolean(L, 3) != 0;
		const Object *src = TheGameLogic ? TheGameLogic->findObjectByID(srcId) : nullptr;
		const Object *dst = TheGameLogic ? TheGameLogic->findObjectByID(dstId) : nullptr;
		const CanAttackResult res = (src && dst)
			? src->getAbleToAttackSpecificObject(forced ? ATTACK_NEW_TARGET_FORCED : ATTACK_NEW_TARGET, dst, CMD_FROM_PLAYER)
			: ATTACKRESULT_NOT_POSSIBLE;
		lua_pushboolean(L, res != ATTACKRESULT_NOT_POSSIBLE ? 1 : 0);
		return 1;
	}},
	{"dragTolerance", [](lua_State *L) -> int {
		lua_pushinteger(L, (TheMouse && TheMouse->m_dragTolerance > 0) ? static_cast<lua_Integer>(TheMouse->m_dragTolerance) : 25);
		return 1;
	}},
	{"ww3dAssetMgrState", [](lua_State *L) -> int {
		const char *splitOld = CSE_LOGIC_ENV("CSE_RA3_WW3D_ASSETMGR_SPLIT_OLD");
		const bool splitActive = TheGlobalData && TheGlobalData->m_ra3Only && !(splitOld != nullptr && splitOld[0] == '1');
		const bool sageUI = TheInGameUI && TheInGameUI->isModernDeviceInGameUI();
		const bool assetMgrNull = TheDisplay && !TheDisplay->hasLegacyWW3DAssetManager();
		lua_createtable(L, 0, 3);
		setBool(L, "splitActive", splitActive);
		setBool(L, "sageInGameUI", sageUI);
		setBool(L, "ww3dAssetMgrNull", assetMgrNull);
		return 1;
	}},
	{"orderFeedbackState", [](lua_State *L) -> int {
		const RA3OrderFeedback::DestinationMarkerState &mk = RA3OrderFeedback::destinationMarker();
		lua_createtable(L, 0, 12);
		setBool(L, "enabled", RA3OrderFeedback::orderFeedbackOn() != FALSE);
		setBool(L, "markerActive", mk.active != FALSE);
		setInteger(L, "markerType", mk.type);
		setInteger(L, "markerSpawnCount", static_cast<lua_Integer>(mk.spawnCount));
		setNumber(L, "markerAgeSec", RA3OrderFeedback::destinationMarkerAgeSeconds());
		lua_createtable(L, 0, 3);
		setNumber(L, "x", mk.pos.x);
		setNumber(L, "y", mk.pos.y);
		setNumber(L, "z", mk.pos.z);
		lua_setfield(L, -2, "markerPos");
		setInteger(L, "activeLineCount", static_cast<lua_Integer>(RA3OrderFeedback::activeLines().size()));
		setInteger(L, "fadingLineCount", static_cast<lua_Integer>(RA3OrderFeedback::fadingLines().size() + RA3OrderFeedback::pendingNewLines().size()));
		Real maxAlpha = !RA3OrderFeedback::pendingNewLines().empty() ? 1.0f : 0.0f;
		for (const RA3OrderFeedback::OrderLineSegment &seg : RA3OrderFeedback::fadingLines())
		{
			if (seg.alpha > maxAlpha)
				maxAlpha = seg.alpha;
		}
		setNumber(L, "fadingMaxAlpha", maxAlpha);
		setInteger(L, "activeDecalCount", static_cast<lua_Integer>(RA3OrderFeedback::activeNodeDecals().size()));
		setInteger(L, "fadingDecalCount", static_cast<lua_Integer>(RA3OrderFeedback::fadingNodeDecals().size()));
		setInteger(L, "totalLinesSpawned", static_cast<lua_Integer>(RA3OrderFeedback::totalLinesSpawned()));
		setInteger(L, "lastLineType", RA3OrderFeedback::lastLineType());
		return 1;
	}},
	{"clearTutorialReturn", gClearTutorialReturn},
	{"ackTutorialPopup", gAckTutorialPopup},
	{"setTutorialProposition", gSetTutorialProposition},
	{"triggerTutorialEvent", gTriggerTutorialEvent},
	{"activateHotSpot", gActivateHotSpot},
	{"setCoopAIOrder", gSetCoopAIOrder},
	{"tutorialConfigure", gTutorialConfigure},
	{"profiles", gProfiles},
	{"currentProfile", gCurrentProfile},
	{"addProfile", gAddProfile},
	{"setCurrentProfile", gSetCurrentProfile},
	{"deleteProfile", gDeleteProfile},
	{"careerStats", gCareerStats},
	{"recordCareerMatch", gRecordCareerMatch},
	{"movieArchive", gMovieArchive},
	{"startCredits", gStartCredits},
	{"stopCredits", gStopCredits},
	{"scrollCredits", gScrollCredits},
	{"credits", gCredits},
	{"campaigns", gCampaigns},
	{"campaignState", gCampaignState},
	{"setCampaignState", gSetCampaignState},
	{"campaignSaves", gCampaignSaves},
	{"saveCampaignSlot", gSaveCampaignSlot},
	{"deleteCampaignSave", gDeleteCampaignSave},
	{"startCampaignMission", gStartCampaignMission},
	{"restartCampaignMission", gRestartCampaignMission},
	{"campaignMission", gCampaignMission},
	{"clearCampaignReturn", gClearCampaignReturn},
	{"scenarioCatalog", gScenarioCatalog},
	{"scenarioState", gScenarioState},
	{"selectScenario", gSelectScenario},
	{"completeScenario", gCompleteScenario},
	{"startChallenge", gStartChallenge},
	{"restartChallenge", gRestartChallenge},
	{"challenge", gChallenge},
	{"clearChallengeReturn", gClearChallengeReturn},
	{"redAlert", gRedAlert},
	{"markScenarioMilestone", gMarkScenarioMilestone},
	{"resetScenarioState", gResetScenarioState},
	{"intelCatalog", gIntelCatalog},
	{"unlockIntel", gUnlockIntel},
	{nullptr, nullptr},
};

} // namespace

/// CustomSageEngine (E262 12-14: the tester's report 8; RA3GameAPI.h) what is being placed is drawn: the ghost, or a wall line's pieces.
/// CSE_RA3_PLACE_HIDE_POINTER_OLD=1: never (the mouse cursor drawn while placing, as before)
namespace RA3AimCursor
{
void setBeacon(int type, float radius)
{
	const RA3TacticalUIData::BeaconTypeCursorSpec *spec = type >= 0 ? RA3TacticalUIData::placeAIBeacon(type) : nullptr;
	s_beacon = spec ? type : -1;
	s_beaconRadius = radius;
	s_beaconShown = false;
	s_beaconFilter = RA3AI::ObjectFilter();
	if (!spec)
		return;
	if (spec->attachable.valid())
		s_beaconFilter.compile(spec->attachable);
	s_beaconOn = engineCursor(spec->attachedCursor);
	s_beaconAt = engineCursor(spec->unattachedCursor);
	s_invalid = engineCursor("Invalid");
}
bool placing()
{
	static const bool old = getenv("CSE_RA3_PLACE_HIDE_POINTER_OLD") && getenv("CSE_RA3_PLACE_HIDE_POINTER_OLD")[0] == '1';
	return !old && (ghost() != nullptr || !gWallIds.empty());
}
}

// --- (rules 4, base package 1 / M-43) the placement assistance (RA3GameAPI.h) ---------------------------------------------
namespace RA3PlacementAssist
{
namespace
{
std::vector<Hint> s_hints;                  ///< the table game.placementHints made (while placing)
const ThingTemplate *s_hintsOf = nullptr;   ///< for that building
const Player *s_hintsFor = nullptr;         ///< and that player
UnsignedInt s_hintsFrame = 0;               ///< made at that logic frame (a frame before it now: another game, made again)
std::vector<DrawableID> s_shownIds;
std::vector<Drawable *> s_shown;

bool switchSet(const char *v)
{
	return v && v[0] == '1';
}

/// an importer's filter line (Importer::objectFilter: its rule, +KIND / -KIND by Red Alert 3's names, relationships,
/// +THING: / -THING:, +STATUS: / -STATUS:)
struct Filter
{
	bool set = false;
	int rule = 3;                                  ///< 0 UNPARSED, 1 ALL, 2 ANY, 3 NONE (the default)
	std::vector<std::string> include, exclude, things, notThings;
	unsigned relations = 0;                        ///< 1 allies, 2 enemies, 4 neutral, 8 the same player
};

Filter parseFilter(const AsciiString &line)
{
	Filter f;
	const std::string s = line.str();
	size_t at = 0;
	while (at < s.size())
	{
		const size_t end = s.find(' ', at);
		const std::string w = s.substr(at, end == std::string::npos ? std::string::npos : end - at);
		at = end == std::string::npos ? s.size() : end + 1;
		if (w.empty())
			continue;
		f.set = true;
		if (w == "UNPARSED")
			f.rule = 0;
		else if (w == "ALL")
			f.rule = 1;
		else if (w == "ANY")
			f.rule = 2;
		else if (w == "NONE")
			f.rule = 3;
		else if (w == "ALLIES")
			f.relations |= 1;
		else if (w == "ENEMIES")
			f.relations |= 2;
		else if (w == "NEUTRAL")
			f.relations |= 4;
		else if (w == "SAME_PLAYER")
			f.relations |= 8;
		else if (w.size() > 1 && (w[0] == '+' || w[0] == '-'))
		{
			const bool plus = w[0] == '+';
			const std::string name = w.substr(1);
			if (name.compare(0, 6, "THING:") == 0)
				(plus ? f.things : f.notThings).push_back(name.substr(6));
			else if (name.compare(0, 7, "STATUS:") != 0)
				(plus ? f.include : f.exclude).push_back(name);
		}
	}
	return f;
}

/// (AA31C0, 6E0740, 71BC40) CSE_RA3_HINT_STEPS_OLD=1: the hints by the filters below, not by the original's (RA3ObjectFilter)
bool hintStepsOn()
{
	return !switchSet(getenv("CSE_RA3_HINT_STEPS_OLD")) && !Sage::tiberiumGame();
}

const RA3ObjectFilter &hintFilter(const AsciiString &line)
{
	static std::map<std::string, RA3ObjectFilter> s_read;
	const auto it = s_read.find(line.str());
	if (it != s_read.end())
		return it->second;
	RA3ObjectFilter &made = s_read[line.str()];
	made.parseString(line.str());
	return made;
}

/// as before CSE_RA3_HINT_STEPS_OLD: the named things take it, the excluded kinds refuse it, then the rule on the included kinds
bool templatePasses(const Filter &f, const ThingTemplate *t)
{
	if (!f.set)
		return true;
	if (!t)
		return false;
	const char *name = t->getName().str();
	for (const std::string &n : f.things)
		if (_stricmp(n.c_str(), name) == 0)
			return true;
	for (const std::string &n : f.notThings)
		if (_stricmp(n.c_str(), name) == 0)
			return false;
	for (const std::string &k : f.exclude)
		if (gameKindOf(t, k.c_str()))
			return false;
	switch (f.rule)
	{
		case 1:
			return true;
		case 0:
			return false;
		case 3:
			for (const std::string &k : f.include)
				if (!gameKindOf(t, k.c_str()))
					return false;
			return !f.include.empty();
		default:
			for (const std::string &k : f.include)
				if (gameKindOf(t, k.c_str()))
					return true;
			return false;
	}
}

/// an object: its relationship to the player (the player's own: allies and the same player), then as its template
bool objectPasses(const Filter &f, const Object *o, const Player *player)
{
	if (!f.set)
		return true;
	if (f.relations && player)
	{
		const bool same = o->getControllingPlayer() == player;
		const Relationship r = same ? ALLIES : player->getRelationship(o->getTeam());
		const unsigned bits = (r == ALLIES ? 1u : r == ENEMIES ? 2u : 4u) | (same ? 8u : 0u);
		if (!(f.relations & bits))
			return false;
	}
	return templatePasses(f, o->getTemplate());
}

/// 71BC40 -> 9977E0 (E1): an object its PlacementRestriction's filter takes for that player, its centre within FilterRadius of the place
/// (2D), dead or not
bool restrictedSet(bool set, Real radius, const AsciiString &filterLine, const Player *player, const Coord3D &pos)
{
	if (!set || !ThePartitionManager)
		return false;
	if (hintStepsOn())
	{
		const RA3ObjectFilter &filter = hintFilter(filterLine);
		SimpleObjectIterator *around = ThePartitionManager->iterateObjectsInRange(&pos, radius, FROM_CENTER_2D);
		MemoryPoolObjectHolder holdAround(around);
		for (Object *o = around->first(); o; o = around->next())
			if (filter.matchesForPlayer(o, player))
				return true;
		return false;
	}
	const Filter f = parseFilter(filterLine);
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&pos, radius, FROM_CENTER_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
		if (!o->isEffectivelyDead() && objectPasses(f, o, player))
			return true;
	return false;
}

const ThingTemplate *hintForInfo(const RA3AssistedPlacementInfoBehaviorModuleData *info, const Player *player, const ThingTemplate *placed,
                                 float &opacity, bool &shaders)
{
	for (const RA3AssistedPlacementInfoBehaviorModuleData::HintObject &h : info->m_hints)
	{
		if (h.playerTemplate.isNotEmpty())
		{
			const RA3PlayerTechManager *tm = RA3Player::techManagerOf(player);
			const RA3PlayerTemplate *pt = tm ? tm->getPlayerTemplate() : nullptr;
			if (player->getSide().compareNoCase(h.playerTemplate) != 0 &&
			    !(pt && (pt->getRawName().compareNoCase(h.playerTemplate) == 0 || pt->getSide().compareNoCase(h.playerTemplate) == 0)))
				continue;
		}
		if (h.filter.isNotEmpty() && !(hintStepsOn() ? hintFilter(h.filter).matchesTemplate(placed, player, nullptr) : templatePasses(parseFilter(h.filter), placed)))	// (6E0796: 4DFF50)
			continue;
		opacity = h.opacity;
		shaders = h.shaders != FALSE;
		return TheThingFactory ? TheThingFactory->findTemplate(h.displayObject, FALSE) : nullptr;
	}
	return nullptr;
}

void dropShown()
{
	for (size_t i = 0; i < s_shownIds.size(); ++i)
	{
		Drawable *d = TheGameClient ? TheGameClient->findDrawableByID(s_shownIds[i]) : nullptr;
		if (d && d == s_shown[i] && !d->getObject())
			TheGameClient->destroyDrawable(d);
	}
	s_shownIds.clear();
	s_shown.clear();
}
} // namespace

bool on()
{
	return RA3Pathfinder::ra3Rules4Game() && !switchSet(CSE_LOGIC_ENV("CSE_RA3_ASSIST_PLACE_OLD"));
}

bool cornerOn()
{
	return RA3Pathfinder::ra3Rules4Game() && RA3BuildabilityGrid::gridRule() && !switchSet(CSE_LOGIC_ENV("CSE_RA3_PLACE_CORNER_OLD"));
}

static bool uiPlaceQueueR3On()
{
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game()
	       && !switchSet(CSE_LOGIC_ENV("CSE_RA3_UI_PLACE_QUEUE_R3_OLD"));
}

void build(const ThingTemplate *placed, const Player *player, std::vector<Hint> &out)
{
	out.clear();
	if (!placed || !player || !TheGameLogic)
		return;
	// (9970D0 -> 996FC0, E1: every object on the map with AssistedPlacementInfoBehavior, dead or not, in the partition's own list; here in the
	// order of their ids: it tells only between two hints that are both within the building's SnappingDistance)
	std::vector<Object *> nodes;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (hintStepsOn() ? o->isOffMap() : o->isEffectivelyDead())
			continue;
		if (RA3AssistedPlacementInfoBehavior::dataOf(o->getTemplate()) != nullptr)
			nodes.push_back(o);
	}
	std::sort(nodes.begin(), nodes.end(), [](const Object *x, const Object *y) { return x->getID() < y->getID(); });
	for (const Object *node : nodes)
	{
		const RA3AssistedPlacementInfoBehaviorModuleData *info = RA3AssistedPlacementInfoBehavior::dataOf(node->getTemplate());
		if (!info)
			continue;
		const Coord3D &suggestedOffset = info->m_suggestedOffset;
		const Bool allowShrouded = info->m_allowShrouded;
		// its transform x SuggestedOffset
		const Vector3 in(suggestedOffset.x, suggestedOffset.y, suggestedOffset.z);
		Vector3 v;
		Matrix3D::Transform_Vector(*node->getTransformMatrix(), in, &v);
		Coord3D pos;
		pos.set(v.X, v.Y, v.Z);
		// AllowShrouded or seen (6FBA90 = 1: KindOf bit 54 ALWAYS_VISIBLE or non-human / shroud-off returns 1 immediately;
		// else PartitionData shroud slot == OBJECTSHROUD_CLEAR), and no object its PlacementRestriction takes near (71BC40)
		if (!allowShrouded)
		{
			bool nodeSeen = false;
			if (uiPlaceQueueR3On())
			{
				static const Int s_alwaysVisBit = RA3GameObjectTemplate::kindOfBit("ALWAYS_VISIBLE");
				const ThingTemplate *nt = node->getTemplate();
				const bool alwaysVis = nt && RA3GameObjectTemplate::of(nt).hasKindOf() && s_alwaysVisBit >= 0 && RA3GameObjectTemplate::of(nt).hasKindOfBit(s_alwaysVisBit);
				const bool playerUsesShroud = player->getPlayerType() == PLAYER_HUMAN && (!TheGlobalData || TheGlobalData->m_shroudOn);
				nodeSeen = alwaysVis || !playerUsesShroud || node->getShroudedStatus(player->getPlayerIndex()) == OBJECTSHROUD_CLEAR;
			}
			else
			{
				nodeSeen = (node->getShroudedStatus(player->getPlayerIndex()) == OBJECTSHROUD_CLEAR);
			}
			if (!nodeSeen)
				continue;
		}
		if (restrictedSet(info->m_restriction.set != FALSE, info->m_restriction.radius, info->m_restriction.filter, player, pos))
			continue;
		Hint h;
		h.hint = hintForInfo(info, player, placed, h.opacity, h.shaders);
		if (!h.hint)
			continue;
		h.node = static_cast<unsigned>(node->getID());
		// facing the node (|node - place|^2 <= 1e-4: the hint template's own angle, its data's +100: taken as PlacementViewAngle, not checked against the layout)
		const Coord3D *n = node->getPosition();
		const float dx = n->x - pos.x, dy = n->y - pos.y, dz = n->z - pos.z;
		h.angle = dx * dx + dy * dy + dz * dz > 0.0001f ? atan2f(dy, dx) : h.hint->getPlacementViewAngle();
		if (!CC3BuildAssistant::freePlacementOn())
		{
			h.angle = snapAngle(h.angle);
			snapCorner(h.hint, pos, h.angle);
		}
		h.pos = pos;
		out.push_back(h);
	}
}

float snapAngle(float a)
{
	// 4D6180 (E2 capstone): less 45 degrees, into (-pi, pi], to 0 / 90 / -90 / 180 degrees by 45 / 135 / -45 / -135 (a value on
	// a boundary goes away from 0), 45 degrees back, into (-pi, pi] again
	const float q = PI / 4, half = PI / 2;
	a -= q;
	while (a > PI)
		a -= 2 * PI;
	while (a <= -PI)
		a += 2 * PI;
	if (a >= 0.0f)
		a = a < q ? 0.0f : a < half + q ? half : PI;
	else
		a = a > -q ? 0.0f : a > -(half + q) ? -half : PI;
	a += q;
	while (a > PI)
		a -= 2 * PI;
	while (a <= -PI)
		a += 2 * PI;
	return a;
}

static void snapCornerRadii(float a, float b, Coord3D &pos, float angle)
{
	const float c = cosf(angle), s = sinf(angle);
	const float ox = c * a - s * b, oy = s * a + c * b;
	const float x = pos.x + ox, y = pos.y + oy;
	const float h = 0.70710677f, tx = RA3BuildabilityGrid::gridTranslation();
	float qx = (-h * y + h * x) + tx, qy = h * x + h * y;
	qx = static_cast<float>(static_cast<int>(qx * (1.0f / 30.0f) + 0.5f) * 30);
	qy = static_cast<float>(static_cast<int>(qy * (1.0f / 30.0f) + 0.5f) * 30);
	const float u = qx - tx;
	pos.x = h * (u + qy) - ox;
	pos.y = h * (qy - u) - oy;
}

void snapCorner(const ThingTemplate *t, Coord3D &pos, float angle)
{
	// 4E0720 (E1 + E2): A, B from PlacementShape if present (+104), else composite GeometryInfo +36/+40 (max |offset|+radius
	// across shapes), multiplied by ThingTemplate +0x90 (+144) AssetScale (CSE_RA3_UI_PLACE_QUEUE_R3_OLD=1: scale 1, as before);
	// its corner at (A, B) turned by the angle; 4DC9E0: that corner on the grid, each axis to (int)(q / 30 + 0.5) x 30, back.
	if (!t)
		return;
	const GeometryInfo &g = t->getTemplateGeometryInfo();
	const float scale = uiPlaceQueueR3On() ? t->getAssetScale() : 1.0f;
	float a = g.getMajorRadius() * scale;
	float b = (g.getGeomType() == GEOMETRY_BOX ? g.getMinorRadius() : g.getMajorRadius()) * scale;
	const char *specSnapOld = CSE_LOGIC_ENV("CSE_RA3_SPECTRUM_SNAP_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
	    !(specSnapOld != nullptr && specSnapOld[0] == '1') && RA3GeometryInfo::shapesOf(g) && !RA3GeometryInfo::shapesOf(g)->empty())
	{
		float maxA = 0.0f, maxB = 0.0f;
		for (const RA3GeometryShape &sh : *RA3GeometryInfo::shapesOf(g))
		{
			const float rx = fabsf(sh.x) + sh.majorRadius;
			const float ry = fabsf(sh.y) + (sh.type == GEOMETRY_BOX ? sh.minorRadius : sh.majorRadius);
			if (rx > maxA) maxA = rx;
			if (ry > maxB) maxB = ry;
		}
		if (maxA > 0.0f && maxB > 0.0f)
		{
			a = maxA * scale;
			b = maxB * scale;
		}
	}
	if (RA3BuildabilityGrid::footprintExitGridOn())
	{
		const RA3GeometryInfo::PlacementShape &shape = RA3GeometryInfo::of(t).getPlacementShape();
		if (shape.shape != 0)
		{
			a = shape.major * scale;
			b = (shape.shape == 3 ? shape.minor : shape.major) * scale;
		}
	}
	snapCornerRadii(a, b, pos, angle);
}

void snapCornerWithScaleForTest(float majorR, float minorR, float assetScale, Coord3D &pos, float angle)
{
	const float scale = uiPlaceQueueR3On() ? assetScale : 1.0f;
	snapCornerRadii(majorR * scale, minorR * scale, pos, angle);
}

bool snapToHint(const ThingTemplate *placed, const std::vector<Hint> &hints, Coord3D &pos, float &angle)
{
	// A867A0 (E2 capstone): no hints, or the building without AssistedPlacementBehavior: no; r^2 = SnappingDistance^2; the first
	// hint in the table within it (3D, <=) gives the place and the angle (no grid after: the hint went through 544E40 already)
	if (hints.empty())
		return false;
	const RA3AssistedPlacementBehaviorModuleData *ap = RA3AssistedPlacementBehavior::dataOf(placed);
	if (!ap)
		return false;
	const float snapDist = ap->m_snappingDistance;
	const float r2 = snapDist * snapDist;
	for (const Hint &h : hints)
	{
		const float dx = h.pos.x - pos.x, dy = h.pos.y - pos.y, dz = h.pos.z - pos.z;
		if (r2 >= dx * dx + dy * dy + dz * dz)
		{
			pos = h.pos;
			angle = h.angle;
			return true;
		}
	}
	return false;
}

bool cursor(const ThingTemplate *placed, const Player *player, Coord3D &pos, float &angle)
{
	pos.z = surface(pos.x, pos.y);
	if (!CC3BuildAssistant::freePlacementOn())
	{
		if (cornerOn())
		{
			// (B126E0 / B129E0: the angle through 544E30, the place through 544E40)
			angle = snapAngle(angle);
			snapCorner(placed, pos, angle);
		}
		else
			RA3BuildabilityGrid::snapToGrid(pos, angle);
	}
	if (!on() || !placed || !player)
		return false;
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	if (s_hintsOf == placed && s_hintsFor == player && now >= s_hintsFrame)
		return snapToHint(placed, s_hints, pos, angle);
	std::vector<Hint> hints;
	build(placed, player, hints);
	return snapToHint(placed, hints, pos, angle);
}

bool dragOn()
{
	return CC3BuildAssistant::freePlacementOn() ||
	       (RA3Pathfinder::ra3Rules4Game() && RA3BuildabilityGrid::gridRule() && !switchSet(CSE_LOGIC_ENV("CSE_RA3_PLACE_DRAGROT_OLD")));
}

bool dragStarts(double dx, double dy, bool *atOnce)
{
	if (CC3BuildAssistant::freePlacementOn())
	{
		if (atOnce)
			*atOnce = true;
		return dx * dx + dy * dy >= 36.0;
	}
	static const bool old = getenv("CSE_RA3_DRAG_START_OLD") && getenv("CSE_RA3_DRAG_START_OLD")[0] == '1';
	if (atOnce)
		*atOnce = !old;
	const double d2 = dx * dx + dy * dy;
	return old ? d2 >= 36.0 : d2 > 0.0;
}

bool rotate(const ThingTemplate *placed, const Player *player, Coord3D &pos, const Coord3D &to, float &angle)
{
	// B129E0 (E2 capstone): the angle from the building's place to the mouse's ground point (fpatan), through 544E30; the place
	// through 544E40 again, with the new angle (CSE_RA3_PLACE_CORNER_OLD=1: RA3BuildabilityGrid::snapToGrid); then A867A0 (on a hint:
	// its place and angle, the preview's angle too). The original keeps the place it gets as the next drag's (its entry +0xC).
	// CC3 1.9 (0x7DE2AD / 0x7DE739 -> 0x568B23): continuous 360-degree atan2(dy, dx) around fixed pos, no grid/angle quantization.
	pos.z = surface(pos.x, pos.y);
	const float dx = to.x - pos.x, dy = to.y - pos.y;
	if (!CC3BuildAssistant::freePlacementOn() || dx * dx + dy * dy > 0.0f)
		angle = atan2f(dy, dx);
	if (!CC3BuildAssistant::freePlacementOn())
	{
		if (cornerOn())
		{
			angle = snapAngle(angle);
			snapCorner(placed, pos, angle);
		}
		else
			RA3BuildabilityGrid::snapToGrid(pos, angle);
	}
	if (!on() || !placed || !player)
		return false;
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	if (s_hintsOf == placed && s_hintsFor == player && now >= s_hintsFrame)
		return snapToHint(placed, s_hints, pos, angle);
	std::vector<Hint> hints;
	build(placed, player, hints);
	return snapToHint(placed, hints, pos, angle);
}

int show(const ThingTemplate *placed)
{
	dropShown();
	s_hints.clear();
	s_hintsOf = nullptr;
	s_hintsFor = nullptr;
	Player *player = localPlayer();
	if (!placed || !player || !on() || !TheGameClient || !TheThingFactory || !TheGameLogic || !TheGameLogic->isInGame())
		return 0;
	build(placed, player, s_hints);
	s_hintsOf = placed;
	s_hintsFor = player;
	s_hintsFrame = TheGameLogic->getFrame();
	for (const Hint &h : s_hints)
	{
		Drawable *d = TheThingFactory->newDrawable(h.hint, DRAWABLE_STATUS_NO_STATE_PARTICLES);
		if (!d)
			continue;
		d->setDrawableOpacity(h.opacity);
		if (hintStepsOn())
		{
			// (A8D3F0, E1) in its player's colour, as being placed, and with the placement's shader where the HintObject says so
			d->setIndicatorColor(player->getPlayerColor());
			d->setModelConditionState(MODELCONDITION_BUILD_PLACEMENT_CURSOR);
			if (h.shaders)
				RA3DrawableExtension::setRiftShader(d, ghostPlacementShader());
		}
		Coord3D at = h.pos;
		d->setPosition(&at);
		d->setOrientation(h.angle);
		s_shownIds.push_back(d->getID());
		s_shown.push_back(d);
	}
	return static_cast<int>(s_hints.size());
}
}

//-------------------------------------------------------------------------------------------------
// (rules 4, terrain package R40C-1) the scenarios' placegrid (RA3GameAPI.h)
namespace RA3PlacementGrid
{
bool judge(const ThingTemplate *t, Player *player, const Coord3D &at, float angle, bool ok, std::vector<Judged> &out)
{
	out.clear();
	if (!t || !TheTerrainLogic || !ThePartitionManager || !TheAI || !TheAI->pathfinder())
		return false;
	if (CC3BuildAssistant::freePlacementOn())
		return true;
	const bool cellCheck = gridCellCheckOn();
	if (cellCheck)
		makeGridCells(t, at, angle, player, &out);
	else
	{
		makeGrid(t, at, angle, ok, player);
		// (the old grid's cells: its u = 30 j, its v (less the shift when drawn so) = -30 (i + 1))
		const Real shift = gridDrawOn() ? gridShift() : 0.0f;
		for (const Cell &c : s_cells)
		{
			Judged one;
			one.j = static_cast<int>(floorf(c.u / GRID + 0.5f));
			one.i = -static_cast<int>(floorf((c.v - shift) / GRID + 0.5f)) - 1;
			one.kind = c.kind;
			one.foot = c.kind == FOOT_FREE || c.kind == FOOT_BLOCKED;
			out.push_back(one);
		}
	}
	gGridKey = GridKey();	// (game.grid makes its own again)
	return cellCheck;
}

static bool buildRangeFrameOn()
{
	static const bool old = getenv("CSE_RA3_BUILD_RANGE_FRAME_OLD") && getenv("CSE_RA3_BUILD_RANGE_FRAME_OLD")[0] == '1';
	return !old && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game();
}

static Int ra3KindBitByName(const char *want)
{
	for (const Sage::EnumName *e = Sage::KindOfNames; e && e->name != nullptr; ++e)
		if (strcmp(e->name, want) == 0)
			return e->value;
	return -1;
}

static bool hasGameOrRa3Bit(const ThingTemplate *tt, Int bit)
{
	if (!tt || bit < 0)
		return false;
	return CC3BuildAssistant::freePlacementOn() ? (RA3GameObjectTemplate::of(tt).hasGameKindOfBit(bit) != FALSE)
	                                            : (RA3GameObjectTemplate::of(tt).hasKindOfBit(bit) != FALSE);
}

static Real defenseWeaponRadiusOf(const Object *o)
{
	if (!o)
		return 0.0f;
	Real best = 0.0f;
	for (Int s = 0; s < RA3_WEAPONSLOT_COUNT; ++s)
		if (const Weapon *w = o->getWeaponInWeaponSlot((WeaponSlotType)s))
			best = std::max(best, w->getAttackRange(o));
	return best > 0.0f ? o->getGeometryInfo().getBoundingCircleRadius() + best : 0.0f;
}

static Real templateDefenseWeaponRadiusOf(const ThingTemplate *t)
{
	if (!t)
		return 0.0f;
	const WeaponTemplateSet *ws = t->findWeaponTemplateSet(WeaponSetFlags());
	Real best = 0.0f;
	if (ws)
		for (Int s = 0; s < RA3_WEAPONSLOT_COUNT; ++s)
			if (const WeaponTemplate *wt = ws->getNth((WeaponSlotType)s))
				best = std::max(best, wt->getAttackRange(WeaponBonus()));
	return best > 0.0f ? t->getTemplateGeometryInfo().getBoundingCircleRadius() + best : 0.0f;
}

bool buildCloudBoxAddOn()
{
	if (CC3BuildAssistant::freePlacementOn())
		return false;
	const char *v = getenv("CSE_RA3_BUILD_CLOUD_BOX_ADD_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

bool footprintExitGridOn()
{
	return RA3BuildabilityGrid::footprintExitGridOn() != FALSE;
}

static void appendBuildAreaBoxes(const RA3ProjectedBuildabilityInfo *bd, const Coord3D &pos, Real heading, Real tx,
                                 const ThingTemplate *filterWhat, const AsciiString &placementType,
                                 std::vector<RangeBox> &out)
{
	if (!bd)
		return;
	static const Real SQRT_HALF = 0.70710677f;
	static const Real INV_CELL = 1.0f / 30.0f;
	static const Real EDGE = 0.51f;
	const Real qx = (-SQRT_HALF * pos.y + SQRT_HALF * pos.x) + tx;
	const Real qy = SQRT_HALF * pos.x + SQRT_HALF * pos.y;
	Real d = heading - 0.785398163f;
	while (d > 3.14159265f)
		d -= 6.2831853f;
	while (d <= -3.14159265f)
		d += 6.2831853f;
	const Real cs = fabsf(cosf(d)), sn = fabsf(sinf(d));
	for (const RA3ProjectedBuildabilityInfo::Area &a : bd->m_areas)
	{
		if (a.radiusX <= 0.0f)
			continue;
		const Real ry = a.radiusY > 0.0f ? a.radiusY : a.radiusX;
		if (filterWhat && placementType.isNotEmpty() && !RA3BuildabilityGrid::areaTakes(a, filterWhat, placementType))
			continue;
		const Real hx = sn * a.radiusX + cs * ry, hy = cs * a.radiusX + sn * ry;
		RangeBox rb;
		rb.ilo = static_cast<int>(ceilf((qx - hx) * INV_CELL - EDGE));
		rb.jlo = static_cast<int>(ceilf((qy - hy) * INV_CELL - EDGE));
		rb.ihi = static_cast<int>((qx + hx) * INV_CELL + EDGE);
		rb.jhi = static_cast<int>((qy + hy) * INV_CELL + EDGE);
		rb.baseZ = pos.z;
		rb.heightVar = a.heightVariation;
		if (rb.ihi > rb.ilo && rb.jhi > rb.jlo)
			out.push_back(rb);
	}
}

void rangeBoxes(std::vector<RangeBox> &out, float &outGridTx)
{
	out.clear();
	outGridTx = 0.0f;
	if (!buildCloudBoxAddOn() || !buildRangeFrameOn() || !TheGameLogic || !TheGameLogic->isInGame() || !TheInGameUI || !TheTerrainLogic)
		return;
	Player *me = localPlayer();
	if (!me)
		return;
	outGridTx = RA3BuildabilityGrid::gridTranslation();
	static Int s_conYardBit = -2, s_outpostBit = -2;
	if (s_conYardBit == -2)
	{
		s_conYardBit = ra3KindBitByName("CONSTRUCTION_YARD");
		s_outpostBit = ra3KindBitByName("OUTPOST");
	}
	Drawable *gd = ghost();
	if (gd != nullptr && gGhostOf != nullptr)
	{
		const bool anyRange = (gGridKey.what == gGhostOf && gGridKey.yard == INVALID_ID && gridUnpackAnyRangeOn());
		const RA3ProjectedBuildabilityInfo *placedBd = RA3ProjectedBuildabilityInfo::of(gGhostOf);
		const AsciiString placementType = placedBd ? placedBd->m_placementType : AsciiString::TheEmptyString;
		if (!anyRange)
		{
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			{
				if (o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || !o->getControllingPlayer())
					continue;
				if (o->getControllingPlayer() != me && (!o->getTeam() || me->getRelationship(o->getTeam()) != ALLIES))
					continue;
				appendBuildAreaBoxes(RA3ProjectedBuildabilityInfo::of(o->getTemplate()), *o->getPosition(), o->getOrientation(),
				                     outGridTx, gGhostOf, placementType, out);
			}
		}
		if (placedBd)
			appendBuildAreaBoxes(placedBd, *gd->getPosition(), gd->getOrientation(), outGridTx, nullptr, AsciiString::TheEmptyString, out);
		return;
	}
	if (TheInGameUI->getSelectCount() != 1)
		return;
	const Drawable *selDraw = TheInGameUI->getAllSelectedDrawables()->front();
	const Object *sel = selDraw ? selDraw->getObject() : nullptr;
	if (!sel || sel->isEffectivelyDead() || sel->getControllingPlayer() != me || sel->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return;
	const ThingTemplate *st = sel->getTemplate();
	const bool isYardOrOutpost = hasGameOrRa3Bit(st, s_conYardBit) ||
	                             hasGameOrRa3Bit(st, s_outpostBit) ||
	                             (RA3ConstructionQueue::of(sel) != nullptr);
	if (!isYardOrOutpost)
		return;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || !o->getControllingPlayer())
			continue;
		if (o->getControllingPlayer() != me && (!o->getTeam() || me->getRelationship(o->getTeam()) != ALLIES))
			continue;
		appendBuildAreaBoxes(RA3ProjectedBuildabilityInfo::of(o->getTemplate()), *o->getPosition(), o->getOrientation(),
		                     outGridTx, nullptr, AsciiString::TheEmptyString, out);
	}
}

void rangeCircles(std::vector<RangeCircle> &out)
{
	out.clear();
	if (!buildRangeFrameOn() || !TheGameLogic || !TheGameLogic->isInGame() || !TheInGameUI)
		return;
	Player *me = localPlayer();
	if (!me)
		return;
	if (RA3AimCursor::s_beacon >= 0 && RA3AimCursor::s_beaconShown && RA3AimCursor::s_beaconRadius > 0.0f && !RA3UI::mouseOverInterface())
	{
		// (0xB0EE30) DefenseTexture's circle, white
		RangeCircle c;
		c.x = RA3AimCursor::s_beaconPos.x;
		c.y = RA3AimCursor::s_beaconPos.y;
		c.r = RA3AimCursor::s_beaconRadius;
		c.mode = 1;
		out.push_back(c);
	}
	static const Sage::EnumName *s_kinds = nullptr;
	static Int s_conYardBit = -2, s_outpostBit = -2, s_broadcastInvisBit = -2;
	if (s_kinds != Sage::KindOfNames || s_conYardBit == -2)
	{
		s_kinds = Sage::KindOfNames;
		s_conYardBit = ra3KindBitByName("CONSTRUCTION_YARD");
		s_outpostBit = ra3KindBitByName("OUTPOST");
		s_broadcastInvisBit = ra3KindBitByName("BROADCASTS_INVISIBILITY");
	}

	Drawable *gd = ghost();
	if (gd != nullptr && gGhostOf != nullptr)
	{
		const bool anyRange = (gGridKey.what == gGhostOf && gGridKey.yard == INVALID_ID && gridUnpackAnyRangeOn());
		const RA3ProjectedBuildabilityInfo *placedBd = RA3ProjectedBuildabilityInfo::of(gGhostOf);
		const AsciiString placementType = placedBd ? placedBd->m_placementType : AsciiString::TheEmptyString;
		if (CC3BuildAssistant::freePlacementOn())
		{
			// CC3 1.9 0x7DDF6D -> 0x7DDE79 / 0x7DDDB1: yard builds show union of live projectors matching StatusToReject,
			// ModelConditionsToReject, and PROJECT_BUILDABILITY_FOR_ALLIES; MCV/Surveyor unpacks preview placedBd at ghost.
			const Object *builderObj = (gGridKey.yard != INVALID_ID) ? TheGameLogic->findObjectByID(gGridKey.yard) : nullptr;
			if (!anyRange)
			{
				for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
				{
					Real rad = 0.0f;
					if (CC3BuildAssistant::projectsBuildabilityForFeedback(o, gGhostOf, builderObj, me, rad))
						out.push_back(RangeCircle{o->getPosition()->x, o->getPosition()->y, rad, 0});
				}
			}
			else if (placedBd && !placedBd->m_areas.empty() && placedBd->m_areas[0].radiusX > 0.0f)
			{
				out.push_back(RangeCircle{gd->getPosition()->x, gd->getPosition()->y, placedBd->m_areas[0].radiusX, 0});
			}
			if (gGhostOf->isKindOf(KINDOF_STRUCTURE) && gGhostOf->isKindOf(KINDOF_CAN_ATTACK))
			{
				const Int wCat = RA3GameObjectTemplate::of(gGhostOf).getWeaponCategory();
				for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
				{
					if (o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || o->getControllingPlayer() != me)
						continue;
					if (!o->isKindOf(KINDOF_STRUCTURE) || !o->isKindOf(KINDOF_CAN_ATTACK) || RA3GameObjectTemplate::of(o->getTemplate()).getWeaponCategory() != wCat)
						continue;
					const Real rad = defenseWeaponRadiusOf(o);
					if (rad > 0.0f)
						out.push_back(RangeCircle{o->getPosition()->x, o->getPosition()->y, rad, 1});
				}
				const Real ghostRad = templateDefenseWeaponRadiusOf(gGhostOf);
				if (ghostRad > 0.0f)
					out.push_back(RangeCircle{gd->getPosition()->x, gd->getPosition()->y, ghostRad, 1});
			}
			else if (hasGameOrRa3Bit(gGhostOf, s_broadcastInvisBit))
			{
				// CC3 1.9 0x7DE507 + 0xA11F9B: preview stealth broadcast ring (mode 1 DefenseTexture) when placing Disruption Tower.
				const ModuleInfo &mi = gGhostOf->getBehaviorModuleInfo();
				for (Int i = 0; i < mi.getCount(); ++i)
				{
					if (const RA3InvisibilityBroadcastUpdateModuleData *imd = dynamic_cast<const RA3InvisibilityBroadcastUpdateModuleData *>(mi.getNthData(i)))
					{
						if (imd->m_range > 0.0f)
							out.push_back(RangeCircle{gd->getPosition()->x, gd->getPosition()->y, imd->m_range, 1});
						break;
					}
				}
			}
			return;
		}
		if (!anyRange)
		{
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			{
				if (o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || !o->getControllingPlayer())
					continue;
				if (o->getControllingPlayer() != me && (!o->getTeam() || me->getRelationship(o->getTeam()) != ALLIES))
					continue;
				const RA3ProjectedBuildabilityInfo *bd = RA3ProjectedBuildabilityInfo::of(o->getTemplate());
				if (!bd || bd->m_areas.empty() || bd->m_areas[0].radiusX <= 0.0f)
					continue;
				if (placementType.isNotEmpty() && !RA3BuildabilityGrid::areaTakes(bd->m_areas[0], gGhostOf, placementType))
					continue;
				RangeCircle rc;
				rc.x = o->getPosition()->x;
				rc.y = o->getPosition()->y;
				rc.r = bd->m_areas[0].radiusX;
				rc.mode = 0;
				out.push_back(rc);
			}
		}
		if (placedBd && !placedBd->m_areas.empty() && placedBd->m_areas[0].radiusX > 0.0f)
		{
			RangeCircle rc;
			rc.x = gd->getPosition()->x;
			rc.y = gd->getPosition()->y;
			rc.r = placedBd->m_areas[0].radiusX;
			rc.mode = 0;
			out.push_back(rc);
		}
		if (gGhostOf->isKindOf(KINDOF_STRUCTURE) && gGhostOf->isKindOf(KINDOF_CAN_ATTACK))
		{
			const Int wCat = RA3GameObjectTemplate::of(gGhostOf).getWeaponCategory();
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			{
				if (o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || o->getControllingPlayer() != me)
					continue;
				if (!o->isKindOf(KINDOF_STRUCTURE) || !o->isKindOf(KINDOF_CAN_ATTACK) || RA3GameObjectTemplate::of(o->getTemplate()).getWeaponCategory() != wCat)
					continue;
				const Real rad = defenseWeaponRadiusOf(o);
				if (rad > 0.0f)
					out.push_back(RangeCircle{o->getPosition()->x, o->getPosition()->y, rad, 1});
			}
			const Real ghostRad = templateDefenseWeaponRadiusOf(gGhostOf);
			if (ghostRad > 0.0f)
				out.push_back(RangeCircle{gd->getPosition()->x, gd->getPosition()->y, ghostRad, 1});
		}
		return;
	}

	if (TheInGameUI->getSelectCount() != 1)
		return;
	const Drawable *selDraw = TheInGameUI->getAllSelectedDrawables()->front();
	const Object *sel = selDraw ? selDraw->getObject() : nullptr;
	if (!sel || sel->isEffectivelyDead() || sel->getControllingPlayer() != me || sel->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return;
	const ThingTemplate *st = sel->getTemplate();
	const bool isYardOrOutpost = hasGameOrRa3Bit(st, s_conYardBit) ||
	                             hasGameOrRa3Bit(st, s_outpostBit) ||
	                             (RA3ConstructionQueue::of(sel) != nullptr);
	if (isYardOrOutpost)
	{
		if (CC3BuildAssistant::freePlacementOn())
		{
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			{
				Real rad = 0.0f;
				if (CC3BuildAssistant::projectsBuildabilityForFeedback(o, nullptr, sel, me, rad))
					out.push_back(RangeCircle{o->getPosition()->x, o->getPosition()->y, rad, 0});
			}
			return;
		}
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || !o->getControllingPlayer())
				continue;
			if (o->getControllingPlayer() != me && (!o->getTeam() || me->getRelationship(o->getTeam()) != ALLIES))
				continue;
			const RA3ProjectedBuildabilityInfo *bd = RA3ProjectedBuildabilityInfo::of(o->getTemplate());
			if (!bd || bd->m_areas.empty() || bd->m_areas[0].radiusX <= 0.0f)
				continue;
			out.push_back(RangeCircle{o->getPosition()->x, o->getPosition()->y, bd->m_areas[0].radiusX, 0});
		}
		return;
	}
	if (sel->isKindOf(KINDOF_STRUCTURE) && sel->isKindOf(KINDOF_CAN_ATTACK))
	{
		const Int wCat = RA3GameObjectTemplate::of(st).getWeaponCategory();
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || o->getControllingPlayer() != me)
				continue;
			if (!o->isKindOf(KINDOF_STRUCTURE) || !o->isKindOf(KINDOF_CAN_ATTACK) || RA3GameObjectTemplate::of(o->getTemplate()).getWeaponCategory() != wCat)
				continue;
			const Real rad = defenseWeaponRadiusOf(o);
			if (rad > 0.0f)
				out.push_back(RangeCircle{o->getPosition()->x, o->getPosition()->y, rad, 1});
		}
		return;
	}
	if (hasGameOrRa3Bit(st, s_broadcastInvisBit))
	{
		static const NameKeyType invisKey = NAMEKEY("RA3InvisibilityBroadcastUpdate");
		const RA3InvisibilityBroadcastUpdate *ib = static_cast<const RA3InvisibilityBroadcastUpdate *>(sel->findUpdateModule(invisKey));
		if (ib && ib->getBroadcastRange() > 0.0f)
			out.push_back(RangeCircle{sel->getPosition()->x, sel->getPosition()->y, ib->getBroadcastRange(), 1});
	}
}
}
//-------------------------------------------------------------------------------------------------
void RA3GameAPI::open(lua_State *L)
{
	lua_newtable(L);
	luaL_setfuncs(L, GAME_FUNCTIONS, 0);
	lua_newtable(L);
	luaL_setfuncs(L, LAN_FUNCTIONS, 0);
	lua_setfield(L, -2, "lan");
	lua_setglobal(L, "game");
}

/// between two frames: the interface that asked for it is not running then
void RA3SavedGames::loadAsked()
{
	if (s_savedGameToLoad.isEmpty() || !TheGameState)
		return;
	TheWritableGlobalData->m_loadSaveGame = s_savedGameToLoad;
	s_savedGameToLoad.clear();
	TheGameState->loadQueuedSaveGame();
}
