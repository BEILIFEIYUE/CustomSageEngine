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

// RA3Game.cpp -- see RA3Game.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/FramePacer.h"
#include "Common/LogicSwitch.h"
#include "Common/SageCC3Modules.h"

#include "Common/RA3Game.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/SageSettings/SageAIDataSettings.h"
#include "Common/SageSettings/SageCameraSettings.h"
#include "Common/SageSettings/SageMultiplayerSettings.h"
#include "Common/SageSettings/SageSettingsSource.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/RA3Profile.h"
#include "Common/RAUChallenge.h"
#include "Common/RA3Tutorial.h"

#include "Common/ActionManager.h"
#include "Common/ArchiveFileSystem.h"
#include "Common/file.h"
#include "Common/BuildAssistant.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/INIException.h"
#include "Common/KindOf.h"
#include "Common/MessageStream.h"
#include "Common/MultiplayerSettings.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "GameLogic/RA3Bridge.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Pathfinder.h"
#include "Common/RandomValue.h"
#include "Common/SageAssetManager.h"
#include "Common/SageAudio.h"
#include "Common/SageAudioEventImport.h"
#include "Common/SageGameData.h"
#include "Common/GameAudio.h"
#include "Common/AudioEventRTS.h"
#include "Common/AudioEventInfo.h"
#include "Common/SageObjectImport.h"
#include "Common/SageW3D.h"
#include "Common/Team.h"
#include "Common/Dict.h"
#include "Common/WellKnownKeys.h"
#include "Common/ThingFactory.h"
#include "GameLogic/ObjectCreationList.h"	// OpenCNC (E128 12-01, OC-1)
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/RA3PickAndPlayInfo.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3Eva.h"
#include "GameClient/FXList.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/LookAtXlat.h"
#include "GameClient/Module/RA3AnimationSoundClientBehavior.h"
#include "GameClient/Module/RA3ModelConditionAudioLoopClientBehavior.h"
#include "GameClient/Module/RA3SoundSelectorClientUpdate.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Mouse.h"
#include "GameClient/RA3TacticalUIData.h"
#include "GameClient/RA3VisualSettings6.h"
#include "GameClient/RA3AudioSettings4.h"
#include "Common/SageSettings/SageAudioSettings.h"
#include "Common/RA3CampaignData5.h"
#include "GameLogic/KWMetaGameLogic.h"
#include "GameLogic/ScriptEngine.h"
#include "GameClient/View.h"
#include "GameClient/RA3PlayerTechStoreTemplate.h"
#include "GameClient/RA3PurchasePlayerTechButtonTemplate.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageEnums.h"
#include "Common/RA3OriginalReplay.h"
#include "Common/OpenCNCRules.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3BridgeView.h"
#include "GameLogic/RA3ScriptData.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3HitReactionBehavior.h"
#include "GameLogic/Module/RA3EmotionTrackerUpdate.h"
#include "GameLogic/SageFsm.h"	// (E47) expect <unit> fsm
#include "GameLogic/Damage.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/RA3ArmorTemplate.h"
#include "GameLogic/RA3AttributeModifier.h"
#include "GameLogic/RA3ExperienceLevelTemplate.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3GameDependency.h"
#include "GameLogic/RA3ObjectFilterAsset.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3PlayerTechManager.h"
#include "GameLogic/RA3PlayerTechRank.h"
#include "GameLogic/RA3PlayerTechUpgradeBinding.h"
#include "GameLogic/RA3PlayerTemplate.h"
#include "GameLogic/RA3RedAlertManager.h"
#include "GameLogic/RA3RedAlertTemplate.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/RA3LogicCommand.h"
#include "GameLogic/RA3LogicCommandSet.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GameLogicExtension.h"
#include "Common/LatchRestore.h"	// OpenCNC (E161 12-06, PT6-8) uimoveclient: the logic's in-update flag off while it asks
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3ShieldBody.h"
#include "GameLogic/Module/RA3DistributedMoney.h"
#include "GameLogic/Module/RA3TiberiumFieldBehavior.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3RepairUpdate.h"
#include "GameLogic/Module/RA3BuildingDestruction.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/RA3SecondaryDamageTracker.h"	// (E187 12-07, NBM-7: the test verb cold)
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"	// OpenCNC (rules 4, E178 12-06) the test aids
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/Module/RA3TechUpgradeReceiver.h"
#include "GameLogic/Module/RA3TemporaryOwnerSpecialPower.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3MonitorConditionUpdate.h"
#include "GameLogic/Module/RA3AssistedPlacementInfoBehavior.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3QueueDockBehavior.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/Module/SlowDeathBehavior.h"
#include "GameLogic/Module/RA3SlowDeathBehavior.h"
#include "GameLogic/Module/RA3ShipSlowDeathBehavior.h"
#include "GameClient/RA3GameAPI.h"

// OpenCNC (E272 12-18, PICK_COLBOX: headless scenario ray-pick test aid, read only, not in CRC)
Drawable *(*TheRA3PickQuery)(const Coord3D *start, const Coord3D *end, UnsignedInt pickType) = nullptr;
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3StoreObjectsSpecialPower.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3ProjectileUpdate.h"
#include "GameLogic/Module/RA3SqueezeFlingUpdate.h"
#include "GameLogic/Module/RA3SuppressionUpdate.h"	// OpenCNC (rules 4, E138 12-01) RA3Suppression: "suppress", "expect .. suppressed"
#include "GameLogic/Module/RA3WallHubBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RA3TargetScan.h"
#include "Common/MapObject.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/VictoryConditions.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3WeaponSounds.h"
#include "GameLogic/RA3Commands.h"
#include "GameLogic/RA3AIData.h"
#include "GameLogic/RA3Orders.h"	// (E149 12-05, spec F) the AI player's power at a place
#include "GameClient/RA3Lua.h"
#include "GameClient/RA3UI.h"
#include "GameClient/RA3GameAPI.h"	// (base package 1: RA3PlacementAssist)
#include "GameClient/RA3Commander.h"
#include "GameClient/RA3Movie.h"
#include "GameClient/RA3Plan.h"
#include "lua.h"
#include "lauxlib.h"
#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "GameNetwork/GameInfo.h"
#include "Common/Recorder.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <functional>
#include <set>
#include <string>
#include <vector>
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Weapon/RA3WeaponHitContext.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameClient/RA3Selection.h"
#include "GameClient/SelectionInfo.h"
#include "GameClient/SelectionXlat.h"

namespace
{

void say(const char *fmt, ...)
{
	char buf[2048];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	DEBUG_LOG(("[ra3game] %s", buf));
	fprintf(stderr, "[ra3game] %s\n", buf);
	fflush(stderr);
}

std::vector<std::string> spawnList()
{
	std::vector<std::string> out;
	const char *s = TheGlobalData ? TheGlobalData->m_ra3Spawn.str() : "";
	std::string cur;
	for (; ; ++s)
	{
		if (*s == ',' || *s == 0)
		{
			if (!cur.empty())
				out.push_back(cur);
			cur.clear();
			if (*s == 0)
				break;
		}
		else if (*s != ' ')
			cur += *s;
	}
	return out;
}

std::vector<std::string> g_imported;      // engine template names that were made
bool g_spawned = false;
std::vector<ObjectID> g_units;
ObjectID g_target = INVALID_ID;
UnsignedInt g_startFrame = 0;

/// (0.4) RA3_IMPORT_ALL: the definitions the engine does not accept are not written out (only with RA3_IMPORT_ALL=dump)
bool g_quietImportFailures = false;

/// the generated text with line numbers (INI errors give a line number per block)
void dump(const Sage::ImportResult &r)
{
	if (g_quietImportFailures)
		return;
	for (const std::string *t : {&r.upgradeIni, &r.specialPowerIni, &r.fxListIni, &r.armorIni, &r.locomotorIni, &r.weaponIni, &r.projectileIni, &r.createdIni, &r.oclIni, &r.objectIni})
	{
		unsigned n = 0;
		size_t p = 0;
		while (p < t->size())
		{
			size_t e = t->find('\n', p);
			if (e == std::string::npos)
				e = t->size();
			fprintf(stderr, "%4u  %s\n", ++n, t->substr(p, e - p).c_str());
			p = e + 1;
		}
	}
	fflush(stderr);
}

void loadIni(const std::string &name, const std::string &textIn)
{
	if (textIn.empty())
		return;
	// RA3_IMPORT_SKIP=<module>[,<module>...]: the imported objects without those modules (finding what breaks)
	std::string text = CC3Modules::engineIni(textIn);
	if (const char *skip = GGC_LOGIC_ENV("RA3_IMPORT_SKIP"))
	{
		std::string list = std::string(",") + skip + ",";
		size_t at = 0;
		while ((at = text.find("  Behavior = ", at)) != std::string::npos)
		{
			const size_t nameEnd = text.find(' ', at + 13);
			const std::string module = text.substr(at + 13, nameEnd - at - 13);
			const size_t end = text.find("\n  End\n", at);
			if (nameEnd != std::string::npos && end != std::string::npos && list.find("," + module + ",") != std::string::npos)
				text.erase(at, end + 7 - at);
			else
				++at;
		}
	}
	// RA3_DUMP_INI=<text>: the imported INI blocks with that text in them, in the log (what the importer made)
	if (const char *want = getenv("RA3_DUMP_INI"))
	{
		size_t from = 0;
		while (from < text.size())
		{
			size_t end = text.find("\nEnd\n", from);
			end = end == std::string::npos ? text.size() : end + 5;
			const std::string block = text.substr(from, end - from);
			if (block.find(want) != std::string::npos)
				fprintf(stderr, "[ra3ini] %s:\n%s\n", name.c_str(), block.c_str());
			from = end;
		}
	}
	INI ini;
	ini.loadFromMemory(AsciiString(name.c_str()), text.c_str(), text.size(), INI_LOAD_OVERWRITE, nullptr);
}

/// (multi-game 1.3.5) the scenario's "me": the local player; while a replay plays (its viewer is an observer) the player
/// who recorded it, the replay's local slot, so that a scenario puts its units down for the same players as when the
/// replay was recorded (the replay has the orders: what the scenario posts as the player's then is dropped)
Player *scenarioPlayer()
{
	if (!ThePlayerList)
		return nullptr;
	if (TheRecorder && TheRecorder->isPlaybackMode())
		if (const GameInfo *info = TheRecorder->getGameInfo())
			if (info->getLocalSlotNum() >= 0)
			{
				const AsciiString name = GameLogicExtension::current().getSlotPlayerName(*info, info->getLocalSlotNum());
				if (Player *p = ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(name)))
					return p;
			}
	return ThePlayerList->getLocalPlayer();
}

Player *enemyOf(Player *me)
{
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p && p != me && p->isPlayableSide() && me->getRelationship(p->getDefaultTeam()) == ENEMIES)
			return p;
	}
	return nullptr;
}

/// (R7.8 (4)) a scenario's owner word: me, enemy, neutral, p<k> (the player of the k-th slot: p1 the local player)
Player *ownerNamed(const std::string &word, Player *me)
{
	if (word == "me")
		return me;
	if (word == "enemy")
		return me ? enemyOf(me) : nullptr;
	if (word == "neutral")
		return ThePlayerList->getNeutralPlayer();
	if (word.size() >= 2 && word[0] == 'p' && isdigit((unsigned char)word[1]))
	{
		if (!TheGameInfo)
			return nullptr;
		const AsciiString name = GameLogicExtension::current().getSlotPlayerName(*TheGameInfo, atoi(word.c_str() + 1) - 1);
		return ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(name));
	}
	return nullptr;
}

/// (0.5) a template by the name a scenario gives it: the engine's (CC3_GDIPredator) or the game's own (GDIPredator: the
/// engine names the other games' objects with their prefix, Common/SageGame.h objectName)
const ThingTemplate *findThing(const char *name)
{
	if (!name || !TheThingFactory)
		return nullptr;
	if (const ThingTemplate *tt = TheThingFactory->findTemplate(AsciiString(name), FALSE))
		return tt;
	return Sage::prefixedObjects() ? TheThingFactory->findTemplate(AsciiString(Sage::objectName(name).c_str()), FALSE) : nullptr;
}

/// (0.5) a science (protocol) by the name a scenario gives it, with or without the current game's prefix (RA3_...)
std::string scienceName(const std::string &name)
{
	const std::string prefix = Sage::definitionPrefix();
	return name.compare(0, prefix.size(), prefix) == 0 ? name : prefix + name;
}

/// a player as a map's scripts name him
std::string scriptNameOf(const Player *player)
{
	return player ? TheNameKeyGenerator->keyToName(player->getPlayerNameKey()).str() : "";
}

/// a team as they name it from another player's script: its owner in front
AsciiString scriptNameOf(const Player *owner, const Team *team)
{
	AsciiString name;
	if (owner && team)
		name.format("%s/%s", scriptNameOf(owner).c_str(), team->getName().str());
	return name;
}

/// a script's parameter in a scenario line: @me, @enemy (their names: <This Player's Enemy> of a human is the first human, 0x5572B0), and ~ for a space
std::string scriptWord(const std::string &w)
{
	Player *const me = scenarioPlayer();
	if (w == "@me")
		return scriptNameOf(me);
	if (w == "@enemy")
		return scriptNameOf(me ? enemyOf(me) : nullptr);
	std::string word = w;
	std::replace(word.begin(), word.end(), '~', ' ');
	return word;
}

Object *create(const char *templateName, Player *owner, const Coord3D &where, Real angle)
{
	const ThingTemplate *tt = findThing(templateName);
	if (!tt || !owner)
		return nullptr;
	Object *obj = TheThingFactory->newObject(tt, owner->getDefaultTeam());
	if (!obj)
		return nullptr;
	if (RA3ObjectExtension::purchasePriceOn())
		RA3ObjectExtension::setPurchasePrice(obj, (Real)tt->calcCostToBuild(owner));
	Coord3D pos = where;
	pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	obj->setOrientation(angle);
	obj->setPosition(&pos);
	// (and as a factory's its place is its own, 73E390: else it would not stand there for the others, 68C030)
	const char *goalOld = GGC_LOGIC_ENV("GGC_RA3_STAND_GOAL_OLD");
	if (!(goalOld != nullptr && goalOld[0] == '1') && RA3Pathfinder::get() != nullptr)
		RA3Pathfinder::get()->ra3ClaimBirthPlace(obj, pos);
	// (R6.1) as if it had been built (the map's objects and a factory's units are): its create modules' build-complete
	// work (a refinery joins its players' supply centres)
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (CreateModuleInterface *cm = (*m)->getCreate())
			cm->onBuildComplete();
	RA3Scripts::notifyObjectReady(obj);
	return obj;
}

void spawn()
{
	g_spawned = true;
	Player *me = scenarioPlayer();
	if (!me || g_imported.empty())
		return;
	// next to the local player's first unit (the command centre or dozer at the start position)
	Coord3D base = {0, 0, 0};
	Bool found = FALSE;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o->getControllingPlayer() == me)
		{
			base = *o->getPosition();
			found = TRUE;
			break;
		}
	if (!found)
	{
		say("the local player has no unit to spawn next to");
		return;
	}
	// towards the middle of the map
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	const Real cx = (extent.lo.x + extent.hi.x) / 2, cy = (extent.lo.y + extent.hi.y) / 2;
	Real dx = cx - base.x, dy = cy - base.y;
	const Real len = sqrtf(dx * dx + dy * dy);
	dx = len > 1 ? dx / len : 1;
	dy = len > 1 ? dy / len : 0;
	const Real angle = DETMATH_atan2f(dy, dx);
	Int k = 0;
	for (const std::string &name : g_imported)
	{
		Coord3D pos = base;
		pos.x += dx * 120 - dy * 40 * k;
		pos.y += dy * 120 + dx * 40 * k;
		say("creating %s at %.0f %.0f", name.c_str(), pos.x, pos.y);
		Object *obj = create(name.c_str(), me, pos, angle);
		if (!obj)
		{
			say("%s: could not create the object", name.c_str());
			continue;
		}
		++k;
		g_units.push_back(obj->getID());
		say("spawned %s (id %u) for %ls at %.0f %.0f %.0f", name.c_str(), (unsigned)obj->getID(),
		    me->getPlayerDisplayName().str(), obj->getPosition()->x, obj->getPosition()->y, obj->getPosition()->z);
	}
	if (g_units.empty())
		return;
	Object *first = TheGameLogic->findObjectByID(g_units[0]);
	if (TheTacticalView && first)
		TheTacticalView->lookAt(first->getPosition());

	if (TheGlobalData->m_ra3Test && first)
	{
		// an enemy tank, out of range, further towards the middle of the map
		Player *enemy = enemyOf(me);
		Coord3D pos = *first->getPosition();
		pos.x += dx * 330;
		pos.y += dy * 330;
		Object *t = enemy ? create("AmericaTankCrusader", enemy, pos, angle + PI) : nullptr;
		if (!t)
			t = enemy ? create("ChinaTankBattleMaster", enemy, pos, angle + PI) : nullptr;
		if (t)
		{
			g_target = t->getID();
			// keep it from wandering off: it only defends itself
			if (t->getAI())
				t->getAI()->aiIdle(CMD_FROM_SCRIPT);
			say("test target %s (id %u) for %ls at %.0f %.0f", t->getTemplate()->getName().str(), (unsigned)t->getID(),
			    enemy->getPlayerDisplayName().str(), pos.x, pos.y);
		}
		else
			say("test: no enemy player, no target");
	}
}

void report(UnsignedInt frame)
{
	for (ObjectID id : g_units)
	{
		Object *o = TheGameLogic->findObjectByID(id);
		if (!o)
		{
			say("t=%.1fs unit %u is gone", (frame - g_startFrame) / (Real)LOGICFRAMES_PER_SECOND, (unsigned)id);
			continue;
		}
		Real turret = 0, pitch = 0;
		if (o->getAI())
			o->getAI()->getTurretRotAndPitch(TURRET_MAIN, &turret, &pitch);
		const Drawable *d = o->getDrawable();
		const Bool moving = d && d->getModelConditionFlags().test(MODELCONDITION_MOVING);
		const Bool firing = d && (d->getModelConditionFlags().test(MODELCONDITION_FIRING_A) ||
		                          d->getModelConditionFlags().test(MODELCONDITION_RELOADING_A) ||
		                          d->getModelConditionFlags().test(MODELCONDITION_BETWEEN_FIRING_SHOTS_A));
		Object *t = g_target != INVALID_ID ? TheGameLogic->findObjectByID(g_target) : nullptr;
		say("t=%.1fs %s at %.0f %.0f facing %.0f turret %.0f pitch %.0f%s%s health %.0f | target %s",
		    (frame - g_startFrame) / (Real)LOGICFRAMES_PER_SECOND, o->getTemplate()->getName().str(), o->getPosition()->x, o->getPosition()->y,
		    o->getOrientation() * 180 / PI, turret * 180 / PI, pitch * 180 / PI, moving ? " MOVING" : "", firing ? " FIRING" : "",
		    o->getBodyModule() ? o->getBodyModule()->getHealth() : -1.0f,
		    t ? (t->isEffectivelyDead() ? "dead" : "alive") : (g_target != INVALID_ID ? "destroyed" : "none"));
		if (t && t->getBodyModule())
			say("        target health %.0f / %.0f", t->getBodyModule()->getHealth(), t->getBodyModule()->getMaxHealth());
	}
}


// --- test scenarios (-ra3scenario) -------------------------------------------------------
// A text file, one command per line ('#' at the start of a line or after a space starts a comment):
//   <frame>: <command>        at that logic frame (counted from the scenario's start, frame 0)
//   every <n>: <command>      every n frames
//   faction: <mine> [<enemy>]  (R6.7) the skirmish's factions (with "players:", one for each: Allies Soviet ...)
//   players: <n>               (R7.8 (4)) the skirmish's players (-ra3skirmish; default 2; 1: the local player alone): the local player and n - 1
//                              computers, on the map's first n start positions, each against all others; "p<k>" names
//                              the k-th (p1 the local player, p2 the "enemy")
//   ai: <difficulty> [<personality>]   (R8.2) the computers play (Red Alert 3's skirmish AI: easy, medium, hard,
//                              brutal; the personality an AIPersonalityDefinition, none: one of the side's at random);
//                              "ai p<k>: ..." the k-th player only. Without it they do nothing (the test scenarios)
//   observe: on                (R8.2) the local player only watches (an observer); "players: <n>" computers play, on
//                              the map's first n start positions ("p<k>": the k-th of them, from p2)
//   colors: <c1> <c2> ...      (R11) the players' colours, in the order of "faction:" (the multiplayer colours' numbers,
//                              from 0; default: the local player 0, the k-th computer k)
//   teams: <t1> <t2> ...       (R8.4) the players' teams, in the order of "faction:" (1, 2 ...: those of a team are
//                              allies; 0 or none: each alone)
//   messages: on               (R7.5; or RA3_SCN_MESSAGES=1) the local player's commands (build, place, wall, cancel,
//                              hold, resume, produce, research, sell, repair, rally, stance, ability, protocol, and the
//                              orders move, attackmove, attack, stop, enter, evacuate) go to the logic as GameMessages,
//                              as the interface sends them (GameLogic/RA3Commands.h), and are carried out a frame
//                              later; what place and wall name is named once it is there. The rest, and what is done
//                              to the enemy, stay direct (a test's set-up).
//   <frame>: lua <module>      (R7.5) Data/Lua/<module>.lua gives the player's steps by frame, in the interface's Lua
//                              (see openScenarioModule)
// Commands:
//   spawn <unit> me|enemy|neutral|p<k> <GameObject or engine template> <where> [facing <degrees>] [onwater] [nosolid]
//                                       (M3 item 6, 2026-11-04 by default: a structure goes into the pathfinding map, as
//                                       one a dozer or a construction yard puts down does (BuildAssistant,
//                                       RA3Construction) and one on the map does; nosolid: it is only an object, units
//                                       path through it (as before 2026-11-04); "solid" is still accepted)
//   squad <name> me|enemy|neutral|p<k> <GameObject> <count> <where> [facing <degrees>] [spacing <d>]   (R7.8 (4): that
//                                       many in rows around <where>, <d> apart (default 40): the group <name>,
//                                       "<name>#<n>" each)
//   <unit> move <where>                 <unit> attack <unit2>
//   <unit> attackmove <where>           <unit> stop
//   <unit> attackground <where>         (F3: the force attack on the ground, MSG_DO_FORCE_ATTACK_GROUND: root 9)
//   <unit> move|attackmove <where> facing <degrees>   (F2 part 3: the move dragged to face, MSG_RA3_MOVE_FACING)
//   <unit> heal                         (back to full health)
//   <unit> health <percent>             (damaged down to that much of its full health)
//   <unit> construct <percent>          (as a building under construction; 100 = finished)
//   <unit> condition <MODELCONDITION> [off]   (on the drawable only: what the model shows)
//   <unit> level <0..3>                 (to that veterancy level: regular .. heroic)
//   <unit> experience <points>          (gains that much experience)
//   <unit> upgrade <Upgrade>            (is given that upgrade: RA3_<UpgradeTemplate>; a player upgrade: its player)
//   <unit> stance AGGRESSIVE|GUARD|HOLD_POSITION|HOLD_FIRE   (one its StancesBehavior allows)
//   <unit> voice select|move|attack     (plays the unit's response)
//   <unit> fire <weapon> <unit2>        (fires an engine weapon, e.g. RA3_<WeaponTemplate>, once at once: no range, no aim)
//   <unit> enter <unit2>                (gets into a transport or building)
//   <unit> exit                         (gets out of what it is in)        <unit> evacuate   (lets everyone out)
//   <unit> kill
//   <unit> charge <RA3_SpecialPower>    (R6.8: its power ready now: a superweapon's charge skipped)
//   <unit> ability <RA3_SpecialPower> [<unit2> | <where> [facing <degrees>]]   (uses its ability, if it is ready: a
//                                       toggle, ...; facing: the way a power at a place goes, an airstrike's)
//   <unit> uiability <RA3_SpecialPower> [<unit2> | <where> [facing <degrees>]]   (E114 11-30, messages: on only: as ability, but
//                                       posted as the interface's (RA3Commands::postPower); ability's are the scenario tool's
//                                       (postScenarioPower): under rules 4 a TargetType that does not fit the command is refused
//                                       for these, and (E121 11-30, STP-20) for the interface's too)
//                                       (E133 12-01) ability / uiability at a place: "then <where>" once or more after it (and
//                                       after facing): the places after the first, in the same command (the Surveillance
//                                       Sweep's two, as the interface's TargetCount 2 sends them: rules 4, the power at them
//                                       all, SpecialPowerModuleInterface::ra3DoSpecialPowerAtPoints; GGC_RA3_SWEEP_PATHLINE_OLD=1:
//                                       the first only)
//   play <audio event>                  (not tied to a unit)
//   probe <where>                       (the ground height there, and the water's if it is under water)
//   query <unit> <unit2> [<tag>]        (R11.2: a "[ra3matrix]" line: can it attack the other, by the player's order and
//                                       by its AI, the weapon it would choose, its estimate and range, ... (matrix.py))
//   anchor <where>                      (from now on "start" in a <where> means that point: a test's place on the map)
//   fx <Red Alert 3 FXList> <where> [to <x> <y>]   (its particles, sounds, view shakes: for the eye; to: its target, 10
//                              above the ground there: the nuggets that UseTarget, the Tesla bolts)
//   movie <name>                        (a Red Alert 3 movie over the game)
//   select <unit>     camera <unit> | <where>     report <unit> [<unit> ...]
//   uibox <unit> [<unit> ...]          (the local player draws a box that has their places in it, and nobody else's)
//   uimove <unit> <where>              (P-F PF-10: the unit selected, the local player's click on the ground there as the
//                                       interface takes it (CommandTranslator: a move; under rules 4 refused when nobody
//                                       selected reaches it); "[ra3scenario] uimove ...: issued <message> | refused")
//   ordermode <0 | 1 | 2 | 3>          (the local player's orders from now on: at once, behind what is ordered, into a plan; 3: the plan
//                                       dropped. As RA3Plan sends it: MSG_RA3_ORDER_MODE)
//   uimoveclient <unit> <where>        (E161 12-06, PT6-8: as uimove, asked as the interface asks it, outside the logic's update
//                                       (GameLogic's in-update flag off while it asks; the logic's own queries before and after as
//                                       ever): "[ra3scenario] uimoveclient ...: issued <message> | refused")
//   reveal                              (R7.8 (4): the local player sees the whole map from now on)
//   expect <unit> health <|<=|=|>=|> <value>
//   expect <unit> healthpct <|<=|=|>=|> <percent>   (bridges, commit 4: of its full health; B8's 66.67)
//   expect <unit> facing = <degrees>             (R10.11: within 2 degrees)
//   expect <unit> level <|<=|=|>=|> <0..3>       expect <unit> experience <|<=|=|>=|> <points>
//   expect <unit> crusher | crushable <|<=|=|>=|> <level>   (now: with ExtraCrushLevels, R5.10)
//   expect <unit> weapon | noweapon <RA3_WeaponTemplate>    (one of its slots has it now, or none)
//   expect <unit> dead | alive | moving | still | water | land | airborne | grounded
//   expect <unit> gone | here                (no more / still there, dead or not: a slow death, R5.11)
//   expect objects <GameObject>[+<GameObject>...] <|<=|=|>=|> <n>   (how many there are now: the wrecks deaths leave, R5.11)
//   expect <unit> disabled [EMP|HELD|PARALYZED|...] | enabled
//   expect <unit> modified | unmodified <AttributeModifier>
//   expect <unit> condition | nocondition <MODELCONDITION>[|<MODELCONDITION>...]   (its model condition now; with "A|B":
//                                       condition: any of them set, nocondition: none of them)
//   expect <unit> inside <unit2> | outside              (in a transport or building, or not)
//   expect <unit> passengers <|<=|=|>=|> <count>         (how many are in it)
//   expect <unit> owner me|enemy|neutral
//   expect <unit> ready | notready <RA3_SpecialPower>    (its ability can be used now)
//   expect <unit> status | nostatus <STATUS>            (Red Alert 3's name: for its weapons, or the engine's)
//   expect <unit> selected | notselected                (by the local player, now)
//   expect <unit> locomotorset <SET_NORMAL | SET_NORMAL_UPGRADED | ...>   (the set it moves with now)
//   expect <unit> canenter | cannotenter <unit2>         (whether it may get into that now)
//   expect <unit> uimove <where> issued | refused      (P-F PF-10: the unit selected, the interface's cursor for a move there:
//                                                        a move's, or the forbidden one)
//   expect <unit> uimoveclient <where> issued | refused   (E161 12-06, PT6-8: as expect uimove, asked outside the logic's update)
//   expect <unit> touches | nottouches <unit2>           (R11.5 (5): whether their geometries meet now, all their shapes)
//   expect <unit> radius <|<=|=|>=|> <value>             (R11.5 (5): its bounding circle)
//   expect <squad> members <|<=|=|>=|> <n>               (1.3.2: how many members of an infantry squad are alive)
//   expect <squad> formed [<distance>]                   (1.3.2: each member within that (15) of its place in the
//                                                        formation, around the squad as it stands)
//   money <amount> [enemy]              (R6.1: the local player's money, or the enemy's, set to that)
//   expect money [enemy] <|<=|=|>=|> <value>
//   expect store [enemy] <|<=|=|>=|> <n>   (E257 12-14, TEST-ONLY: how many template names the player's Red Alert 3 store holds now)
//   mark power [enemy]                  (R6.2: from now on "expect power" counts from here)
//   expect power [enemy] produced | consumed | balance <|<=|=|>=|> <value>   (R6.2: since "mark power")
//   expect power [enemy] low | enough   (R6.2: it uses more than it makes, or not)
//   find <unit> <GameObject> <where>    (R6.1: names the one of them nearest that place: the map's, another's making)
//   list <GameObject>                   (R6.1: where each of them is)
//   <unit> ore <trips>                  (R6.1: an ore mine with that many trips left; 0: empty)
//   <unit> cargo <value>                (E82 11-29, MT-9; a test's cheat: a miner's load set to one box worth that much; 0: none)
//   expect <unit> ore <|<=|=|>=|> <trips>    expect <unit> cargo <|<=|=|>=|> <value>   (a miner's load now)
//   expect <unit> mining | notmining    (R6.1: a miner at work: going to or at a mine or a refinery)
//   <factory> produce <GameObject> [count]   (R6.3: queued as a player would: its command set, prerequisites, money)
//   <factory> rally <where>             (R6.3: where what it makes goes)
//   expect <factory> queue <|<=|=|>=|> <n>   (R6.3: what it has in its production queue)
//   expect <unit> stance GUARD|AGGRESSIVE|HOLD_POSITION|HOLD_FIRE   (R6.3: a unit's, or a factory's stance now)
//   expect <unit> fsm <path>            (E47 11-24: its machine's path, SageFsm::describeObject, is that one or begins with
//                                       it and ">": "5:94", "7:1>86")
//   expect <unit> dropped <|<=|=|>=|> <n>   (E47: how many of its commands the repeated-command filter dropped so far)
//   expect <unit> remembered none|some|ability|idle|move|<n>   (E47: the repeated-command filter's memory now: none =
//                                       forgotten; ability = our command 85; idle / move = AICMD_IDLE / _MOVE_TO_POSITION)
//   <yard> build <building>             (R6.4: a construction yard builds it: queue, command, prerequisites, money)
//   <yard> place <name> <building> <where> [facing <degrees>]   (R6.4: puts the built one down: it unpacks there)
//   expect <yard> construct <building> none|building|held|ready     expect <unit> constructed <|<=|=|>=|> <percent>
//   <yard or factory> hold|resume <building, unit or upgrade>   (R6.10 (3): building or making the first of them on
//                                       hold, or not)
//   expect <factory> making <unit or upgrade> <|<=|=|>=|> <percent>   (R6.10 (3): how far the first of them is; -1 none)
//   expect <unit> spotted|unspotted       (12-24: the local player sees it, through the fog too; seen: the ground where it is)
//   expect <unit> maxhealth|vision|shroud|range [<weapon>] <|<=|=|>=|> <value>   (R6.10 (4): full health, vision and
//                                       shroud clearing ranges, a weapon's range, with its attribute modifiers)
//   expect <unit> modifier <ATTRIBUTE> <|<=|=|>=|> <value>   (R6.10 (4): its active attribute modifiers' product)
//   expect <unit> shield <|<=|=|>=|> <value>   (multi-game 1.3.15: what its force field has now; -1: it has none)
//   expect <unit> topspeed <|<=|=|>=|> <value>   (R6.10 (4): the top speed of its measurement so far)
//   expect <unit> distance <unit2> | <where> <|<=|=|>=|> <value>   (R6.3: or from a place)
//   expect <unit> height <|<=|=|>=|> <value>   (above the ground, or the sea where there is water)
//   expect <unit> table | tableskew <|<=|=|>=|> <degrees>   (E169 12-06, tbl47: its dock's turntable as drawn now, in (-180, 180];
//                                       tableskew: how far it is off the nearest half turn, 0..90; -999 without a turntable)
//   expect <unit> speed <|<=|=|>=|> <value>    (the mean speed of its measurement so far, units per second)
//   expect <unit> shots <|<=|=|>=|> <value>    (the shots of its measurement so far)
//   expect <unit> shotlag | shotframe <|<=|=|>=|> <value>   (E192 12-07, FIRE_ROUND: of its measurement's shots, the largest distance
//                                                from where it was at a shot to where it was at that frame's end; its last shot's frame)
//   expect <unit> moved | displacement <|<=|=|>=|> <value>   (of its measurement so far: the way it went; how far it
//                                                (straight) from where it was)
//   measure <unit> [vs <unit2>]         (from now on: its movement, turning, shots and the damage unit2 takes)
//   radarjam|radarhack <seconds>        (12-24) the player's radar taken, or stopped, as by an enemy's power; expect radarhacked|radarfree
//   measure <unit> report               (one "[ra3measure]" line: speeds, turn rate, shot intervals, damage)
//   quit
// <where> is "at <x> <y>" or "near <unit>|start <dx> <dy>" (start: the local player's first unit).
//   group <name> <GameObject>[+<GameObject>...] [enemy]   (R6.10: all of them the player has now: "<name> <order>",
//                                       "report <name>", "<name>#<n>" the n-th)
//   cells <x0> <y0> <x1> <y1>           (R6.10: the pathfinder's cells there: clear, water, cliff, structure)
// <unit> is a name given by spawn, or "all" (every unit the scenario spawned for the local player), or "everyone"
// (every unit it spawned: e.g. "everyone stance HOLD_FIRE", so that only the scenario's orders fire).
// The GameObjects named by spawn are imported at start-up (engine templates are used as they are).
// Results go to stderr as "[ra3scenario]" lines; the last one sums up the expectations.
struct ScnCommand;
UnsignedInt scenarioToLogic(UnsignedInt f);
UnsignedInt logicToScenario(UnsignedInt t);
void runLuaStepAt(UnsignedInt t);

struct ScnCommand
{
	UnsignedInt frame = 0;
	UnsignedInt every = 0;      // > 0: repeated
	std::vector<std::string> words;
	int line = 0;
};

struct Scenario
{
	bool loaded = false;
	UnsignedInt timebase = 30;  // (R11.5 (6)) the frames a second its frame numbers count: 30, unless "timebase: <n>"
	bool started = false;
	bool finished = false;
	UnsignedInt start = 0;
	std::vector<ScnCommand> commands;
	std::map<std::string, ObjectID> units;
	std::map<std::string, std::vector<ObjectID> > groups;   // (R6.10) "group": what a player made, by kind
	std::map<std::string, const ThingTemplate *> kinds;  // (R5.12) what each is (its sounds, once it is gone)
	std::map<std::string, bool> mine;
	Int powerMark[2][2] = {};   // (R6.2) "mark power": what me / the enemy made and used then
	Int rankPointsMark[2] = {}; // (R6.7) "mark rankpoints": my / the enemy's rank points then
	bool anchored = false;      // anchor: "start" is this point (R3.12)
	Coord3D anchor = {0, 0, 0};
	unsigned passed = 0, failed = 0;
	std::vector<std::string> factions;   // (R6.7) "faction: <mine> [<enemy>]" (Allies, Soviet, Japan): else random
	int players = 0;                     // (R7.8 (4)) "players: <n>": the skirmish's (0: two)
	// (R8.2) "ai: <difficulty> [<personality>]", "ai p<k>: ...": how the computers play (none: passive, as before);
	// by slot (0: all)
	std::map<int, std::pair<int, std::string> > ai;
	std::string challenge;               // "challenge: Scenario_08": the skirmish is that Commander's Challenge of Uprising
	bool observe = false;                // (R8.2) "observe: on": the local player watches; the players are all computers
	std::vector<int> teams;              // (R8.4) "teams: 1 2 1 2 ...": the players' teams (none, 0: each alone)
	std::vector<int> colors;             // (R11) "colors: 3 0 ...": the players' colours (none: 0, 1, 2 ...)
	std::vector<int> starts;             // (test9) "starts: 1 0 ...": the players' start positions (none: 0, 1, 2 ...)
	std::map<int, std::string> originals;   // (test9) "original p<k>: <file>": the k-th player's orders (a human then)
	// (R7.5) "messages: on" (or RA3_SCN_MESSAGES=1): the local player's commands go to the logic as GameMessages
	// (GameLogic/RA3Commands.h), as the interface sends them, and are carried out a frame later
	bool messages = false;
	struct Pending
	{
		std::string name;
		const ThingTemplate *what = nullptr;
		Coord3D at = {0, 0, 0};
		UnsignedInt posted = 0;
	};
	std::vector<Pending> pendingNames;   // (R7.5) placed by a message: named once they are there
	int luaSteps = -2;          // (R7.5) "lua <module>": its table of steps by frame (a registry reference; -2: none)
	ScnCommand luaCommand;      // (that line: the steps' expectations are its)
};
Scenario g_scn;

/// (R11.5 (6)) a frame number of the scenario's timebase as a logic frame (rounded down), and the first frame of the
/// timebase a logic frame stands for (rounded up)
UnsignedInt scenarioToLogic(UnsignedInt f)
{
	return (UnsignedInt)(((unsigned long long)f * (UnsignedInt)LOGICFRAMES_PER_SECOND) / g_scn.timebase);
}
UnsignedInt logicToScenario(UnsignedInt t)
{
	const unsigned long long fps = (UnsignedInt)LOGICFRAMES_PER_SECOND;
	return (UnsignedInt)(((unsigned long long)t * g_scn.timebase + fps - 1) / fps);
}

/// (R5.12) the sounds asked for since the scenario began (expect <unit> sound): what the engine asks the audio for,
/// before it decides whether it is heard (TheAudioRequestObserver). A sound asked for again on the next frame is the
/// same one (the engine asks for looping ambient sounds every frame until they play: Drawable::updateDrawable).
/// GGC_RA3_SOUNDS=1: each in the log.
/// (E6, the coordinator 11-16) the name a std::string of its own: as AsciiString copies (up to 100000 here) one sound's
/// shared buffer passed AsciiString's 16-bit count (65535) in a long game (ai6v6, "JAP_JetTengu_WeaponFire"), wrapped to 0
/// and was freed while still in use (c60's ai6v6_b1 crash). Compared as before (_stricmp: AsciiString::compareNoCase)
struct SoundHeard
{
	UnsignedInt t;
	ObjectID unit;
	std::string name;
};
std::vector<SoundHeard> g_heard;
/// (R5.13) an object that jumps far in a frame: where from and to, and the code that moved it (return addresses:
/// ~/tools/symbolize.sh) -- GGC_RA3_JUMPS=<distance> (1: 100)
void objectJumped(const Object *obj, const Coord3D &from)
{
	void *frames[16] = {};
	const USHORT n = CaptureStackBackTrace(1, 16, frames, nullptr);
	const uintptr_t base = (uintptr_t)GetModuleHandle(nullptr);
	char stack[16 * 20] = "";
	for (USHORT i = 0; i < n; ++i)
	{
		char b[24];
		snprintf(b, sizeof(b), " +%llx", (unsigned long long)((uintptr_t)frames[i] - base));
		strncat(stack, b, sizeof(stack) - strlen(stack) - 1);
	}
	fprintf(stderr, "[ra3jump] frame %u %s %u from %.1f %.1f to %.1f %.1f:%s\n", TheGameLogic ? TheGameLogic->getFrame() : 0,
	        obj->getTemplate()->getName().str(), (unsigned)obj->getID(), from.x, from.y, obj->getPosition()->x, obj->getPosition()->y,
	        stack);
}

/// (R5.12) Red Alert 3's audio events with nothing to play (empty in its data: a Multisound's part that is silent there too)
std::set<std::string> g_silentAudio;
std::map<std::pair<std::string, ObjectID>, UnsignedInt> g_heardLast;

void soundRequested(const AudioEventRTS *e)
{
	static const bool log = getenv("GGC_RA3_SOUNDS") && getenv("GGC_RA3_SOUNDS")[0] == '1';
	const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	ObjectID unit = const_cast<AudioEventRTS *>(e)->getObjectID();
	// (a sound of a drawable: its object's)
	if (unit == INVALID_ID && e->getOwnerType() == OT_Drawable && TheGameClient)
		if (const Drawable *d = TheGameClient->findDrawableByID(const_cast<AudioEventRTS *>(e)->getDrawableID()))
			if (d->getObject())
				unit = d->getObject()->getID();
	bool again = false;
	if (g_scn.started && !g_scn.finished)
	{
		UnsignedInt &last = g_heardLast[std::make_pair(std::string(e->getEventName().str()), unit)];
		again = last != 0 && last + 1 >= frame;
		last = frame;
		if (!again && g_heard.size() < 100000)
			g_heard.push_back({frame - g_scn.start, unit, std::string(e->getEventName().str())});
	}
	if (again)
		return;
	if (log)
	{
		const Object *o = unit != INVALID_ID && TheGameLogic ? TheGameLogic->findObjectByID(unit) : nullptr;
		fprintf(stderr, "[ra3sound] frame %u %s%s%s\n", frame, e->getEventName().str(), o ? " by " : "",
		        o ? o->getTemplate()->getName().str() : "");
	}
}

/// (R6.8 (2)) the announcements asked for (played FALSE) and played since the scenario began (expect eva / evaasked):
/// GGC_RA3_EVA=1, each in the log
struct EvaHeard
{
	UnsignedInt t;
	std::string name;	///< (E6, 11-16) a std::string of its own, as SoundHeard's
	Bool played;
};
std::vector<EvaHeard> g_eva;

void evaHeard(const AsciiString &name, Bool played)
{
	static const bool log = getenv("GGC_RA3_EVA") && getenv("GGC_RA3_EVA")[0] == '1';
	const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	if (g_scn.started && !g_scn.finished && g_eva.size() < 100000)
		g_eva.push_back({frame - g_scn.start, std::string(name.str()), played});
	if (log)
		fprintf(stderr, "[ra3eva] frame %u %s %s%s\n", frame, played ? "plays" : "asked", name.str(),
		        !played && TheEva && !RA3Eva::get()->hasRA3Event(name) ? " (no such announcement)" : "");
}

/// (1.1.5) the game's INI files (Command & Conquer 3's, Kane's Wrath's data\ini\...) from its archives only: RA3Base's
/// own Data\INI (the engine's GameData.ini...) are loose files of the same names, which the file system finds first
struct GameArchiveFiles : public Sage::FileSource
{
	bool read(const std::string &path, std::vector<uint8_t> &out) override
	{
		File *f = TheSageAssetManager ? TheSageAssetManager->openGameFile(path.c_str(), File::READ | File::BINARY) : nullptr;
		if (!f && TheArchiveFileSystem)
			f = TheArchiveFileSystem->openFile(path.c_str(), File::READ | File::BINARY, 0);
		if (f == nullptr)
			return false;
		const Int size = f->size();
		out.resize(size > 0 ? static_cast<size_t>(size) : 0);
		const bool ok = size <= 0 || f->read(out.data(), size) == size;
		f->close();
		return ok;
	}
};

/// (R6.8 (2)) Red Alert 3's announcements (EvaEvent, Sage::readEvaEvents: Priority, TimeBetweenEvents, ExpirationTime,
/// QuietTime, TimeToWaitBeforePlaying (seconds), SideSound {Sound, Side}, OtherEvaEventToBlock), and the ones Red Alert 3
/// makes for the engine's messages (MiscEvaEvents: +4 LowPower, +12 BuildingStolen, +48 CannotBuildDueToFunds, +84
/// UpgradeComplete, +88 BuildingBeingStolen, +96 BeaconPlacedAlly, EvaEventRefs; the same in Tiberian Twilight).
/// (1.1.5) Command & Conquer 3's and Kane's Wrath's are in data\ini\eva.ini (Sage::readEvaIni)
void importEvaEvents()
{
	if (!TheEva || !TheSageAssetManager)
		return;
	TheRA3EvaObserver = &evaHeard;
	auto frames = [](float seconds) { return (UnsignedInt)std::max(0.0f, roundf(seconds * LOGICFRAMES_PER_SECOND)); };
	std::vector<std::string> notes;
	std::vector<Sage::EvaEventData> defs = Sage::readEvaEvents(TheSageAssetManager->database(),
		[](const char *type, uint32_t id) { return TheSageAssetManager->find(Sage::hash(type), id); }, &notes);
	const bool iniGame = Sage::currentGame() == Sage::Game::TiberiumWars || Sage::currentGame() == Sage::Game::KanesWrath;
	const bool fromIni = iniGame && defs.empty();
	if (fromIni)
	{
		std::string defaults, text;
		GameArchiveFiles files;
		Sage::readGameIni(files, "data\\ini\\default\\eva.ini", defaults);
		if (!Sage::readGameIni(files, "data\\ini\\eva.ini", text))
			say("announcements: %s has no data\\ini\\eva.ini", Sage::gameName(Sage::currentGame()));
		defs = Sage::readEvaIni(defaults, text, &notes);
	}
	for (const std::string &n : notes)
		say("announcements: %s", n.c_str());
	unsigned events = 0, sides = 0;
	for (const Sage::EvaEventData &e : defs)
	{
		RA3EvaCheckInfo *info = RA3Eva::get()->newRA3Event(AsciiString(e.name.c_str()));
		if (!info)
			continue;
		info->m_priority = std::max(0, e.priority) + 1;   // (the engine plays only priorities above 0)
		info->m_framesBetweenChecks = frames(e.timeBetween);
		info->m_framesToExpire = std::max(1u, frames(e.expiration));
		info->m_framesQuiet = frames(e.quiet);
		info->m_framesToWait = frames(e.wait);
		info->m_timeBetween = e.timeBetween;
		info->m_expiration = e.expiration;
		info->m_quiet = e.quiet;
		info->m_wait = e.wait;
		for (const auto &ss : e.sideSounds)
		{
			EvaSideSounds side;
			side.m_side = ss.first.c_str();
			side.m_soundNames.push_back(AsciiString(ss.second.c_str()));
			info->m_evaSideSounds.push_back(side);
			++sides;
		}
		for (const std::string &b : e.blocks)
			info->m_ra3Blocks.push_back(AsciiString(b.c_str()));
		++events;
	}
	std::string mapped;
	if (fromIni)
	{
		// (1.1.5) the engine's messages: the events of the same names (as Red Alert 3's MiscEvaEvents names its fields)
		static const struct { const char *event; EvaMessage message; } MAP[] = {
			{"LowPower", EVA_LowPower}, {"BuildingStolen", EVA_BuildingStolen}, {"CannotBuildDueToFunds", EVA_InsufficientFunds},
			{"UpgradeComplete", EVA_UpgradeComplete}, {"BuildingBeingStolen", EVA_BuildingBeingStolen},
			{"BeaconPlacedAlly", EVA_BeaconDetected}};
		for (const auto &e : MAP)
			if (RA3Eva::get()->hasRA3Event(AsciiString(e.event)))
			{
				RA3Eva::get()->setRA3Event(e.message, AsciiString(e.event));
				mapped += std::string(" ") + Eva::messageToName(e.message).str() + "=" + e.event;
			}
		for (const char *e : {"AllyDefeated", "EnemyDefeated", "LocalPlayerDefeated", "LocalPlayerVictorious", "ObservedPlayerDefeated", "BuildQueuePausedDueToFunds"})
			if (RA3Eva::get()->hasRA3Event(AsciiString(e)))
			{
				RA3Eva::get()->setRA3Misc(AsciiString(e), AsciiString(e));
				mapped += std::string(" ") + e;
			}
	}
	for (const Sage::Asset *m : TheSageAssetManager->database().all(Sage::hash("MiscEvaEvents")))
	{
		static const struct { uint32_t off; EvaMessage message; } MAP[] = {
			{4, EVA_LowPower}, {12, EVA_BuildingStolen}, {48, EVA_InsufficientFunds}, {84, EVA_UpgradeComplete},
			{88, EVA_BuildingBeingStolen}, {96, EVA_BeaconDetected}};
		for (const auto &e : MAP)
			if (const Sage::Asset *ev = m->size >= e.off + 4 ? m->reference(e.off) : nullptr)
			{
				RA3Eva::get()->setRA3Event(e.message, AsciiString(ev->instanceName()));
				mapped += std::string(" ") + Eva::messageToName(e.message).str() + "=" + ev->instanceName();
			}
		// (R6.9 (1)) its other events, by their names: +20 AllyDefeated, +24 EnemyDefeated, +28 LocalPlayerDefeated,
		// +32 LocalPlayerVictorious, +100 ObservedPlayerDefeated
		static const struct { uint32_t off; const char *event; } MISC[] = {
			{20, "AllyDefeated"}, {24, "EnemyDefeated"}, {28, "LocalPlayerDefeated"}, {32, "LocalPlayerVictorious"},
			{40, "BuildQueuePausedDueToCPLimit"}, {44, "BuildQueuePausedDueToFunds"},	// (7BA770, 70F440)
			{64, "NewMissionObjective"}, {68, "CompletedMissionObjective"}, {72, "NewBonusObjective"}, {76, "CompletedBonusMissionObjective"},	// (0x4DFB30)
			{92, "BeaconPlacedPlayer"}, {96, "BeaconPlacedAlly"},	// (539690)
			{100, "ObservedPlayerDefeated"}};
		for (const auto &e : MISC)
			if (const Sage::Asset *ev = m->size >= e.off + 4 ? m->reference(e.off) : nullptr)
			{
				RA3Eva::get()->setRA3Misc(AsciiString(e.event), AsciiString(ev->instanceName()));
				mapped += std::string(" ") + e.event + "=" + ev->instanceName();
			}
		// (0x539600: +156) an order's beacon, by its kind
		if (Sage::isRedAlert3Family())
			for (const Sage::TokenObject &beacon : Sage::TokenObject::root(*m).list("AIBeaconTypeSettings"))
				if (const Sage::Asset *ev = beacon.asset() ? beacon.asset()->reference(beacon.offset("PlacedEvent")) : nullptr)
				{
					AsciiString event;
					event.format("AIBeaconPlaced%d", beacon.getInt("BeaconType", -1));
					RA3Eva::get()->setRA3Misc(event, AsciiString(ev->instanceName()));
				}
		break;
	}
	say("announcements: %u (%u sounds by side); for the engine's:%s", events, sides, mapped.empty() ? " none" : mapped.c_str());
	if (TheRauAssetManager != nullptr && Sage::isDualRauMode())
	{
		Sage::ScopedGame sg(TheRauAssetManager->game());
		std::vector<std::string> rauNotes;
		std::vector<Sage::EvaEventData> rauDefs = Sage::readEvaEvents(TheRauAssetManager->database(),
			[](const char *type, uint32_t id) { return TheRauAssetManager->find(Sage::hash(type), id); }, &rauNotes);
		unsigned rauEvents = 0, rauSides = 0;
		for (const Sage::EvaEventData &e : rauDefs)
		{
			RA3EvaCheckInfo *info = RA3Eva::get()->findRA3Event(AsciiString(e.name.c_str()));
			if (!info)
			{
				info = RA3Eva::get()->newRA3Event(AsciiString(e.name.c_str()));
				if (!info)
					continue;
				info->m_priority = std::max(0, e.priority) + 1;
				info->m_framesBetweenChecks = frames(e.timeBetween);
				info->m_framesToExpire = std::max(1u, frames(e.expiration));
				info->m_framesQuiet = frames(e.quiet);
				info->m_framesToWait = frames(e.wait);
				info->m_timeBetween = e.timeBetween;
				info->m_expiration = e.expiration;
				info->m_quiet = e.quiet;
				info->m_wait = e.wait;
				for (const std::string &b : e.blocks)
					info->m_ra3Blocks.push_back(AsciiString(b.c_str()));
				++rauEvents;
			}
			for (const auto &ss : e.sideSounds)
			{
				EvaSideSounds side;
				side.m_side = (std::string("RAU") + ss.first).c_str();
				side.m_soundNames.push_back(AsciiString(ss.second.c_str()));
				info->m_evaSideSounds.push_back(side);
				++rauSides;
			}
		}
		say("announcements (dual RAU): %u new events, %u RAU side sounds", rauEvents, rauSides);
	}
}

/// (R5.12) a unit's sound by its kind: one of its named sounds (UnitSpecificSounds: VoiceSelectUnderFire,
/// SoundCrushing...), one of the engine's fields (VoiceSelect...), else the audio event of that name
AsciiString unitSound(const ThingTemplate *tt, const std::string &kind)
{
	if (tt)
	{
		const AudioEventRTS *named = tt->getPerUnitSound(AsciiString(kind.c_str()));
		if (named && !named->getEventName().isEmpty())
			return named->getEventName();
		const AudioEventRTS *field = kind == "VoiceSelect" ? tt->getVoiceSelect() : kind == "VoiceMove" ? tt->getVoiceMove()
		                             : kind == "VoiceAttack" ? tt->getVoiceAttack() : kind == "VoiceAttackAir" ? tt->getVoiceAttackAir()
		                             : kind == "VoiceGuard" ? tt->getVoiceGuard() : kind == "VoiceFear" ? tt->getVoiceFear()
		                             : kind == "VoiceCreated" ? tt->getVoiceCreated() : kind == "VoiceTaskComplete" ? tt->getVoiceTaskComplete()
		                             : kind == "VoiceEnter" ? tt->getVoiceEnter() : kind == "VoiceGarrison" ? tt->getVoiceGarrison()
		                             : nullptr;
		if (field)
			return field->getEventName();
		if (kind.compare(0, 5, "Voice") == 0 || kind.compare(0, 5, "Sound") == 0)
			return AsciiString();
	}
	return AsciiString(kind.c_str());
}

/// what a unit does (measure): to compare with what Red Alert 3's data says (R5). Reads only.
struct Measure
{
	ObjectID unit = INVALID_ID, target = INVALID_ID;
	UnsignedInt start = 0, frames = 0;
	Coord3D first, last;                    // where it was when the measurement began; last frame
	Real lastAngle = 0;
	bool haveLast = false;
	Real moved = 0, topStep = 0;            // distance in the plane; the top speed, a frame's (R5.13: over 10 frames going straight)
	std::vector<Coord3D> trail;             // (R5.13) where it was the last 10 frames
	std::vector<Real> trailTurn;            // and how far it turned each of them
	UnsignedInt movingFrames = 0;
	Real turned = 0, topTurn = 0;           // radians
	UnsignedInt turningFrames = 0;
	UnsignedInt lastShot[RA3_WEAPONSLOT_COUNT] = {};
	std::vector<UnsignedInt> shots;         // logic frames of the shots (any weapon)
	std::vector<UnsignedInt> slotShots[RA3_WEAPONSLOT_COUNT]; // (R5.13) and of each slot's
	Real firstShotDistance = -1;
	Real lastHealth = -1, damage = 0;       // the target's
	std::vector<Real> hitAmounts;           // (R5.13) each hit's
	unsigned hits = 0;
	Int targetDied = -1;                    // frame (from the start) the target died
	Real maxShotLag = -1;                   // (E192 12-07, FIRE_ROUND test aid) the largest distance from where it was at a shot
	                                        // (Weapon::ra3LastShotFrom) to where it was at that frame's end (-1: none yet)
	UnsignedInt lastShotAt = 0;             // and the logic frame of its last shot
};
std::map<std::string, Measure> g_measures;

void scn(const char *fmt, ...)
{
	char buf[2048];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	DEBUG_LOG(("[ra3scenario] %s", buf));
	fprintf(stderr, "[ra3scenario] %s\n", buf);
	fflush(stderr);
}

std::vector<std::string> splitWords(const std::string &s)
{
	std::vector<std::string> out;
	std::string cur;
	for (char c : s)
	{
		if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
		{
			if (!cur.empty())
				out.push_back(cur);
			cur.clear();
		}
		else
			cur += c;
	}
	if (!cur.empty())
		out.push_back(cur);
	return out;
}

/// (R7.5) a command message the logic refused
void commandRefused(const char *text)
{
	scn("t=%u %s", TheGameLogic && g_scn.started ? TheGameLogic->getFrame() - g_scn.start : 0u, text);
}

bool loadScenario(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f)
	{
		scn("cannot open %s", path);
		return false;
	}
	char line[1024];
	int n = 0;
	while (fgets(line, sizeof(line), f))
	{
		++n;
		std::string s = line;
		// (R10.11) a comment's '#' starts the line or follows a space: "<group>#<n>" is a unit
		size_t hash = s.find('#');
		while (hash != std::string::npos && hash > 0 && s[hash - 1] != ' ' && s[hash - 1] != '\t')
			hash = s.find('#', hash + 1);
		if (hash != std::string::npos)
			s.erase(hash);
		const size_t colon = s.find(':');
		if (colon == std::string::npos)
		{
			if (!splitWords(s).empty())
				scn("line %d: no '<frame>:' in front", n);
			continue;
		}
		ScnCommand c;
		c.line = n;
		std::vector<std::string> head = splitWords(s.substr(0, colon));
		// (R6.7) the factions of the skirmish: "faction: Allies Soviet" (mine, the enemy's)
		if (head.size() == 1 && head[0] == "faction")
		{
			g_scn.factions = splitWords(s.substr(colon + 1));
			continue;
		}
		// (R7.8 (4)) "players: 12": the skirmish's players
		if (head.size() == 1 && head[0] == "players")
		{
			const std::vector<std::string> v = splitWords(s.substr(colon + 1));
			g_scn.players = v.empty() ? 0 : atoi(v[0].c_str());
			continue;
		}
		// (R8.2) "ai: hard [1SovietBalanced]", "ai p3: brutal": how the computers play
		if (!head.empty() && head[0] == "ai" && head.size() <= 2)
		{
			const std::vector<std::string> v = splitWords(s.substr(colon + 1));
			const int level = v.empty() ? -1 : RA3AI::difficultyByName(v[0].c_str());
			int slot = 0;
			if (head.size() == 2)
				slot = head[1].size() > 1 && head[1][0] == 'p' ? atoi(head[1].c_str() + 1) - 1 : -1;
			if (level < 0 || slot < 0)
				scn("line %d: ai: <easy|medium|hard|brutal> [<personality>], ai p<k>: ...", n);
			else
				g_scn.ai[slot] = std::make_pair(level, v.size() > 1 ? v[1] : std::string());
			continue;
		}
		// (R11) "colors: 3 0": the players' colours, in the order of "faction:"
		if (head.size() == 1 && head[0] == "colors")
		{
			g_scn.colors.clear();
			for (const std::string &w : splitWords(s.substr(colon + 1)))
				g_scn.colors.push_back(atoi(w.c_str()));
			continue;
		}
		// (R8.4) "teams: 1 1 2 2": the players' teams, in the order of "faction:"
		if (head.size() == 1 && head[0] == "teams")
		{
			g_scn.teams.clear();
			for (const std::string &w : splitWords(s.substr(colon + 1)))
				g_scn.teams.push_back(atoi(w.c_str()));
			continue;
		}
		// "challenge: Scenario_08": the game counts as that Commander's Challenge (its map, players and teams are not set)
		if (head.size() == 1 && head[0] == "challenge")
		{
			const std::vector<std::string> v = splitWords(s.substr(colon + 1));
			g_scn.challenge = v.empty() ? std::string() : v[0];
			continue;
		}
		// (R8.2) "observe: on": the local player watches
		if (head.size() == 1 && head[0] == "observe")
		{
			const std::vector<std::string> v = splitWords(s.substr(colon + 1));
			g_scn.observe = !v.empty() && v[0] == "on";
			continue;
		}
		// (R11.5 (6)) "timebase: 15": its frame numbers are frames of that many a second (default 30: the scenarios
		// written while the logic ran at 30; they are turned into logic frames, Red Alert 3's 15 a second)
		if (head.size() == 1 && head[0] == "timebase")
		{
			const std::vector<std::string> v = splitWords(s.substr(colon + 1));
			if (!v.empty() && atoi(v[0].c_str()) > 0)
				g_scn.timebase = (UnsignedInt)atoi(v[0].c_str());
			continue;
		}
		// (V1) "original: <orders file>": an original replay's orders for the local player (tools/ra3/ra3orig.py,
		// Common/RA3OriginalReplay.h)
		if (head.size() == 1 && head[0] == "original")
		{
			const std::vector<std::string> v = splitWords(s.substr(colon + 1));
			if (!v.empty())
				RA3OriginalReplay::load(v[0].c_str(), nullptr);
			continue;
		}
		// (test9) "original p2: <orders file>": another player's orders from the same replay (two humans); that slot is a
		// human's (no computer plays it), his orders go as his messages
		if (head.size() == 2 && head[0] == "original" && head[1].size() > 1 && head[1][0] == 'p')
		{
			const std::vector<std::string> v = splitWords(s.substr(colon + 1));
			const int k = atoi(head[1].c_str() + 1);
			if (!v.empty() && k >= 2)
			{
				g_scn.originals[k - 1] = v[0];
				RA3OriginalReplay::loadFor(k - 1, v[0].c_str(), nullptr);
			}
			else
				scn("line %d: original p<k>: <orders file> (k from 2)", n);
			continue;
		}
		// (test9) "starts: 1 0": the players' start positions, in the order of "faction:" (as the original replay's slots)
		if (head.size() == 1 && head[0] == "starts")
		{
			g_scn.starts.clear();
			for (const std::string &w : splitWords(s.substr(colon + 1)))
				g_scn.starts.push_back(atoi(w.c_str()));
			continue;
		}
		// (R7.5) "messages: on": the player's commands as GameMessages
		if (head.size() == 1 && head[0] == "messages")
		{
			const std::vector<std::string> v = splitWords(s.substr(colon + 1));
			g_scn.messages = !v.empty() && v[0] == "on";
			continue;
		}
		if (head.size() == 2 && head[0] == "every")
			c.every = (UnsignedInt)atoi(head[1].c_str());
		else if (head.size() == 1)
			c.frame = (UnsignedInt)atoi(head[0].c_str());
		else
		{
			scn("line %d: '%s' is not a frame", n, s.substr(0, colon).c_str());
			continue;
		}
		c.words = splitWords(s.substr(colon + 1));
		if (!c.words.empty())
			g_scn.commands.push_back(c);
	}
	fclose(f);
	// (R11.5 (6)) the frame numbers as logic frames, rounded up (those on the same logic frame run in the file's order)
	if (g_scn.timebase != (UnsignedInt)LOGICFRAMES_PER_SECOND)
		for (ScnCommand &c : g_scn.commands)
		{
			if (c.every)
				c.every = std::max<UnsignedInt>(1, scenarioToLogic(c.every));
			else
				c.frame = (UnsignedInt)(((unsigned long long)c.frame * (UnsignedInt)LOGICFRAMES_PER_SECOND + g_scn.timebase - 1) / g_scn.timebase);
		}
	if (const char *m = getenv("RA3_SCN_MESSAGES"))
		g_scn.messages = m[0] == '1';
	scn("%s: %u commands%s", path, (unsigned)g_scn.commands.size(), g_scn.messages ? " (the player's as GameMessages)" : "");
	if (g_scn.messages)
		RA3Commands::setLog(&commandRefused);
	return true;
}

/// GameObject names the scenario spawns
/// (1.1) the GameObjects a lineup puts out: the side's (as the data names it: GDI, NOD, ALIEN...) with a build cost,
/// its units or its buildings, by name
std::vector<std::string> lineupObjects(const std::string &side, bool structures)
{
	std::vector<std::string> out;
	if (!TheSageAssetManager)
		return out;
	for (const Sage::Asset *a : TheSageAssetManager->database().all(Sage::hash("GameObject")))
		if (a->data && a->name && strncmp(a->name, "GameObject:", 11) == 0)
		{
			// (3.1a: Tiberian Twilight's units cost command points; Red Alert 3's powers' bombers have some too, not built)
			const Sage::ObjectSummary s = Sage::objectSummary(*a,
				[](const char *type, uint32_t id) { return TheSageAssetManager->find(Sage::hash(type), id); });
			const bool built = s.cost > 0 || (s.commandPoints > 0 && Sage::currentGame() == Sage::Game::TiberianTwilight);
			if (built && _stricmp(s.side.c_str(), side.c_str()) == 0 && s.structure == structures)
				out.push_back(a->name + 11);
		}
	std::sort(out.begin(), out.end(), [](const std::string &a, const std::string &b) { return _stricmp(a.c_str(), b.c_str()) < 0; });
	out.erase(std::unique(out.begin(), out.end(), [](const std::string &a, const std::string &b) { return _stricmp(a.c_str(), b.c_str()) == 0; }),
	          out.end());
	return out;
}

std::vector<std::string> scenarioObjects()
{
	std::vector<std::string> out;
	for (const ScnCommand &c : g_scn.commands)
	{
		if (c.words.size() >= 4 && (c.words[0] == "spawn" || c.words[0] == "squad"))
			out.push_back(c.words[3]);
		if (c.words.size() >= 3 && (c.words[1] == "build" || c.words[1] == "produce"))
			out.push_back(c.words[2]);
		if (c.words.size() >= 4 && (c.words[1] == "place" || (c.words[1] == "wall" && c.words[2] != "to")))
			out.push_back(c.words[3]);
		// (1.1) lineup <prefix> <owner> <side> units|structures ...
		if (c.words.size() >= 5 && c.words[0] == "lineup")
			for (const std::string &n : lineupObjects(c.words[3], c.words[4] == "structures"))
				out.push_back(n);
	}
	return out;
}

Object *unitByName(const std::string &name)
{
	// (R6.7) the players' spell books (their powers): "spellbook", "enemyspellbook"
	if (name == "spellbook" || name == "enemyspellbook")
	{
		Player *me = scenarioPlayer();
		Player *p = name == "spellbook" ? me : (me ? enemyOf(me) : nullptr);
		return p ? TheGameLogic->findObjectByID(RA3Player::of(p)->getRA3SpellBook()) : nullptr;
	}
	// (R6.10) "<group>#<n>": the n-th (from 1) of a group
	const size_t hash = name.find('#');
	if (hash != std::string::npos)
	{
		std::map<std::string, std::vector<ObjectID> >::const_iterator g = g_scn.groups.find(name.substr(0, hash));
		const size_t n = (size_t)atoi(name.c_str() + hash + 1);
		return g != g_scn.groups.end() && n >= 1 && n <= g->second.size() ? TheGameLogic->findObjectByID(g->second[n - 1]) : nullptr;
	}
	std::map<std::string, ObjectID>::const_iterator it = g_scn.units.find(name);
	if (it != g_scn.units.end())
		return TheGameLogic->findObjectByID(it->second);
	return TheScriptEngine != nullptr ? TheScriptEngine->getUnitNamed(AsciiString(name.c_str())) : nullptr;	// (a map's own, by its name in the scripts)
}

/// (1.1) the middle of a scenario group's objects that are still there (false: none)
bool groupCentre(const std::string &name, Coord3D &out)
{
	std::map<std::string, std::vector<ObjectID> >::const_iterator g = g_scn.groups.find(name);
	if (g == g_scn.groups.end())
		return false;
	Real lo[2] = {0, 0}, hi[2] = {0, 0};
	unsigned n = 0;
	for (ObjectID id : g->second)
		if (const Object *o = TheGameLogic->findObjectByID(id))
		{
			const Coord3D *p = o->getPosition();
			if (n == 0 || p->x < lo[0]) lo[0] = p->x;
			if (n == 0 || p->y < lo[1]) lo[1] = p->y;
			if (n == 0 || p->x > hi[0]) hi[0] = p->x;
			if (n == 0 || p->y > hi[1]) hi[1] = p->y;
			++n;
		}
	if (!n)
		return false;
	out.x = (lo[0] + hi[0]) * 0.5f;
	out.y = (lo[1] + hi[1]) * 0.5f;
	out.z = 0;
	return true;
}

/// OpenCNC (rules 4, E149 12-05, the computer package, spec F) the place "aideploy" last chose for a unit (by its id) and how
struct DeploySpot
{
	Coord3D at;
	std::string how;
};
static std::map<ObjectID, DeploySpot> g_deploySpots;

/// "at x y" or "near <unit>|start dx dy" from words[i]; i moves past it
bool parseWhere(const std::vector<std::string> &w, size_t &i, Coord3D &out)
{
	if (i + 2 < w.size() && w[i] == "at")
	{
		out.x = (Real)atof(w[i + 1].c_str());
		out.y = (Real)atof(w[i + 2].c_str());
		out.z = 0;
		i += 3;
		return true;
	}
	if (i + 3 < w.size() && w[i] == "near")
	{
		Coord3D base = {0, 0, 0};
		if (w[i + 1] == "start" && g_scn.anchored)
			base = g_scn.anchor;
		else if (w[i + 1] == "start")
		{
			Player *me = scenarioPlayer();
			bool found = false;
			for (Object *o = TheGameLogic->getFirstObject(); o && me; o = o->getNextObject())
				if (o->getControllingPlayer() == me)
				{
					std::map<std::string, ObjectID>::const_iterator it = g_scn.units.begin();
					bool ours = false;
					for (; it != g_scn.units.end(); ++it)
						if (it->second == o->getID())
							ours = true;
					if (ours)
						continue;
					base = *o->getPosition();
					found = true;
					break;
				}
			if (!found)
				return false;
		}
		else
		{
			Object *o = unitByName(w[i + 1]);
			if (!o)
				return false;
			base = *o->getPosition();
		}
		out.x = base.x + (Real)atof(w[i + 2].c_str());
		out.y = base.y + (Real)atof(w[i + 3].c_str());
		out.z = 0;
		i += 4;
		return true;
	}
	return false;
}

bool compare(Real value, const std::string &op, Real ref)
{
	if (op == "<") return value < ref;
	if (op == "<=") return value <= ref;
	if (op == "=" || op == "==") return fabs(value - ref) < 0.01f;
	if (op == ">=") return value >= ref;
	if (op == ">") return value > ref;
	return false;
}

UnsignedInt g_scnNow = 0;   // the scenario's frame now (an "every" line's expectations)

void expectResult(const ScnCommand &c, bool ok, const char *what)
{
	if (ok)
		++g_scn.passed;
	else
		++g_scn.failed;
	scn("frame %u line %d: expect %s: %s", c.every ? g_scnNow : c.frame, c.line, what, ok ? "PASS" : "FAIL");
}

/// (R6.1) an ore mine's dock (the engine's supply warehouse), or none
// --- (R7.5) the scenario's Lua: "lua <module>" requires Data/Lua/<module>.lua in the interface's Lua state (the
// game's, made for it without graphics too); the module gives a table of functions by scenario frame, each called on its
// frame (after that frame's commands) with the frame. They play as the interface does: game.* reads the game and posts
// the player's commands (GameClient/RA3GameAPI.h). Besides, the table `scenario`:
//   scenario.unit(name) -> id or nil       a unit the scenario named
//   scenario.name(name, id)                names one for the scenario's lines
//   scenario.expect(ok, text) -> ok        an expectation (counted with the scenario's)
//   scenario.log(text)                     scenario.time() -> the scenario's frame
//   scenario.quit()                        (R7.6) ends it as "quit" does (a test that knows when it is done)

int luaScnUnit(lua_State *L)
{
	Object *o = unitByName(luaL_checkstring(L, 1));
	if (o && !o->isEffectivelyDead())
		lua_pushinteger(L, (lua_Integer)o->getID());
	else
		lua_pushnil(L);
	return 1;
}

int luaScnName(lua_State *L)
{
	const std::string name = luaL_checkstring(L, 1);
	Object *o = TheGameLogic->findObjectByID((ObjectID)luaL_checkinteger(L, 2));
	if (!o)
		return luaL_error(L, "scenario.name: no object %d", (int)lua_tointeger(L, 2));
	g_scn.units[name] = o->getID();
	g_scn.kinds[name] = o->getTemplate();
	g_scn.mine[name] = o->getControllingPlayer() == (scenarioPlayer());
	return 0;
}

int luaScnExpect(lua_State *L)
{
	const bool ok = lua_toboolean(L, 1) != 0;
	ScnCommand c = g_scn.luaCommand;
	c.every = 1;	// (R7.6: the frame it is checked at, not the lua line's)
	expectResult(c, ok, luaL_optstring(L, 2, "(lua)"));
	lua_pushboolean(L, ok);
	return 1;
}

int luaScnLog(lua_State *L)
{
	scn("t=%u lua: %s", g_scnNow, luaL_checkstring(L, 1));
	return 0;
}

int luaScnTime(lua_State *L)
{
	lua_pushinteger(L, g_scnNow);
	return 1;
}

int luaScnQuit(lua_State *L)
{
	if (!g_scn.finished)
	{
		scn("t=%u quit (lua)", g_scnNow);
		g_scn.finished = true;
		scn("expectations: %u passed, %u failed", g_scn.passed, g_scn.failed);
		RA3Game::gapReport("scenario quit");
		if (TheGameEngine)
			TheGameEngine->setQuitting(TRUE);
	}
	return 0;
}

void openScenarioModule(lua_State *L)
{
	static const luaL_Reg FUNCTIONS[] = {
		{"unit", luaScnUnit}, {"name", luaScnName}, {"expect", luaScnExpect}, {"log", luaScnLog}, {"time", luaScnTime},
		{"quit", luaScnQuit},
		{nullptr, nullptr},
	};
	lua_newtable(L);
	luaL_setfuncs(L, FUNCTIONS, 0);
	lua_setglobal(L, "scenario");
}

/// the step of the scenario's Lua for this frame, if it has one. (R11.5 (6)) Its steps count frames of the scenario's
/// timebase: those this logic frame stands for (two at 30 when the logic runs at 15), each in turn
void runLuaStep(UnsignedInt t)
{
	if (g_scn.timebase != (UnsignedInt)LOGICFRAMES_PER_SECOND)
	{
		for (UnsignedInt k = logicToScenario(t); scenarioToLogic(k) == t; ++k)
			runLuaStepAt(k);
		return;
	}
	runLuaStepAt(t);
}

void runLuaStepAt(UnsignedInt t)
{
	if (g_scn.luaSteps == LUA_NOREF)
		return;
	RA3UI *ui = RA3UI::instance();
	lua_State *L = ui ? ui->lua().state() : nullptr;
	if (!L)
		return;
	lua_rawgeti(L, LUA_REGISTRYINDEX, g_scn.luaSteps);
	if (!lua_istable(L, -1))
	{
		lua_pop(L, 1);
		return;
	}
	lua_rawgeti(L, -1, (lua_Integer)t);
	lua_remove(L, -2);
	if (!lua_isfunction(L, -1))
	{
		lua_pop(L, 1);
		return;
	}
	lua_pushinteger(L, (lua_Integer)t);
	if (!ui->lua().protectedCall(1, 0))
	{
		char text[512];
		snprintf(text, sizeof(text), "lua step %u: %s", t, ui->lua().lastError().str());
		ScnCommand c = g_scn.luaCommand;
		c.every = 1;
		expectResult(c, false, text);
	}
}

SupplyWarehouseDockUpdate *oreMine(Object *o)
{
	static const NameKeyType key = NAMEKEY("SupplyWarehouseDockUpdate");
	return o ? (SupplyWarehouseDockUpdate *)o->findUpdateModule(key) : nullptr;
}

void reportUnit(const std::string &name, UnsignedInt t)
{
	Object *o = unitByName(name);
	if (!o)
	{
		scn("t=%u %s: gone", t, name.c_str());
		return;
	}
	Real turret = 0, pitch = 0;
	if (o->getAI())
		o->getAI()->getTurretRotAndPitch(TURRET_MAIN, &turret, &pitch);
	const Drawable *d = o->getDrawable();
	const Bool moving = d && d->getModelConditionFlags().test(MODELCONDITION_MOVING);
	const Bool firing = d && (d->getModelConditionFlags().test(MODELCONDITION_FIRING_A) ||
	                          d->getModelConditionFlags().test(MODELCONDITION_RELOADING_A) ||
	                          d->getModelConditionFlags().test(MODELCONDITION_BETWEEN_FIRING_SHOTS_A));
	const BodyModuleInterface *b = o->getBodyModule();
	// the display name, as UTF-8 (stderr)
	char shown[256] = {0};
	WideCharToMultiByte(CP_UTF8, 0, o->getTemplate()->getDisplayName().str(), -1, shown, sizeof(shown) - 1, nullptr, nullptr);
	// disabled: by what, until when
	std::string disabled;
	for (Int i = 0; i < DISABLED_COUNT; ++i)
		if (o->isDisabledByType((DisabledType)i))
		{
			char b2[64];
			snprintf(b2, sizeof(b2), "%s%s %+d", disabled.empty() ? " DISABLED " : ", ", DisabledMaskType::getNameFromSingleBit(i),
			         (int)o->getDisabledUntil((DisabledType)i) - (int)TheGameLogic->getFrame());
			disabled += b2;
		}
	// (2026-10-30) stealthed (the Mirage tank's field): and how see-through it is drawn
	if (o->testStatus(OBJECT_STATUS_STEALTHED))
	{
		char b2[64];
		snprintf(b2, sizeof(b2), " STEALTHED%s opacity %.2f", o->testStatus(OBJECT_STATUS_DETECTED) ? " DETECTED" : "",
		         d ? d->getEffectiveOpacity() : -1.0f);
		disabled += b2;
	}
	// the AI's state, its locomotor, whether it has a path (R5.6)
	if (getenv("RA3_REPORT_AI"))
		if (const AIUpdateInterface *ai = o->getAI())
		{
			const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai);
			const char *locoName = (ra3Ai && ra3Ai->getRA3CurLocomotor())
				? ra3Ai->getRA3CurLocomotor()->getTemplateName().str()
				: (ai->getCurLocomotor() ? ai->getCurLocomotor()->getTemplateName().str() : "-");
			disabled += std::string(" AI ") + ai->getCurrentStateName().str() + "#" + std::to_string((int)ai->getCurrentStateID());
			disabled += std::string(" loco ") + locoName;
			disabled += ai->isWaitingForPath() ? " WAITING_FOR_PATH" : ai->getPath() ? " PATH" : " NO_PATH";
			disabled += std::string(" STANCE ") + RA3AIUpdateInterface::ra3StanceName(RA3AIUpdateInterface::fromAI(ai)->getRA3Stance());
			if (const Object *goal = const_cast<AIUpdateInterface *>(ai)->getGoalObject())
			{
				char b2[96];
				snprintf(b2, sizeof(b2), " GOAL %s #%u", goal->getTemplate()->getName().str(), (unsigned)goal->getID());
				disabled += b2;
			}
			// (R6.10) what it shoots at now
			if (const Object *victim = ai->getCurrentVictim())
			{
				char b2[128];
				snprintf(b2, sizeof(b2), " VICTIM %s #%u%s", victim->getTemplate()->getName().str(), (unsigned)victim->getID(),
				         victim->isEffectivelyDead() ? " (dead)" : "");
				disabled += b2;
			}
			else if (const Coord3D *at = ai->getCurrentVictimPos())
			{
				char b2[96];
				snprintf(b2, sizeof(b2), " VICTIMPOS %.0f %.0f", at->x, at->y);
				disabled += b2;
			}
			// (R6.10 (2)) its current weapon: ready, out of ammo, between shots, reloading, aiming; the shots in its clip
			if (const Weapon *weapon = o->getCurrentWeapon())
			{
				static const char *const STATUS[] = {"READY", "OUT_OF_AMMO", "BETWEEN_SHOTS", "RELOADING", "PRE_ATTACK"};
				const Int st = (Int)weapon->getStatus();
				char b2[96];
				snprintf(b2, sizeof(b2), " WEAPON %s %s AMMO %u", weapon->getName().str(),
				         st >= 0 && st < (Int)WEAPON_STATUS_COUNT ? STATUS[st] : "?", weapon->getRemainingAmmo());
				disabled += b2;
			}
		}
	// (1.3.2) an infantry squad: its members, how far the farthest is from its place in the formation
	if (const RA3HordeContain *horde = RA3HordeContain::of(o))
	{
		char b2[96];
		snprintf(b2, sizeof(b2), " SQUAD %d members, farthest %.1f from its place", (int)horde->getMemberCount(), horde->getFarthestFromPlace());
		disabled += b2;
	}
	// (multi-game 1.4.1) a Tiberium field's crystals, what a storage building keeps, a harvester's load
	if (const RA3TiberiumFieldBehavior *field = RA3TiberiumFieldBehavior::of(o))
		disabled += " TIBERIUM " + std::to_string(field->getCrystalMoney()) + " in " + std::to_string(field->getCrystalCount()) + " crystals";
	if (const RA3DistributedMoney *storage = RA3DistributedMoney::of(o))
		disabled += " STORED " + std::to_string(storage->getStored());
	if (const AIUpdateInterface *tai = o->getAI())
		if (const SupplyTruckAIInterface *truck = tai->getSupplyTruckAIInterface())
			disabled += " BOXES " + std::to_string(truck->getNumberBoxes()) + " CARGO " + std::to_string(truck->getCargoValue());
	// (R5.8) in what, and how many are in it
	if (const Object *in = o->getContainedBy())
		disabled += std::string(" IN ") + in->getTemplate()->getName().str();
	if (const ContainModuleInterface *ci = o->getContain())
		if (ci->getContainCount() > 0)
			disabled += " PASSENGERS " + std::to_string((int)ci->getContainCount());
	// thrown down (R5.7): flying, lying, getting up
	if (d && d->getModelConditionFlags().test(MODELCONDITION_STUNNED_FLAILING))
		disabled += " FLAILING";
	if (d && d->getModelConditionFlags().test(MODELCONDITION_STUNNED))
		disabled += " LYING";
	if (d && d->getModelConditionFlags().test(MODELCONDITION_STUNNED_STANDING_UP))
		disabled += " STANDING_UP";
	// veterancy (R5.7): level and experience, when it can gain any
	if (const RA3ExperienceTracker *ra3Xp = RA3ObjectExtension::experienceTracker(o))
	{
		if (ra3Xp->isTrainable())
		{
			char b2[64];
			snprintf(b2, sizeof(b2), " LEVEL %d XP %d", (int)ra3Xp->getVeterancyLevel(), (int)ra3Xp->getCurrentExperience());
			disabled += b2;
		}
	}
	else if (const ExperienceTracker *xp = o->getExperienceTracker())
		if (xp->isTrainable())
		{
			char b2[64];
			snprintf(b2, sizeof(b2), " LEVEL %d XP %d", (int)xp->getVeterancyLevel(), (int)xp->getCurrentExperience());
			disabled += b2;
		}
	// (multi-game 1.3.15) a force field
	if (const RA3ShieldBody *sb = RA3ShieldBody::of(o))
		if (sb->isShieldEnabled())
		{
			char b2[64];
			snprintf(b2, sizeof(b2), " SHIELD %.1f", sb->getShield());
			disabled += b2;
		}
	// attribute modifiers (R5.4)
	if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(o))
	{
		const AsciiString mods = pool->describe();
		if (mods.isNotEmpty())
			disabled += std::string(" MODIFIERS ") + mods.str();
	}
	scn("t=%u %s (%s \"%s\") at %.1f %.1f %.1f facing %.0f turret %.0f%s%s health %.1f / %.1f%s%s", t, name.c_str(),
	    o->getTemplate()->getName().str(), shown, o->getPosition()->x, o->getPosition()->y, o->getPosition()->z,
	    o->getOrientation() * 180 / PI, turret * 180 / PI, moving ? " MOVING" : "", firing ? " FIRING" : "",
	    b ? b->getHealth() : -1.0f, b ? b->getMaxHealth() : -1.0f, o->isEffectivelyDead() ? " DEAD" : "", disabled.c_str());
}

/// one frame of every measurement
void updateMeasures()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	for (auto &kv : g_measures)
	{
		Measure &m = kv.second;
		Object *o = TheGameLogic->findObjectByID(m.unit);
		if (!o || o->isEffectivelyDead())
			continue;
		Object *target = m.target != INVALID_ID ? TheGameLogic->findObjectByID(m.target) : nullptr;
		const Coord3D p = *o->getPosition();
		const Real angle = o->getOrientation();
		if (m.haveLast)
		{
			const Real step = sqrtf((p.x - m.last.x) * (p.x - m.last.x) + (p.y - m.last.y) * (p.y - m.last.y));
			if (step > 0.001f)
			{
				m.moved += step;
				++m.movingFrames;
			}
			// (R5.13) the top speed over 10 frames, from where it was then to where it is (a single frame's step jumps
			// while it turns on the spot)
			// (going straight: turning about a pivot behind its centre swings the centre round, faster than it drives)
			Real frameTurn = angle - m.lastAngle;
			while (frameTurn > PI)
				frameTurn -= 2 * PI;
			while (frameTurn < -PI)
				frameTurn += 2 * PI;
			m.trail.push_back(p);
			m.trailTurn.push_back(fabsf(frameTurn));
			if (m.trail.size() > 11)
			{
				m.trail.erase(m.trail.begin());
				m.trailTurn.erase(m.trailTurn.begin());
			}
			Real turning = 0;
			for (size_t k = 1; k < m.trailTurn.size(); ++k)
				turning += m.trailTurn[k];
			if (m.trail.size() == 11 && turning < PI / 180)
			{
				const Coord3D &then = m.trail.front();
				const Real d = sqrtf((p.x - then.x) * (p.x - then.x) + (p.y - then.y) * (p.y - then.y));
				m.topStep = std::max(m.topStep, d / 10);
			}
			Real turn = angle - m.lastAngle;
			while (turn > PI)
				turn -= 2 * PI;
			while (turn < -PI)
				turn += 2 * PI;
			if (fabsf(turn) > 1e-5f)
			{
				m.turned += fabsf(turn);
				++m.turningFrames;
				m.topTurn = std::max(m.topTurn, fabsf(turn));
			}
		}
		if (!m.haveLast)
			m.first = p;
		m.last = p;
		m.lastAngle = angle;
		m.haveLast = true;
		++m.frames;
		for (Int k = 0; k < RA3_WEAPONSLOT_COUNT; ++k)
			if (const Weapon *wp = o->getWeaponInWeaponSlot((WeaponSlotType)k))
				if (wp->getLastShotFrame() != m.lastShot[k])
				{
					// (a weapon set chosen again has new weapons, never fired: not a shot)
					const bool fresh = wp->getLastShotFrame() < m.lastShot[k] || wp->getLastShotFrame() == 0;
					m.lastShot[k] = wp->getLastShotFrame();
					// ((R6.10 (4)) not the shots after its target died: at another)
					if (fresh || (m.target != INVALID_ID && m.targetDied >= 0))
						continue;
					if (m.shots.empty() && target)
					{
						const Coord3D *q = target->getPosition();
						m.firstShotDistance = sqrtf((p.x - q->x) * (p.x - q->x) + (p.y - q->y) * (p.y - q->y));
					}
					m.shots.push_back(m.lastShot[k]);
					m.slotShots[k].push_back(m.lastShot[k]);
					// (E192 12-07, FIRE_ROUND test aid) where it was at the shot against where it is now (that frame's end)
					{
						const Coord3D &f = RA3Weapon::orNone(wp).ra3LastShotFrom();
						const Real lag = sqrtf((p.x - f.x) * (p.x - f.x) + (p.y - f.y) * (p.y - f.y) + (p.z - f.z) * (p.z - f.z));
						m.maxShotLag = std::max(m.maxShotLag, lag);
						m.lastShotAt = m.lastShot[k];
					}
				}
		// (R5.13) gone since the last frame (killed and removed at once, a ship that sinks at once): its last health was the hit
		if (!target && m.target != INVALID_ID && m.targetDied < 0 && m.lastHealth > 0)
		{
			m.damage += m.lastHealth;
			++m.hits;
			m.lastHealth = 0;
			m.targetDied = (Int)(frame - m.start);
		}
		if (target && m.targetDied < 0 && target->getBodyModule())
		{
			const Real h = target->isEffectivelyDead() ? 0 : target->getBodyModule()->getHealth();
			if (m.lastHealth >= 0 && h < m.lastHealth - 0.001f)
			{
				m.damage += m.lastHealth - h;
				m.hitAmounts.push_back(m.lastHealth - h);
				++m.hits;
			}
			m.lastHealth = h;
			if (target->isEffectivelyDead())
				m.targetDied = (Int)(frame - m.start);
		}
	}
}

/// a measurement as one line: "[ra3measure] <unit> <template> key=value..." (speeds in units per second,
/// turn rates in degrees per second, shot intervals in seconds)
void reportMeasure(const std::string &name, UnsignedInt t)
{
	auto it = g_measures.find(name);
	if (it == g_measures.end())
	{
		scn("t=%u measure %s: not measured", t, name.c_str());
		return;
	}
	const Measure &m = it->second;
	const Object *o = TheGameLogic->findObjectByID(m.unit);
	const Real fps = (Real)LOGICFRAMES_PER_SECOND;
	Real minGap = 0, maxGap = 0, sumGap = 0;
	for (size_t i = 1; i < m.shots.size(); ++i)
	{
		const Real gap = (m.shots[i] - m.shots[i - 1]) / fps;
		minGap = i == 1 ? gap : std::min(minGap, gap);
		maxGap = std::max(maxGap, gap);
		sumGap += gap;
	}
	const Int firstShot = m.shots.empty() ? -1 : (Int)(m.shots[0] - m.start);
	char line[1024];
	snprintf(line, sizeof(line),
	         "%s %s t=%u frames=%u moved=%.1f moving_frames=%u speed=%.2f top_speed=%.2f turned=%.1f turning_frames=%u "
	         "turn_rate=%.1f top_turn_rate=%.1f shots=%u first_shot=%d first_shot_distance=%.1f interval=%.3f "
	         "min_interval=%.3f max_interval=%.3f hits=%u damage=%.1f target_died=%d",
	         name.c_str(), o ? o->getTemplate()->getName().str() : "?", t, m.frames, m.moved, m.movingFrames,
	         m.movingFrames ? m.moved / (m.movingFrames / fps) : 0.0f, m.topStep * fps, m.turned * 180 / PI, m.turningFrames,
	         m.turningFrames ? (m.turned * 180 / PI) / (m.turningFrames / fps) : 0.0f, m.topTurn * fps * 180 / PI,
	         (unsigned)m.shots.size(), firstShot, m.firstShotDistance, m.shots.size() > 1 ? sumGap / (m.shots.size() - 1) : 0.0f,
	         minGap, maxGap, m.hits, m.damage, m.targetDied);
	// (R5.13) each slot that fired more than once: its own intervals (several slots fire at once: the shots mix); the
	// middle hit (a few small ones besides: a submarine's dummy shots that bring it up)
	std::string slots;
	if (!m.hitAmounts.empty())
	{
		std::vector<Real> sorted = m.hitAmounts;
		std::sort(sorted.begin(), sorted.end());
		char b[48];
		snprintf(b, sizeof(b), " hit_median=%.2f", sorted[sorted.size() / 2]);
		slots += b;
		// (and how many hits of each size: several weapons, each its own)
		std::vector<std::pair<int, Real>> sizes;     // count, amount
		for (size_t i = 0; i < sorted.size();)
		{
			size_t j = i;
			while (j < sorted.size() && sorted[j] - sorted[i] < 0.01f)
				++j;
			sizes.push_back(std::make_pair((int)(j - i), sorted[i]));
			i = j;
		}
		std::sort(sizes.rbegin(), sizes.rend());
		slots += " hits_by_amount=";
		for (size_t i = 0; i < sizes.size() && i < 8; ++i)
		{
			snprintf(b, sizeof(b), "%s%.2f:%d", i ? "," : "", sizes[i].second, sizes[i].first);
			slots += b;
		}
	}
	for (Int k = 0; k < RA3_WEAPONSLOT_COUNT; ++k)
	{
		const std::vector<UnsignedInt> &v = m.slotShots[k];
		if (v.size() < 2)
			continue;
		Real lo = 0, hi = 0, sum = 0;
		for (size_t i = 1; i < v.size(); ++i)
		{
			const Real gap = (v[i] - v[i - 1]) / fps;
			lo = i == 1 ? gap : std::min(lo, gap);
			hi = std::max(hi, gap);
			sum += gap;
		}
		char b[160];
		snprintf(b, sizeof(b), " slot%d_shots=%u slot%d_interval=%.3f slot%d_min_interval=%.3f slot%d_max_interval=%.3f", k,
		         (unsigned)v.size(), k, sum / (v.size() - 1), k, lo, k, hi);
		slots += b;
	}
	fprintf(stderr, "[ra3measure] %s%s\n", line, slots.c_str());
	fflush(stderr);
	scn("t=%u measured %s", t, name.c_str());
}

/// (E133 12-01, BTN-2's logic half) an ability's places after its first: each "then <where>" after it, on the ground
void thenPlaces(const std::vector<std::string> &w, std::vector<Coord3D> &out)
{
	out.clear();
	for (size_t i = 4; i < w.size(); ++i)
		if (w[i] == "then")
		{
			size_t k = i + 1;
			Coord3D p;
			if (!parseWhere(w, k, p))
				break;
			p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
			out.push_back(p);
			i = k - 1;
		}
}

/// (R7.5) the scenario's message mode: an order to the local player's objects, as GameMessages (RA3Commands); false
/// when it is not one of the player's commands (a test's cheat: done directly)
bool postOrders(const ScnCommand &c, UnsignedInt t, const std::vector<Object *> &who)
{
	const std::vector<std::string> &w = c.words;
	Player *me = scenarioPlayer();
	for (Object *o : who)
		if (o->getControllingPlayer() != me)
			return false;
	const std::string &verb = w[1];
	std::vector<const Object *> objects(who.begin(), who.end());
	const ThingTemplate *what = w.size() >= 3 ? findThing(w[2].c_str()) : nullptr;
	if ((verb == "ability" || verb == "uiability") && w.size() >= 3)	// (E114 11-30: uiability, as the interface)
	{
		const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore ? TheRA3SpecialPowerStore->findSpecialPowerTemplate(AsciiString(w[2].c_str())) : nullptr;
		if (!sp)
		{
			scn("t=%u line %d: no ability %s", t, c.line, w[2].c_str());
			return true;
		}
		size_t k = 3;
		Coord3D at;
		Object *target = nullptr;
		Real angle = INVALID_ANGLE;
		const bool place = w.size() >= 4 && (w[3] == "at" || w[3] == "near") && parseWhere(w, k, at);
		if (place)
		{
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			if (k + 1 < w.size() && w[k] == "facing")
				angle = (Real)atof(w[k + 1].c_str()) * PI / 180.0f;
		}
		else if (w.size() >= 4)
			target = unitByName(w[3]);
		// (E133 12-01) "then <where>": the places after the first, in the same command (a command at a place only)
		std::vector<Coord3D> more;
		if (place)
			thenPlaces(w, more);
		const std::vector<Coord3D> *also = more.empty() ? nullptr : &more;
		for (Object *o : who)
			if (verb == "uiability")
				RA3Commands::postPower(o, sp, place ? &at : nullptr, target, angle, also);
			else
				RA3Commands::postScenarioPower(o, sp, place ? &at : nullptr, target, angle, also);
	}
	else if (verb == "produce" && w.size() >= 3)
	{
		for (Object *o : who)
			RA3Commands::postProduce(o, what, w.size() >= 4 ? atoi(w[3].c_str()) : 1);
	}
	else if (verb == "build" && w.size() >= 3)
	{
		for (Object *o : who)
			RA3Commands::postConstruct(o, what);
	}
	else if (verb == "cancel" && w.size() >= 3)
	{
		for (Object *o : who)
			RA3Commands::postCancelConstruct(o, what);
	}
	else if ((verb == "hold" || verb == "resume") && w.size() >= 3)
	{
		const RA3UpgradeTemplate *u = (what || !TheRA3UpgradeCenter) ? nullptr : TheRA3UpgradeCenter->findUpgrade(w[2].c_str());
		for (Object *o : who)
			RA3Commands::postHold(o, what, u, verb == "hold");
	}
	else if (verb == "research" && w.size() >= 3)
	{
		const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(w[2].c_str()) : nullptr;
		for (Object *o : who)
			RA3Commands::postResearch(o, u);
	}
	else if (verb == "cancelresearch" && w.size() >= 3)
	{
		const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(w[2].c_str()) : nullptr;
		for (Object *o : who)
			RA3Commands::postCancelResearch(o, u);
	}
	else if (verb == "cancelproduce" && w.size() >= 3)
	{
		for (Object *o : who)
			RA3Commands::postCancelProduce(o, what);
	}
	else if (verb == "sell")
	{
		for (Object *o : who)
			RA3Commands::postSell(o);
	}
	else if (verb == "repair")
	{
		for (Object *o : who)
			RA3Commands::postRepair(o);
	}
	else if ((verb == "place" || verb == "wall") && w.size() >= 6)
	{
		// <yard> place <name> <building> <where> [facing <degrees>]; <yard> wall <name> <piece> <where> to <where>: the
		// name is given once the building is there
		size_t k = 4;
		Coord3D at, to;
		const ThingTemplate *building = findThing(w[3].c_str());
		if (!building || !parseWhere(w, k, at))
		{
			scn("t=%u line %d: %s: no such object or no place", t, c.line, verb.c_str());
			return true;
		}
		at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
		if (verb == "wall")
		{
			if (!(k < w.size() && w[k] == "to" && parseWhere(w, ++k, to)))
			{
				scn("t=%u line %d: wall: no line", t, c.line);
				return true;
			}
			to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
			RA3Commands::postPlaceLine(who[0], building, at, to);
		}
		else
		{
			Real angle = 0;
			if (k + 1 < w.size() && w[k] == "facing")
				angle = (Real)atof(w[k + 1].c_str()) * PI / 180;
			RA3Commands::postPlace(who[0], building, at, angle);
		}
		Scenario::Pending p;
		p.name = w[2];
		p.what = building;
		p.at = at;
		p.posted = t;
		g_scn.pendingNames.push_back(p);
	}
	else if (verb == "rally" && w.size() >= 4)
	{
		size_t k = 2;
		Coord3D at;
		if (!parseWhere(w, k, at))
			return false;
		at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
		for (Object *o : who)
			RA3Commands::postRallyPoint(o, at);
	}
	else if (verb == "stance" && w.size() >= 3)
		RA3Commands::postStance(objects, RA3AIUpdateInterface::ra3StanceByName(w[2].c_str()));
	else if (verb == "stop" || verb == "evacuate" || verb == "enter" || verb == "attack" || verb == "forceattack" || verb == "move" ||
	         verb == "attackmove" || verb == "reverse" || verb == "attackground")
	{
		// orders to what is selected: the selection first
		Coord3D pos;
		size_t k = 2;
		Object *target = w.size() >= 3 ? unitByName(w[2]) : nullptr;
		const bool place = (verb == "move" || verb == "attackmove" || verb == "reverse" || verb == "attackground") &&
		                   parseWhere(w, k, pos);
		if ((verb == "move" || verb == "attackmove" || verb == "reverse" || verb == "attackground") && !place)
			return false;
		// (135) "attack <unit> seen <where>", "enter <unit> seen <where>": one he only remembers in the fog, standing or gone
		const std::map<std::string, ObjectID>::const_iterator named = w.size() >= 5 && w[3] == "seen" ? g_scn.units.find(w[2]) : g_scn.units.end();
		if ((verb == "enter" || verb == "attack") && named != g_scn.units.end() && (k = 4, parseWhere(w, k, pos)))
		{
			pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
			RA3Commands::postSelect(objects);
			RA3Commands::postSeenOrder(named->second, pos, verb == "enter");
			scn("t=%u %s %s, remembered (message)", t, w[0].c_str(), verb.c_str());
			return true;
		}
		if ((verb == "enter" || verb == "attack" || verb == "forceattack") && !target)
		{
			scn("t=%u line %d: %s: no such unit", t, c.line, verb.c_str());
			return true;
		}
		RA3Commands::postSelect(objects);
		if (place)
		{
			pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
			// (bridges, commit 3) a point on a Red Alert 3 bridge's quadrangle: its deck's height, as the client's pick gives
			// (W3DView::screenToTerrain: TerrainLogic::pickBridge, above the terrain), so the order goes onto the bridge
			// (TerrainLogic::getLayerForDestination takes the layer nearest the order's z)
			for (Bridge *b = TheTerrainLogic->getFirstBridge(); b; b = b->getNext())
				if (RA3Bridge::of(b) && b->isPointOnBridge(&pos) && b->getBridgeHeight(&pos, nullptr) > pos.z)
					pos.z = b->getBridgeHeight(&pos, nullptr);
			// (F2 part 3 test) "move <where> facing <degrees>": the move dragged to face (MSG_RA3_MOVE_FACING: forwards,
			// the formation by how many go), so each turns to the facing once there (803CB0's 87)
			// "attackmove <where> facing <degrees>": the same in the attack move mode
			const bool faced = (verb == "move" || verb == "attackmove") && k + 1 < w.size() && w[k] == "facing";
			if (faced)
				RA3Commands::postMoveFacing(pos, (Real)atof(w[k + 1].c_str()) * PI / 180, FALSE, -1, verb == "attackmove");
			else if (verb == "move")
				RA3Commands::postMoveTo(pos);
			else if (verb == "reverse")
				RA3Commands::postReverseMoveTo(pos);	// (F2 part 2 test: the reverse move order)
			else if (verb == "attackground")
				RA3Commands::postForceAttackGround(pos);	// (F3 test: the ground attacked, 9 UnitAIAttackPositionState)
			else
				RA3Commands::postAttackMoveTo(pos);
		}
		else if (verb == "stop")
			RA3Commands::postStop();
		else if (verb == "evacuate")
			RA3Commands::postEvacuate();
		else if (verb == "enter")
			RA3Commands::postEnter(target);
		else if (verb == "forceattack")
			RA3Commands::postForceAttack(target);   // (2026-10-30) a force attack (on one's own: test5's Yuriko)
		else
			RA3Commands::postAttack(target);
	}
	else
		return false;
	scn("t=%u %s %s (message)", t, w[0].c_str(), verb.c_str());
	return true;
}

/// (R7.5) the objects placed by messages: named once they are there (the newest of that kind near where it was put)
void namePlaced(UnsignedInt t)
{
	Player *me = scenarioPlayer();
	for (size_t i = 0; i < g_scn.pendingNames.size();)
	{
		const Scenario::Pending &p = g_scn.pendingNames[i];
		Object *found = nullptr;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getTemplate() != p.what || o->getControllingPlayer() != me || o->isEffectivelyDead())
				continue;
			const Real dx = o->getPosition()->x - p.at.x, dy = o->getPosition()->y - p.at.y;
			if (dx * dx + dy * dy > 30.0f * 30.0f)
				continue;
			if (!found || o->getID() > found->getID())
				found = o;
		}
		if (found)
		{
			g_scn.units[p.name] = found->getID();
			g_scn.kinds[p.name] = found->getTemplate();
			g_scn.mine[p.name] = TRUE;
			scn("t=%u placed %s = %s (id %u) at %.1f %.1f", t, p.name.c_str(), p.what->getName().str(),
			    (unsigned)found->getID(), found->getPosition()->x, found->getPosition()->y);
			g_scn.pendingNames.erase(g_scn.pendingNames.begin() + i);
		}
		else if (t > p.posted + 30)
		{
			scn("t=%u %s was not put down", t, p.name.c_str());
			g_scn.pendingNames.erase(g_scn.pendingNames.begin() + i);
		}
		else
			++i;
	}
}

/// (bridges, commit 0) a Red Alert 3 bridge's shell: what its RA3BridgeBuilderBehavior shows (RA3BridgeView.h); nullptr:
/// not a shell
static const RA3BridgeView *bridgeViewOf(const Object *o)
{
	if (!o)
		return nullptr;
	for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m)
		if (const RA3BridgeView *v = dynamic_cast<const RA3BridgeView *>(*m))
			return v;
	return nullptr;
}

/// (bridges, commit 0) the bridges' shells, in the map file's order (their ObjectIDs grow in it): bridge k is [k - 1]
static std::vector<Object *> bridgeShells()
{
	std::vector<Object *> out;
	for (Object *x = TheGameLogic->getFirstObject(); x; x = x->getNextObject())
		if (bridgeViewOf(x))
			out.push_back(x);
	std::sort(out.begin(), out.end(), [](const Object *a, const Object *b) { return (UnsignedInt)a->getID() < (UnsignedInt)b->getID(); });
	return out;
}

/// (bridges, commit 0) "report bridges": per bridge its shell, its parts' IDs, nA / nB, the deck's height, its layer, the
/// quadrangle and the broken stretches; then a line per part (where it is)
static void reportBridges(UnsignedInt t)
{
	const std::vector<Object *> shells = bridgeShells();
	scn("t=%u bridges: %u", t, (unsigned)shells.size());
	for (size_t k = 0; k < shells.size(); ++k)
	{
		const Object *s = shells[k];
		const RA3BridgeView *v = bridgeViewOf(s);
		std::string parts, burnt, gaps;
		for (Int i = 0; i < v->getPartCount(); ++i)
			parts += (i ? " " : "") + std::to_string((unsigned)v->getPartID(i));
		for (Int i = 0; i < 4; ++i)
			burnt += (i ? " " : "") + std::to_string((unsigned)v->getBurntID(i));
		for (Int i = 0; i < v->getGapCount(); ++i)
		{
			Real from = 0, to = 0;
			v->getGap(i, &from, &to);
			char g[64];
			snprintf(g, sizeof(g), "%s%.1f-%.1f", i ? " " : "", from, to);
			gaps += g;
		}
		const Coord3D *at = s->getPosition();
		const Coord3D end = v->getEnd();
		Coord3D q[4];
		v->getQuad(q);
		scn("t=%u bridge %u: %s shell id %u at %.1f %.1f %.1f, end %.1f %.1f %.1f; nA %d nB %d; deck z %.1f; layer %d",
			t, (unsigned)(k + 1), s->getTemplate()->getName().str(), (unsigned)s->getID(), at->x, at->y, at->z, end.x, end.y,
			end.z, v->getCountA(), v->getCountB(), v->getDeckZ(), v->getLayer());
		scn("t=%u bridge %u: parts [%s]; IDs taken unused before parts 0-3 [%s]", t, (unsigned)(k + 1), parts.c_str(),
			burnt.c_str());
		scn("t=%u bridge %u: quad %.1f %.1f / %.1f %.1f / %.1f %.1f / %.1f %.1f (from-left, from-right, to-right, to-left); "
			"gaps [%s]", t, (unsigned)(k + 1), q[0].x, q[0].y, q[1].x, q[1].y, q[2].x, q[2].y, q[3].x, q[3].y, gaps.c_str());
		// (bridges, commit 4; IDA round 20 reader B, item 4) under the deck: the cell centres (10 apart) on the quadrangle,
		// deck - water over the water, deck - ground on land (the clearance blocks a cell when it is under 10)
		{
			Int nw = 0, nl = 0;
			Real wLo = 1e9f, wHi = -1e9f, lLo = 1e9f;
			Real lx = q[0].x, hx = q[0].x, ly = q[0].y, hy = q[0].y;
			for (Int c = 1; c < 4; ++c)
			{
				lx = min(lx, q[c].x); hx = max(hx, q[c].x); ly = min(ly, q[c].y); hy = max(hy, q[c].y);
			}
			for (Real y = floorf(ly / 10.0f) * 10.0f + 5.0f; y <= hy; y += 10.0f)
				for (Real x = floorf(lx / 10.0f) * 10.0f + 5.0f; x <= hx; x += 10.0f)
				{
					Bool in = true;
					for (Int c = 0; c < 4 && in; ++c)
					{
						const Coord3D &a = q[c], &b = q[(c + 1) % 4];
						const Real cr = (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
						const Real cr0 = (b.x - a.x) * (q[(c + 2) % 4].y - a.y) - (b.y - a.y) * (q[(c + 2) % 4].x - a.x);
						in = cr * cr0 >= 0.0f;
					}
					if (!in)
						continue;
					const Real ground = TheTerrainLogic->getGroundHeight(x, y);
					Real waterZ = 0.0f;
					if (TheTerrainLogic->isUnderwater(x, y, &waterZ) && waterZ > ground)
					{
						++nw;
						wLo = min(wLo, v->getDeckZ() - waterZ);
						wHi = max(wHi, v->getDeckZ() - waterZ);
					}
					else
					{
						++nl;
						lLo = min(lLo, v->getDeckZ() - ground);
					}
				}
			scn("t=%u bridge %u: under the deck (cell centres on the quad): %d over water, deck - water %.4f to %.4f; %d on "
				"land, deck - ground from %.4f", t, (unsigned)(k + 1), (int)nw, nw ? wLo : 0.0f, nw ? wHi : 0.0f, (int)nl,
				nl ? lLo : 0.0f);
		}
		for (Int i = 0; i < v->getPartCount(); ++i)
		{
			const Object *p = TheGameLogic->findObjectByID(v->getPartID(i));
			if (p)
				scn("t=%u bridge %u part %d: id %u %s at %.1f %.1f %.1f angle %.1f%s", t, (unsigned)(k + 1), (int)i,
					(unsigned)p->getID(), p->getTemplate()->getName().str(), p->getPosition()->x, p->getPosition()->y,
					p->getPosition()->z, p->getOrientation() * 180.0f / PI, p->isEffectivelyDead() ? " (dead)" : "");
			else
				scn("t=%u bridge %u part %d: id %u gone", t, (unsigned)(k + 1), (int)i, (unsigned)v->getPartID(i));
		}
	}
}

// OpenCNC (rules 4, bridge package 2, E45 11-24; GGC_RA3_SCN_DECKZ_OLD; claude_docs/bridge2_plan_1123.md, bridge2_1124.md)
// the direct mode's point (no "messages: on": "<unit> move at", attackmove, path) on a Red Alert 3 bridge's quadrangle takes
// its deck's height, as the message mode's (above), the client's pick (W3DView::screenToTerrain: TerrainLogic::pickBridge) and
// the original's replays give (t38d, E3: the original's orders on bridge 1's deck carry z 280 into 693A00 and keep the
// bridge's layer, 4 / 4); it took the ground's (G-16: t30_bridge's goal at z 80, layer 1, the river bed under the deck).
// GGC_RA3_SCN_DECKZ_OLD=1, or not rules 4: the ground's, as before. The scenario tool only (no replay, no real game)
static void scnDeckZ(Coord3D &pos, UnsignedInt t, const std::string &who, const char *verb)
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SCN_DECKZ_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1'))
		return;
	for (Bridge *b = TheTerrainLogic->getFirstBridge(); b; b = b->getNext())
		if (RA3Bridge::of(b) && b->isPointOnBridge(&pos) && b->getBridgeHeight(&pos, nullptr) > pos.z)
		{
			pos.z = b->getBridgeHeight(&pos, nullptr);
			scn("t=%u %s %s %.1f %.1f: on a bridge's deck, z %.1f", t, who.c_str(), verb, pos.x, pos.y, pos.z);
		}
}

void runCommand(const ScnCommand &c, UnsignedInt t)
{
	const std::vector<std::string> &w = c.words;
	Player *me = scenarioPlayer();
	// (bridges, commit 4b) "ifenv NAME=VALUE <command>", "ifenv NAME!=VALUE <command>": the command only when the
	// environment variable NAME is (is not) VALUE; an empty VALUE: unset or empty; "ifenv NAME <command>": NAME=1. A
	// switch's expectations next to the default's in one scenario (bridge_break.txt's GGC_RA3_BRIDGE_PIECEDMG_OWN=1)
	if (w[0] == "ifenv" && w.size() >= 3)
	{
		const size_t ne = w[1].find("!=");
		const size_t eq = ne != std::string::npos ? ne : w[1].find('=');
		const std::string name = w[1].substr(0, eq);
		const std::string want = eq == std::string::npos ? std::string("1") : w[1].substr(eq + (ne != std::string::npos ? 2 : 1));
		const char *v = getenv(name.c_str());
		std::string have = v != nullptr ? v : "";
		// (landing L) GGC_RULES_ON unset: since rules 4 became the Red Alert 3 default a run without it can have the physics
		// and the fsm on; the scenarios' "ifenv GGC_RULES_ON=physics,fsm" lines mean those rules, so an unset GGC_RULES_ON
		// reads as the features this game has on ("physics,fsm", "physics", "fsm"; none: unset, as before L)
		if (name == "GGC_RULES_ON" && have.empty())
		{
			const Bool ph = OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS);
			const Bool fs = OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_STATE_MACHINE);
			have = ph && fs ? "physics,fsm" : ph ? "physics" : fs ? "fsm" : "";
		}
		const bool is = have == want;
		if (is == (ne == std::string::npos))
		{
			ScnCommand rest = c;
			rest.words.erase(rest.words.begin(), rest.words.begin() + 2);
			runCommand(rest, t);
		}
		return;
	}
	// OpenCNC (rules 4, E178 12-06; a test aid) "within <a> <b> <command>": the command only on the scenario's frames a .. b (its
	// timebase's, as the frame lines', rounded up the same way); with "every 1:" an expectation on each frame of a window (the
	// per-frame checks of magnet_order / magnet_attract: a player's order not overridden)
	if (w[0] == "within" && w.size() >= 4)
	{
		const UnsignedInt tb = g_scn.timebase;
		UnsignedInt a = (UnsignedInt)atoi(w[1].c_str()), b = (UnsignedInt)atoi(w[2].c_str());
		if (tb != 0 && tb != (UnsignedInt)LOGICFRAMES_PER_SECOND)
		{
			a = (UnsignedInt)(((unsigned long long)a * (UnsignedInt)LOGICFRAMES_PER_SECOND + tb - 1) / tb);
			b = (UnsignedInt)(((unsigned long long)b * (UnsignedInt)LOGICFRAMES_PER_SECOND + tb - 1) / tb);
		}
		if (t >= a && t <= b)
		{
			ScnCommand rest = c;
			rest.words.erase(rest.words.begin(), rest.words.begin() + 3);
			runCommand(rest, t);
		}
		return;
	}
	// (XSD fixes package 1) "ifr4new SWITCH <command>": the command only when the game is under rules 4
	// (RA3Pathfinder::ra3Rules4Game) and the _OLD switch SWITCH is not 1 (the new way on); "ifr4old SWITCH <command>": in the other
	// runs (rules 2 / 3, or SWITCH=1). A scenario's expectations of both ways, each where it holds (maxsimul.txt ...)
	if ((w[0] == "ifr4new" || w[0] == "ifr4old") && w.size() >= 3)
	{
		const char *v = getenv(w[1].c_str());
		const Bool on = RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
		if (on == (w[0] == "ifr4new"))
		{
			ScnCommand rest = c;
			rest.words.erase(rest.words.begin(), rest.words.begin() + 2);
			runCommand(rest, t);
		}
		return;
	}
	// OpenCNC (E222 12-12, the 10' leftovers 10'-b TW1 / R47B-17; TEST-ONLY: only this scenario runner reaches it) "drawmark": the logic
	// stream's draw count now kept (GetGameLogicRandomDrawCount; nothing drawn); "expect drawssince <cmp> <n>": the draws since the mark
	// (an event's own draws: the commands of its frame round it)
	static UnsignedInt s_ra3DrawMark = 0;
	if (w[0] == "drawmark")
	{
		s_ra3DrawMark = GetGameLogicRandomDrawCount();
		scn("t=%u line %d: drawmark at %u draws", t, c.line, s_ra3DrawMark);
		return;
	}
	if (w[0] == "expect" && w.size() >= 4 && w[1] == "drawssince")
	{
		const UnsignedInt n = GetGameLogicRandomDrawCount() - s_ra3DrawMark;
		char text[128];
		snprintf(text, sizeof(text), "drawssince %u %s %s", n, w[2].c_str(), w[3].c_str());
		expectResult(c, compare((Real)n, w[2], (Real)atof(w[3].c_str())), text);
		return;
	}
	// OpenCNC (rules 4, E222 12-12, 10'-b E205-DDI; TEST-ONLY) "ddisave": the WeaponStore's delayed damage written as GameLogic's save (version
	// 12) writes it and read back in place (WeaponStore::ra3SaveRoundTrip: Red Alert 3 mode's games cannot be loaded yet): an expectation,
	// PASS when what was read writes the same bytes and the count is kept. GGC_RA3_DDI_SAVE_OLD=1 or not rules 4: nothing (a line only).
	// "expect delayed <cmp> <n>": the delayed damage records now
	if (w[0] == "ddisave")
	{
		if (!RA3WeaponTemplateStore::ra3DdiSaveOn() || TheRA3WeaponStore == nullptr)
		{
			scn("t=%u line %d: ddisave: off", t, c.line);
			return;
		}
		Int before = 0, after = 0;
		const Bool same = TheRA3WeaponStore->ra3SaveRoundTrip(before, after);
		char text[160];
		snprintf(text, sizeof(text), "ddisave: %d delayed written, %d read back, %s", (int)before, (int)after, same ? "the same" : "NOT the same");
		expectResult(c, same && before == after, text);
		return;
	}
	if (w[0] == "expect" && w.size() >= 4 && w[1] == "delayed")
	{
		const Int n = TheRA3WeaponStore ? TheRA3WeaponStore->ra3DelayedCount() : 0;
		char text[128];
		snprintf(text, sizeof(text), "delayed %d %s %s", (int)n, w[2].c_str(), w[3].c_str());
		expectResult(c, compare((Real)n, w[2], (Real)atof(w[3].c_str())), text);
		return;
	}
	// OpenCNC (E145 12-04, the weapon package one; TEST-ONLY: only this scenario runner reaches it, never a replay, a game, an AI's or
	// a network game) "loadclips": every weapon made from now on starts with its clip full, as before WPN-3 (Weapon::ra3StartNew:
	// the original's new weapon starts empty and reloads, 742470), for the scenarios whose units must be ready from their making
	// (their tests are of something else; WPN-3's own: newunit_firstshot.txt); "loadclips off": not any more. Written
	// "0: ifr4new GGC_RA3_INSTANT_CLIP_OLD loadclips" before a scenario's first command (the old way loads them anyway). It only
	// sets a flag the making reads (Weapon::ra3SetScenarioLoadedClips): no random value drawn, no reload, status or timer touched
	if (w[0] == "loadclips")
	{
		const Bool on = !(w.size() >= 2 && w[1] == "off");
		RA3Weapon::ra3SetScenarioLoadedClips(on);
		scn("t=%u line %d: loadclips %s", t, c.line, on ? "on" : "off");
		return;
	}
	if (w[0] == "spawn" && w.size() >= 5)
	{
		// (R5.8) neutral: the map's neutral player (a civilian building); (R7.8 (4)) p<k>: the k-th slot's
		Player *owner = ownerNamed(w[2], me);
		size_t i = 4;
		Coord3D pos;
		if (!owner || !parseWhere(w, i, pos))
		{
			scn("line %d: spawn %s: no owner or position", c.line, w[1].c_str());
			return;
		}
		Real angle = 0;
		Bool onWater = FALSE, solid = TRUE;
		for (size_t k = i; k < w.size(); ++k)
		{
			if (w[k] == "facing" && k + 1 < w.size())
				angle = (Real)atof(w[++k].c_str()) * PI / 180;
			else if (w[k] == "solid")
				solid = TRUE;
			else if (w[k] == "nosolid")
				solid = FALSE;
			else if (w[k] == "onwater")
				onWater = TRUE;   // (R11.2 (6)) at the sea's surface, as an OCL's USE_WATER_SURFACE puts it (a radiation field)
		}
		Object *o = create(w[3].c_str(), owner, pos, angle);
		if (!o)
		{
			scn("line %d: spawn %s: %s could not be created", c.line, w[1].c_str(), w[3].c_str());
			return;
		}
		Real waterZ;
		if (onWater && TheTerrainLogic->isUnderwater(o->getPosition()->x, o->getPosition()->y, &waterZ) && waterZ > o->getPosition()->z)
		{
			Coord3D at = *o->getPosition();
			at.z = waterZ;
			o->setPosition(&at);
		}
		// (M3 item 6) "solid": into the pathfinding map (the grid, the navmesh's tiles, the steering's obstacles), as a
		// building put down is; the terrain is not flattened (the scenarios' ground is flat). By default since 2026-11-04
		// (the baselines re-recorded); "nosolid": out of the map, as before
		if (solid)
			TheAI->pathfinder()->addObjectToPathfindMap(o);
		g_scn.units[w[1]] = o->getID();
		g_scn.kinds[w[1]] = o->getTemplate();
		g_scn.mine[w[1]] = owner == me;
		if (owner != me && o->getAI())
			o->getAI()->aiIdle(CMD_FROM_SCRIPT);   // only defends itself unless ordered
		scn("t=%u spawned %s = %s (id %u) at %.1f %.1f", t, w[1].c_str(), w[3].c_str(), (unsigned)o->getID(),
		    o->getPosition()->x, o->getPosition()->y);
		return;
	}
	if (w[0] == "squad" && w.size() >= 6)
	{
		// (R7.8 (4)) squad <name> <owner> <GameObject> <count> <where> [facing <degrees>] [spacing <d>]: that many in
		// rows (a square) around the place, facing that way; the group <name>, "<name>#<n>" each
		Player *owner = ownerNamed(w[2], me);
		const int count = atoi(w[4].c_str());
		size_t i = 5;
		Coord3D pos;
		if (!owner || count <= 0 || !parseWhere(w, i, pos))
		{
			scn("line %d: squad %s: no owner, count or position", c.line, w[1].c_str());
			return;
		}
		Real angle = 0, spacing = 40;
		for (; i + 1 < w.size(); i += 2)
		{
			if (w[i] == "facing")
				angle = (Real)atof(w[i + 1].c_str()) * PI / 180;
			else if (w[i] == "spacing")
				spacing = (Real)atof(w[i + 1].c_str());
		}
		const int side = (int)ceil(sqrt((double)count));
		std::vector<ObjectID> &g = g_scn.groups[w[1]];
		g.clear();
		for (int k = 0; k < count; ++k)
		{
			Coord3D at = pos;
			at.x += ((k % side) - (side - 1) * 0.5f) * spacing;
			at.y += ((k / side) - (side - 1) * 0.5f) * spacing;
			Object *o = create(w[3].c_str(), owner, at, angle);
			if (!o)
			{
				scn("line %d: squad %s: %s could not be created", c.line, w[1].c_str(), w[3].c_str());
				return;
			}
			char name[96];
			snprintf(name, sizeof(name), "%s#%d", w[1].c_str(), k + 1);
			g.push_back(o->getID());
			g_scn.units[name] = o->getID();
			g_scn.kinds[name] = o->getTemplate();
			g_scn.mine[name] = owner == me;
			if (owner != me && o->getAI())
				o->getAI()->aiIdle(CMD_FROM_SCRIPT);
		}
		scn("t=%u squad %s: %d %s around %.0f %.0f", t, w[1].c_str(), count, w[3].c_str(), pos.x, pos.y);
		return;
	}
	// area <name> <x0> <y0> <x1> <y1>: a trigger area for the map scripts (campaign5 act / cond)
	if (w[0] == "area" && w.size() >= 6)
	{
		const Int x[2] = {atoi(w[2].c_str()), atoi(w[4].c_str())}, y[2] = {atoi(w[3].c_str()), atoi(w[5].c_str())};
		PolygonTrigger *area = newInstance(PolygonTrigger)(4);
		area->setTriggerName(AsciiString(w[1].c_str()));
		for (Int i = 0; i < 4; ++i)
		{
			ICoord3D corner;
			corner.x = x[i == 1 || i == 2 ? 1 : 0];
			corner.y = y[i / 2];
			corner.z = 0;
			area->addPoint(corner);
		}
		PolygonTrigger::addPolygonTrigger(area);
		return;
	}
	if (w[0] == "lua" && w.size() >= 2)
	{
		// (R7.5) the scenario's Lua (see openScenarioModule)
		RA3UI *ui = RA3UI::instance(TRUE);
		lua_State *L = ui && ui->lua().isOpen() ? ui->lua().state() : nullptr;
		if (!L)
		{
			scn("t=%u line %d: no Lua state", t, c.line);
			return;
		}
		openScenarioModule(L);
		// (R11.3) the words after the module's name: scenario.args (the sweep's units, what to leave out)
		lua_getglobal(L, "scenario");
		lua_createtable(L, (int)(w.size() > 2 ? w.size() - 2 : 0), 0);
		for (size_t i = 2; i < w.size(); ++i)
		{
			lua_pushstring(L, w[i].c_str());
			lua_rawseti(L, -2, (lua_Integer)(i - 1));
		}
		lua_setfield(L, -2, "args");
		lua_pop(L, 1);
		// (R7.6) it may play with the mouse (apt.inject) and its clicks go by the view: the player's own mouse (the
		// window may lie under it, held at its edge) must neither scroll it nor reach the interface or the game
		if (TheLookAtTranslator)
			TheLookAtTranslator->setScreenEdgeScrollMode(0);
		RA3UI::scriptedMouse(TRUE);
		lua_getglobal(L, "require");
		lua_pushstring(L, w[1].c_str());
		if (!ui->lua().protectedCall(1, 1))
		{
			scn("t=%u line %d: lua %s: %s", t, c.line, w[1].c_str(), ui->lua().lastError().str());
			return;
		}
		if (!lua_istable(L, -1))
		{
			lua_pop(L, 1);
			scn("t=%u line %d: lua %s gives no table of steps", t, c.line, w[1].c_str());
			return;
		}
		if (g_scn.luaSteps != LUA_NOREF)
			luaL_unref(L, LUA_REGISTRYINDEX, g_scn.luaSteps);
		g_scn.luaSteps = luaL_ref(L, LUA_REGISTRYINDEX);
		g_scn.luaCommand = c;
		scn("t=%u lua %s", t, w[1].c_str());
		return;
	}
	if (w[0] == "quit")
	{
		scn("t=%u quit", t);
		RA3OriginalReplay::report();
		g_scn.finished = true;
		scn("expectations: %u passed, %u failed", g_scn.passed, g_scn.failed);
		RA3Game::gapReport("scenario quit");
		TheGameEngine->setQuitting(TRUE);
		return;
	}
	if (w[0] == "movie" && w.size() >= 2)
	{
		// a Red Alert 3 movie (Data/Movies/<name>.vp6) over the game, like the in-game movies
		if (TheInGameUI)
			TheInGameUI->playMovie(AsciiString(w[1].c_str()));
		scn("t=%u movie %s", t, w[1].c_str());
		return;
	}
	if (w[0] == "find" && w.size() >= 6)
	{
		// (R6.1) find <unit> <GameObject> <where>: the name for the one of them nearest that place (the map's, or what
		// another object made: the refinery's free miner)
		size_t k = 3;
		Coord3D pos;
		if (!parseWhere(w, k, pos))
		{
			scn("line %d: find %s: no position", c.line, w[1].c_str());
			return;
		}
		Object *best = nullptr;
		Real bestDist = 0;
		for (Object *x = TheGameLogic->getFirstObject(); x; x = x->getNextObject())
			if (!x->isEffectivelyDead() && x->getTemplate()->getName().compareNoCase(w[2].c_str()) == 0)
			{
				const Real dx = x->getPosition()->x - pos.x, dy = x->getPosition()->y - pos.y;
				if (!best || dx * dx + dy * dy < bestDist)
				{
					best = x;
					bestDist = dx * dx + dy * dy;
				}
			}
		if (!best)
		{
			scn("t=%u line %d: find %s: no %s", t, c.line, w[1].c_str(), w[2].c_str());
			return;
		}
		g_scn.units[w[1]] = best->getID();
		g_scn.kinds[w[1]] = best->getTemplate();
		g_scn.mine[w[1]] = best->getControllingPlayer() == me;
		scn("t=%u found %s = %s (id %u) at %.1f %.1f", t, w[1].c_str(), w[2].c_str(), (unsigned)best->getID(),
		    best->getPosition()->x, best->getPosition()->y);
		return;
	}
	if (w[0] == "name" && w.size() >= 4 && (w[2] == "id" || w[2] == "bridge"))
	{
		// (bridges, commit 0) name <name> id <n>: the object with that ObjectID (looking for test9's 19); name <name> bridge
		// <k> part <i>|shell: the k-th bridge's (from 1, in the map file's order) part i (RA3BridgeView.h: 0, 1 the
		// gatehouses, 2, 3 the end caps, 4.. the centre pieces) or its shell
		Object *o = nullptr;
		if (w[2] == "id")
			o = TheGameLogic->findObjectByID((ObjectID)atoi(w[3].c_str()));
		else if (w.size() >= 6 && w[4] == "part")
		{
			const std::vector<Object *> shells = bridgeShells();
			const size_t k = (size_t)atoi(w[3].c_str());
			Object *shell = k >= 1 && k <= shells.size() ? shells[k - 1] : nullptr;
			if (shell && w[5] == "shell")
				o = shell;
			else if (shell && !w[5].empty() && w[5].find_first_not_of("0123456789") == std::string::npos)
				o = TheGameLogic->findObjectByID(bridgeViewOf(shell)->getPartID(atoi(w[5].c_str())));
		}
		if (!o)
		{
			scn("t=%u line %d: name %s: no such object", t, c.line, w[1].c_str());
			return;
		}
		g_scn.units[w[1]] = o->getID();
		g_scn.kinds[w[1]] = o->getTemplate();
		g_scn.mine[w[1]] = o->getControllingPlayer() == me;
		scn("t=%u named %s = %s (id %u) at %.1f %.1f %.1f", t, w[1].c_str(), o->getTemplate()->getName().str(),
			(unsigned)o->getID(), o->getPosition()->x, o->getPosition()->y, o->getPosition()->z);
		return;
	}
	if (w[0] == "member" && w.size() >= 4)
	{
		// (multi-game 1.3.5) member <unit> <squad> <n>: the name for the squad's n-th member (from 1; an order to it is
		// one for its squad: a selection names the squad, an attack on another squad's member is one on that squad)
		Object *sq = unitByName(w[2]);
		const RA3HordeContain *horde = sq ? RA3HordeContain::of(sq) : nullptr;
		const Int k = atoi(w[3].c_str());
		Object *m = horde && k >= 1 && k <= horde->getMemberCount() ? TheGameLogic->findObjectByID(horde->getMember(k - 1)) : nullptr;
		if (!m)
		{
			scn("t=%u line %d: member %s: %s has no member %s", t, c.line, w[1].c_str(), w[2].c_str(), w[3].c_str());
			return;
		}
		g_scn.units[w[1]] = m->getID();
		g_scn.kinds[w[1]] = m->getTemplate();
		g_scn.mine[w[1]] = m->getControllingPlayer() == scenarioPlayer();
		scn("t=%u named %s = member %d of %s (%s, id %u)", t, w[1].c_str(), k, w[2].c_str(), m->getTemplate()->getName().str(),
		    (unsigned)m->getID());
		return;
	}
	if (w[0] == "group" && w.size() >= 3)
	{
		// (R6.10) group <name> <GameObject>[+<GameObject>...] [enemy]: names all of them the local player (or the enemy) has
		// now, alive (what his factories made); "<name> <order>" orders them all
		Player *who = w.size() >= 4 && w[3] == "enemy" ? (me ? enemyOf(me) : nullptr) : me;
		std::vector<std::string> kinds;
		for (size_t from = 0; from <= w[2].size();)
		{
			const size_t plus = w[2].find('+', from);
			kinds.push_back(w[2].substr(from, plus == std::string::npos ? std::string::npos : plus - from));
			if (plus == std::string::npos)
				break;
			from = plus + 1;
		}
		std::vector<ObjectID> &g = g_scn.groups[w[1]];
		g.clear();
		for (Object *x = TheGameLogic->getFirstObject(); x; x = x->getNextObject())
			if (who && x->getControllingPlayer() == who && !x->isEffectivelyDead())
				for (const std::string &k : kinds)
					if (x->getTemplate()->getName().compareNoCase(k.c_str()) == 0)
						g.push_back(x->getID());
		scn("t=%u group %s: %u", t, w[1].c_str(), (unsigned)g.size());
		return;
	}
	if (w[0] == "list" && w.size() >= 2)
	{
		// (R6.1) list <GameObject>: where each of them is, and whose
		for (Object *x = TheGameLogic->getFirstObject(); x; x = x->getNextObject())
			if (x->getTemplate()->getName().compareNoCase(w[1].c_str()) == 0)
				scn("t=%u %s (id %u) at %.1f %.1f, %s%s", t, w[1].c_str(), (unsigned)x->getID(), x->getPosition()->x,
				    x->getPosition()->y, x->getControllingPlayer() == me ? "mine" : x->isNeutralControlled() ? "neutral" : "another's",
				    x->isEffectivelyDead() ? ", dead" : "");
		return;
	}
	if (w[0] == "reveal")
	{
		// (R7.8 (4)) the whole map seen (the frame rate's test: everything there is drawn)
		if (me && ThePartitionManager)
			ThePartitionManager->revealMapForPlayerPermanently(me->getPlayerIndex());
		scn("t=%u the map revealed", t);
		return;
	}
	if (w[0] == "shroud")
	{
		if (me && ThePartitionManager)
		{
			PartitionCell::setNeverSeenStatus(CELLSHROUD_SHROUDED);
			ThePartitionManager->shroudMapForPlayer(me->getPlayerIndex());
		}
		scn("t=%u the map shrouded", t);
		return;
	}
	if (w[0] == "anchor" && w.size() >= 2)
	{
		size_t k = 1;
		Coord3D pos;
		if (!parseWhere(w, k, pos))
		{
			scn("t=%u line %d: anchor: no such place", t, c.line);
			return;
		}
		g_scn.anchor = pos;
		g_scn.anchored = true;
		scn("t=%u anchor %.0f %.0f: ground %.1f", t, pos.x, pos.y, TheTerrainLogic->getGroundHeight(pos.x, pos.y));
		return;
	}
	if (w[0] == "probe" && w.size() >= 2)
	{
		// the ground and water heights at a place (where the ships go: R5.6)
		size_t i = 1;
		Coord3D pos;
		if (!parseWhere(w, i, pos))
		{
			scn("line %d: probe: no position", c.line);
			return;
		}
		Real waterZ = 0, groundZ = 0;
		const Bool under = TheTerrainLogic->isUnderwater(pos.x, pos.y, &waterZ, &groundZ);
		scn("t=%u probe %.0f %.0f: ground %.1f%s", t, pos.x, pos.y, TheTerrainLogic->getGroundHeight(pos.x, pos.y),
		    under ? (" WATER at " + std::to_string((int)waterZ)).c_str() : "");
		return;
	}
	if (w[0] == "query" && w.size() >= 3)
	{
		// (R11.2) query <unit> <unit2> [<tag>]: what the engine says about the first attacking the second, one
		// "[ra3matrix]" line (tools/ra3/matrix.py): whether it can (by the player's order, by its own AI), the weapon
		// it would choose and that weapon's damage estimate and range, how far they are, the second's health, whether
		// the first is attacking it now, the second's anti mask (what a weapon must be able to hit, with Red Alert 3's
		// classes), each weapon of the first
		Object *a = unitByName(w[1]);
		Object *v = unitByName(w[2]);
		const char *tag = w.size() >= 4 ? w[3].c_str() : "-";
		if (!a || !v)
		{
			scn("t=%u line %d: query: %s or %s is not there", t, c.line, w[1].c_str(), w[2].c_str());
			fprintf(stderr, "[ra3matrix] %s gone a=%s t=%s\n", tag, a ? a->getTemplate()->getName().str() : w[1].c_str(),
			        v ? v->getTemplate()->getName().str() : w[2].c_str());
			return;
		}
		static const char *const RESULTS[] = {"no", "invalid", "aftermoving", "yes"};
		auto result = [](CanAttackResult r) { return (Int)r >= 0 && (Int)r < 4 ? RESULTS[(Int)r] : "?"; };
		const CanAttackResult byPlayer = a->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, v, CMD_FROM_PLAYER);
		const CanAttackResult byAI = a->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, v, CMD_FROM_AI);
		std::string weapon = "none";
		Real estimate = 0, range = 0;
		Int slot = -1;
		if (!a->isEffectivelyDead() && a->chooseBestWeaponForTarget(v, PREFER_MOST_DAMAGE, CMD_FROM_PLAYER))
		{
			WeaponSlotType ws = PRIMARY_WEAPON;
			if (Weapon *wp = a->getCurrentWeapon(&ws))
			{
				weapon = wp->getName().str();
				estimate = wp->estimateWeaponDamage(a, v);
				range = wp->getAttackRange(a);
				slot = (Int)ws;
			}
		}
		// each weapon of the first: its slot, whether it may target the second, its estimate, range and minimum range
		std::string slots;
		for (Int s = 0; s < RA3_WEAPONSLOT_COUNT; ++s)
			if (Weapon *wp = a->getWeaponInWeaponSlot((WeaponSlotType)s))
			{
				char one[256];
				snprintf(one, sizeof(one), "%s%d:%s:%d:%.1f:%.0f:%.0f", slots.empty() ? "" : ",", (int)s, wp->getName().str(),
				         RA3WeaponSet::antiMaskTakes(wp->getAntiMask(), v, RA3Weapon::orNone(wp).getForbiddenAntiMask()) ? 1 : 0, wp->estimateWeaponDamage(a, v),
				         wp->getAttackRange(a), wp->getTemplate()->getMinimumAttackRange());
				slots += one;
			}
		const AIUpdateInterface *ai = a->getAI();
		const Bool attacking = ai && ai->getCurrentVictim() == v;
		const BodyModuleInterface *body = v->getBodyModule();
		const Real dx = a->getPosition()->x - v->getPosition()->x, dy = a->getPosition()->y - v->getPosition()->y;
		fprintf(stderr, "[ra3matrix] %s t=%u a=%s v=%s player=%s ai=%s weapon=%s slot=%d estimate=%.1f range=%.0f dist=%.0f "
		        "health=%.0f/%.0f attacking=%d vairborne=%d vwater=%d dead=%d vmask=0x%x slots=%s\n", tag, t, a->getTemplate()->getName().str(),
		        v->getTemplate()->getName().str(), result(byPlayer), result(byAI), weapon.c_str(), slot, estimate, range,
		        sqrtf(dx * dx + dy * dy), body ? body->getHealth() : -1.0f, body ? body->getMaxHealth() : -1.0f, attacking ? 1 : 0,
		        v->isAirborneTarget() ? 1 : 0,
		        TheTerrainLogic && TheTerrainLogic->isUnderwater(v->getPosition()->x, v->getPosition()->y) ? 1 : 0,
		        v->isEffectivelyDead() ? 1 : 0, (unsigned)RA3WeaponSet::victimAntiMask(v, TRUE), slots.empty() ? "-" : slots.c_str());
		return;
	}
	if (w[0] == "cells" && w.size() >= 5)
	{
		// (R6.10) cells <x0> <y0> <x1> <y1>: the pathfinder's ground cells there, a line each 10 down from y1 ('.' clear,
		// 'w' water, '#' cliff, 'r' rubble, 'o' structure, 'x' impassable), and the zone of the first
		RA3Pathfinder *pf = RA3Pathfinder::get();
		if (!pf)
			return;
		const Int x0 = atoi(w[1].c_str()), y0 = atoi(w[2].c_str()), x1 = atoi(w[3].c_str()), y1 = atoi(w[4].c_str());
		for (Int y = y1; y >= y0; y -= 10)
		{
			std::string row;
			for (Int x = x0; x <= x1; x += 10)
			{
				Coord3D at = {(Real)x, (Real)y, 0};
				const PathfindCell *cell = pf->getClippedCell(LAYER_GROUND, &at);
				static const char TYPES[] = ".w#rob?x", TYPES20[] = ".w#roxxw?oo";
				const Int on = pf->ra3Map10() ? -1 : pf->ra3TypeAt(1, at);	// (a cell of 20 shows twice)
				row += cell ? TYPES[cell->getType() & 7] : on >= 0 && on <= 10 ? TYPES20[on] : ' ';
			}
			scn("t=%u cells %5d %s", t, (int)y, row.c_str());
		}
		return;
	}
	if (w[0] == "placerotate" && w.size() >= 6)
	{
		// (rules 4, base package 1, BASE1-6) placerotate <GameObject> <x> <y> <toX> <toY> [expect <x> <y> <degrees>]: the building at
		// x, y dragged toward the ground point toX, toY (RA3PlacementAssist::rotate, as game.snapRotate; "off" under
		// GGC_RA3_PLACE_DRAGROT_OLD=1 or not under rules 4), "[ra3place] rotate" in the log; within 0.02 and 0.05 degrees
		const ThingTemplate *tt = findThing(w[1].c_str());
		if (!tt || !me)
		{
			scn("t=%u line %d: placerotate %s: no such object or no player", t, c.line, w[1].c_str());
			return;
		}
		if (!RA3PlacementAssist::dragOn())
		{
			scn("t=%u placerotate %s: off", t, w[1].c_str());
			return;
		}
		Coord3D at, to;
		at.x = (Real)atof(w[2].c_str());
		at.y = (Real)atof(w[3].c_str());
		at.z = 0;
		to.x = (Real)atof(w[4].c_str());
		to.y = (Real)atof(w[5].c_str());
		to.z = 0;
		const Coord3D from = at;
		float angle = 0;
		const bool hinted = RA3PlacementAssist::rotate(tt, me, at, to, angle);
		fprintf(stderr, "[ra3place] rotate %s at %.2f %.2f toward %.2f %.2f -> %.2f %.2f %.2f facing %.2f%s\n", w[1].c_str(), from.x,
		        from.y, to.x, to.y, at.x, at.y, at.z, angle * 180.0f / PI, hinted ? " (a hint)" : "");
		scn("t=%u placerotate %s %.2f %.2f toward %.2f %.2f -> %.2f %.2f facing %.2f%s", t, w[1].c_str(), from.x, from.y, to.x, to.y,
		    at.x, at.y, angle * 180.0f / PI, hinted ? " (a hint)" : "");
		if (w.size() >= 10 && w[6] == "expect")
		{
			Real d = angle * 180.0f / PI - (Real)atof(w[9].c_str());
			while (d > 180.0f)
				d -= 360.0f;
			while (d <= -180.0f)
				d += 360.0f;
			char text[192];
			snprintf(text, sizeof(text), "placerotate %s %s %s toward %s %s -> %s %s %s", w[1].c_str(), w[2].c_str(), w[3].c_str(),
			         w[4].c_str(), w[5].c_str(), w[7].c_str(), w[8].c_str(), w[9].c_str());
			expectResult(c, fabs(at.x - (Real)atof(w[7].c_str())) <= 0.02f && fabs(at.y - (Real)atof(w[8].c_str())) <= 0.02f &&
			                 fabs(d) <= 0.05f, text);
		}
		return;
	}
	if (w[0] == "placegrid" && w.size() >= 6)
	{
		// (rules 4, terrain package R40C-1 / R40C-6 / R40C-17; claude_docs/terrain_1128.md) placegrid <yard> <GameObject> <x> <y>
		// <degrees> [cell <i> <j> <FF | FB | NF | NB | none>]... [count <FF | FB | NF | NB> <n>]... [foot <n>] [place <yes | no>]: the
		// placement grid the interface shows for that building there (RA3PlacementGrid::judge, as game.grid, for the yard's
		// player), each cell "[ra3grid] cell" in the log (the logic's i, j, footprint or not, its verdict, how drawn); a cell's
		// kind (none: not drawn, not in the grid), a kind's count, how many footprint cells; whether the yard may put it down there (whyNotHere, its
		// answer in the log). Under GGC_RA3_GRID_CELLCHECK_OLD=1 (or not rules 4) the old grid: its cells' kinds, no verdicts
		Object *yard = unitByName(w[1]);
		const ThingTemplate *tt = findThing(w[2].c_str());
		const RA3ConstructionQueue *cq = yard ? RA3ConstructionQueue::of(yard) : nullptr;
		Player *owner = yard ? yard->getControllingPlayer() : nullptr;
		if (!tt || !cq || !owner)
		{
			scn("t=%u line %d: placegrid %s %s: no such yard or object", t, c.line, w[1].c_str(), w[2].c_str());
			return;
		}
		Coord3D at;
		at.x = (Real)atof(w[3].c_str());
		at.y = (Real)atof(w[4].c_str());
		at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
		const Real angle = (Real)atof(w[5].c_str()) * PI / 180;
		const char *why = cq->whyNotHere(tt, at, angle);
		std::vector<RA3PlacementGrid::Judged> cells;
		const bool judged = RA3PlacementGrid::judge(tt, owner, at, angle, why == nullptr, cells);
		static const char *const KINDS[] = {"NF", "NB", "FF", "FB", "WL"};
		Int count[5] = {0, 0, 0, 0, 0};
		for (const RA3PlacementGrid::Judged &one : cells)
		{
			if (one.kind >= 0 && one.kind < 5)
				++count[one.kind];
			fprintf(stderr, "[ra3grid] cell %d %d %s code %d %s\n", one.i, one.j, one.foot ? "foot" : "near", one.code,
			        one.kind >= 0 && one.kind < 5 ? KINDS[one.kind] : "none");
		}
		scn("t=%u placegrid %s at %.2f %.2f facing %.1f: %s grid, %d cells: FF %d FB %d NF %d NB %d WL %d; %s%s", t, w[2].c_str(), at.x, at.y,
		    (Real)atof(w[5].c_str()), judged ? "the original's" : "the old", (int)cells.size(), count[2], count[3],
		    count[0], count[1], count[4], why ? "refused: " : "may stand", why ? why : "");
		for (size_t k = 6; k < w.size();)
		{
			char text[200];
			if (w[k] == "cell" && k + 3 < w.size())
			{
				const int ci = atoi(w[k + 1].c_str()), cj = atoi(w[k + 2].c_str());
				const char *got = "none";
				for (const RA3PlacementGrid::Judged &one : cells)
					if (one.i == ci && one.j == cj && one.kind >= 0 && one.kind < 5)
						got = KINDS[one.kind];
				snprintf(text, sizeof(text), "placegrid %s cell %d %d %s (it is %s)", w[2].c_str(), ci, cj, w[k + 3].c_str(), got);
				expectResult(c, w[k + 3] == got, text);
				k += 4;
			}
			else if (w[k] == "count" && k + 2 < w.size())
			{
				int n = -1;
				for (int q = 0; q < 5; ++q)
					if (w[k + 1] == KINDS[q])
						n = count[q];
				snprintf(text, sizeof(text), "placegrid %s count %s %s (it is %d)", w[2].c_str(), w[k + 1].c_str(), w[k + 2].c_str(), n);
				expectResult(c, n == atoi(w[k + 2].c_str()), text);
				k += 3;
			}
			else if (w[k] == "foot" && k + 1 < w.size())
			{
				int n = 0;
				for (const RA3PlacementGrid::Judged &one : cells)
					if (one.foot)
						++n;
				snprintf(text, sizeof(text), "placegrid %s foot %s (it has %d)", w[2].c_str(), w[k + 1].c_str(), n);
				expectResult(c, n == atoi(w[k + 1].c_str()), text);
				k += 2;
			}
			else if (w[k] == "place" && k + 1 < w.size())
			{
				snprintf(text, sizeof(text), "placegrid %s place %s (%s)", w[2].c_str(), w[k + 1].c_str(), why ? why : "it may stand");
				expectResult(c, (why == nullptr) == (w[k + 1] == "yes"), text);
				k += 2;
			}
			else
			{
				scn("t=%u line %d: placegrid: what is %s?", t, c.line, w[k].c_str());
				break;
			}
		}
		return;
	}
	if (w[0] == "placedrag" && w.size() >= 4)
	{
		// (rules 4, terrain package, BASE1-6: the user's decision of 11-27 23:51) placedrag <dx> <dy> <yes | no>: whether a move of
		// dx, dy pixels from where the building being placed was pressed turns it (RA3PlacementAssist::dragStarts, which
		// commandbar.lua's drag asks: any move; GGC_RA3_DRAG_START_OLD=1: 6 pixels); client only
		bool atOnce = false;
		const bool starts = RA3PlacementAssist::dragStarts(atof(w[1].c_str()), atof(w[2].c_str()), &atOnce);
		scn("t=%u placedrag %s %s: %s (%s)", t, w[1].c_str(), w[2].c_str(), starts ? "it turns" : "it does not turn",
		    atOnce ? "at once, again at the release" : "from 6 pixels");
		char text[160];
		snprintf(text, sizeof(text), "placedrag %s %s %s", w[1].c_str(), w[2].c_str(), w[3].c_str());
		expectResult(c, starts == (w[3] == "yes"), text);
		return;
	}
	if ((w[0] == "placehints" || w[0] == "placesnap") && w.size() >= 2)
	{
		// (rules 4, base package 1 / M-43; claude_docs/base1_1123.md) the interface's placement assistance without the interface
		// (RA3PlacementAssist, GameClient/RA3GameAPI.h), for the scenario's player; logs and expectations only:
		// placehints <GameObject> [count <op> <n>] [has <x> <y> <degrees>] [hasnot <x> <y>]: the hints placing it shows (AA31C0;
		// none under GGC_RA3_ASSIST_PLACE_OLD=1 or not under rules 4), each "[ra3place] hint" in the log;
		// placesnap <GameObject> <x> <y> [facing <degrees>] [expect <x> <y> <degrees>]: where game.snap puts a cursor's point
		// there (544E40, then A867A0; facing: its PlacementViewAngle unless given), "[ra3place] snap"; within 0.02 and 0.05 degrees
		const ThingTemplate *tt = findThing(w[1].c_str());
		if (!tt || !me)
		{
			scn("t=%u line %d: %s %s: no such object or no player", t, c.line, w[0].c_str(), w[1].c_str());
			return;
		}
		auto close2 = [](Real a, Real b) { return fabs(a - b) <= 0.02f; };
		auto sameAngle = [](Real radians, Real degrees)
		{
			Real d = radians * 180.0f / PI - degrees;
			while (d > 180.0f)
				d -= 360.0f;
			while (d <= -180.0f)
				d += 360.0f;
			return fabs(d) <= 0.05f;
		};
		if (w[0] == "placehints")
		{
			std::vector<RA3PlacementAssist::Hint> hints;
			if (RA3PlacementAssist::on())
				RA3PlacementAssist::build(tt, me, hints);
			scn("t=%u placehints %s: %d", t, w[1].c_str(), (int)hints.size());
			for (size_t h = 0; h < hints.size(); ++h)
			{
				const RA3PlacementAssist::Hint &x = hints[h];
				const Object *node = TheGameLogic->findObjectByID((ObjectID)x.node);
				fprintf(stderr, "[ra3place] hint %d: node %u %s at %.2f %.2f -> %s at %.2f %.2f %.2f facing %.2f opacity %.2f\n", (int)h,
				        x.node, node ? node->getTemplate()->getName().str() : "?", node ? node->getPosition()->x : 0.0f,
				        node ? node->getPosition()->y : 0.0f, x.hint ? x.hint->getName().str() : "?", x.pos.x, x.pos.y, x.pos.z,
				        x.angle * 180.0f / PI, x.opacity);
			}
			for (size_t k = 2; k < w.size();)
			{
				char text[192];
				if (w[k] == "count" && k + 2 < w.size())
				{
					snprintf(text, sizeof(text), "placehints %s count %s %s (%d)", w[1].c_str(), w[k + 1].c_str(), w[k + 2].c_str(),
					         (int)hints.size());
					expectResult(c, compare((Real)hints.size(), w[k + 1], (Real)atof(w[k + 2].c_str())), text);
					k += 3;
				}
				else if ((w[k] == "has" && k + 3 < w.size()) || (w[k] == "hasnot" && k + 2 < w.size()))
				{
					const bool want = w[k] == "has";
					const Real x = (Real)atof(w[k + 1].c_str()), y = (Real)atof(w[k + 2].c_str());
					bool found = false;
					for (const RA3PlacementAssist::Hint &h : hints)
						found = found || (close2(h.pos.x, x) && close2(h.pos.y, y) && (!want || sameAngle(h.angle, (Real)atof(w[k + 3].c_str()))));
					snprintf(text, sizeof(text), "placehints %s %s %s %s%s%s", w[1].c_str(), w[k].c_str(), w[k + 1].c_str(),
					         w[k + 2].c_str(), want ? " " : "", want ? w[k + 3].c_str() : "");
					expectResult(c, found == want, text);
					k += want ? 4 : 3;
				}
				else
				{
					scn("t=%u line %d: placehints: what is %s?", t, c.line, w[k].c_str());
					break;
				}
			}
			return;
		}
		if (w.size() < 4)
		{
			scn("t=%u line %d: placesnap: no place", t, c.line);
			return;
		}
		Coord3D at;
		at.x = (Real)atof(w[2].c_str());
		at.y = (Real)atof(w[3].c_str());
		at.z = 0;
		size_t k = 4;
		Real angle = tt->getPlacementViewAngle();
		if (k + 1 < w.size() && w[k] == "facing")
		{
			angle = (Real)atof(w[k + 1].c_str()) * PI / 180;
			k += 2;
		}
		const Coord3D from = at;
		const bool hinted = RA3PlacementAssist::cursor(tt, me, at, angle);
		fprintf(stderr, "[ra3place] snap %s cursor %.2f %.2f -> %.2f %.2f %.2f facing %.2f%s\n", w[1].c_str(), from.x, from.y, at.x, at.y,
		        at.z, angle * 180.0f / PI, hinted ? " (a hint)" : "");
		scn("t=%u placesnap %s %.2f %.2f -> %.2f %.2f facing %.2f%s", t, w[1].c_str(), from.x, from.y, at.x, at.y, angle * 180.0f / PI,
		    hinted ? " (a hint)" : "");
		if (k + 3 < w.size() && w[k] == "expect")
		{
			char text[192];
			snprintf(text, sizeof(text), "placesnap %s %s %s -> %s %s %s", w[1].c_str(), w[2].c_str(), w[3].c_str(), w[k + 1].c_str(),
			         w[k + 2].c_str(), w[k + 3].c_str());
			expectResult(c, close2(at.x, (Real)atof(w[k + 1].c_str())) && close2(at.y, (Real)atof(w[k + 2].c_str())) &&
			                 sameAngle(angle, (Real)atof(w[k + 3].c_str())), text);
		}
		return;
	}
	if (w[0] == "legal" && w.size() >= 3)
	{
		// (R6.4) legal <GameObject> <where>: whether that building may stand there on the ground (BuildAssistant's code:
		// 0 yes, 1 the terrain, 2 not flat, 3 something in the way, ...), not asking where the player may build
		size_t i = 2;
		Coord3D pos;
		const ThingTemplate *tt = findThing(w[1].c_str());
		if (!tt || !parseWhere(w, i, pos))
		{
			scn("line %d: legal %s: no such object or place", c.line, w[1].c_str());
			return;
		}
		pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
		const LegalBuildCode code = TheBuildAssistant->isLocationLegalToBuild(&pos, tt, 0, BuildAssistant::TERRAIN_RESTRICTIONS |
		                                                                      BuildAssistant::NO_OBJECT_OVERLAP, nullptr, me);
		scn("t=%u legal %s at %.0f %.0f: %d", t, w[1].c_str(), pos.x, pos.y, (int)code);
		return;
	}
	if (w[0] == "fx" && w.size() >= 4)
	{
		// a Red Alert 3 FXList at a place (what the weapons and deaths play), for the eye
		size_t i = 2;
		Coord3D pos;
		if (!parseWhere(w, i, pos))
		{
			scn("line %d: fx %s: no position", c.line, w[1].c_str());
			return;
		}
		pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
		Coord3D target = pos;
		const bool aimed = i + 2 < w.size() && w[i] == "to";
		if (aimed)
		{
			target.x = (Real)atof(w[i + 1].c_str());
			target.y = (Real)atof(w[i + 2].c_str());
			target.z = TheTerrainLogic->getGroundHeight(target.x, target.y) + 10;
		}
		SageFXListStore::playFXListById(Sage::instanceHash(w[1].c_str()), &pos, nullptr, nullptr, aimed ? &target : nullptr, nullptr);
		scn("t=%u fx %s at %.0f %.0f", t, w[1].c_str(), pos.x, pos.y);
		return;
	}
	if (w[0] == "play" && w.size() >= 2)
	{
		// an audio event, not tied to a unit (interface sounds, speech)
		AudioEventRTS ev(AsciiString(w[1].c_str()));
		const AudioHandle h = TheAudio ? TheAudio->addAudioEvent(&ev) : 0;
		scn("t=%u play %s (handle %u)", t, w[1].c_str(), (unsigned)h);
		return;
	}
	if (w[0] == "report" && w.size() == 2 && w[1] == "bridges" && !g_scn.units.count(w[1]) && !g_scn.groups.count(w[1]))
	{
		// (bridges, commit 0) Red Alert 3's bridges (a unit or group of that name: as before)
		reportBridges(t);
		return;
	}
	if (w[0] == "report")
	{
		// (a group: each of it)
		for (size_t i = 1; i < w.size(); ++i)
			if (g_scn.groups.count(w[i]))
				for (size_t k = 1; k <= g_scn.groups[w[i]].size(); ++k)
					reportUnit(w[i] + "#" + std::to_string(k), t);
			else
				reportUnit(w[i], t);
		return;
	}
	if (w[0] == "measure" && w.size() >= 2)
	{
		if (w.size() >= 3 && w[2] == "report")
		{
			reportMeasure(w[1], t);
			return;
		}
		Object *o = unitByName(w[1]);
		if (!o)
		{
			scn("line %d: measure %s: no such unit", c.line, w[1].c_str());
			return;
		}
		Measure m;
		m.unit = o->getID();
		m.start = TheGameLogic->getFrame();
		for (Int k = 0; k < RA3_WEAPONSLOT_COUNT; ++k)
			if (const Weapon *wp = o->getWeaponInWeaponSlot((WeaponSlotType)k))
				m.lastShot[k] = wp->getLastShotFrame();
		if (w.size() >= 4 && w[2] == "vs")
			if (Object *target = unitByName(w[3]))
			{
				m.target = target->getID();
				if (target->getBodyModule())
					m.lastHealth = target->getBodyModule()->getHealth();
			}
		g_measures[w[1]] = m;
		scn("t=%u measuring %s%s%s", t, w[1].c_str(), m.target != INVALID_ID ? " vs " : "", m.target != INVALID_ID ? w[3].c_str() : "");
		return;
	}
	if (w[0] == "lineup" && w.size() >= 6)
	{
		// (1.1) lineup <prefix> <owner> <side> units|structures <where> [columns <n>] [spacing <d>] [facing <degrees>]:
		// every kind of object of that side with a build cost (its units, or its buildings), by name, in rows from the
		// place (the next rows further along y); each "<prefix><k>", the group "<prefix>" and each row's "<prefix>.<row>"
		// (camera, shot)
		Player *owner = ownerNamed(w[2], me);
		const bool structures = w[4] == "structures";
		size_t i = 5;
		Coord3D pos;
		if (!owner || (!structures && w[4] != "units") || !parseWhere(w, i, pos))
		{
			scn("line %d: lineup %s: no owner, kind or position", c.line, w[1].c_str());
			return;
		}
		int columns = 10;
		Real spacing = structures ? 250.0f : 80.0f, angle = 0;
		for (; i + 1 < w.size(); i += 2)
		{
			if (w[i] == "columns")
				columns = std::max(1, atoi(w[i + 1].c_str()));
			else if (w[i] == "spacing")
				spacing = (Real)atof(w[i + 1].c_str());
			else if (w[i] == "facing")
				angle = (Real)atof(w[i + 1].c_str()) * PI / 180;
		}
		const std::vector<std::string> kinds = lineupObjects(w[3], structures);
		std::vector<ObjectID> &all = g_scn.groups[w[1]];
		all.clear();
		for (size_t k = 0; k < kinds.size(); ++k)
		{
			const int row = (int)k / columns + 1;
			Coord3D at = pos;
			at.x += (Real)((int)k % columns) * spacing;
			at.y += (Real)(row - 1) * spacing;
			const std::string name = w[1] + std::to_string(k + 1);
			Object *o = create(kinds[k].c_str(), owner, at, angle);
			if (!o)
			{
				scn("t=%u lineup %s: %s could not be created", t, name.c_str(), kinds[k].c_str());
				continue;
			}
			g_scn.units[name] = o->getID();
			g_scn.kinds[name] = o->getTemplate();
			g_scn.mine[name] = owner == me;
			if (owner != me && o->getAI())
				o->getAI()->aiIdle(CMD_FROM_SCRIPT);
			all.push_back(o->getID());
			g_scn.groups[w[1] + "." + std::to_string(row)].push_back(o->getID());
			scn("t=%u lineup %s = %s (row %d) at %.0f %.0f", t, name.c_str(), kinds[k].c_str(), row, at.x, at.y);
		}
		scn("t=%u lineup %s: %u %s of side %s in %d rows", t, w[1].c_str(), (unsigned)all.size(), w[4].c_str(), w[3].c_str(),
		    (int)(kinds.size() + columns - 1) / columns);
		return;
	}
	// (1.1) shot <name> [<group>]: the next frame shown saved as <VK8_DUMP_DIR>\<name>.bmp (with a group: only when it
	// has something left)
	if (w[0] == "shot" && w.size() >= 2)
	{
		Coord3D centre;
		if (w.size() >= 3 && !groupCentre(w[2], centre))
			return;
		if (TheDisplay)
			TheDisplay->dumpNextFrame(w[1].c_str());
		scn("t=%u shot %s", t, w[1].c_str());
		return;
	}
	// OpenCNC (E161 12-06, PT6-8; the playtest's issue 1) uimoveclient <unit> <where>: as uimove, but asked as the interface asks it,
	// outside the logic's update (GameLogic's in-update flag off while it asks: ra3ZoneMayBuild sees what the interface's query sees)
	if (w[0] == "uimoveclient" && w.size() >= 4)
	{
		Object *o = unitByName(w[1]);
		size_t k = 2;
		Coord3D at;
		if (!o || !o->getDrawable() || !TheInGameUI || !TheGameLogic || !parseWhere(w, k, at))
		{
			scn("t=%u uimoveclient %s: no such unit or place", t, w[1].c_str());
			return;
		}
		at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
		TheInGameUI->deselectAllDrawables();
		TheInGameUI->selectDrawable(o->getDrawable());
		RA3Commands::postSelect(std::vector<const Object *>{o});
		static CommandTranslator s_uiClient;
		GameMessage::Type m;
		{
			LatchRestore<Bool> outside(TheGameLogic->friend_inUpdateFlag(), FALSE);
			m = s_uiClient.scenarioMoveOrder(&at, CommandTranslator::DO_COMMAND);
		}
		scn("t=%u uimoveclient %s at %.1f %.1f: %s %d", t, w[1].c_str(), at.x, at.y, m == GameMessage::MSG_INVALID ? "refused" : "issued", (int)m);
		return;
	}
	if (w[0] == "ordermode" && w.size() >= 2)
	{
		RA3Commands::postOrderMode(atoi(w[1].c_str()));
		scn("t=%u ordermode %s", t, w[1].c_str());
		return;
	}
	// (P-F PF-10) uimove <unit> <where>: the unit selected, a click on the ground there through the interface (a move)
	if (w[0] == "uimove" && w.size() >= 4)
	{
		Object *o = unitByName(w[1]);
		size_t k = 2;
		Coord3D at;
		if (!o || !o->getDrawable() || !TheInGameUI || !parseWhere(w, k, at))
		{
			scn("t=%u uimove %s: no such unit or place", t, w[1].c_str());
			return;
		}
		at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
		TheInGameUI->deselectAllDrawables();
		TheInGameUI->selectDrawable(o->getDrawable());
		// (the logic's selection too, as the interface sends it on selecting: the order is for what the logic has selected)
		RA3Commands::postSelect(std::vector<const Object *>{o});
		static CommandTranslator s_ui;
		const GameMessage::Type m = s_ui.scenarioMoveOrder(&at, CommandTranslator::DO_COMMAND);
		scn("t=%u uimove %s at %.1f %.1f: %s %d", t, w[1].c_str(), at.x, at.y, m == GameMessage::MSG_INVALID ? "refused" : "issued", (int)m);
		return;
	}
	// uibox <unit> [<unit> ...]: what a box round them takes (SelectionTranslator::onMouseLeftClick, without the view)
	if (w[0] == "uibox" && w.size() >= 2)
	{
		DrawableList inside;
		PickDrawableStruct pds;
		pds.drawableListToFill = &inside;
		for (size_t i = 1; i < w.size(); ++i)
			if (Object *o = unitByName(w[i]))
				if (o->getDrawable())
				{
					const Bool listed = addDrawableToList(o->getDrawable(), &pds);
					scn("t=%u uibox %s: %s, %s, %s", t, w[i].c_str(), listed ? "listed" : "not listed",
						CanSelectDrawable(o->getDrawable(), TRUE) ? "can be boxed" : "cannot be boxed", o->isLocallyControlled() ? "his own" : "not his");
				}
		RA3Selection::box(inside);
		scn("t=%u uibox: %d of %d, %d selected", t, (int)inside.size(), (int)w.size() - 1, TheInGameUI ? (int)TheInGameUI->getSelectCount() : 0);
		return;
	}
	// OpenCNC (E272 12-18, FRIEND_WEAPON_TARGET) uiclick <unit> <target>: the unit selected, a right-click on target through the interface
	if (w[0] == "uiclick" && w.size() >= 3)
	{
		Object *o = unitByName(w[1]);
		Object *target = unitByName(w[2]);
		if (!o || !o->getDrawable() || !target || !target->getDrawable() || !TheInGameUI)
		{
			scn("t=%u uiclick %s %s: no such unit", t, w[1].c_str(), w[2].c_str());
			return;
		}
		TheInGameUI->deselectAllDrawables();
		TheInGameUI->selectDrawable(o->getDrawable());
		RA3Commands::postSelect(std::vector<const Object *>{o});
		static CommandTranslator s_uiClick;
		const GameMessage::Type m = s_uiClick.scenarioContextOrder(target->getDrawable(), target->getPosition(), CommandTranslator::DO_COMMAND);
		scn("t=%u uiclick %s %s: %s %d", t, w[1].c_str(), w[2].c_str(), m == GameMessage::MSG_INVALID ? "refused" : "issued", (int)m);
		return;
	}
	if ((w[0] == "select" || w[0] == "camera") && w.size() >= 2)
	{
		// (R7.8 (4)) camera <where>: a place
		size_t k = 1;
		Coord3D at;
		// (3.1a) a scenario that moves the view has it: the screen's edge no longer scrolls it (with the cursor left at
		// the desktop's edge and edge scrolling in a window allowed, the view slid off the map before a shot)
		if (w[0] == "camera" && TheLookAtTranslator)
			TheLookAtTranslator->setScreenEdgeScrollMode(0);
		// (3.1a) camera where: where the view looks (and whether it is being scrolled)
		if (w[0] == "camera" && TheTacticalView && w[1] == "where")
		{
			const Coord3D &p = TheTacticalView->getPosition();
			const Coord2D s = TheInGameUI ? TheInGameUI->getScrollAmount() : Coord2D{0, 0};
			scn("t=%u camera at %.1f %.1f %.1f, zoom %.3f, angle %.1f, pitch %.1f%s %.1f %.1f", t, p.x, p.y, p.z,
			    TheTacticalView->getZoom(), TheTacticalView->getAngle() * 180 / PI, TheTacticalView->getPitch() * 180 / PI,
			    TheInGameUI && TheInGameUI->isScrolling() ? ", scrolling" : ", scroll", s.x, s.y);
			const Coord3D eye = TheTacticalView->get3DCameraPosition();
			scn("t=%u camera's eye %.1f %.1f %.1f", t, eye.x, eye.y, eye.z);
			return;
		}
		// camera follow <unit>, camera tether <unit> <play>, camera free: locked to it, as the map scripts do
		if (w[0] == "camera" && TheTacticalView && (w[1] == "follow" || w[1] == "tether" || w[1] == "free"))
		{
			Object *lockTo = w.size() >= 3 ? unitByName(w[2]) : nullptr;
			TheTacticalView->setCameraLock(lockTo && w[1] != "free" ? lockTo->getID() : INVALID_ID);
			if (lockTo && w[1] == "follow")
				TheTacticalView->setSnapMode(View::LOCK_FOLLOW, 0.0f);
			if (lockTo && w[1] == "tether")
				TheTacticalView->setSnapMode(View::LOCK_TETHER, w.size() >= 4 ? (Real)atof(w[3].c_str()) : 0.0f);
			return;
		}
		// (2026-10-28) camera zoom <z>: closer (z < 1) or further (pictures for tests, as RA3_HOLD_CAMERA's)
		if (w[0] == "camera" && TheTacticalView && w[1] == "zoom" && w.size() >= 3)
		{
			const Real z = (Real)atof(w[2].c_str());
			if (z > 0)
				TheTacticalView->setZoom(z);
			return;
		}
		if (w[0] == "camera" && TheTacticalView && (w[1] == "at" || w[1] == "near") && parseWhere(w, k, at))
		{
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			TheTacticalView->lookAt(&at);
			return;
		}
		// (1.1) camera <group>: the middle of what is left of it
		if (w[0] == "camera" && TheTacticalView && !unitByName(w[1]) && groupCentre(w[1], at))
		{
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			TheTacticalView->lookAt(&at);
			return;
		}
		Object *o = unitByName(w[1]);
		if (!o)
			return;
		if (w[0] == "camera" && TheTacticalView)
			TheTacticalView->lookAt(o->getPosition());
		if (w[0] == "select" && TheInGameUI && o->getDrawable())
		{
			TheInGameUI->deselectAllDrawables();
			TheInGameUI->selectDrawable(o->getDrawable());
		}
		return;
	}
	// (E113 11-30, SD-1 / SD-8 of claude_docs/seed_1130.md) the logic stream's seed: "expect randomseed <n>": the last
	// seeding's (GetGameLogicRandomSeed: what a replay records; n signed or unsigned); "expect randomstream <n>": the logic
	// stream's six words now are k draws after a seeding with n (k up to 2000000), and k is the number of draws counted since
	// the last seeding (GetGameLogicRandomDrawCount); the text has k, the draws so far
	if (w[0] == "expect" && w.size() >= 3 && (w[1] == "randomseed" || w[1] == "randomstream"))
	{
		const UnsignedInt want = (UnsignedInt)strtoll(w[2].c_str(), nullptr, 10);
		char text[192];
		if (w[1] == "randomseed")
		{
			const UnsignedInt seed = GetGameLogicRandomSeed();
			snprintf(text, sizeof(text), "randomseed %d (%u), wanted %d", (Int)seed, seed, (Int)want);
			expectResult(c, seed == want, text);
		}
		else
		{
			const Int k = GetGameLogicRandomStreamIndex(want, 2000000u);
			const UnsignedInt n = GetGameLogicRandomDrawCount();
			snprintf(text, sizeof(text), "randomstream %d: %d draws after it (%u counted since the last seeding)", (Int)want, k, n);
			expectResult(c, k >= 0 && (UnsignedInt)k == n, text);
		}
		return;
	}
	// (E131 12-01, the random alignment package: claude_docs/rndpkg_1201.md) "expect logicdraws <cmp> <n>": the logic stream's
	// draws since the last seeding (GetGameLogicRandomDrawCount; an original replay's scenario against the original's count
	// at that frame, a t44s trace); "expect slot <i> start|color <n>": the game's slot i (what the start draws gave)
	if (w[0] == "expect" && w.size() >= 4 && w[1] == "logicdraws")
	{
		const UnsignedInt n = GetGameLogicRandomDrawCount();
		char text[128];
		snprintf(text, sizeof(text), "logicdraws %u %s %s", n, w[2].c_str(), w[3].c_str());
		expectResult(c, compare((Real)n, w[2], (Real)atof(w[3].c_str())), text);
		return;
	}
	if (w[0] == "expect" && w.size() >= 5 && w[1] == "slot" && (w[3] == "start" || w[3] == "color"))
	{
		const GameSlot *slot = TheGameInfo ? TheGameInfo->getConstSlot(atoi(w[2].c_str())) : nullptr;
		const Int v = slot == nullptr ? -99 : w[3] == "start" ? slot->getStartPos() : slot->getColor();
		char text[128];
		snprintf(text, sizeof(text), "slot %s %s %d, wanted %s", w[2].c_str(), w[3].c_str(), (int)v, w[4].c_str());
		expectResult(c, slot != nullptr && v == atoi(w[4].c_str()), text);
		return;
	}
	// (R5.12) expect sounds valid: every sound of every object the game has (its named sounds, with every voice and
	// sound type; its RA3SoundSelectorClientUpdate overrides) is an audio event the engine has, with something to play
	// (files, or parts that have); the missing ones in the log
	if (w[0] == "expect" && w.size() >= 3 && w[1] == "sounds" && w[2] == "valid")
	{
		std::set<std::string> checked, missing;
		unsigned objects = 0;
		std::string why;   // (the part of a Multisound that is not)
		unsigned silent = 0;
		std::function<bool(const AsciiString &, int)> playable = [&](const AsciiString &name, int depth) -> bool
		{
			const AudioEventInfo *info = TheAudio ? TheAudio->findAudioEventInfo(name) : nullptr;
			// (silent in Red Alert 3's data too: an event with nothing in it)
			if (!info && g_silentAudio.count(name.str()))
			{
				++silent;
				return true;
			}
			if (!info || depth > 4)
			{
				why = std::string(name.str()) + (info ? " (too deep)" : " (no such event)");
				return false;
			}
			if (!info->m_subsounds.empty())
			{
				for (const AsciiString &part : info->m_subsounds)
					if (part != name && !playable(part, depth + 1))
						return false;
				return true;
			}
			const bool files = !info->m_sounds.empty() || !info->m_soundsMorning.empty() || !info->m_soundsNight.empty() ||
			                   !info->m_soundsEvening.empty() || !info->m_attackSounds.empty() || !info->m_filename.isEmpty();
			if (!files)
				why = std::string(name.str()) + " (no files)";
			return files;
		};
		auto check = [&](const ThingTemplate *tt, const AsciiString &event)
		{
			if (event.isEmpty() || event == "NoSound" || !checked.insert(event.str()).second)
				return;
			why.clear();
			if (!playable(event, 0))
				missing.insert(std::string(tt->getName().str()) + ":" + event.str() + (why.compare(0, event.getLength(), event.str()) == 0 && why.size() > (size_t)event.getLength() && why[event.getLength()] == ' ' ? why.substr(event.getLength()) : " <- " + why));
		};
		for (const ThingTemplate *tt = TheThingFactory->firstTemplate(); tt; tt = tt->friend_getNextTemplate())
		{
			++objects;
			for (const auto &kv : *tt->getAllPerUnitSounds())
				check(tt, kv.second.getEventName());
			const ModuleInfo &cu = tt->getClientUpdateModuleInfo();
			for (Int i = 0; i < cu.getCount(); ++i)
			{
				const AsciiString &cn = cu.getNthName(i);
				if (cn.compareNoCase("RA3SoundSelectorClientUpdate") == 0 ||
				    cn.compareNoCase("RA3ModelConditionSoundSelectorClientBehavior") == 0 ||
				    cn.compareNoCase("RA3UpgradeSoundSelectorClientBehavior") == 0 ||
				    cn.compareNoCase("RA3ModelConditionEvaEventSelectorClientBehavior") == 0)
					if (const RA3SoundSelectorClientUpdateModuleData *d =
					        static_cast<const RA3SoundSelectorClientUpdateModuleData *>(cu.getNthData(i)))
						for (const auto &o : d->m_overrides)
							for (const auto &kv : o.sounds)
								check(tt, kv.second.getEventName());
				if (cn.compareNoCase("RA3ModelConditionAudioLoopClientBehavior") == 0)
					if (const RA3ModelConditionAudioLoopClientBehaviorModuleData *d =
					        static_cast<const RA3ModelConditionAudioLoopClientBehaviorModuleData *>(cu.getNthData(i)))
						for (const auto &e : d->m_entries)
							check(tt, e.sound);
				if (cn.compareNoCase("RA3AnimationSoundClientBehavior") == 0)
					if (const RA3AnimationSoundClientBehaviorModuleData *d =
					        static_cast<const RA3AnimationSoundClientBehaviorModuleData *>(cu.getNthData(i)))
						for (const auto &e : d->m_entries)
							check(tt, e.sound);
			}
			// its slow deaths' sounds
			const ModuleInfo &bh = tt->getBehaviorModuleInfo();
			for (Int i = 0; i < bh.getCount(); ++i)
				if (bh.getNthName(i).compareNoCase("RA3SlowDeathBehavior") == 0 ||
				    bh.getNthName(i).compareNoCase("RA3ShipSlowDeathBehavior") == 0)
					if (const RA3SlowDeathBehaviorModuleData *d = static_cast<const RA3SlowDeathBehaviorModuleData *>(bh.getNthData(i)))
						for (Int p = 0; p < SD_PHASE_COUNT; ++p)
							for (const AsciiString &e : d->m_sounds[p])
								check(tt, e);
		}
		std::string list;
		for (const std::string &m : missing)
			list += (list.empty() ? "" : ", ") + m;
		scn("t=%u sounds of %u objects: %u audio events (%u silent in Red Alert 3 too), %u not there or with nothing to play%s%s",
		    t, objects, (unsigned)checked.size(), silent, (unsigned)missing.size(), missing.empty() ? "" : ": ", list.c_str());
		char text[128];
		snprintf(text, sizeof(text), "sounds valid (%u events, %u missing)", (unsigned)checked.size(), (unsigned)missing.size());
		expectResult(c, missing.empty() && !checked.empty(), text);
		return;
	}
	// (R5.12) expect sounds <audio event> <cmp> <n>: how many times it was asked for since the start (any unit, or none)
	if (w[0] == "expect" && w.size() >= 5 && w[1] == "sounds")
	{
		Int n = 0;
		for (const SoundHeard &h : g_heard)
			if (_stricmp(h.name.c_str(), w[2].c_str()) == 0)
				++n;
		char text[256];
		snprintf(text, sizeof(text), "sounds %s %d %s %s", w[2].c_str(), (int)n, w[3].c_str(), w[4].c_str());
		expectResult(c, compare((Real)n, w[3], (Real)atof(w[4].c_str())), text);
		return;
	}
	// (3.1a) remove <unit>|<group>|<GameObject>: taken out of the game at once, not killed (a lineup's object that hides
	// the next rows, as the stratospheric transport that climbs to the camera)
	if (w[0] == "remove" && w.size() >= 2)
	{
		std::vector<Object *> list;
		if (Object *o = unitByName(w[1]))
			list.push_back(o);
		else if (g_scn.groups.count(w[1]))
		{
			for (ObjectID id : g_scn.groups[w[1]])
				if (Object *g = TheGameLogic->findObjectByID(id))
					list.push_back(g);
		}
		else
			for (Object *x = TheGameLogic->getFirstObject(); x; x = x->getNextObject())
				if (x->getTemplate()->getName().compareNoCase(w[1].c_str()) == 0)
					list.push_back(x);
		for (Object *o : list)
			TheGameLogic->destroyObject(o);
		scn("t=%u remove %s: %u objects", t, w[1].c_str(), (unsigned)list.size());
		return;
	}
	// (R6.9 (1)) killall me|enemy [structures|counted]: that player's objects die (all of them, its structures, or what
	// keeps it in the game: MP_COUNT_FOR_VICTORY), not its spell book
	if (w[0] == "killall" && w.size() >= 2)
	{
		Player *me = scenarioPlayer();
		Player *p = w[1] == "enemy" ? (me ? enemyOf(me) : nullptr) : me;
		const std::string what = w.size() >= 3 ? w[2] : "all";
		std::vector<Object *> list;
		for (Object *o = TheGameLogic->getFirstObject(); o && p; o = o->getNextObject())
			if (o->getControllingPlayer() == p && !o->isEffectivelyDead() && o->getID() != RA3Player::of(p)->getRA3SpellBook() &&
			    (what == "all" || (what == "structures" && o->isKindOf(KINDOF_STRUCTURE)) ||
			     (what == "counted" && o->isKindOf(KINDOF_MP_COUNT_FOR_VICTORY))))
				list.push_back(o);
		for (Object *o : list)
			o->kill();
		scn("t=%u killall %s %s: %u objects", t, w[1].c_str(), what.c_str(), (unsigned)list.size());
		return;
	}
	// (R6.9 (1)) expect defeated|notdefeated|victorious|radar|noradar [enemy]: the player (the local one, or the enemy) is
	// out by the rule (VictoryConditions), has won, has radar
	if (w[0] == "expect" && w.size() >= 2 && (w[1] == "defeated" || w[1] == "notdefeated" || w[1] == "victorious" ||
	                                          w[1] == "radar" || w[1] == "noradar" || w[1] == "radarhacked" || w[1] == "radarfree"))
	{
		Player *me = scenarioPlayer();
		Player *p = w.size() >= 3 && w[2] == "enemy" ? (me ? enemyOf(me) : nullptr) : me;
		bool v = false;
		if (p && TheVictoryConditions && (w[1] == "defeated" || w[1] == "notdefeated"))
			v = TheVictoryConditions->hasSinglePlayerBeenDefeated(p) == (w[1] == "defeated");
		else if (p && TheVictoryConditions && w[1] == "victorious")
			v = TheVictoryConditions->hasAchievedVictory(p);
		else if (p)
			v = w[1] == "radarhacked" || w[1] == "radarfree" ? RA3Player::of(p)->isRA3RadarHacked() == (w[1] == "radarhacked") :
			    p->hasRadar() == (w[1] == "radar");
		char text[128];
		snprintf(text, sizeof(text), "%s%s%s", w[1].c_str(), w.size() >= 3 ? " " : "", w.size() >= 3 ? w[2].c_str() : "");
		expectResult(c, v, text);
		return;
	}
	// (12-24) radarjam|radarhack <seconds>: as the enemy's power would (none of Red Alert 3's units has them)
	if ((w[0] == "radarjam" || w[0] == "radarhack") && w.size() >= 2)
	{
		Player *me = scenarioPlayer();
		const Player *from = me ? enemyOf(me) : nullptr;
		const UnsignedInt until = TheGameLogic->getFrame() + (UnsignedInt)(atoi(w[1].c_str()) * LOGICFRAMES_PER_SECOND);
		if (from && w[0] == "radarjam")
			RA3Player::jamRA3Radar(from, until, Coord3D(), -1.0f);
		else if (from)
			RA3Player::hackRA3Radar(from, until);
		scn("t=%u %s %s seconds", t, w[0].c_str(), w[1].c_str());
		return;
	}
	// (R6.8 (2)) expect eva|evaasked <EvaEvent> <cmp> <n>: how many times the announcement played to the local player
	// (eva) or was asked for (evaasked) since the start
	if (w[0] == "expect" && w.size() >= 5 && (w[1] == "eva" || w[1] == "evaasked"))
	{
		const bool played = w[1] == "eva";
		Int n = 0;
		for (const EvaHeard &h : g_eva)
			if (h.played == (played ? TRUE : FALSE) && _stricmp(h.name.c_str(), w[2].c_str()) == 0)
				++n;
		char text[256];
		snprintf(text, sizeof(text), "%s %s %d %s %s%s", w[1].c_str(), w[2].c_str(), (int)n, w[3].c_str(), w[4].c_str(),
		         TheEva && RA3Eva::get()->hasRA3Event(AsciiString(w[2].c_str())) ? "" : " (no such announcement)");
		expectResult(c, compare((Real)n, w[3], (Real)atof(w[4].c_str())), text);
		return;
	}
	// (R6.7) the secret protocols (of the local player, or of the enemy: "... enemy"). "protocol <PlayerTech> [enemy]": bought
	// as a player buys it (its points, the protocols it needs); "rankpoints <n> [enemy]": rank points; "threat <n> [enemy]":
	// the threat set. "expect protocol|noprotocol <PlayerTech> [enemy]"; "expect rank|protocolpoints|rankpoints|threat|
	// threatlevel [enemy] <cmp> <n>". A protocol by its PlayerTech name (RA3_ in front: the engine's science)
	if ((w[0] == "protocol" || w[0] == "rankpoints" || w[0] == "threat") && w.size() >= 2)
	{
		Player *p = w.size() >= 3 && w[2] == "enemy" ? (me ? enemyOf(me) : nullptr) : me;
		if (!p)
			return;
		if (w[0] == "rankpoints")
		{
			if (RA3PlayerTechManager *tm = RA3Player::techManagerOf(p))
				tm->addRankPoints(atoi(w[1].c_str()));
			else
				p->addSkillPoints(atoi(w[1].c_str()));
		}
		else if (w[0] == "threat")
		{
			RA3Player::of(p)->setRA3Threat(0);
			RA3Player::of(p)->addRA3Threat((Real)atof(w[1].c_str()));   // (at most MaxAllowedThreat)
		}
		else
		{
			const std::string name = scienceName(w[1]);
			const RA3PlayerTech *tech = TheRA3PlayerTechStore ? TheRA3PlayerTechStore->findPlayerTech(name.c_str()) : nullptr;
			RA3PlayerTechManager *tm = RA3Player::techManagerOf(p);
			if (!tech || !tm)
				scn("t=%u line %d: no protocol %s", t, c.line, name.c_str());
			else if (g_scn.messages && p == me)
			{
				// (R7.5) as the protocol's button
				RA3Commands::postPurchaseProtocol(tech);
				scn("t=%u protocol %s (message)", t, name.c_str());
			}
			else if (!tm->canPurchaseTech(tech))
				scn("t=%u line %d: %s cannot be bought (%d points, rank %d)", t, c.line, name.c_str(), tm->getTechPoints(),
				    tm->getRankLevel());
			else
			{
				tm->purchaseTech(tech);
				scn("t=%u bought %s", t, name.c_str());
			}
		}
		return;
	}
	// (R6.9 (4)) the red alert: "redalert [enemy]" starts it (the game has no button for it); "expect redalert|noredalert
	// [enemy]"
	if (w[0] == "redalert")
	{
		Player *p = w.size() >= 2 && w[1] == "enemy" ? (me ? enemyOf(me) : nullptr) : me;
		if (p)
			RA3Player::of(p)->activateRA3RedAlert();
		return;
	}
	if (w[0] == "expect" && w.size() >= 2 && (w[1] == "redalert" || w[1] == "noredalert"))
	{
		const Player *p = w.size() >= 3 && w[2] == "enemy" ? (me ? enemyOf(me) : nullptr) : me;
		const bool on = p && RA3Player::of(p)->isRA3RedAlert();
		char text[96];
		snprintf(text, sizeof(text), "%s%s", w[1].c_str(), p && p != me ? " enemy" : "");
		expectResult(c, w[1] == "redalert" ? on : !on, text);
		return;
	}
	if (w[0] == "expect" && w.size() >= 3 && (w[1] == "protocol" || w[1] == "noprotocol"))
	{
		Player *p = w.size() >= 4 && w[3] == "enemy" ? (me ? enemyOf(me) : nullptr) : me;
		const std::string name = scienceName(w[2]);
		const RA3PlayerTech *tech = TheRA3PlayerTechStore ? TheRA3PlayerTechStore->findPlayerTech(name.c_str()) : nullptr;
		const bool has = p && tech != nullptr && RA3Player::of(p)->hasRA3Tech(tech);
		char text[192];
		snprintf(text, sizeof(text), "%s %s%s%s", w[1].c_str(), name.c_str(), p && p != me ? " enemy" : "",
		         tech == nullptr ? " (no such protocol)" : "");
		expectResult(c, tech != nullptr && (w[1] == "protocol" ? has : !has), text);
		return;
	}
	if (w[0] == "mark" && w.size() >= 2 && w[1] == "rankpoints")
	{
		const bool enemy = w.size() >= 3 && w[2] == "enemy";
		Player *p = enemy ? (me ? enemyOf(me) : nullptr) : me;
		if (p)
		{
			const RA3PlayerTechManager *tm = RA3Player::techManagerOf(p);
			g_scn.rankPointsMark[enemy] = tm ? tm->getRankPoints() : p->getSkillPoints();
		}
		return;
	}
	// (rankpointsgained: since "mark rankpoints")
	if (w[0] == "expect" && w.size() >= 4 && (w[1] == "rank" || w[1] == "protocolpoints" || w[1] == "rankpoints" ||
	                                          w[1] == "rankpointsgained" || w[1] == "threat" || w[1] == "threatlevel"))
	{
		const bool enemy = w[2] == "enemy";
		Player *p = enemy ? (me ? enemyOf(me) : nullptr) : me;
		const size_t k = enemy ? 3 : 2;
		if (!p || w.size() < k + 2)
			return;
		const RA3PlayerTechManager *tm = RA3Player::techManagerOf(p);
		const Int curRank = tm ? tm->getRankLevel() : p->getRankLevel();
		const Int curTechPts = tm ? tm->getTechPoints() : p->getSciencePurchasePoints();
		const Int curRankPts = tm ? tm->getRankPoints() : p->getSkillPoints();
		const Real v = w[1] == "rank" ? (Real)curRank : w[1] == "protocolpoints" ? (Real)curTechPts
		             : w[1] == "rankpoints" ? (Real)curRankPts
		             : w[1] == "rankpointsgained" ? (Real)(curRankPts - g_scn.rankPointsMark[enemy])
		             : w[1] == "threat" ? RA3Player::of(p)->getRA3Threat() : (Real)RA3Player::of(p)->getRA3ThreatLevel();
		char text[128];
		snprintf(text, sizeof(text), "%s%s %g %s %s", w[1].c_str(), enemy ? " enemy" : "", v, w[k].c_str(), w[k + 1].c_str());
		expectResult(c, compare(v, w[k], (Real)atof(w[k + 1].c_str())), text);
		return;
	}
	// OpenCNC (E257 12-14, TEST-ONLY: a test's check, STORE_CONSUME's scenario) expect store [enemy] <cmp> <n>: how many template names the
	// player's Red Alert 3 store holds now (Player::ra3StoreCount: what the magnetic satellite lifted, less what the Orbital Refuse's random
	// debris took)
	if (w[0] == "expect" && w.size() >= 4 && w[1] == "store")
	{
		const bool enemy = w[2] == "enemy";
		Player *p = enemy ? (me ? enemyOf(me) : nullptr) : me;
		const size_t k = enemy ? 3 : 2;
		if (!p || w.size() < k + 2)
			return;
		const Real v = (Real)RA3Player::of(p)->ra3StoreCount();
		char text[96];
		snprintf(text, sizeof(text), "store%s %g %s %s", enemy ? " enemy" : "", v, w[k].c_str(), w[k + 1].c_str());
		expectResult(c, compare(v, w[k], (Real)atof(w[k + 1].c_str())), text);
		return;
	}
	// (R5.11) expect objects <GameObject> <cmp> <n>: how many of them there are now (what deaths leave: the wrecks)
	// (R6.1) the money of the local player (or the enemy: "expect money enemy > 5000"); "money <amount> [enemy]" sets it
	if (w[0] == "money" && w.size() >= 2)
	{
		Player *me = scenarioPlayer();
		Player *p = w.size() >= 3 ? ownerNamed(w[2], me) : me;
		if (p && p->getMoney())
		{
			Money *m = p->getMoney();
			const RA3Player::NoCheatScope ra3NoCheat;	// OpenCNC (rules 4, E259 12-14, AI_CHEAT_ALLINCOME) the scenario sets it (as a script)
			m->withdraw(m->countMoney(), FALSE);
			m->deposit((UnsignedInt)atoi(w[1].c_str()), FALSE, FALSE);
		}
		return;
	}
	if (w[0] == "expect" && w.size() >= 4 && w[1] == "money")
	{
		Player *me = scenarioPlayer();
		Player *who = w.size() >= 5 ? ownerNamed(w[2], me) : nullptr;
		const bool hasWho = who != nullptr || (w.size() >= 5 && w[2] == "enemy");
		Player *p = hasWho ? who : me;
		const Real money = p && p->getMoney() ? (Real)p->getMoney()->countMoney() : -1.0f;
		const std::string &op = w[hasWho ? 3 : 2], &value = w[hasWho ? 4 : 3];
		char text[128];
		snprintf(text, sizeof(text), "money%s %.0f %s %s", hasWho ? (std::string(" ") + w[2]).c_str() : "", money, op.c_str(), value.c_str());
		expectResult(c, compare(money, op, (Real)atof(value.c_str())), text);
		return;
	}
	// OpenCNC (rules 4, Phase 1C TEST-ONLY scenario helpers & read-only expect checks)
	if (w[0] == "shareresources" && w.size() >= 2)
	{
		Player *p = w.size() >= 3 ? ownerNamed(w[2], me) : me;
		if (p)
			RA3Player::of(p)->setRA3ShareResources((w[1] == "on" || w[1] == "1" || w[1] == "yes") ? TRUE : FALSE);
		return;
	}
	if (w[0] == "handicap" && w.size() >= 2)
	{
		Player *p = w.size() >= 3 ? ownerNamed(w[2], me) : me;
		if (p)
			RA3Player::of(p)->setRA3HandicapPercent(atoi(w[1].c_str()));
		return;
	}
	if (w[0] == "relation" && w.size() >= 4)
	{
		Player *pa = ownerNamed(w[1], me);
		Player *pb = ownerNamed(w[2], me);
		if (pa && pb)
		{
			const Relationship r = w[3] == "allies" ? ALLIES : w[3] == "enemies" ? ENEMIES : NEUTRAL;
			pa->setPlayerRelationship(pb, r);
			pa->setTeamRelationship(pb->getDefaultTeam(), r);
			pb->setPlayerRelationship(pa, r);
			pb->setTeamRelationship(pa->getDefaultTeam(), r);
		}
		return;
	}
	// (tests) mission: from here on the rules that ask whether it is a mission (4D5400: the game's mode, 5 to 8) hear that it is. The map stays as it is
	if (w[0] == "mission")
	{
		TheGameLogic->setGameMode(GAME_SINGLE_PLAYER);
		return;
	}
	if (w[0] == "playertype" && w.size() >= 3)
	{
		Player *p = ownerNamed(w[1], me);
		if (p)
			p->setPlayerType(w[2] == "human" ? PLAYER_HUMAN : PLAYER_COMPUTER, FALSE);
		return;
	}
	if (w[0] == "gift" && w.size() >= 3)
	{
		Object *u = unitByName(w[1]);
		Player *dst = ownerNamed(w[2], me);
		if (u && dst && u->getControllingPlayer())
			RA3GlobalSettings1C::giftObjects(u->getControllingPlayer(), dst, { u->getID() });
		return;
	}
	if (w[0] == "cratespawner")
	{
		if (TheGameInfo != nullptr)
			TheGameInfo->setRandomCrates(TRUE);		// (the spawner asks for it as it is made: 7734D0)
		else
			scn("t=%u line %d: cratespawner: no match set up, no crates will fall", t, c.line);
		RA3GlobalSettings1C::spawnRandomCrateSpawner();
		return;
	}
	if (w[0] == "expect" && w.size() >= 5 && w[1] == "regset")
	{
		const Int setId = RA3GlobalSettings1C::findSetIdByName(w[2].c_str());
		Player *who = (w[3] == "me" || w[3] == "enemy" || w[3] == "neutral" || (w[3].size() >= 2 && w[3][0] == 'p' && isdigit((unsigned char)w[3][1])))
			? ownerNamed(w[3], me) : nullptr;
		const size_t k = who ? 4 : 3;
		if (w.size() >= k + 2 && (w[k] == "has" || w[k] == "lacks"))
		{
			const Object *u = unitByName(w[k + 1]);
			bool present = false;
			if (u && setId >= 0 && RA3GlobalSettings1C::registeredObjSetOn())
			{
				const std::set<ObjectID> &s = who
					? RA3GlobalSettings1C::playerObjectSet(who->getPlayerIndex(), setId)
					: RA3GlobalSettings1C::globalObjectSet(setId);
				present = s.count(u->getID()) != 0;
			}
			const bool ok = w[k] == "has" ? present : !present;
			char text[160];
			snprintf(text, sizeof(text), "regset %s %s %s (%s)", w[2].c_str(), w[k].c_str(), w[k + 1].c_str(), present ? "has" : "lacks");
			expectResult(c, ok, text);
			return;
		}
		if (w.size() >= k + 2)
		{
			Real cnt = 0.0f;
			if (setId >= 0 && RA3GlobalSettings1C::registeredObjSetOn())
			{
				const std::set<ObjectID> &s = who
					? RA3GlobalSettings1C::playerObjectSet(who->getPlayerIndex(), setId)
					: RA3GlobalSettings1C::globalObjectSet(setId);
				cnt = (Real)s.size();
			}
			char text[160];
			snprintf(text, sizeof(text), "regset %s %.0f %s %s", w[2].c_str(), cnt, w[k].c_str(), w[k + 1].c_str());
			expectResult(c, compare(cnt, w[k], (Real)atof(w[k + 1].c_str())), text);
			return;
		}
	}
	if (w[0] == "expect" && w.size() >= 5 && w[1] == "buildtime")
	{
		const ThingTemplate *tt = findThing(w[2].c_str());
		Player *who = (w.size() >= 6 && (w[3] == "me" || w[3] == "enemy" || (w[3].size() >= 2 && w[3][0] == 'p')))
			? ownerNamed(w[3], me) : me;
		const size_t k = (w.size() >= 6 && (w[3] == "me" || w[3] == "enemy" || (w[3].size() >= 2 && w[3][0] == 'p'))) ? 4 : 3;
		const Real bt = (tt && who) ? (Real)tt->calcTimeToBuild(who) : -1.0f;
		char text[160];
		snprintf(text, sizeof(text), "buildtime %s %.0f %s %s", w[2].c_str(), bt, w[k].c_str(), w[k + 1].c_str());
		expectResult(c, compare(bt, w[k], (Real)atof(w[k + 1].c_str())), text);
		return;
	}
	if (w[0] == "expect" && w.size() >= 3 && w[1] == "ordersshader")
	{
		const RA3GlobalSettings1C::OrdersManagerData &om = RA3GlobalSettings1C::ordersManagerData();
		const char *got = (RA3GlobalSettings1C::globalSettings1COn() && om.loaded && om.buildPlacementShader.isNotEmpty())
			? om.buildPlacementShader.str() : "none";
		char text[160];
		snprintf(text, sizeof(text), "ordersshader %s (want %s)", got, w[2].c_str());
		expectResult(c, _stricmp(got, w[2].c_str()) == 0, text);
		return;
	}
	if (w[0] == "expect" && w.size() >= 4 && w[1] == "runahead")
	{
		const Real slack = TheGlobalData ? (Real)TheGlobalData->m_networkRunAheadSlack : -1.0f;
		char text[128];
		snprintf(text, sizeof(text), "runahead %.0f %s %s", slack, w[2].c_str(), w[3].c_str());
		expectResult(c, compare(slack, w[2], (Real)atof(w[3].c_str())), text);
		return;
	}
	if (w[0] == "expect" && w.size() >= 5 && w[1] == "projpath")
	{
		const RA3GlobalSettings1C::ProjectilePathData *pp = RA3GlobalSettings1C::globalSettings1COn()
			? RA3GlobalSettings1C::findProjectilePath(w[2].c_str()) : nullptr;
		const Real pts = pp ? (Real)pp->points.size() : 0.0f;
		bool normOk = true;
		if (pp && !pp->points.empty())
		{
			const auto &last = pp->points.back();
			const Real nSq = last.x * last.x + last.y * last.y + last.z * last.z + last.w * last.w;
			normOk = fabsf(nSq - 1.0f) < 0.01f;
		}
		char text[160];
		snprintf(text, sizeof(text), "projpath %s %.0f %s %s (normOk=%d)", w[2].c_str(), pts, w[3].c_str(), w[4].c_str(), normOk ? 1 : 0);
		expectResult(c, normOk && compare(pts, w[3], (Real)atof(w[4].c_str())), text);
		return;
	}
	if (w[0] == "expect" && w.size() >= 5 && w[1] == "camodetect")
	{
		const Object *det = unitByName(w[2]);
		const Object *self = unitByName(w[3]);
		const bool hit = det && self && RA3GlobalSettings1C::globalSettings1COn() &&
			RA3GlobalSettings1C::matchesCamouflageDetector(det, self);
		const bool want = w[4] == "yes";
		char text[160];
		snprintf(text, sizeof(text), "camodetect %s %s %s", w[2].c_str(), w[3].c_str(), hit ? "yes" : "no");
		expectResult(c, hit == want, text);
		return;
	}
	// (Phase 3 Tactical UI & Cursors) expect tacticalui <metric> <op> <val>
	if (w[0] == "expect" && w.size() >= 5 && w[1] == "tacticalui")
	{
		Real val = 0.0f;
		if (RA3TacticalUIData::tacticalUIDataOn())
		{
			const RA3TacticalUIData::SummaryStats st = RA3TacticalUIData::summaryStats();
			if (w[2] == "types")
				val = (Real)st.wiredTypesLoaded;
			else if (w[2] == "quickchat")
				val = (Real)st.quickChatMessageCount;
			else if (w[2] == "mappablekeys")
				val = (Real)st.mappableKeyCount;
			else if (w[2] == "fontdefaults")
				val = (Real)st.fontDefaultCount;
			else if (w[2] == "fonttranslations")
				val = (Real)st.fontTranslationCount;
			else if (w[2] == "hudgates")
				val = (Real)st.hudHotKeyGateCount;
			else if (w[2] == "tacticalcmds")
				val = (Real)st.tacticalCommandTypeCount;
			else if (w[2] == "buttonhelps")
				val = (Real)st.tacticalButtonHelpCount;
			else if (w[2] == "debughotkeys")
				val = (Real)st.debugHotKeyCount;
			else if (w[2] == "radardotunit")
				val = (Real)RA3TacticalUIData::radarObjectsLayer().minUnitDotSize;
			else if (w[2] == "radardotstruct")
				val = (Real)RA3TacticalUIData::radarObjectsLayer().minStructureDotSize;
			else if (w[2] == "radaricons")
				val = (Real)RA3TacticalUIData::radarObjectsLayer().specialIcons.size();
			else if (w[2] == "dragwidth")
				val = (Real)RA3TacticalUIData::dragSelection().boxEdgeWidth;
			else if (w[2] == "wallopacity")
				val = (Real)RA3TacticalUIData::decalGrid().wallOpacity;
			else if (w[2] == "fonttransy")
			{
				float tx = 0.0f, ty = 0.0f;
				RA3TacticalUIData::fontTranslation("Red Alert Extended", tx, ty);
				val = ty;
			}
			else if (w[2] == "powerslots")
				val = (Real)RA3TacticalUIData::playerPowerSlots().size();
			else if (w[2] == "abilityslots")
				val = (Real)RA3TacticalUIData::unitAbilitySlots().size();
			else if (w[2] == "groupslots")
				val = (Real)RA3TacticalUIData::groupSelectionSlots().size();
			else if (w[2] == "bookmarks")
				val = (Real)RA3TacticalUIData::lookAt().bookmarks.size();
		}
		char text[160];
		snprintf(text, sizeof(text), "tacticalui %s %.2f %s %s", w[2].c_str(), val, w[3].c_str(), w[4].c_str());
		expectResult(c, compare(val, w[3], (Real)atof(w[4].c_str())), text);
		return;
	}
	// (Phase 3 Tactical UI & Cursors) expect tacticalstr <what> <arg> <want>
	if (w[0] == "expect" && w.size() >= 4 && w[1] == "tacticalstr")
	{
		std::string got = "none";
		const std::string &want = w.back();
		if (w[2] == "techsound")
		{
			got = RA3TacticalUIData::tacticalUIDataOn() ? RA3TacticalUIData::techPointAwardedSound() : "GuiPlayerTechPointEarned";
		}
		else if (w[2] == "hudgate" && w.size() >= 5)
		{
			if (RA3TacticalUIData::tacticalUIDataOn())
			{
				const std::string s = RA3TacticalUIData::hudElementHotKeySlot(w[3].c_str());
				if (!s.empty()) got = s;
			}
		}
		else if (w[2] == "sellcursor" && w.size() >= 6)
		{
			const bool valid = w[4] == "valid";
			if (RA3TacticalUIData::tacticalCursorsOn())
				got = RA3TacticalUIData::sellEngineCursorName(w[3].c_str(), valid);
			else
				got = valid ? (std::string("Sell") + w[3]) : (std::string("CantSell") + w[3]);
		}
		else if (w[2] == "repaircursor" && w.size() >= 5)
		{
			const bool valid = w[3] == "valid";
			if (RA3TacticalUIData::tacticalCursorsOn())
				got = RA3TacticalUIData::repairEngineCursorName(valid);
			else
				got = valid ? "DoRepair" : "CantRepair";
		}
		else if (w[2] == "hotkeyfmt" && w.size() >= 5)
		{
			if (RA3TacticalUIData::tacticalUIDataOn())
			{
				std::string fmt;
				if (RA3TacticalUIData::formatHotKeySlotUtf8(w[3].c_str(), fmt) && !fmt.empty())
					got = fmt;
			}
		}
		else if (w[2] == "destmodel")
		{
			if (RA3TacticalUIData::tacticalUIDataOn() && RA3TacticalUIData::destinationMarker().valid)
				got = RA3TacticalUIData::destinationMarker().defaultRender.model;
		}
		else if (w[2] == "telestrator")
		{
			if (RA3TacticalUIData::tacticalUIDataOn())
				got = RA3TacticalUIData::telestratorDrawCursor();
		}
		char text[192];
		snprintf(text, sizeof(text), "tacticalstr %s = %s (want %s)", w[2].c_str(), got.c_str(), want.c_str());
		expectResult(c, _stricmp(got.c_str(), want.c_str()) == 0, text);
		return;
	}
	// (Phase 6 Visual Settings & Draw Parity) expect visualp6 <metric> <op> <val>
	if (w[0] == "expect" && w.size() >= 5 && w[1] == "visualp6")
	{
		Real val = 0.0f;
		if (w[2] == "breeze_period")
		{
			val = TheScriptEngine ? (Real)TheScriptEngine->getBreezeInfo().m_breezePeriod : 0.0f;
		}
		else if (w[2] == "breeze_intensity")
		{
			val = TheScriptEngine ? (Real)TheScriptEngine->getBreezeInfo().m_intensity : 0.0f;
		}
		else if (RA3VisualSettings6::visualSettingsOn())
		{
			const RA3VisualSettings6::SummaryStats st = RA3VisualSettings6::summaryStats();
			if (w[2] == "types")
				val = (Real)st.loadedAssetTypes;
			else if (w[2] == "contact_mappings")
				val = (Real)st.contactMappings;
			else if (w[2] == "lod_presets")
				val = (Real)st.lodPresets;
			else if (w[2] == "graphics_devices")
				val = (Real)st.graphicsDevices;
			else if (w[2] == "mesh_instances")
				val = (Real)st.meshInstanceRules;
			else if (w[2] == "water_settings")
				val = (Real)st.waterSettings;
			else if (w[2] == "autoparticle_groups")
				val = (Real)st.autoParticleGroups;
			else if (w[2] == "terrain_light_groups")
				val = (Real)st.terrainLightGroups;
			else if (w[2] == "w3d_max_tracks")
				val = (Real)RA3VisualSettings6::w3dDeviceSettings().maxTerrainTracks;
			else if (w[2] == "anim_sharing_cap")
				val = (Real)RA3VisualSettings6::modelSettings().animationSharingCap;
			else if (w[2] == "water_z")
				val = (Real)RA3VisualSettings6::terrainVisualSettings().waterPosition[2];
			else if (w[2] == "cloud_dark_rate")
				val = (Real)RA3VisualSettings6::environmentSettings().darkeningRate;
		}
		char text[160];
		snprintf(text, sizeof(text), "visualp6 %s %.4f %s %s", w[2].c_str(), val, w[3].c_str(), w[4].c_str());
		expectResult(c, compare(val, w[3], (Real)atof(w[4].c_str())), text);
		return;
	}
	// (Phase 6 Visual Settings & Draw Parity) expect visualstr <what> ... <want>
	if (w[0] == "expect" && w.size() >= 4 && w[1] == "visualstr")
	{
		std::string got = "none";
		const std::string &want = w.back();
		if (w[2] == "ground_damage_fx")
		{
			if (RA3VisualSettings6::visualSettingsOn() && !RA3VisualSettings6::damageFXSettings().groundDamageFXName.empty())
				got = RA3VisualSettings6::damageFXSettings().groundDamageFXName;
		}
		else if (w[2] == "autoparticle_prefix" && w.size() >= 5)
		{
			const int slot = atoi(w[3].c_str());
			if (RA3VisualSettings6::visualSettingsOn() && slot >= 0 && slot < 7 &&
			    !RA3VisualSettings6::autoParticles().entries[slot].particlePrefix.empty())
			{
				got = RA3VisualSettings6::autoParticles().entries[slot].particlePrefix;
			}
		}
		else if (w[2] == "contact_fx" && w.size() >= 7)
		{
			const int tagA = atoi(w[3].c_str());
			const int tagB = atoi(w[4].c_str());
			const float force = (float)atof(w[5].c_str());
			std::string fxName;
			if (RA3VisualSettings6::lookupContactFX(tagA, tagB, force, &fxName) != 0 && !fxName.empty())
				got = fxName;
		}
		char text[192];
		snprintf(text, sizeof(text), "visualstr %s = %s (want %s)", w[2].c_str(), got.c_str(), want.c_str());
		expectResult(c, _stricmp(got.c_str(), want.c_str()) == 0, text);
		return;
	}
	// (Phase 6 DynamicsDraw & DynamicsUpdate) expect dynamicsp6 <gameObject> <field> <op> <val>
	if (w[0] == "expect" && w.size() >= 6 && w[1] == "dynamicsp6")
	{
		Int drawPrio = -1, lodPrio = -1, boneTag = -1, updTag = -1, updPrio = -1;
		const Bool ok = RA3DrawableExtension::s_dynamicsQuery != nullptr &&
			RA3DrawableExtension::s_dynamicsQuery(w[2].c_str(), 0, &drawPrio, &lodPrio, &boneTag, &updTag, &updPrio);
		Real val = -1.0f;
		if (ok)
		{
			if (w[3] == "drawprio")
				val = (Real)drawPrio;
			else if (w[3] == "lodprio")
				val = (Real)lodPrio;
			else if (w[3] == "bonetag")
				val = (Real)boneTag;
			else if (w[3] == "updtag")
				val = (Real)updTag;
			else if (w[3] == "updprio")
				val = (Real)updPrio;
		}
		char text[192];
		snprintf(text, sizeof(text), "dynamicsp6 %s %s %.1f %s %s", w[2].c_str(), w[3].c_str(), val, w[4].c_str(), w[5].c_str());
		expectResult(c, compare(val, w[4], (Real)atof(w[5].c_str())), text);
		return;
	}
	// (Decoupled SAGE 2.0 Audio Engine verification commands)
	// ra3audio camera <camX> <camY> <camZ> <lookX> <lookY> <lookZ> [<c0x> <c0y> <c1x> <c1y> <c2x> <c2y> <c3x> <c3y>]
	// ra3audio clearcamera | submix <soundfx|voice|music|ambient|movie> <vol01>
	// ra3audio synth <eventName> <typeMask:world|shrouded|ui> <loop:0|1> <ambient:0|1> <minRange> <maxRange> <vol> <minVol> [<offVolPct> <offMinPct>]
	// ra3audio play <slot> <eventName> pos <x> <y> <z> | unit <name> | draw <name> | ui
	// ra3audio stop <slot> | kill <slot> | animtest <unitName> <animHex> <fromFrame> <toFrame>
	static std::map<std::string, AudioHandle> s_scnAudioSlots;
	if (w[0] == "ra3audio" && w.size() >= 2)
	{
		if (w[1] == "clearcamera")
		{
			RA3AudioEngine::clearTestCameraOverride();
			if (TheAudio)
				TheAudio->update();
		}
		else if (w[1] == "resetSlots")
		{
			s_scnAudioSlots.clear();
		}
		else if (w[1] == "camera" && w.size() >= 8)
		{
			Coord3D cam = { (Real)atof(w[2].c_str()), (Real)atof(w[3].c_str()), (Real)atof(w[4].c_str()) };
			Coord3D look = { (Real)atof(w[5].c_str()), (Real)atof(w[6].c_str()), (Real)atof(w[7].c_str()) };
			Coord3D corners[4] = {};
			Bool hasCorners = FALSE;
			if (w.size() >= 16)
			{
				for (Int ci = 0; ci < 4; ++ci)
				{
					corners[ci].x = (Real)atof(w[8 + ci * 2].c_str());
					corners[ci].y = (Real)atof(w[9 + ci * 2].c_str());
					corners[ci].z = look.z;
				}
				hasCorners = TRUE;
			}
			RA3AudioEngine::setTestCameraOverride(cam, look, corners, hasCorners);
			if (TheAudio)
				TheAudio->update();
		}
		else if (w[1] == "submix" && w.size() >= 4)
		{
			const Real v = (Real)atof(w[3].c_str());
			AudioVolumeSlider s = AVS_SOUNDFX;
			if (w[2] == "voice") s = AVS_VOICE;
			else if (w[2] == "music") s = AVS_MUSIC;
			else if (w[2] == "ambient") s = AVS_AMBIENT;
			else if (w[2] == "movie") s = AVS_MOVIE;
			RA3AudioEngine::setSubmixVolume(s, v, TRUE);
			if (TheAudio)
				TheAudio->update();
		}
		else if (w[1] == "synth" && w.size() >= 10 && TheAudio)
		{
			AudioEventInfo *info = TheAudio->newAudioEventInfo(w[2].c_str());
			if (info != nullptr)
			{
				info->m_audioName = w[2].c_str();
				info->m_soundType = AT_SoundEffect;
				AsciiString sampleClip("ScnSynthClip");
				const AudioEventInfoHash &allInfos = TheAudio->getAllAudioEvents();
				for (AudioEventInfoHash::const_iterator ait = allInfos.begin(); ait != allInfos.end(); ++ait)
				{
					if (ait->second != nullptr && ait->second != info && !ait->second->m_sounds.empty()
						&& !ait->second->m_sounds[0].isEmpty())
					{
						sampleClip = ait->second->m_sounds[0];
						break;
					}
				}
				info->m_sounds.assign(1, sampleClip);
				UnsignedInt tmask = ST_EVERYONE;
				if (w[3].find("world") != std::string::npos) tmask |= ST_WORLD;
				if (w[3].find("shrouded") != std::string::npos) tmask |= ST_SHROUDED;
				if (w[3].find("ui") != std::string::npos) tmask |= ST_UI;
				if (w[3].find("voice") != std::string::npos) tmask |= ST_VOICE;
				if (w[3].find("player") != std::string::npos) tmask = (tmask & ~ST_EVERYONE) | ST_PLAYER;
				info->m_type = tmask;
				const Bool loops = atoi(w[4].c_str()) != 0;
				info->m_control = loops ? AC_LOOP : 0;
				info->m_loopCount = loops ? 0 : 1;
				info->m_isAmbientStream = atoi(w[5].c_str()) != 0 ? TRUE : FALSE;
				info->m_submixSlider = (RA3AudioEngine::duckingOn() && BitIsSet(info->m_type, ST_VOICE))
					? AVS_VOICE
					: (info->m_isAmbientStream ? AVS_AMBIENT : AVS_SOUNDFX);
				info->m_minDistance = (Real)atof(w[6].c_str());
				info->m_maxDistance = (Real)atof(w[7].c_str());
				info->m_volume = (Real)atof(w[8].c_str());
				info->m_minVolume = (Real)atof(w[9].c_str());
				if (w.size() >= 11)
					info->m_zoomedInOffscreenVolumePercent = (Real)atof(w[10].c_str());
				if (w.size() >= 12)
					info->m_zoomedInOffscreenMinVolumePercent = (Real)atof(w[11].c_str());
			}
		}
		else if (w[1] == "play" && w.size() >= 5 && TheAudio)
		{
			AudioEventRTS ev(w[3].c_str());
			if (w[4] == "pos" && w.size() >= 8)
			{
				Coord3D p = { (Real)atof(w[5].c_str()), (Real)atof(w[6].c_str()), (Real)atof(w[7].c_str()) };
				ev.setPosition(&p);
			}
			else if (w[4] == "unit" && w.size() >= 6)
			{
				if (Object *uo = unitByName(w[5]))
					ev.setObjectID(uo->getID());
			}
			else if (w[4] == "draw" && w.size() >= 6)
			{
				if (Object *uo = unitByName(w[5]))
					if (uo->getDrawable())
						ev.setDrawableID(uo->getDrawable()->getID());
			}
			else if (w[4] == "player")
			{
				ev.setIsLogicalAudio(TRUE);
				if (ThePlayerList != nullptr && ThePlayerList->getLocalPlayer() != nullptr)
					ev.setPlayerIndex(ThePlayerList->getLocalPlayer()->getPlayerIndex());
			}
			s_scnAudioSlots[w[2]] = TheAudio->addAudioEvent(&ev);
		}
		else if (w[1] == "synthslider" && w.size() >= 4 && TheAudio)
		{
			if (AudioEventInfo *info = TheAudio->findAudioEventInfo(w[2].c_str()))
			{
				Int s = AVS_SOUNDFX;
				if (w[3] == "default") s = AVS_DEFAULT;
				else if (w[3] == "voice") s = AVS_VOICE;
				else if (w[3] == "music") s = AVS_MUSIC;
				else if (w[3] == "ambient") s = AVS_AMBIENT;
				else if (w[3] == "movie") s = AVS_MOVIE;
				else if (w[3] == "none") s = AVS_NONE;
				info->m_submixSlider = s;
				if (TheAudio)
					TheAudio->update();
			}
		}
		else if (w[1] == "synthduck" && w.size() >= 4 && TheAudio)
		{
			if (AudioEventInfo *info = TheAudio->findAudioEventInfo(w[2].c_str()))
			{
				if (w[3] == "clear")
				{
					info->m_volumeSliderMultipliers.clear();
				}
				else if (w.size() >= 5)
				{
					AudioVolumeSliderMultiplierEntry m;
					m.m_slider = AVS_SOUNDFX;
					if (w[3] == "voice") m.m_slider = AVS_VOICE;
					else if (w[3] == "music") m.m_slider = AVS_MUSIC;
					else if (w[3] == "ambient") m.m_slider = AVS_AMBIENT;
					else if (w[3] == "movie") m.m_slider = AVS_MOVIE;
					else if (w[3] == "none") m.m_slider = AVS_NONE;
					m.m_multiplier = (Real)atof(w[4].c_str());
					info->m_volumeSliderMultipliers.push_back(m);
				}
				if (TheAudio)
					TheAudio->update();
			}
		}
		else if (w[1] == "moviestart")
		{
			RA3AudioEngine::notifyMovieAudioStarted();
			if (TheAudio)
				TheAudio->update();
		}
		else if (w[1] == "moviestop")
		{
			RA3AudioEngine::notifyMovieAudioStopped();
			if (TheAudio)
				TheAudio->update();
		}
		else if (w[1] == "stop" && w.size() >= 3 && TheAudio)
		{
			std::map<std::string, AudioHandle>::iterator it = s_scnAudioSlots.find(w[2]);
			if (it != s_scnAudioSlots.end())
			{
				TheAudio->removeAudioEvent(it->second);
				TheAudio->update();
			}
		}
		else if (w[1] == "kill" && w.size() >= 3 && TheAudio)
		{
			std::map<std::string, AudioHandle>::iterator it = s_scnAudioSlots.find(w[2]);
			if (it != s_scnAudioSlots.end())
				TheAudio->killAudioEventImmediately(it->second);
		}
		else if (w[1] == "inaudible" && w.size() >= 4)
		{
			if (Object *uo = unitByName(w[2]))
			{
				RA3WeaponStatuses::setByData(uo, "INAUDIBLE", atoi(w[3].c_str()) != 0 ? TRUE : FALSE);
				if (TheAudio)
					TheAudio->update();
			}
		}
		else if (w[1] == "hide" && w.size() >= 4)
		{
			if (Object *uo = unitByName(w[2]))
			{
				if (Drawable *dr = uo->getDrawable())
					dr->setDrawableHidden(atoi(w[3].c_str()) != 0 ? TRUE : FALSE);
				if (TheAudio)
					TheAudio->update();
			}
		}
		else if (w[1] == "animtest" && w.size() >= 6)
		{
			if (Object *uo = unitByName(w[2]))
			{
				if (Drawable *dr = uo->getDrawable())
				{
					const Real f0 = (Real)atof(w[4].c_str());
					const Real f1 = (Real)atof(w[5].c_str());
					if (w[3] == "first")
						RA3AnimationSoundClientBehavior::triggerFirstEntryForTest(dr, f0, f1);
					else
						RA3AnimationSoundClientBehavior::notifyAnimationFrames(
							dr, (UnsignedInt)strtoul(w[3].c_str(), nullptr, 16), dr->getModelConditionFlags(), f0, f1, FALSE);
				}
			}
		}
		else if (w[1] == "tick" && TheAudio)
		{
			const Int n = w.size() >= 3 ? std::max(1, atoi(w[2].c_str())) : 1;
			for (Int ti = 0; ti < n; ++ti)
				TheAudio->update();
		}
		return;
	}
	// expect ra3audio <metric> <op> <val>
	if (w[0] == "expect" && w.size() >= 5 && w[1] == "ra3audio")
	{
		const RA3AudioDiagnostics d = RA3AudioEngine::getDiagnostics();
		const SageAudioSettings &sas = SageAudioSettings::get();
		Real val = 0.0f;
		if (w[2] == "decoupled") val = RA3AudioEngine::isActive() ? 1.0f : 0.0f;
		else if (w[2] == "settings_loaded") val = sas.isLoaded() ? 1.0f : 0.0f;
		else if (w[2] == "vol_to_gain_exp") val = sas.m_volumeToGainConversionFactor;
		else if (w[2] == "min_vol_before_fade") val = sas.m_minVolumeBeforeFade;
		else if (w[2] == "max_vol_before_fade") val = sas.m_maxVolumeBeforeFade;
		else if (w[2] == "min_sample_vol") val = sas.m_minSampleVolume;
		else if (w[2] == "pan_radius") val = sas.m_panRadiusScaleValue;
		else if (w[2] == "pan_size") val = sas.m_panSize;
		else if (w[2] == "fade_sec") val = sas.m_timeToFadeAudio;
		else if (w[2] == "max_voices") val = (Real)sas.m_maxVoices;
		else if (w[2] == "max_ambient_streams") val = (Real)sas.m_maximumAmbientStreams;
		else if (w[2] == "vol_mic_x") val = d.m_volumeMicPos.x;
		else if (w[2] == "vol_mic_y") val = d.m_volumeMicPos.y;
		else if (w[2] == "vol_mic_z") val = d.m_volumeMicPos.z;
		else if (w[2] == "pan_mic_x") val = d.m_panningMicPos.x;
		else if (w[2] == "pan_mic_y") val = d.m_panningMicPos.y;
		else if (w[2] == "pan_mic_z") val = d.m_panningMicPos.z;
		else if (w[2] == "zoom_boost") val = d.m_zoomBoost;
		else if (w[2] == "zoom_fade") val = d.m_zoomFade;
		else if (w[2] == "min_edge") val = d.m_minGroundEdgeLength;
		else if (w[2] == "active_voices") val = (Real)d.m_activeVoices;
		else if (w[2] == "tracked_loops") val = (Real)d.m_trackedLoops;
		else if (w[2] == "dormant_loops") val = (Real)d.m_dormantLoops;
		else if (w[2] == "ambient_reg") val = (Real)d.m_registeredAmbientStreams;
		else if (w[2] == "ambient_playing") val = (Real)d.m_playingAmbientStreams;
		else if (w[2] == "culled_add") val = (Real)d.m_culledOnAddCount;
		else if (w[2] == "culled_inflight") val = (Real)d.m_culledInFlightCount;
		else if (w[2] == "culled_shroud") val = (Real)d.m_shroudCulledCount;
		else if (w[2] == "loop_wakes") val = (Real)d.m_loopWakeCount;
		else if (w[2] == "loop_sleeps") val = (Real)d.m_loopSleepCount;
		else if (w[2] == "anim_played") val = (Real)d.m_animSoundPlayedCount;
		else if (w[2] == "anim_culled") val = (Real)d.m_animSoundCulledCount;
		else if (w[2] == "active_movies") val = (Real)d.m_activeMovieCount;
		else if (w[2] == "movie_duck_count") val = (Real)sas.m_volumeSliderMultipliersForMovie.size();
		else if (w[2] == "duck_soundfx") val = d.m_duckMultiplier[AVS_SOUNDFX];
		else if (w[2] == "duck_voice") val = d.m_duckMultiplier[AVS_VOICE];
		else if (w[2] == "duck_music") val = d.m_duckMultiplier[AVS_MUSIC];
		else if (w[2] == "duck_ambient") val = d.m_duckMultiplier[AVS_AMBIENT];
		else if (w[2] == "duck_movie") val = d.m_duckMultiplier[AVS_MOVIE];
		else if (w[2] == "duck_none") val = d.m_duckMultiplier[AVS_NONE];
		char text[160];
		snprintf(text, sizeof(text), "ra3audio %s %.4f %s %s", w[2].c_str(), val, w[3].c_str(), w[4].c_str());
		expectResult(c, compare(val, w[3], (Real)atof(w[4].c_str())), text);
		return;
	}
	// expect ra3audiovoice <slotOrEvent> <field> <op> <val>
	if (w[0] == "expect" && w.size() >= 6 && w[1] == "ra3audiovoice")
	{
		RA3AudioVoiceSnapshot snap;
		std::map<std::string, AudioHandle>::const_iterator sit = s_scnAudioSlots.find(w[2]);
		if (sit != s_scnAudioSlots.end())
			RA3AudioEngine::getVoiceSnapshotByHandle(sit->second, snap);
		else
			RA3AudioEngine::getVoiceSnapshotByName(w[2].c_str(), snap);

		Real val = 0.0f;
		if (w[3] == "found") val = snap.m_found ? 1.0f : 0.0f;
		else if (w[3] == "handle_valid") val = (sit != s_scnAudioSlots.end() && sit->second >= AHSV_FirstHandle) ? 1.0f : 0.0f;
		else if (w[3] == "playing") val = snap.m_isPlaying ? 1.0f : 0.0f;
		else if (w[3] == "dormant") val = snap.m_isDormantLoop ? 1.0f : 0.0f;
		else if (w[3] == "ambient") val = snap.m_isAmbientStream ? 1.0f : 0.0f;
		else if (w[3] == "gated") val = snap.m_isGatedQuiet ? 1.0f : 0.0f;
		else if (w[3] == "shrouded") val = snap.m_isShroudCulled ? 1.0f : 0.0f;
		else if (w[3] == "dist_factor") val = snap.m_distanceFactor;
		else if (w[3] == "perc_vol") val = snap.m_perceptualVolume;
		else if (w[3] == "fade") val = snap.m_fadeFactor;
		else if (w[3] == "gain") val = snap.m_finalGain;
		else if (w[3] == "pan") val = snap.m_pan;
		else if (w[3] == "lpf_hz") val = snap.m_lowPassCutoffHz;
		char text[180];
		snprintf(text, sizeof(text), "ra3audiovoice %s %s %.4f %s %s", w[2].c_str(), w[3].c_str(), val, w[4].c_str(), w[5].c_str());
		expectResult(c, compare(val, w[4], (Real)atof(w[5].c_str())), text);
		return;
	}
	// (Decoupled SAGE 2.0 / RA3 1.12 Camera Engine verification commands)
	if (w[0] == "ra3camera" && w.size() >= 2)
	{
		Real args[8] = {};
		Int numArgs = 0;
		const char *strArg = nullptr;
		ObjectID objArg = INVALID_ID;
		if ((w[1] == "follow" || w[1] == "tether") && w.size() >= 3)
		{
			if (Object *uo = unitByName(w[2]))
				objArg = uo->getID();
			for (size_t ai = 3; ai < w.size() && numArgs < 8; ++ai)
				args[numArgs++] = (Real)atof(w[ai].c_str());
		}
		else if (w[1] == "poly_name" && w.size() >= 3)
		{
			strArg = w[2].c_str();
		}
		else
		{
			for (size_t ai = 2; ai < w.size() && numArgs < 8; ++ai)
				args[numArgs++] = (Real)atof(w[ai].c_str());
		}
		RA3CameraEngine::probeCommand(w[1].c_str(), args, numArgs, strArg, objArg);
		return;
	}
	// expect ra3camera <metric> <op> <val>
	if (w[0] == "expect" && w.size() >= 5 && w[1] == "ra3camera")
	{
		const RA3CameraEngine::Diagnostics d = RA3CameraEngine::getDiagnostics();
		const SageCameraSettings &scs = SageCameraSettings::get();
		const SageAIDataSettings &ais = SageAIDataSettings::get();
		Real val = 0.0f;
		if (w[2] == "decoupled") val = d.m_decoupled ? 1.0f : 0.0f;
		else if (w[2] == "has_ra3view") val = d.m_hasRA3View ? 1.0f : 0.0f;
		else if (w[2] == "has_cc3view") val = d.m_hasCC3View ? 1.0f : 0.0f;
		else if (w[2] == "settings_loaded") val = scs.isLoaded() ? 1.0f : 0.0f;
		else if (w[2] == "cfg_min_h") val = scs.m_minHeight;
		else if (w[2] == "cfg_max_h") val = scs.m_maxHeight;
		else if (w[2] == "cfg_pitch_deg") val = scs.m_pitchAngle;
		else if (w[2] == "cfg_yaw_deg") val = scs.m_yawAngle;
		else if (w[2] == "cfg_scroll_scalar") val = scs.m_scrollSpeedScalar;
		else if (w[2] == "cfg_smooth_scalar") val = scs.m_heightMapSmoothnessScalar;
		else if (w[2] == "cfg_scroll_pitch_mult") val = scs.m_scrollPitchMultiplier;
		else if (w[2] == "cfg_adjust_speed") val = scs.m_adjustSpeed;
		else if (w[2] == "cfg_lock_delta") val = scs.m_lockHeightDelta;
		else if (w[2] == "cfg_sample_radius") val = scs.m_terrainSampleRadiusForHeight;
		else if (w[2] == "cfg_ease_factor") val = scs.m_easeFactor;
		else if (w[2] == "cfg_max_shake") val = scs.m_maxShakeIntensity;
		else if (w[2] == "cfg_max_shake_range") val = scs.m_maxShakeRange;
		else if (w[2] == "cfg_horiz_scroll") val = scs.m_horizontalScrollSpeedFactor;
		else if (w[2] == "cfg_vert_scroll") val = scs.m_verticalScrollSpeedFactor;
		else if (w[2] == "cfg_edge_scroll") val = scs.m_screenEdgeScrollSpeedFactor;
		else if (w[2] == "cfg_edge_ramp") val = scs.m_screenEdgeScrollRampTime;
		else if (w[2] == "cfg_kbd_scroll") val = scs.m_keyboardScrollSpeedFactor;
		else if (w[2] == "aidata_alt_zoom") val = ais.m_altCameraZoomOverride;
		else if (w[2] == "aidata_alt_pitch") val = ais.m_altCameraPitchOverride;
		else if (w[2] == "pos_x") val = d.m_pos.x;
		else if (w[2] == "pos_y") val = d.m_pos.y;
		else if (w[2] == "pos_z") val = d.m_pos.z;
		else if (w[2] == "eye_x") val = d.m_eye.x;
		else if (w[2] == "eye_y") val = d.m_eye.y;
		else if (w[2] == "eye_z") val = d.m_eye.z;
		else if (w[2] == "eye_pitch_deg") val = d.m_eyePitchDeg;
		else if (w[2] == "offset_x") val = d.m_offset.x;
		else if (w[2] == "offset_y") val = d.m_offset.y;
		else if (w[2] == "offset_z") val = d.m_offset.z;
		else if (w[2] == "zoom") val = d.m_zoom;
		else if (w[2] == "height_wanted") val = d.m_heightWanted;
		else if (w[2] == "height_cur") val = d.m_heightCur;
		else if (w[2] == "terrain_pivot") val = d.m_terrainPivot;
		else if (w[2] == "angle_deg") val = d.m_angleDeg;
		else if (w[2] == "pitch_deg") val = d.m_pitchDeg;
		else if (w[2] == "default_pitch_deg") val = d.m_defaultPitchDeg;
		else if (w[2] == "fx_pitch") val = d.m_fxPitch;
		else if (w[2] == "fov_deg") val = d.m_fovDeg;
		else if (w[2] == "cam_hfov_deg") val = d.m_camHorizFovDeg;
		else if (w[2] == "scroll_pitch_deg") val = d.m_scrollPitchDeg;
		else if (w[2] == "alt_pitch") val = d.m_altPitch;
		else if (w[2] == "alt_zoom") val = d.m_altZoom;
		else if (w[2] == "smooth_ready") val = d.m_smoothReady ? 1.0f : 0.0f;
		else if (w[2] == "smooth_at_pos") val = d.m_smoothAtPos;
		else if (w[2] == "fivept_at_pos") val = d.m_fivePtAtPos;
		else if (w[2] == "area_lo_x") val = d.m_areaLoX;
		else if (w[2] == "area_hi_x") val = d.m_areaHiX;
		else if (w[2] == "area_lo_y") val = d.m_areaLoY;
		else if (w[2] == "area_hi_y") val = d.m_areaHiY;
		else if (w[2] == "stop_x") val = d.m_stopX ? 1.0f : 0.0f;
		else if (w[2] == "stop_y") val = d.m_stopY ? 1.0f : 0.0f;
		else if (w[2] == "bookmark_zoom") val = d.m_bookmarkZoom;
		else if (w[2] == "shake_intensity") val = d.m_shakeIntensity;
		else if (w[2] == "scripted_active") val = d.m_scriptedActive ? 1.0f : 0.0f;
		char text[180];
		snprintf(text, sizeof(text), "ra3camera %s %.4f %s %s", w[2].c_str(), val, w[3].c_str(), w[4].c_str());
		expectResult(c, compare(val, w[3], (Real)atof(w[4].c_str())), text);
		return;
	}
	// (Phase 4 PathMusic & Audio Settings) pathmusic set <StateSet> | enable | disable | event <EventName>
	if (w[0] == "pathmusic" && w.size() >= 2)
	{
		if (w[1] == "set" && w.size() >= 3)
			RA3AudioSettings4::setDynamicStateSet(w[2].c_str());
		else if (w[1] == "enable")
			RA3AudioSettings4::setDynamicSystemEnabled(TRUE);
		else if (w[1] == "disable")
			RA3AudioSettings4::setDynamicSystemEnabled(FALSE);
		else if (w[1] == "event" && w.size() >= 3)
			RA3AudioSettings4::triggerPathMusicEvent(w[2].c_str());
		else if (w[1] == "camera" && w.size() >= 4 && TheTacticalView && TheTerrainLogic)
		{
			Coord3D at;
			at.x = (Real)atof(w[2].c_str());
			at.y = (Real)atof(w[3].c_str());
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			TheTacticalView->lookAt(&at);
		}
		return;
	}
	// (Phase 4 Audio & PathMusic numeric assertions) expect audiop4 <what> <op> <val>
	if (w[0] == "expect" && w.size() >= 5 && w[1] == "audiop4")
	{
		const RA3AudioSettings4::SummaryStats st = RA3AudioSettings4::summaryStats();
		const RA3AudioSettings4::LargeGroupRuntimeStatus lg = RA3AudioSettings4::largeGroupStatus();
		const RA3AudioSettings4::PathMusicDynamicStatus pm = RA3AudioSettings4::pathMusicStatus();
		Real val = 0.0f;
		if (w[2] == "types")
			val = (Real)st.loadedAssetTypes;
		else if (w[2] == "state_sets")
			val = (Real)st.stateSets;
		else if (w[2] == "states")
			val = (Real)st.dynamicStates;
		else if (w[2] == "transitions")
			val = (Real)st.dynamicTransitions;
		else if (w[2] == "event_sets")
			val = (Real)st.eventSets;
		else if (w[2] == "conditions")
			val = (Real)st.conditionNuggets;
		else if (w[2] == "audio_lods")
			val = (Real)st.audioLODs;
		else if (w[2] == "large_group_maps")
			val = (Real)st.largeGroupMaps;
		else if (w[2] == "eva_scan_range")
			val = RA3AudioSettings4::audioSettingsOn() ? (Real)RA3AudioSettings4::evaSettings().enemySightedMaxVoicePositionScanRange : 0.0f;
		else if (w[2] == "eva_jump_dist")
			val = RA3AudioSettings4::audioSettingsOn() ? (Real)RA3AudioSettings4::evaSettings().minDistanceBetweenJumpToEvents : 0.0f;
		else if (w[2] == "anim_dirty_dist")
			val = RA3AudioSettings4::audioSettingsOn() ? (Real)RA3AudioSettings4::animationSoundSettings().minMicrophoneDistanceToDirty : 0.0f;
		else if (w[2] == "lod_low_voices")
		{
			const RA3AudioSettings4::AudioLODEntry *lo = RA3AudioSettings4::audioSettingsOn() ? RA3AudioSettings4::audioLODByLevel(0) : nullptr;
			val = lo ? (Real)lo->maxVoices : 0.0f;
		}
		else if (w[2] == "lod_high_voices")
		{
			const RA3AudioSettings4::AudioLODEntry *hi = RA3AudioSettings4::audioSettingsOn() ? RA3AudioSettings4::audioLODByLevel(1) : nullptr;
			val = hi ? (Real)hi->maxVoices : 0.0f;
		}
		else if (w[2] == "lga_playing")
			val = lg.anyPlaying ? 1.0f : 0.0f;
		else if (w[2] == "lga_weight")
			val = (Real)lg.activeMaxWeight;
		else if (w[2] == "lga_starts")
			val = (Real)lg.totalStarts;
		else if (w[2] == "lga_stops")
			val = (Real)lg.totalStops;
		else if (w[2] == "lga_units")
			val = (Real)lg.registeredUnits;
		else if (w[2] == "pm_enabled")
			val = pm.enabled ? 1.0f : 0.0f;
		else if (w[2] == "pm_transitions")
			val = (Real)pm.transitionCount;
		else if (w[2] == "pm_events")
			val = (Real)pm.eventCount;
		char text[160];
		snprintf(text, sizeof(text), "audiop4 %s %.2f %s %s", w[2].c_str(), val, w[3].c_str(), w[4].c_str());
		expectResult(c, compare(val, w[3], (Real)atof(w[4].c_str())), text);
		return;
	}
	// (Phase 4 PathMusic & LargeGroupAudio string/event assertions) expect pathmusic <what> <want>
	if (w[0] == "expect" && w.size() >= 4 && w[1] == "pathmusic")
	{
		const RA3AudioSettings4::PathMusicDynamicStatus pm = RA3AudioSettings4::pathMusicStatus();
		const RA3AudioSettings4::LargeGroupRuntimeStatus lg = RA3AudioSettings4::largeGroupStatus();
		const std::string &want = w[3];
		if (w[2] == "heard" || w[2] == "noheard")
		{
			const bool heard = RA3AudioSettings4::hasTriggeredPathMusicEvent(want.c_str()) != FALSE;
			char text[192];
			snprintf(text, sizeof(text), "pathmusic %s %s (heard=%d)", w[2].c_str(), want.c_str(), heard ? 1 : 0);
			expectResult(c, w[2] == "heard" ? heard : !heard, text);
			return;
		}
		std::string got = "none";
		if (w[2] == "stateset" && !pm.stateSetName.empty())
			got = pm.stateSetName;
		else if (w[2] == "state" && !pm.currentStateName.empty())
			got = pm.currentStateName;
		else if (w[2] == "faction_event" && !pm.factionEventName.empty())
			got = pm.factionEventName;
		else if (w[2] == "last_event" && !pm.lastEventName.empty())
			got = pm.lastEventName;
		else if (w[2] == "lga_sound" && !lg.activeSoundName.empty())
			got = lg.activeSoundName;
		char text[192];
		snprintf(text, sizeof(text), "pathmusic %s = %s (want %s)", w[2].c_str(), got.c_str(), want.c_str());
		expectResult(c, _stricmp(got.c_str(), want.c_str()) == 0, text);
		return;
	}
	// (Phase 5 Campaign Data, Victory KeepAlive & Map Script Engine commands)
	// (@enemyteam: the enemy's team that the map's scripts have, "<Name>/team<Name>")
	Player *const theEnemy = w[0] == "campaign5" || (w.size() > 1 && w[1] == "campaign5") ? enemyOf(scenarioPlayer()) : nullptr;
	const Team *const theirs = theEnemy ? RA3Player::of(theEnemy)->getScriptTeam() : nullptr;
	const AsciiString enemyTeam = scriptNameOf(theEnemy, theirs);
	Player *const theOwn = theEnemy ? scenarioPlayer() : nullptr;
	const Team *const ours = theOwn ? RA3Player::of(theOwn)->getScriptTeam() : nullptr;
	const AsciiString myTeam = scriptNameOf(theOwn, ours);
	if (w[0] == "campaign5" && w.size() >= 2)
	{
		if (w[1] == "scripts_on")
			RA3Scripts::setHasRA3ScriptsForTest(TRUE);
		else if (w[1] == "scripts_off")
			RA3Scripts::setHasRA3ScriptsForTest(FALSE);
		else if (w[1] == "intel_unlock" && w.size() >= 3)
			RA3CampaignData5::unlockIntelEntry(w[2].c_str());
		else if (w[1] == "intel_clear")
			RA3CampaignData5::clearUnlockedIntel();
		else if (w[1] == "hotspot_link_pos" && w.size() >= 5)
		{
			Coord3D pos = {(Real)atof(w[3].c_str()), (Real)atof(w[4].c_str()), 0.0f};
			if (TheTerrainLogic)
				pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
			RA3Tutorial::linkHotSpotPosition(w[2].c_str(), pos);
		}
		else if (w[1] == "hotspot_visible" && w.size() >= 4)
			RA3Tutorial::setHotSpotVisible(w[2].c_str(), atoi(w[3].c_str()) != 0);
		else if (w[1] == "hotspot_active" && w.size() >= 4)
			RA3Tutorial::setHotSpotActiveness(w[2].c_str(), atoi(w[3].c_str()) != 0);
		else if (w[1] == "hotspot_unlink" && w.size() >= 3)
			RA3Tutorial::unlinkHotSpot(w[2].c_str());
		else if (w[1] == "name_unit" && w.size() >= 4)
		{
			if (Object *u = unitByName(w[2]))
			{
				u->setName(AsciiString(w[3].c_str()));
				if (TheScriptEngine)
					RA3Scripts::transferObjectName(AsciiString(w[3].c_str()), u);
			}
		}
		else if (w[1] == "kill_player" && w.size() >= 3 && ThePlayerList)
		{
			Player *me = ThePlayerList->getLocalPlayer();
			Player *target = (w[2] == "enemy") ? (me ? enemyOf(me) : nullptr) : me;
			if (target)
				target->killPlayer();
		}
		else if (w[1] == "set_difficulty" && w.size() >= 3 && TheScriptEngine)
		{
			GameDifficulty gd = DIFFICULTY_NORMAL;
			if (_stricmp(w[2].c_str(), "easy") == 0 || w[2] == "0")
				gd = DIFFICULTY_EASY;
			else if (_stricmp(w[2].c_str(), "hard") == 0 || w[2] == "2")
				gd = DIFFICULTY_HARD;
			TheScriptEngine->setGlobalDifficulty(gd);
		}
		else if (w[1] == "set_personality" && w.size() >= 4)
		{
			RA3Scripts::setSidePersonalityForTest(scriptWord(w[2]).c_str(), w[3].c_str());
		}
		else if (w[1] == "set_skirmish_personality" && w.size() >= 4)
		{
			const int slot = atoi(w[2].c_str());
			RA3Game::setSkirmishAIPersonalityForTest(slot, (w[3] == "clear") ? "" : w[3].c_str());
		}
		else if (w[1] == "ai_init_campaign" && w.size() >= 3 && ThePlayerList)
		{
			Player *me = ThePlayerList->getLocalPlayer();
			Player *target = (w[2] == "@enemy") ? (me ? enemyOf(me) : nullptr) : ThePlayerList->findPlayerWithNameKey(NAMEKEY(w[2].c_str()));
			if (RA3AIPlayer *ai = RA3AIPlayer::of(target))
			{
				const Int lvl = w.size() >= 4 ? atoi(w[3].c_str()) : 1;
				const char *pers = w.size() >= 5 ? w[4].c_str() : nullptr;
				ai->setCampaignModeForTest(TRUE, lvl, pers);
			}
		}
		else if (w[1] == "ai_coop_order" && w.size() >= 4)
		{
			Coord3D pos = {0.0f, 0.0f, 0.0f};
			Bool hasPos = FALSE;
			ObjectID targetId = INVALID_ID;
			if (w.size() >= 6)
			{
				pos.x = (Real)atof(w[4].c_str());
				pos.y = (Real)atof(w[5].c_str());
				if (TheTerrainLogic)
					pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
				hasPos = TRUE;
			}
			else if (w.size() == 5 && w[4] != "none")
			{
				if (Object *u = unitByName(w[4]))
				{
					targetId = u->getID();
					pos = *u->getPosition();
					hasPos = TRUE;
				}
			}
			if (w[2] == "@notify")
			{
				RA3Tutorial::setCoopAIOrder(w[3].c_str(), hasPos ? &pos : nullptr, targetId);
				RA3Scripts::notifyCoOpAIOrder(AsciiString(w[3].c_str()), targetId, hasPos ? &pos : nullptr);
			}
			else if (ThePlayerList)
			{
				Player *me = ThePlayerList->getLocalPlayer();
				Player *target = (w[2] == "@enemy") ? (me ? enemyOf(me) : nullptr) : ThePlayerList->findPlayerWithNameKey(NAMEKEY(w[2].c_str()));
				if (RA3AIPlayer *ai = RA3AIPlayer::of(target))
				{
					Int dir = RA3AIPlayer::DIR_NORMAL;
					Int btype = RA3AIPlayer::BEACON_INVALID;
					if (_stricmp(w[3].c_str(), "assault") == 0)
					{
						dir = RA3AIPlayer::DIR_ASSAULT;
						btype = RA3AIPlayer::BEACON_ASSAULT;
					}
					else if (_stricmp(w[3].c_str(), "holdPosition") == 0)
					{
						dir = RA3AIPlayer::DIR_HOLD_POSITION;
						btype = RA3AIPlayer::BEACON_HOLD_POSITION;
					}
					else if (_stricmp(w[3].c_str(), "holdObject") == 0)
					{
						dir = RA3AIPlayer::DIR_HOLD_OBJECT;
						btype = RA3AIPlayer::BEACON_HOLD_OBJECT;
					}
					ai->setStrategicDirective(dir, btype, hasPos ? &pos : nullptr, targetId);
				}
			}
		}
		else if (w[1] == "queue_unit" && w.size() >= 4)
		{
			Object *fac = unitByName(w[2]);
			const ThingTemplate *ut = findThing(w[3].c_str());
			ProductionUpdateInterface *pu = fac ? fac->getProductionUpdateInterface() : nullptr;
			if (pu && ut)
				pu->queueCreateUnit(ut, pu->requestUniqueUnitID());
		}
		else if (w[1] == "queue_upgrade" && w.size() >= 4)
		{
			Object *fac = unitByName(w[2]);
			const RA3UpgradeTemplate *upg = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(AsciiString(w[3].c_str())) : nullptr;
			if (!upg && TheRA3UpgradeCenter)
				upg = TheRA3UpgradeCenter->findUpgrade(AsciiString((Sage::definitionPrefix() + w[3]).c_str()));
			RA3ProductionUpdate *ra3Pu = fac ? RA3ProductionUpdate::of(fac) : nullptr;
			if (ra3Pu && upg)
				ra3Pu->queueRA3Upgrade(upg);
		}
		else if (w[1] == "act" && w.size() >= 3)
		{
			std::vector<RA3ScriptParameter> parms;
			for (size_t pi = 3; pi < w.size(); ++pi)
			{
				const std::string tok = w[pi] == "@enemyteam" ? std::string(enemyTeam.str()) : w[pi] == "@myteam" ? std::string(myTeam.str()) : scriptWord(w[pi]);
				parms.push_back(RA3ScriptParameter(tok.c_str()));
			}
			const RA3ScriptAction act(w[2].c_str(), parms);
			RA3Scripts::executeActionForTest(&act);
		}
		// campaign5 borders <x0> <y0> <x1> <y1> ...: the map's borders as MAP_SWITCH_BORDER counts them, in cells of the height map
		else if (w[1] == "borders" && w.size() >= 6)
		{
			std::vector<IRegion2D> borders;
			for (size_t i = 2; i + 3 < w.size(); i += 4)
			{
				IRegion2D one;
				one.lo.x = atoi(w[i].c_str());
				one.lo.y = atoi(w[i + 1].c_str());
				one.hi.x = atoi(w[i + 2].c_str());
				one.hi.y = atoi(w[i + 3].c_str());
				borders.push_back(one);
			}
			RA3Scripts::setMapBorders(borders);
		}
		// campaign5 team <owner>/<name> me|enemy <Template> <count> ...   (up to three kinds: a team as a map has it, for CREATE_REINFORCEMENT_TEAM)
		else if (w[1] == "team" && w.size() >= 6 && TheTeamFactory != nullptr && TheTeamFactory->findTeamPrototype(AsciiString(w[2].c_str())) == nullptr)
		{
			const NameKeyType kinds[] = { TheKey_teamUnitType1, TheKey_teamUnitType2, TheKey_teamUnitType3 };
			const NameKeyType least[] = { TheKey_teamUnitMinCount1, TheKey_teamUnitMinCount2, TheKey_teamUnitMinCount3 };
			const NameKeyType most[] = { TheKey_teamUnitMaxCount1, TheKey_teamUnitMaxCount2, TheKey_teamUnitMaxCount3 };
			const Player *const its = w[3] == "enemy" ? theEnemy : scenarioPlayer();
			Dict what;
			for (size_t i = 0; i < 3 && 5 + 2 * i < w.size(); ++i)
				if (const ThingTemplate *kind = findThing(w[4 + 2 * i].c_str()))
				{
					what.setAsciiString(kinds[i], kind->getName());
					what.setInt(least[i], atoi(w[5 + 2 * i].c_str()));
					what.setInt(most[i], atoi(w[5 + 2 * i].c_str()));
				}
			if (its != nullptr)
				TheTeamFactory->initTeam(AsciiString(w[2].c_str()), KEYNAME(its->getPlayerNameKey()), FALSE, &what);
		}
		// campaign5 sequence <unit> <ACTION> <parameters> ; <ACTION> <parameters> ...   (a sequential script of that unit)
		else if (w[1] == "sequence" && w.size() >= 4)
		{
			std::unique_ptr<RA3ScriptAction> first;
			std::unique_ptr<RA3ScriptAction> *next = &first;
			for (size_t i = 3; i < w.size(); ++i)
			{
				const std::string &name = w[i];
				std::vector<RA3ScriptParameter> parms;
				for (++i; i < w.size() && w[i] != ";"; ++i)
					parms.push_back(RA3ScriptParameter(w[i].c_str()));
				*next = std::make_unique<RA3ScriptAction>(name.c_str(), parms);
				next = &(*next)->m_next;
			}
			if (const Object *obj = unitByName(w[2]))
				RA3Scripts::runSequenceForTest(obj, std::move(first));
		}
		return;
	}
	// (Phase 5 Campaign condition & numeric assertions) expect campaign5 <what> <op> <val>
	if (w[0] == "expect" && w.size() >= 5 && w[1] == "campaign5")
	{
		if (w[2] == "cond" && w.size() >= 6)
		{
			const size_t opIdx = w.size() - 2;
			std::vector<RA3ScriptParameter> parms;
			for (size_t pi = 4; pi < opIdx; ++pi)
			{
				const std::string tok = w[pi] == "@enemyteam" ? std::string(enemyTeam.str()) : w[pi] == "@myteam" ? std::string(myTeam.str()) : scriptWord(w[pi]);
				parms.push_back(RA3ScriptParameter(tok.c_str()));
			}
			const RA3ScriptCondition cond(w[3].c_str(), parms);
			const Real got = RA3Scripts::evaluateConditionForTest(&cond) ? 1.0f : 0.0f;
			char text[192];
			snprintf(text, sizeof(text), "campaign5 cond %s %.0f %s %s", w[3].c_str(), got, w[opIdx].c_str(), w[opIdx + 1].c_str());
			expectResult(c, compare(got, w[opIdx], (Real)atof(w[opIdx + 1].c_str())), text);
			return;
		}
		const RA3CampaignData5::SummaryStats st = RA3CampaignData5::summaryStats();
		Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		Player *enemy = me ? enemyOf(me) : nullptr;
		Real val = 0.0f;
		if (w[2] == "types")
			val = (Real)st.loadedAssetTypes;
		else if (w[2] == "intel_entries")
			val = (Real)st.intelEntries;
		else if (w[2] == "intel_categories")
			val = (Real)st.intelCategories;
		else if (w[2] == "intel_unlocked")
			val = (Real)st.unlockedIntelEntries;
		else if (w[2] == "hotspot_components")
			val = (Real)st.hotSpotComponents;
		else if (w[2] == "hotspot_markers")
			val = (Real)st.activeHotSpotMarkers;
		else if (w[2] == "defeated_me")
			val = (TheVictoryConditions && me && TheVictoryConditions->hasSinglePlayerBeenDefeated(me)) ? 1.0f : 0.0f;
		else if (w[2] == "defeated_enemy")
			val = (TheVictoryConditions && enemy && TheVictoryConditions->hasSinglePlayerBeenDefeated(enemy)) ? 1.0f : 0.0f;
		else if (w[2] == "share_me")
			val = (me && RA3Player::of(me)->isRA3ShareResources()) ? 1.0f : 0.0f;
		else if (w[2] == "power_me")
			val = (me && me->getEnergy()) ? (Real)me->getEnergy()->getProduction() : 0.0f;
		else if (w[2] == "timers_shown")
			val = (Real)RA3Tutorial::state().displayedTimers.size();
		else if (w[2] == "counters_shown")
			val = (Real)RA3Tutorial::state().displayedCounters.size();
		else if (w[2].compare(0, 8, "counter:") == 0)
			val = (Real)RA3Scripts::getCounterValue(w[2].c_str() + 8);
		else if (w[2].compare(0, 18, "hotspot_is_active:") == 0)
			val = RA3Tutorial::isHotSpotActive(w[2].c_str() + 18) ? 1.0f : 0.0f;
		else if (w[2] == "diff_script_easy")
			val = RA3Scripts::evalDifficultyScriptForTest(TRUE, FALSE, FALSE) ? 1.0f : 0.0f;
		else if (w[2] == "diff_script_normal")
			val = RA3Scripts::evalDifficultyScriptForTest(FALSE, TRUE, FALSE) ? 1.0f : 0.0f;
		else if (w[2] == "diff_script_hard")
			val = RA3Scripts::evalDifficultyScriptForTest(FALSE, FALSE, TRUE) ? 1.0f : 0.0f;
		else if (w[2].compare(0, 17, "objective_status:") == 0)
		{
			const char *wantId = w[2].c_str() + 17;
			for (const RA3Tutorial::Objective &ob : RA3Tutorial::state().objectives)
				if (_stricmp(ob.id.c_str(), wantId) == 0)
					val = (Real)static_cast<int>(ob.status);
		}
		else if (w[2].compare(0, 3, "ai_") == 0 && ThePlayerList)
		{
			const size_t colon = w[2].find(':');
			const std::string key = colon == std::string::npos ? w[2] : w[2].substr(0, colon);
			const std::string arg = colon == std::string::npos ? "" : w[2].substr(colon + 1);
			const RA3AIPlayer *ai = RA3AIPlayer::of(enemy);
			if (key == "ai_aistate_count")
			{
				std::vector<Object *> members;
				RA3AIPlayer::collectAITeamMembers(arg.c_str(), members);
				val = (Real)members.size();
			}
			else if (key == "ai_recruitable_unit")
			{
				const Object *u = unitByName(arg);
				const RA3AIPlayer *uai = u ? RA3AIPlayer::of(u->getControllingPlayer()) : ai;
				val = (u && uai && uai->isUnitRecruitable(u)) ? 1.0f : 0.0f;
			}
			else if (ai)
			{
				if (key == "ai_campaign")
					val = ai->isCampaignMode() ? 1.0f : 0.0f;
				else if (key == "ai_active")
					val = ai->isActive() ? 1.0f : 0.0f;
				else if (key == "ai_paused")
					val = ai->isSkirmishAIPaused() ? 1.0f : 0.0f;
				else if (key == "ai_build_started")
					val = ai->isBuildStarted() ? 1.0f : 0.0f;
				else if (key == "ai_repairs")
					val = ai->useRepairs() ? 1.0f : 0.0f;
				else if (key == "ai_rebuild")
					val = ai->isUsingRebuildSystem() ? 1.0f : 0.0f;
				else if (key == "ai_rebuild_slots")
					val = (Real)ai->rebuildSlotCount();
				else if (key == "ai_base_x" || key == "ai_base_y")
				{
					Coord3D at = {0.0f, 0.0f, 0.0f};
					if (ai->mainBaseForTest(at))
						val = key == "ai_base_x" ? at.x : at.y;
				}
				else if (key == "ai_bases")
					val = (Real)ai->scriptedBaseCount();
				else if (key == "ai_recruit_count")
					val = (Real)ai->recruitableUnitCount();
				else if (key == "ai_ops")
					val = (Real)ai->runningOperationCount();
				else if (key == "ai_coop_allowed")
					val = ai->isCoopAllowed() ? 1.0f : 0.0f;
				else if (key == "ai_directive")
					val = (Real)ai->strategicDirective();
				else if (key == "ai_beacon")
					val = ai->hasBeacon(arg.empty() ? -1 : atoi(arg.c_str())) ? 1.0f : 0.0f;
				else if (key == "ai_mgr")
					val = ai->isManagerEnabled(atoi(arg.c_str())) ? 1.0f : 0.0f;
				else if (key == "ai_has_enemy_prio")
					val = ai->hasScriptedEnemyPriorities() ? 1.0f : 0.0f;
				else if (key == "ai_enemy_prio_me")
					val = me ? (Real)ai->scriptedEnemyPriority(me->getPlayerIndex()) : -1.0f;
				else if (key == "ai_consider_me")
					val = (me && ai->considersEnemyWhenBuilding(me)) ? 1.0f : 0.0f;
			}
		}
		char text[192];
		snprintf(text, sizeof(text), "campaign5 %s %.2f %s %s", w[2].c_str(), val, w[3].c_str(), w[4].c_str());
		expectResult(c, compare(val, w[3], (Real)atof(w[4].c_str())), text);
		return;
	}
	// (Phase 5 Campaign string assertions) expect campaign5_str <what> <want>
	if (w[0] == "expect" && w.size() >= 4 && w[1] == "campaign5_str")
	{
		const std::string &want = w[3];
		std::string got = "none";
		if (w[2] == "waypoint_marker")
		{
			const char *wm = RA3CampaignData5::waypointMarkerTemplateName();
			if (wm && *wm)
				got = wm;
		}
		else if (w[2].compare(0, 10, "intel_tex:") == 0)
		{
			if (const RA3CampaignData5::IntelDBEntrySpec *e = RA3CampaignData5::findIntelEntry(w[2].c_str() + 10))
				if (!e->textureId.empty())
					got = e->textureId;
		}
		else if (w[2].compare(0, 14, "objective_cat:") == 0)
		{
			const char *wantId = w[2].c_str() + 14;
			for (const RA3Tutorial::Objective &ob : RA3Tutorial::state().objectives)
				if (_stricmp(ob.id.c_str(), wantId) == 0 && !ob.category.empty())
					got = ob.category;
		}
		else if (w[2] == "caption")
		{
			if (!RA3Tutorial::state().militaryCaption.empty())
				got = RA3Tutorial::state().militaryCaption;
		}
		else if (w[2] == "ai_personality" && ThePlayerList)
		{
			Player *me = ThePlayerList->getLocalPlayer();
			Player *enemy = me ? enemyOf(me) : nullptr;
			if (const RA3AIPlayer *ai = RA3AIPlayer::of(enemy))
				if (ai->getPersonality() && ai->getPersonality()->name && *ai->getPersonality()->name)
					got = ai->getPersonality()->name;
		}
		char text[192];
		snprintf(text, sizeof(text), "campaign5_str %s = %s (want %s)", w[2].c_str(), got.c_str(), want.c_str());
		expectResult(c, _stricmp(got.c_str(), want.c_str()) == 0, text);
		return;
	}
	// (Route 3 Phase 3 & Phase 6 0-CRC Client UI / Drawable assertions) expect route3_ui <what> ... <op> <val>
	if (w[0] == "expect" && w.size() >= 6 && w[1] == "route3_ui")
	{
		Real val = 0.0f;
		const size_t opIdx = w.size() - 2;
		if (w[2] == "snap_x" && w.size() >= 10)
		{
			Coord3D pos = {(Real)atof(w[6].c_str()), (Real)atof(w[7].c_str()), 0.0f};
			RA3PlacementAssist::snapCornerWithScaleForTest((float)atof(w[3].c_str()), (float)atof(w[4].c_str()),
			                                               (float)atof(w[5].c_str()), pos, 0.0f);
			val = pos.x;
		}
		else if (w[2] == "row_ratio" && w.size() >= 7)
		{
			const Object *fac = unitByName(w[3]);
			const int wantQ = atoi(w[4].c_str());
			if (fac)
			{
				std::vector<RA3UIData::BarRow> rows;
				RA3UIData::overheadRows(fac, rows);
				for (size_t ri = 0; ri < rows.size(); ++ri)
				{
					if (rows[ri].kind == RA3UIData::BarRow::PRODUCTION && rows[ri].queue == wantQ)
					{
						val = rows[ri].ratio;
						break;
					}
				}
			}
		}
		else if (w[2] == "smooth_asin" && w.size() >= 6)
		{
			val = RA3DrawableExtension::centerSmoothAngleForTest((Real)atof(w[3].c_str()));
		}
		char text[192];
		snprintf(text, sizeof(text), "route3_ui %s %.4f %s %s", w[2].c_str(), val, w[opIdx].c_str(), w[opIdx + 1].c_str());
		expectResult(c, compare(val, w[opIdx], (Real)atof(w[opIdx + 1].c_str())), text);
		return;
	}
	// (R6.2) the local player's (or the enemy's) power: what it makes, what it uses, the difference (since "mark power")
	if (w[0] == "mark" && w.size() >= 2 && w[1] == "power")
	{
		Player *p = w.size() >= 3 && w[2] == "enemy" ? (me ? enemyOf(me) : nullptr) : me;
		const bool enemy = w.size() >= 3 && w[2] == "enemy";
		if (p)
		{
			g_scn.powerMark[enemy][0] = p->getEnergy()->getProduction();
			g_scn.powerMark[enemy][1] = p->getEnergy()->getConsumption();
			scn("t=%u power%s: makes %d, uses %d", t, enemy ? " (enemy)" : "", g_scn.powerMark[enemy][0], g_scn.powerMark[enemy][1]);
		}
		return;
	}
	if (w[0] == "expect" && w.size() >= 3 && w[1] == "power")
	{
		const bool enemy = w[2] == "enemy";
		const size_t k = enemy ? 3 : 2;
		Player *p = enemy ? (me ? enemyOf(me) : nullptr) : me;
		if (!p || w.size() < k + 1)
			return;
		if (w[k] == "low" || w[k] == "enough")
		{
			// low power: it uses more than it makes (its POWERED buildings are off)
			char text[128];
			snprintf(text, sizeof(text), "power%s %s (makes %d, uses %d)", enemy ? " enemy" : "", w[k].c_str(),
			         p->getEnergy()->getProduction(), p->getEnergy()->getConsumption());
			expectResult(c, (w[k] == "low") == !p->getEnergy()->hasSufficientPower(), text);
			return;
		}
		if (w.size() < k + 3)
			return;
		const Int made = p->getEnergy()->getProduction() - g_scn.powerMark[enemy][0];
		const Int used = p->getEnergy()->getConsumption() - g_scn.powerMark[enemy][1];
		const std::string &what = w[k];
		const Real v = (Real)(what == "produced" ? made : what == "consumed" ? used : made - used);
		char text[160];
		snprintf(text, sizeof(text), "power%s %s %.0f %s %s", enemy ? " enemy" : "", what.c_str(), v, w[k + 1].c_str(), w[k + 2].c_str());
		expectResult(c, compare(v, w[k + 1], (Real)atof(w[k + 2].c_str())), text);
		return;
	}
	// expect earned <who> <cmp> <n>: what his score says he earned
	if (w[0] == "expect" && w.size() >= 5 && w[1] == "earned")
	{
		Player *who = ownerNamed(w[2], scenarioPlayer());
		if (who == nullptr)
			who = ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(w[2].c_str()));
		const Real earned = who ? (Real)who->getScoreKeeper()->getTotalMoneyEarned() : -1.0f;
		char text[128];
		snprintf(text, sizeof(text), "earned %s %.0f %s %s", w[2].c_str(), earned, w[3].c_str(), w[4].c_str());
		expectResult(c, who && compare(earned, w[3], (Real)atof(w[4].c_str())), text);
		return;
	}
	if (w[0] == "expect" && w.size() >= 5 && w[1] == "objects")
	{
		// (several: a+b+c)
		std::vector<std::string> kinds;
		for (size_t from = 0;;)
		{
			const size_t plus = w[2].find('+', from);
			kinds.push_back(w[2].substr(from, plus == std::string::npos ? std::string::npos : plus - from));
			if (plus == std::string::npos)
				break;
			from = plus + 1;
		}
		Int n = 0;
		for (Object *x = TheGameLogic->getFirstObject(); x; x = x->getNextObject())
			if (!x->isDestroyed())
				for (const std::string &k : kinds)
					if (x->getTemplate()->getName().compareNoCase(k.c_str()) == 0)
						++n;
		char text[256];
		snprintf(text, sizeof(text), "objects %s %d %s %s", w[2].c_str(), (int)n, w[3].c_str(), w[4].c_str());
		expectResult(c, compare((Real)n, w[3], (Real)atof(w[4].c_str())), text);
		return;
	}
	if (w[0] == "expect" && w.size() >= 3)
	{
		Object *o = unitByName(w[1]);
		const std::string what = w[2];
		char text[256];
		// (R5.12) sound / nosound <kind>: the unit asked for that sound since the start (dead or gone too); <kind>: one of
		// its own (VoiceSelectUnderFire, SoundCrushing, VoiceSelect...) or an audio event
		if ((what == "sound" || what == "nosound") && w.size() >= 4)
		{
			const std::map<std::string, ObjectID>::const_iterator id = g_scn.units.find(w[1]);
			const std::map<std::string, const ThingTemplate *>::const_iterator kind = g_scn.kinds.find(w[1]);
			const AsciiString event = unitSound(kind != g_scn.kinds.end() ? kind->second : nullptr, w[3]);
			bool heard = false;
			for (const SoundHeard &h : g_heard)
				if (id != g_scn.units.end() && h.unit == id->second && !event.isEmpty() && _stricmp(h.name.c_str(), event.str()) == 0)
					heard = true;
			snprintf(text, sizeof(text), "%s %s %s (%s)", w[1].c_str(), what.c_str(), w[3].c_str(),
			         event.isEmpty() ? "the unit has no such sound" : event.str());
			expectResult(c, !event.isEmpty() && (what == "sound" ? heard : !heard), text);
			return;
		}
		// (R5.11) gone: the object is no more (its slow death over); here: it still is, dead or alive
		if (what == "gone" || what == "here")
		{
			snprintf(text, sizeof(text), "%s %s", w[1].c_str(), what.c_str());
			expectResult(c, what == "gone" ? !o : o != nullptr, text);
			return;
		}
		if (what == "dead" || what == "alive")
		{
			const bool dead = !o || o->isEffectivelyDead();
			snprintf(text, sizeof(text), "%s %s", w[1].c_str(), what.c_str());
			expectResult(c, what == "dead" ? dead : !dead, text);
			return;
		}
		if (!o)
		{
			snprintf(text, sizeof(text), "%s %s (the unit is gone)", w[1].c_str(), what.c_str());
			expectResult(c, false, text);
			return;
		}
		if (what == "aifilter" && w.size() >= 6)
		{
			// OpenCNC (E88 11-29, the KindOf readers package B1; a test of the rule) the computer's ObjectFilter kinds' rule on its
			// template by Red Alert 3's KindOfs (RA3AI::ObjectFilter::ra3KindsRule): aifilter ALL|ANY|NONE|UNPARSED yes|no <KIND> ...
			// (-<KIND>: excluded)
			static const char *const RULES[] = {"UNPARSED", "ALL", "ANY", "NONE"};
			Int rule = -1;
			for (Int k = 0; k < 4; ++k)
				if (w[3] == RULES[k])
					rule = k;
			RA3AI::RA3Kinds inc, exc;
			Bool known = rule >= 0 && (w[4] == "yes" || w[4] == "no");
			for (size_t k = 5; k < w.size(); ++k)
			{
				const Bool minus = w[k][0] == '-';
				const Int bit = RA3GameObjectTemplate::kindOfBit(w[k].c_str() + (minus ? 1 : 0));
				if (bit < 0)
					known = FALSE;
				else
					(minus ? exc : inc).bits.push_back(bit);
			}
			const Bool yes = known && RA3AI::ObjectFilter::ra3KindsRule(rule, inc, exc, o->getTemplate());
			snprintf(text, sizeof(text), "%s aifilter %s %s%s", w[1].c_str(), w[3].c_str(), yes ? "yes" : "no", known ? "" : " (no such rule or kind)");
			expectResult(c, known && yes == (w[4] == "yes"), text);
			return;
		}
		if (what == "deployspot" && w.size() >= 4)
		{
			// OpenCNC (rules 4, E149 12-05, spec F; a test of 8A5DB0) how the unit's last "aideploy" chose its place (path, along, down,
			// up, random, self) and, given a place and a distance, that it is within it (2D):
			// expect <unit> deployspot <how> [at <x> <y> | near <unit>|start <dx> <dy>] [<distance>]
			const std::map<ObjectID, DeploySpot>::const_iterator ds = o != nullptr ? g_deploySpots.find(o->getID()) : g_deploySpots.end();
			Bool ok = ds != g_deploySpots.end() && ds->second.how == w[3];
			size_t k = 4;
			Coord3D want;
			Real off = -1.0f;
			if (ok && w.size() > k && parseWhere(w, k, want) && k < w.size())
			{
				const Real dx = ds->second.at.x - want.x, dy = ds->second.at.y - want.y;
				off = sqrtf(dx * dx + dy * dy);
				ok = off <= (Real)atof(w[k].c_str());
			}
			if (ds == g_deploySpots.end())
				snprintf(text, sizeof(text), "%s deployspot: none chosen", w[1].c_str());
			else
				snprintf(text, sizeof(text), "%s deployspot %s at %.2f %.2f %.2f, wanted %s (off %.2f)", w[1].c_str(), ds->second.how.c_str(),
						 ds->second.at.x, ds->second.at.y, ds->second.at.z, w[3].c_str(), off);
			expectResult(c, ok, text);
			return;
		}
		if ((what == "teamstate" || what == "teamseen" || what == "teamnotseen") && w.size() >= 4)
		{
			// OpenCNC (rules 4, E152 12-05, package 8B) the skirmish AI team micromanager's state of the unit's team now (teamstate), or
			// one its team has been in (teamseen) / not (teamnotseen), by the original's names (ALPHA_STRIKE, RETREAT, COMBAT, CLEANUP,
			// SIEGE, GATHER, OPEN_TARGET, HARVEST, IDLE, DEMOLISH_WALL): expect <unit> teamstate|teamseen|teamnotseen <STATE>
			UnsignedInt seen = 0;
			const char *now = RA3AI::teamMicroStateOf(o, &seen);
			Bool ok = FALSE;
			if (what == "teamstate")
				ok = w[3] == now;
			else
				for (Int s = 0; s < 10; ++s)
					if ((seen & (1u << s)) != 0 && w[3] == RA3AI::microStateNameOf(s))
						ok = TRUE;
			if (what == "teamnotseen")
				ok = !ok;
			snprintf(text, sizeof(text), "%s %s %s (now %s, seen 0x%X)", w[1].c_str(), what.c_str(), w[3].c_str(), now[0] ? now : "-",
					 (unsigned)seen);
			expectResult(c, ok, text);
			return;
		}
		if (what == "aitargetstatus" && w.size() >= 5)
		{
			// OpenCNC (E132 12-01, AIK-3; a test of the rule) the statuses' part of the computer's AITargetingHeuristic of that name on the
			// unit as it is now (RA3AI::targetStatusesTake; GGC_RA3_AI_STATUSNAMES_OLD=1 or not rules 4: by the engine's names):
			// expect <unit> aitargetstatus <AITargetingHeuristic> yes|no
			Bool known = FALSE;
			const Bool yes = RA3AI::targetStatusesTake(w[3].c_str(), o, known);
			snprintf(text, sizeof(text), "%s aitargetstatus %s %s%s", w[1].c_str(), w[3].c_str(), yes ? "yes" : "no",
					 known ? "" : " (no such heuristic)");
			expectResult(c, known && yes == (w[4] == "yes"), text);
			return;
		}
		if ((what == "incoming" || what == "tracked") && w.size() >= 6)
		{
			// OpenCNC (E132 12-01, NBM-5 / NUG-7; GGC_RA3_INFORM_TARGET_OLD) the damage coming at it within <frames> (its
			// TrackIncomingWeaponFireBehavior's records: RA3AI::incomingDamage), taken in the last <frames> (TrackDamage's:
			// RA3AI::takenDamage); none kept: 0. expect <unit> incoming|tracked <frames> <cmp> <value>
			const UnsignedInt frames = static_cast<UnsignedInt>(atoi(w[3].c_str()));
			const Real v = what == "incoming" ? RA3AI::incomingDamage(o, frames) : RA3AI::takenDamage(o, frames);
			snprintf(text, sizeof(text), "%s %s %u: %.1f %s %s", w[1].c_str(), what.c_str(), frames, v, w[4].c_str(), w[5].c_str());
			expectResult(c, compare(v, w[4], static_cast<Real>(atof(w[5].c_str()))), text);
			return;
		}
		if ((what == "canuse" || what == "cannotuse") && w.size() >= 4)
		{
			// (R6.7) it may use that power now (its player's protocols, the objects it needs: canUseSpecialPower)
			const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore ? TheRA3SpecialPowerStore->findSpecialPowerTemplate(AsciiString(w[3].c_str())) : nullptr;
			const bool can = sp && TheRA3SpecialPowerStore->canUseSpecialPower(o, sp);
			snprintf(text, sizeof(text), "%s %s %s%s", w[1].c_str(), what.c_str(), w[3].c_str(), sp ? "" : " (no such power)");
			expectResult(c, sp && (what == "canuse" ? can : !can), text);
			return;
		}
		if ((what == "canbuild" || what == "cannotbuild") && w.size() >= 4)
		{
			// (rules 4, E91 11-29, GD-6 / GD-5; a test's look) expect <object> canbuild <thing>: its player may build it as far as the
			// thing's prerequisites go (Player::canBuild: its GameDependency, the scripts, Buildable) and the object upgrades it
			// needs on this object (evaluateForProducer)
			const ThingTemplate *tt = findThing(w[3].c_str());
			const Player *pl = o->getControllingPlayer();
			Bool can = tt != nullptr && pl != nullptr && pl->canBuild(tt);
			if (can)
				if (const RA3GameDependency *dep = RA3GameDependency::findForTemplate(tt))
					can = dep->evaluateForProducer(o);
			snprintf(text, sizeof(text), "%s %s %s (%s)%s", w[1].c_str(), what.c_str(), w[3].c_str(), can ? "can" : "cannot",
			         tt ? "" : " (no such object)");
			expectResult(c, tt && (what == "canbuild" ? can : !can), text);
			return;
		}
		if (what == "commandset" && w.size() >= 4)
		{
			// (E104 11-30, UG-4) its command set now: expect <unit> commandset <name> | default (its template's: no upgrade's in
			// place)
			const AsciiString &now = o->getCommandSetString();
			const bool ok = w[3] == "default" ? now == o->getTemplate()->friend_getCommandSetString() : now.compareNoCase(w[3].c_str()) == 0;
			snprintf(text, sizeof(text), "%s commandset %s (now %s)", w[1].c_str(), w[3].c_str(), now.str());
			expectResult(c, ok, text);
			return;
		}
		if ((what == "upgraded" || what == "notupgraded") && w.size() >= 4)
		{
			// (R6.5) it has an upgrade (an object upgrade), or its player has (a player upgrade)
			const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(w[3].c_str()) : nullptr;
			const bool has = u && (u->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER ? o->getControllingPlayer() && RA3Player::of(o->getControllingPlayer())->hasRA3UpgradeComplete(u)
			                                                                      : RA3ObjectExtension::hasUpgrade(o, u));
			snprintf(text, sizeof(text), "%s %s %s%s", w[1].c_str(), what.c_str(), w[3].c_str(), u ? "" : " (no such upgrade)");
			expectResult(c, u && (what == "upgraded" ? has : !has), text);
			return;
		}
		if (what == "disabled" || what == "enabled")
		{
			// disabled at all, or by a type: expect <unit> disabled [EMP|HELD|PARALYZED|...]
			Bool disabled = o->isDisabled();
			if (w.size() >= 4)
			{
				Int type = DisabledMaskType::getSingleBitFromName(w[3].c_str());
				if (type < 0)
					type = DisabledMaskType::getSingleBitFromName(("DISABLED_" + w[3]).c_str());
				disabled = type >= 0 && o->isDisabledByType((DisabledType)type);
			}
			snprintf(text, sizeof(text), "%s %s%s%s", w[1].c_str(), what.c_str(), w.size() >= 4 ? " " : "", w.size() >= 4 ? w[3].c_str() : "");
			expectResult(c, what == "disabled" ? disabled : !disabled, text);
			return;
		}
		if ((what == "modified" || what == "unmodified") && w.size() >= 4)
		{
			// with / without that attribute modifier: expect <unit> modified <AttributeModifier>
			const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(o);
			const AsciiString mods = pool ? pool->describe() : AsciiString();
			const std::string list = std::string(", ") + mods.str() + ",";
			const bool has = list.find(", " + w[3] + ",") != std::string::npos || list.find(", " + w[3] + " ") != std::string::npos;
			snprintf(text, sizeof(text), "%s %s %s", w[1].c_str(), what.c_str(), w[3].c_str());
			expectResult(c, what == "modified" ? has : !has, text);
			return;
		}
		if (what == "suppressed" || what == "notsuppressed")
		{
			// OpenCNC (rules 4, E138 12-01, NBM-3) Red Alert 3's suppression of the unit now (RA3Suppression: its SuppressionUpdate's
			// +0x28; never without one or off)
			const bool on = RA3Suppression::isSuppressed(o) != FALSE;
			snprintf(text, sizeof(text), "%s %s", w[1].c_str(), what.c_str());
			expectResult(c, what == "suppressed" ? on : !on, text);
			return;
		}
		// OpenCNC (E260 12-14, the fourth cycle's no. 10; test aids, read only, the client's: not in the CRC) "expect <unit> drawn|undrawn":
		// its drawable shown or hidden (isDrawableEffectivelyHidden); "expect <unit> riftshader|animpaused|healicon yes|no": drawn with a
		// Chronal Rift's ShaderOverride (RIFT_SHADER), its animations stopped as an AnimationsRequirePower draw's (RA3DrawableExtension::mayAnimate(TRUE):
		// ANIM_PAUSE), the heal / repair icon over it for the local player (RA3DrawableExtension::healIconWanted: HEAL_ICON). No drawable: fails
		if (what == "drawn" || what == "undrawn" || ((what == "riftshader" || what == "animpaused" || what == "healicon") && w.size() >= 4))
		{
			const Drawable *d = o->getDrawable();
			Bool v = FALSE;
			if (d && (what == "drawn" || what == "undrawn"))
				v = !d->isDrawableEffectivelyHidden();
			else if (d && what == "riftshader")
				v = RA3DrawableExtension::riftShader(d) != nullptr;
			else if (d && what == "animpaused")
				v = !RA3DrawableExtension::mayAnimate(d, TRUE);
			else if (d)
				v = RA3DrawableExtension::healIconWanted(d);
			const Bool want = what == "drawn" ? TRUE : what == "undrawn" ? FALSE : w[3] == "yes";
			snprintf(text, sizeof(text), "%s %s%s%s (%s)", w[1].c_str(), what.c_str(), w.size() >= 4 && what != "drawn" && what != "undrawn" ? " " : "",
						w.size() >= 4 && what != "drawn" && what != "undrawn" ? w[3].c_str() : "", d ? (v ? "yes" : "no") : "no drawable");
			expectResult(c, d != nullptr && v == want, text);
			return;
		}
		// OpenCNC (E273 12-18, visuals package; read-only test aids, not in CRC)
		if (what == "hoveroutline" && w.size() >= 4)
		{
			const bool on = RA3UIData::hoverOutlined(o);
			snprintf(text, sizeof(text), "%s hoveroutline %s (%s)", w[1].c_str(), w[3].c_str(), on ? "yes" : "no");
			expectResult(c, (w[3] == "yes") == on, text);
			return;
		}
		if (what == "healthboxz" && w.size() >= 5)
		{
			Coord3D hp;
			o->getHealthBoxPosition(hp);
			const Real dz = hp.z - o->getPosition()->z;
			snprintf(text, sizeof(text), "%s healthboxz %.1f %s %s", w[1].c_str(), dz, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(dz, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "bhscale" && w.size() >= 5)
		{
			static const NameKeyType magnetKey = NAMEKEY("RA3MagneticEffectUpdate");
			const RA3MagneticEffectUpdate *m = static_cast<const RA3MagneticEffectUpdate *>(o->findUpdateModule(magnetKey));
			AsciiString modId, bone;
			Real amt = -1.0f;
			const Bool ok = m != nullptr && m->ra3ScaledBone(modId, bone, amt);
			snprintf(text, sizeof(text), "%s bhscale %.1f (%s/%s) %s %s", w[1].c_str(), amt, modId.str(), bone.str(), w[3].c_str(), w[4].c_str());
			expectResult(c, ok && compare(amt, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "rangecircles" && w.size() >= 6)
		{
			if (o->getDrawable() && TheInGameUI)
			{
				TheInGameUI->deselectAllDrawables();
				TheInGameUI->selectDrawable(o->getDrawable());
			}
			const int wantMode = atoi(w[3].c_str());
			std::vector<RA3PlacementGrid::RangeCircle> circles;
			RA3PlacementGrid::rangeCircles(circles);
			int cnt = 0;
			for (const auto &rc : circles)
				if (rc.mode == wantMode)
					++cnt;
			snprintf(text, sizeof(text), "%s rangecircles mode %d: %d %s %s", w[1].c_str(), wantMode, cnt, w[4].c_str(), w[5].c_str());
			expectResult(c, compare((Real)cnt, w[4], (Real)atof(w[5].c_str())), text);
			return;
		}
		if (what == "subobject" && w.size() >= 5)
		{
			// OpenCNC (E153 12-05, package 9B Lua: LUA-3) "expect <unit> subobject <name> shown|hidden|unset": a part of its Red Alert 3
			// model shown or hidden for good (RA3DrawableExtension::s_subObjectQuery: the scripts' ObjectHideSubObjectPermanently, SubObjectsUpgrade;
			// the client's, not in the CRC); one never set fails shown/hidden and passes unset
			const Drawable *d = o->getDrawable();
			const Int v = d && RA3DrawableExtension::s_subObjectQuery ? RA3DrawableExtension::s_subObjectQuery(d, AsciiString(w[3].c_str())) : -1;
			snprintf(text, sizeof(text), "%s subobject %s %s (%s)", w[1].c_str(), w[3].c_str(), w[4].c_str(),
					 v < 0 ? "never set" : v ? "shown" : "hidden");
			const bool match = w[4] == "unset" ? (v < 0) : (v >= 0 && (w[4] == "shown" ? v == 1 : v == 0));
			expectResult(c, match, text);
			return;
		}
		if (what == "destructionbone" && w.size() >= 5)
		{
			const Drawable *d = o->getDrawable();
			const Int v = d && RA3DrawableExtension::s_destructionBoneQuery ? RA3DrawableExtension::s_destructionBoneQuery(d, 0, w[3].c_str()) : -1;
			snprintf(text, sizeof(text), "%s destructionbone %s %s (%s)", w[1].c_str(), w[3].c_str(), w[4].c_str(),
					 v < 0 ? "unset" : v ? "shown" : "hidden");
			const bool match = w[4] == "unset" ? (v < 0) : (v >= 0 && (w[4] == "shown" ? v == 1 : v == 0));
			expectResult(c, match, text);
			return;
		}
		if (what == "brokenpieces" && w.size() >= 6)
		{
			const Drawable *d = o->getDrawable();
			Int broken = 0;
			if (d && RA3DrawableExtension::s_destructionBoneQuery)
			{
				for (int bi = 1; bi <= 28; ++bi)
				{
					char boneBuf[128];
					snprintf(boneBuf, sizeof(boneBuf), "%s%02d", w[3].c_str(), bi);
					const Int v = RA3DrawableExtension::s_destructionBoneQuery(d, 0, boneBuf);
					if (v == 0)
						++broken;
				}
			}
			snprintf(text, sizeof(text), "%s brokenpieces %s %d %s %s", w[1].c_str(), w[3].c_str(), (int)broken, w[4].c_str(), w[5].c_str());
			expectResult(c, compare((Real)broken, w[4], (Real)atof(w[5].c_str())), text);
			return;
		}
		if ((what == "condition" || what == "nocondition" || what == "drawcondition" || what == "nodrawcondition") && w.size() >= 4)
		{
			// (R5.7) a model condition is set (or not) on it now. (Rules-4 triage, crushdeath (b), ours) "A|B": condition passes
			// when any of them is set, nocondition when none is; a name that is no condition fails the line, as before. "drawcondition": those its model states are picked
			// by (RA3DrawableExtension::getDrawConditions)
			const Drawable *d = o->getDrawable();
			const ModelConditionFlags have = !d ? ModelConditionFlags() : what.find("draw") != std::string::npos
				? RA3DrawableExtension::getDrawConditions(d) : d->getModelConditionFlags();
			bool known = true, set = false;
			for (size_t from = 0;;)
			{
				const size_t bar = w[3].find('|', from);
				const std::string name = w[3].substr(from, bar == std::string::npos ? std::string::npos : bar - from);
				const Int bit = ModelConditionFlags::getSingleBitFromName(name.c_str());
				if (bit < 0)
					known = false;
				else if (have.test((ModelConditionFlagType)bit))
					set = true;
				if (bar == std::string::npos)
					break;
				from = bar + 1;
			}
			snprintf(text, sizeof(text), "%s %s %s%s", w[1].c_str(), what.c_str(), w[3].c_str(), known ? "" : " (no such condition)");
			expectResult(c, known && (what.compare(0, 2, "no") != 0 ? set : !set), text);
			return;
		}
		if (what == "inside" || what == "outside")
		{
			// (R5.8) in a transport or building (that one), or in none
			const Object *in = o->getContainedBy();
			const Object *want = what == "inside" && w.size() >= 4 ? unitByName(w[3]) : nullptr;
			snprintf(text, sizeof(text), "%s %s%s%s (in %s)", w[1].c_str(), what.c_str(), want ? " " : "", want ? w[3].c_str() : "",
			         in ? in->getTemplate()->getName().str() : "nothing");
			expectResult(c, what == "inside" ? in && (!want || in == want) : !in, text);
			return;
		}
		if (what == "spotted" || what == "unspotted")
		{
			// (12-24) the local player sees the thing itself (its own state in the fog, not the ground's under it)
			const Player *me = scenarioPlayer();
			const bool spotted = me && o->getShroudedStatus(me->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR;
			snprintf(text, sizeof(text), "%s %s", w[1].c_str(), what.c_str());
			expectResult(c, what == "spotted" ? spotted : !spotted, text);
			return;
		}
		if (what == "seen" || what == "unseen")
		{
			// (R6.9 (4)) the local player (or the enemy: "... enemy") sees where it is now (no shroud, no fog there)
			Player *me = scenarioPlayer();
			const Player *who = w.size() >= 4 && w[3] == "enemy" ? (me ? enemyOf(me) : nullptr) : me;
			const bool seen = who && ThePartitionManager &&
			                  ThePartitionManager->getShroudStatusForPlayer(who->getPlayerIndex(), o->getPosition()) == CELLSHROUD_CLEAR;
			snprintf(text, sizeof(text), "%s %s%s", w[1].c_str(), what.c_str(), who && who != me ? " enemy" : "");
			expectResult(c, what == "seen" ? seen : !seen, text);
			return;
		}
		if (what == "explored" || what == "shrouded")
		{
			// test aid (read-only, not in CRC): whether black shroud has been cleared (CELLSHROUD_FOGGED or CELLSHROUD_CLEAR) at its position
			Player *me = scenarioPlayer();
			const Player *who = w.size() >= 4 && w[3] == "enemy" ? (me ? enemyOf(me) : nullptr) : me;
			const bool shrouded = !who || !ThePartitionManager ||
			                      ThePartitionManager->getShroudStatusForPlayer(who->getPlayerIndex(), o->getPosition()) == CELLSHROUD_SHROUDED;
			snprintf(text, sizeof(text), "%s %s%s", w[1].c_str(), what.c_str(), who && who != me ? " enemy" : "");
			expectResult(c, what == "shrouded" ? shrouded : !shrouded, text);
			return;
		}
		// (a test aid, read only) the local player sees the object (Object::getShroudedStatus, as the scans and the drawing ask)
		if (what == "shown" || what == "notshown")
		{
			const Player *me = scenarioPlayer();
			const bool shown = me && o->getShroudedStatus(me->getPlayerIndex()) == OBJECTSHROUD_CLEAR;
			snprintf(text, sizeof(text), "%s %s", w[1].c_str(), what.c_str());
			expectResult(c, what == "shown" ? shown : !shown, text);
			return;
		}
		if (what == "spied" || what == "notspied")
		{
			// (R6.9 (2)) the local player sees what it sees (a spy's vision: Object::setVisionSpied)
			const Player *me = scenarioPlayer();
			const bool spied = me && (o->getVisionSpiedMask() & (1 << me->getPlayerIndex())) != 0;
			snprintf(text, sizeof(text), "%s %s", w[1].c_str(), what.c_str());
			expectResult(c, what == "spied" ? spied : !spied, text);
			return;
		}
		if (what == "charged" && w.size() >= 6)
		{
			// (R6.8 (2)) how far its power is charged, in percent (100: ready)
			const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore ? TheRA3SpecialPowerStore->findSpecialPowerTemplate(AsciiString(w[3].c_str())) : nullptr;
			const RA3SpecialPowerModule *spm = sp ? RA3ObjectExtension::specialPowerModule(o, sp) : nullptr;
			const Real pct = spm ? spm->getPercentReady() * 100.0f : -1.0f;
			snprintf(text, sizeof(text), "%s charged %s %.1f %s %s%s", w[1].c_str(), w[3].c_str(), pct, w[4].c_str(), w[5].c_str(),
			         spm ? "" : " (no such ability)");
			expectResult(c, spm && compare(pct, w[4], (Real)atof(w[5].c_str())), text);
			return;
		}
		if ((what == "ready" || what == "notready") && w.size() >= 4)
		{
			// (R5.9) its ability can be used now
			const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore ? TheRA3SpecialPowerStore->findSpecialPowerTemplate(AsciiString(w[3].c_str())) : nullptr;
			const RA3SpecialPowerModule *spm = sp ? RA3ObjectExtension::specialPowerModule(o, sp) : nullptr;
			const bool ready = spm && spm->isReady();
			snprintf(text, sizeof(text), "%s %s %s%s", w[1].c_str(), what.c_str(), w[3].c_str(), spm ? "" : " (no such ability)");
			expectResult(c, spm && (what == "ready" ? ready : !ready), text);
			return;
		}
		if (what == "locomotorset" && w.size() >= 4)
		{
			// (R5.9) the locomotor set it moves with now
			const AIUpdateInterface *ai = o->getAI();
			const Int set = ai ? (Int)ai->getCurLocomotorSetType() : -1;
			static const char *const NAMES[] = {"SET_NORMAL", "SET_NORMAL_UPGRADED", "SET_FREEFALL", "SET_WANDER", "SET_PANIC",
			                                    "SET_TAXIING", "SET_SUPERSONIC", "SET_SLUGGISH", "SET_ATTACKING",
			                                    "SET_EXITING_PRODUCTION", "SET_SPECIALABILITY_ACTIVE"};	// (P-D PF-15, RU1-18)
			const char *now = set >= 0 && set < (Int)(sizeof(NAMES) / sizeof(NAMES[0])) ? NAMES[set] : "none";
			snprintf(text, sizeof(text), "%s locomotorset %s (%s)", w[1].c_str(), w[3].c_str(), now);
			expectResult(c, w[3] == now, text);
			return;
		}
		if (what == "selected" || what == "notselected")
		{
			const bool is = o->getDrawable() != nullptr && o->getDrawable()->isSelected();
			snprintf(text, sizeof(text), "%s %s", w[1].c_str(), what.c_str());
			expectResult(c, what == "selected" ? is : !is, text);
			return;
		}
		if ((what == "status" || what == "nostatus") && w.size() >= 4)
		{
			// (R5.9) a status: for its weapons (RA3WeaponStatuses), or the engine's of that name
			const Int bit = ObjectStatusMaskType::getSingleBitFromName(w[3].c_str());
			const bool on = RA3WeaponStatuses::isOn(o, w[3].c_str()) ||
			                (bit >= 0 && o->getStatusBits().test((ObjectStatusTypes)bit));
			snprintf(text, sizeof(text), "%s %s %s", w[1].c_str(), what.c_str(), w[3].c_str());
			expectResult(c, what == "status" ? on : !on, text);
			return;
		}
		if ((what == "mayenter" || what == "maynotenter") && w.size() >= 4)
		{
			// (R6.9 (2)) whether it may be told to get in now (TheActionManager's rules too, as a script tells it)
			const Object *into = unitByName(w[3]);
			const bool can = into && TheActionManager->canEnterObject(o, into, CMD_FROM_SCRIPT, CHECK_CAPACITY);
			snprintf(text, sizeof(text), "%s %s %s", w[1].c_str(), what.c_str(), w[3].c_str());
			expectResult(c, what == "mayenter" ? can : !can, text);
			return;
		}
		if ((what == "touches" || what == "nottouches") && w.size() >= 4)
		{
			// (R11.5 (5)) whether their geometries meet now (all their shapes: PartitionManager::geomCollidesWithGeom)
			const Object *other = unitByName(w[3]);
			const bool touches = other && ThePartitionManager->geomCollidesWithGeom(o->getPosition(), o->getGeometryInfo(),
				o->getOrientation(), other->getPosition(), other->getGeometryInfo(), other->getOrientation());
			snprintf(text, sizeof(text), "%s %s %s", w[1].c_str(), what.c_str(), w[3].c_str());
			expectResult(c, other && (what == "touches" ? touches : !touches), text);
			return;
		}
		if (what == "uimoveclient" && w.size() >= 5)
		{
			// (E161 12-06, PT6-8) as uimove below (the cursor, DO_HINT), asked outside the logic's update (its in-update flag off)
			size_t k = 3;
			Coord3D at;
			if (o && o->getDrawable() && TheInGameUI && TheGameLogic && parseWhere(w, k, at) && k < w.size() && (w[k] == "issued" || w[k] == "refused"))
			{
				at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
				TheInGameUI->deselectAllDrawables();
				TheInGameUI->selectDrawable(o->getDrawable());
				static CommandTranslator s_uiClientHint;
				GameMessage::Type m;
				{
					LatchRestore<Bool> outside(TheGameLogic->friend_inUpdateFlag(), FALSE);
					m = s_uiClientHint.scenarioMoveOrder(&at, CommandTranslator::DO_HINT);
				}
				const bool issued = m != GameMessage::MSG_DO_INVALID_HINT && m != GameMessage::MSG_INVALID;
				snprintf(text, sizeof(text), "%s uimoveclient at %.1f %.1f %s (cursor %d)", w[1].c_str(), at.x, at.y, w[k].c_str(), (int)m);
				expectResult(c, w[k] == "issued" ? issued : !issued, text);
				return;
			}
		}
		if (what == "uiattack" && w.size() >= 5)
		{
			// OpenCNC (E272 12-18, FRIEND_WEAPON_TARGET: read-only test aid, not in CRC) expect <unit> uiattack <target> yes|no|invalid
			const Object *target = unitByName(w[3]);
			const CanAttackResult res = (o && target) ? o->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, target, CMD_FROM_PLAYER)
			                                          : ATTACKRESULT_NOT_POSSIBLE;
			const char *got = (res == ATTACKRESULT_POSSIBLE || res == ATTACKRESULT_POSSIBLE_AFTER_MOVING) ? "yes"
			                : (res == ATTACKRESULT_INVALID_SHOT) ? "invalid" : "no";
			snprintf(text, sizeof(text), "%s uiattack %s %s (%s)", w[1].c_str(), w[3].c_str(), w[4].c_str(), got);
			expectResult(c, target != nullptr && w[4] == got, text);
			return;
		}
		if (what == "uipick" && w.size() >= 5)
		{
			// OpenCNC (E272 12-18, PICK_COLBOX: read-only test aid, not in CRC) expect <unit> uipick <where> <unit2>|none
			size_t k = 3;
			Coord3D at;
			if (parseWhere(w, k, at) && k < w.size())
			{
				at.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(at.x, at.y) : 0.0f;
				const Coord3D rayStart = {at.x, at.y, at.z + 400.0f};
				const Coord3D rayEnd = {at.x, at.y, at.z - 50.0f};
				Drawable *pickedDraw = TheRA3PickQuery ? TheRA3PickQuery(&rayStart, &rayEnd, PICK_TYPE_SELECTABLE) : nullptr;
				const Object *pickedObj = pickedDraw ? pickedDraw->getObject() : nullptr;
				const Object *wantObj = w[k] == "none" ? nullptr : unitByName(w[k]);
				snprintf(text, sizeof(text), "uipick at %.1f %.1f %s (got %s)", at.x, at.y, w[k].c_str(),
				         pickedObj ? pickedObj->getTemplate()->getName().str() : "none");
				expectResult(c, TheRA3PickQuery != nullptr && pickedObj == wantObj && (wantObj != nullptr || w[k] == "none"), text);
				return;
			}
		}
		if (what == "uimove" && w.size() >= 5)
		{
			// (P-F PF-10) the unit selected: the interface's cursor for a move on the ground there (DO_HINT)
			size_t k = 3;
			Coord3D at;
			if (o && o->getDrawable() && TheInGameUI && parseWhere(w, k, at) && k < w.size() && (w[k] == "issued" || w[k] == "refused"))
			{
				at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
				TheInGameUI->deselectAllDrawables();
				TheInGameUI->selectDrawable(o->getDrawable());
				static CommandTranslator s_uiHint;
				const GameMessage::Type m = s_uiHint.scenarioMoveOrder(&at, CommandTranslator::DO_HINT);
				const bool issued = m != GameMessage::MSG_DO_INVALID_HINT && m != GameMessage::MSG_INVALID;
				snprintf(text, sizeof(text), "%s uimove at %.1f %.1f %s (cursor %d)", w[1].c_str(), at.x, at.y, w[k].c_str(), (int)m);
				expectResult(c, w[k] == "issued" ? issued : !issued, text);
				return;
			}
		}
		if (what == "uiclickhint" && w.size() >= 5)
		{
			// (Phase 3, 0xA8CF20 / 0xB107E0 / 0xB10E60 / 0xB110B0 / 0xB11200) select o, evaluate right-click DO_HINT on target
			const Object *target = unitByName(w[3]);
			if (o && o->getDrawable() && target && target->getDrawable() && TheInGameUI)
			{
				TheInGameUI->deselectAllDrawables();
				TheInGameUI->selectDrawable(o->getDrawable());
				static CommandTranslator s_uiCtx;
				const GameMessage::Type m = s_uiCtx.scenarioContextOrder(target->getDrawable(), target->getPosition(), CommandTranslator::DO_HINT);
				const bool issued = m != GameMessage::MSG_DO_INVALID_HINT && m != GameMessage::MSG_INVALID;
				if (w[4] == "issued" || w[4] == "refused")
				{
					snprintf(text, sizeof(text), "%s uiclickhint %s %s (msg %d)", w[1].c_str(), w[3].c_str(), w[4].c_str(), (int)m);
					expectResult(c, w[4] == "issued" ? issued : !issued, text);
					return;
				}
				Mouse::MouseCursor cur = Mouse::INVALID_MOUSE_CURSOR;
				if (!RA3TacticalUIData::resolveTacticalHintCursor(m, target, cur))
				{
					switch (m)
					{
					case GameMessage::MSG_DO_ATTACK_OBJECT_HINT: cur = Mouse::ATTACK_OBJECT; break;
					case GameMessage::MSG_DO_ATTACK_OBJECT_AFTER_MOVING_HINT: cur = Mouse::OUTRANGE; break;
					case GameMessage::MSG_DO_FORCE_ATTACK_OBJECT_HINT: cur = Mouse::FORCE_ATTACK_OBJECT; break;
					case GameMessage::MSG_ENTER_HINT: cur = Mouse::ENTER_FRIENDLY; break;
					case GameMessage::MSG_SABOTAGE_HINT:
					case GameMessage::MSG_HIJACK_HINT: cur = Mouse::ENTER_AGGRESSIVELY; break;
					case GameMessage::MSG_CAPTUREBUILDING_HINT: cur = Mouse::CAPTUREBUILDING; break;
					case GameMessage::MSG_DOCK_HINT: cur = Mouse::DOCK; break;
					case GameMessage::MSG_DO_MOVETO_HINT:
					case GameMessage::MSG_DO_SALVAGE_HINT: cur = Mouse::MOVETO; break;
					case GameMessage::MSG_DO_INVALID_HINT: cur = Mouse::GENERIC_INVALID; break;
					default: cur = Mouse::NORMAL; break;
					}
				}
				const char *gotName = Mouse::getCursorName(cur);
				if (!gotName) gotName = "Invalid";
				snprintf(text, sizeof(text), "%s uiclickhint %s = %s (want %s, msg %d)", w[1].c_str(), w[3].c_str(), gotName, w[4].c_str(), (int)m);
				expectResult(c, _stricmp(gotName, w[4].c_str()) == 0, text);
				return;
			}
		}
		if ((what == "canhit" || what == "cannothit") && w.size() >= 4)
		{
			// (171_10) whether it may take that one for a target by itself (7AE610)
			const Object *victim = unitByName(w[3]);
			const bool can = victim && o->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, victim, CMD_FROM_AI) != ATTACKRESULT_NOT_POSSIBLE;
			snprintf(text, sizeof(text), "%s %s %s", w[1].c_str(), what.c_str(), w[3].c_str());
			expectResult(c, victim && (what == "canhit" ? can : !can), text);
			return;
		}
		if ((what == "canenter" || what == "cannotenter") && w.size() >= 4)
		{
			// (R5.8) whether that would take it now (its contain's rules: who, how many)
			const Object *into = unitByName(w[3]);
			ContainModuleInterface *ci = into ? into->getContainFor(o, TRUE) : nullptr;
			const bool can = ci && ci->isValidContainerFor(o, TRUE);
			snprintf(text, sizeof(text), "%s %s %s", w[1].c_str(), what.c_str(), w[3].c_str());
			expectResult(c, what == "canenter" ? can : !can, text);
			return;
		}
		if (what == "owner" && w.size() >= 4)
		{
			// (R5.8) whose it is now (a garrisoned civilian building is its garrison's)
			Player *me = scenarioPlayer();
			const Player *p = o->getControllingPlayer();
			const char *who = p == me ? "me" : p == ThePlayerList->getNeutralPlayer() ? "neutral" : me && p == enemyOf(me) ? "enemy" : "other";
			snprintf(text, sizeof(text), "%s owner %s (%s)", w[1].c_str(), w[3].c_str(), who);
			expectResult(c, w[3] == who, text);
			return;
		}
		if (what == "passengers" && w.size() >= 5)
		{
			const ContainModuleInterface *ci = o->getContain();
			const Real n = ci ? (Real)ci->getContainCount() : 0;
			snprintf(text, sizeof(text), "%s passengers %.0f %s %s", w[1].c_str(), n, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(n, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		// (1.3.2) an infantry squad (Command & Conquer 3, Kane's Wrath): how many members, whether they stand in formation
		if (what == "members" && w.size() >= 5)
		{
			const RA3HordeContain *horde = RA3HordeContain::of(o);
			const Real n = horde ? (Real)horde->getMemberCount() : 0;
			snprintf(text, sizeof(text), "%s members %.0f %s %s", w[1].c_str(), n, w[3].c_str(), w[4].c_str());
			expectResult(c, horde && compare(n, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		// expect <unit> linked <other>|none: whether a connection line runs from it to that one (none: to no one)
		if (what == "linked" && w.size() >= 4)
		{
			std::vector<RA3TechUpgradeReceiver::TechConnectionLine> lines;
			RA3TechUpgradeReceiver::collectActiveConnectionLines(lines);
			RA3TemporaryOwnerSpecialPower::addConnectionLines(lines);
			const Object *other = w[3] == "none" ? nullptr : unitByName(w[3]);
			Int from = 0;
			Bool to = FALSE;
			for (const RA3TechUpgradeReceiver::TechConnectionLine &l : lines)
				if (l.sourceID == o->getID())
				{
					++from;
					to = to || ( other != nullptr && l.receiverID == other->getID() );
				}
			snprintf(text, sizeof(text), "%s linked %s (%d lines)", w[1].c_str(), w[3].c_str(), (int)from);
			expectResult(c, w[3] == "none" ? from == 0 : to, text);
			return;
		}
		// expect <squad> targets <op> <n>: how many different ones its members attack now
		if (what == "targets" && w.size() >= 5)
		{
			const RA3HordeContain *horde = RA3HordeContain::of(o);
			std::set<ObjectID> at;
			for (Int i = 0; horde && i < horde->getMemberCount(); ++i)
				if (const Object *m = TheGameLogic->findObjectByID(horde->getMember(i)))
					if (m->getAI() && m->getAI()->isAttacking() && m->getAI()->getCurrentVictim())
						at.insert(m->getAI()->getCurrentVictim()->getID());
			snprintf(text, sizeof(text), "%s targets %d %s %s", w[1].c_str(), (int)at.size(), w[3].c_str(), w[4].c_str());
			expectResult(c, horde && compare((Real)at.size(), w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "formed")
		{
			const RA3HordeContain *horde = RA3HordeContain::of(o);
			const Real most = w.size() >= 4 ? (Real)atof(w[3].c_str()) : 15.0f;
			const Real farthest = horde ? horde->getFarthestFromPlace() : 0;
			snprintf(text, sizeof(text), "%s formed (farthest from its place %.1f, at most %.1f)", w[1].c_str(), farthest, most);
			expectResult(c, horde && horde->getMemberCount() > 0 && farthest <= most, text);
			return;
		}
		// OpenCNC (rules 4, E178 12-06; a test aid, read only) expect <unit> attacking none: its AI attacks nothing now (a player's
		// order not overridden by a black hole armor: magnet_order)
		if (what == "attacking" && w.size() >= 4 && w[3] == "none")
		{
			const AIUpdateInterface *ai = o->getAI();
			const Object *victim = ai ? ai->getCurrentVictim() : nullptr;
			snprintf(text, sizeof(text), "%s attacking none (attacks %s)", w[1].c_str(),
					 victim ? victim->getTemplate()->getName().str() : "nothing");
			expectResult(c, ai != nullptr && victim == nullptr, text);
			return;
		}
		// OpenCNC (rules 4, E178 12-06; a test aid, read only) expect <unit> turnedto <unit>|none: the black hole armor whose owner its
		// weapon fires at now (RA3MagneticEffectUpdate::ra3TurnedTo), or none
		if (what == "turnedto" && w.size() >= 4)
		{
			const Object *armor = RA3MagneticEffectUpdate::ra3TurnedTo(o);
			const Object *want = w[3] == "none" ? nullptr : unitByName(w[3]);
			snprintf(text, sizeof(text), "%s turnedto %s (%s)", w[1].c_str(), w[3].c_str(),
					 armor ? armor->getTemplate()->getName().str() : "none");
			expectResult(c, armor == want && (want != nullptr || w[3] == "none"), text);
			return;
		}
		// (a test aid, read only) expect <unit> takesin <area> <unit>|none [<a script's attack priorities>]: whom an attack of that area would take now
		// (814480: state 31, which no armed object of the game's data has a root for)
		if (what == "takesin" && w.size() >= 5)
		{
			const PolygonTrigger *area = nullptr;
			for (PolygonTrigger *t = PolygonTrigger::getFirstPolygonTrigger(); t && !area; t = t->getNext())
				if (t->getTriggerName() == w[3].c_str())
					area = t;
			const AttackPriorityInfo *worth = w.size() >= 6 ? TheScriptEngine->getAttackInfo(AsciiString(w[5].c_str())) : nullptr;
			const Object *taken = area ? RA3TargetScan::findInArea(o, worth, area) : nullptr;
			const Object *want = w[4] == "none" ? nullptr : unitByName(w[4]);
			snprintf(text, sizeof(text), "%s takesin %s %s (%s)", w[1].c_str(), w[3].c_str(), w[4].c_str(),
			         taken ? taken->getTemplate()->getName().str() : "none");
			expectResult(c, area != nullptr && taken == want && (want != nullptr || w[4] == "none") && (w.size() < 6 || worth != nullptr), text);
			return;
		}
		// (1.3.4) expect <unit> attacking <unit>: what its AI attacks now is that one
		if (what == "attacking" && w.size() >= 4)
		{
			const AIUpdateInterface *ai = o->getAI();
			const Object *victim = ai ? ai->getCurrentVictim() : nullptr;
			const Object *want = unitByName(w[3]);
			snprintf(text, sizeof(text), "%s attacking %s (attacks %s)", w[1].c_str(), w[3].c_str(),
			         victim ? victim->getTemplate()->getName().str() : "nothing");
			expectResult(c, want != nullptr && victim == want, text);
			return;
		}
		if (what == "moving" || what == "still")
		{
			const Drawable *d = o->getDrawable();
			const bool moving = d && d->getModelConditionFlags().test(MODELCONDITION_MOVING);
			snprintf(text, sizeof(text), "%s %s", w[1].c_str(), what.c_str());
			expectResult(c, what == "moving" ? moving : !moving, text);
			return;
		}
		if ((what == "weapon" || what == "noweapon") && w.size() >= 4)
		{
			// (R5.7) one of its weapon slots has that weapon now (its engine name: RA3_<WeaponTemplate>); (R5.8) or none
			bool has = false;
			std::string all;
			for (Int k = 0; k < RA3_WEAPONSLOT_COUNT; ++k)
				if (const Weapon *wp = o->getWeaponInWeaponSlot((WeaponSlotType)k))
				{
					has |= wp->getName() == w[3].c_str();
					all += std::string(all.empty() ? "" : " ") + wp->getName().str();
				}
			snprintf(text, sizeof(text), "%s %s %s (has %s)", w[1].c_str(), what.c_str(), w[3].c_str(), all.empty() ? "none" : all.c_str());
			expectResult(c, what == "weapon" ? has : !has, text);
			return;
		}
		if (what == "construct" && w.size() >= 5)
		{
			// (R6.4) expect <yard> construct <building> none|building|ready
			const RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o);
			const ThingTemplate *tt = findThing(w[3].c_str());
			Real progress = 0;
			const RA3ConstructionQueue::State st = cq && tt ? cq->stateOf(tt, &progress) : RA3ConstructionQueue::NONE;
			static const char *const NAMES[] = {"none", "building", "ready"};
			// ((R6.10 (3)) "held": building it, on hold)
			const char *name = st == RA3ConstructionQueue::BUILDING && cq->isOnHold(tt) ? "held" : NAMES[st];
			snprintf(text, sizeof(text), "%s construct %s %s (%s, %.0f%%)%s", w[1].c_str(), w[3].c_str(), w[4].c_str(), name,
			         progress * 100, cq ? "" : " (not a construction yard)");
			expectResult(c, cq && w[4] == name, text);
			return;
		}
		if (what == "making" && w.size() >= 6)
		{
			// (R6.10 (3)) expect <factory> making <unit or upgrade> <cmp> <percent>: how far the first of them in its queue is
			// (-1: none in it), "on hold" in the log when it is
			const ProductionUpdateInterface *pu = o->getProductionUpdateInterface();
			const ThingTemplate *tt = findThing(w[3].c_str());
			const RA3UpgradeTemplate *u = (tt || !TheRA3UpgradeCenter) ? nullptr : TheRA3UpgradeCenter->findUpgrade(w[3].c_str());
			Real v = -1;
			Bool held = FALSE;
			for (const RA3ProductionUpdate *each : RA3ProductionUpdate::queuesOf(o))
			for (const ProductionEntry *e = v < 0 ? each->firstProduction() : nullptr; e; e = each->nextProduction(e))
				if ((tt && e->getProductionType() == PRODUCTION_UNIT && e->getProductionObject()->isEquivalentTo(tt)) ||
				    (u && e->getProductionType() == PRODUCTION_UPGRADE && RA3ProductionUpdate::getEntryRA3Upgrade(e) == u))
				{
					v = e->getPercentComplete();
					held = RA3ProductionUpdate::isEntryOnHold(e);
					break;
				}
			snprintf(text, sizeof(text), "%s making %s %.1f %s %s%s%s", w[1].c_str(), w[3].c_str(), v, w[4].c_str(), w[5].c_str(),
			         held ? " (on hold)" : "", pu ? "" : " (not a factory)");
			expectResult(c, pu && compare(v, w[4], (Real)atof(w[5].c_str())), text);
			return;
		}
		if (what == "held" && w.size() >= 6)
		{
			// (rules 4, E90 11-29, R42C-9b) expect <factory> held <unit> <cmp> <n>: how many of them in its queue are on hold
			const ProductionUpdateInterface *pu = o->getProductionUpdateInterface();
			const ThingTemplate *tt = findThing(w[3].c_str());
			Int n = 0;
			Int all = 0;
			for (const ProductionEntry *e = pu && tt ? pu->firstProduction() : nullptr; e; e = pu->nextProduction(e))
				if (e->getProductionType() == PRODUCTION_UNIT && e->getProductionObject()->isEquivalentTo(tt))
				{
					++all;
					n += RA3ProductionUpdate::isEntryOnHold(e) ? 1 : 0;
				}
			snprintf(text, sizeof(text), "%s held %s %d %s %s (of %d)", w[1].c_str(), w[3].c_str(), (int)n, w[4].c_str(), w[5].c_str(),
			         (int)all);
			expectResult(c, pu && tt && compare((Real)n, w[4], (Real)atof(w[5].c_str())), text);
			return;
		}
		if (what == "constructed" && w.size() >= 5)
		{
			// (R6.4) how far a building is (100: finished)
			const Real v = o->getConstructionPercent() == CONSTRUCTION_COMPLETE ? 100.0f : o->getConstructionPercent();
			snprintf(text, sizeof(text), "%s constructed %.1f %s %s", w[1].c_str(), v, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "stance" && w.size() >= 4)
		{
			// (R6.3) its stance now (a unit's, or a factory's: what it gives what it makes)
			const RA3StancesBehavior *sb = RA3StancesBehavior::of(o);
			const Int now = sb ? sb->currentStance() : o->getAI() ? RA3AIUpdateInterface::fromAI(o->getAI())->getRA3Stance() : -1;
			snprintf(text, sizeof(text), "%s stance %s (now %d)", w[1].c_str(), w[3].c_str(), (int)now);
			expectResult(c, now >= 0 && now == RA3AIUpdateInterface::ra3StanceByName(w[3].c_str()), text);
			return;
		}
		if (what == "queue" && w.size() >= 5)
		{
			// (R6.3) what a factory has in its queue (being made and waiting)
			const ProductionUpdateInterface *pu = o->getProductionUpdateInterface();
			Real v = pu ? 0.0f : -1.0f;
			for (const RA3ProductionUpdate *each : RA3ProductionUpdate::queuesOf(o))
				v += (Real)each->getProductionCount();
			snprintf(text, sizeof(text), "%s queue %.0f %s %s%s", w[1].c_str(), v, w[3].c_str(), w[4].c_str(), pu ? "" : " (not a factory)");
			expectResult(c, pu && compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "mining" || what == "notmining")
		{
			// (R6.1) a miner at work: on its way to a mine or a refinery, or at one
			const SupplyTruckAIInterface *truck = o->getAI() ? o->getAI()->getSupplyTruckAIInterface() : nullptr;
			snprintf(text, sizeof(text), "%s %s%s", w[1].c_str(), what.c_str(), truck ? "" : " (not a miner)");
			expectResult(c, truck && (what == "mining") == (truck->isCurrentlyFerryingSupplies() != FALSE), text);
			return;
		}
		if ((what == "ore" || what == "cargo") && w.size() >= 5)
		{
			// (R6.1) an ore mine's trips left; what a miner's load is worth now
			Real v = -1;
			if (what == "ore")
			{
				if (const RA3OreNodeBehavior *oreNode = RA3OreNodeBehavior::of(o))
					v = (Real)oreNode->getBoxesStored();
				else if (const SupplyWarehouseDockUpdate *dock = oreMine(o))
					v = (Real)dock->getBoxesStored();
			}
			else if (const SupplyTruckAIInterface *truck = o->getAI() ? o->getAI()->getSupplyTruckAIInterface() : nullptr)
				v = (Real)truck->getCargoValue();
			snprintf(text, sizeof(text), "%s %s %.0f %s %s%s", w[1].c_str(), what.c_str(), v, w[3].c_str(), w[4].c_str(),
			         v < 0 ? (what == "ore" ? " (not an ore mine)" : " (not a miner)") : "");
			expectResult(c, v >= 0 && compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "experience" && w.size() >= 5 && (RA3ObjectExtension::experienceTracker(o) || o->getExperienceTracker()))
		{
			// (R5.7) its experience points
			const Real v = RA3ObjectExtension::experienceTracker(o)
				? (Real)RA3ObjectExtension::experienceTracker(o)->getCurrentExperience()
				: (Real)o->getExperienceTracker()->getCurrentExperience();
			snprintf(text, sizeof(text), "%s experience %.0f %s %s", w[1].c_str(), v, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if ((what == "crusher" || what == "crushable") && w.size() >= 5)
		{
			// (R5.10) its crusher / crushable level now (with ExtraCrushLevels for its model conditions)
			const Real v = (Real)(what == "crusher" ? o->getCrusherLevel() : o->getCrushableLevel());
			snprintf(text, sizeof(text), "%s %s %.0f %s %s", w[1].c_str(), what.c_str(), v, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "level" && w.size() >= 5 && (RA3ObjectExtension::experienceTracker(o) || o->getExperienceTracker()))
		{
			// (R5.7) its veterancy level: 0 regular .. 3 heroic
			const Real v = (Real)o->getVeterancyLevel();
			snprintf(text, sizeof(text), "%s level %.0f %s %s", w[1].c_str(), v, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "hituntil" && w.size() >= 5)
		{
			// OpenCNC (rules 4, E187 12-07, the damage package: NBM-6) its HitReactionBehavior's until (the frame its reaction ends; 0: none
			// going on, or ended and woken: RA3WeaponStatuses::ra3HitUntil)
			const Real v = (Real)RA3HitReactionBehavior::ra3HitUntil(o);
			snprintf(text, sizeof(text), "%s hituntil %.0f %s %s", w[1].c_str(), v, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "facing" && w.size() >= 5)
		{
			// (R10.11) facing = <degrees>: its facing within 2 degrees of that (the way round counted: -180 = 180)
			const Real now = o->getOrientation() * 180 / PI;
			Real d = (Real)fmod(now - (Real)atof(w[4].c_str()) + 540.0, 360.0) - 180;
			snprintf(text, sizeof(text), "%s facing %.1f %s %s", w[1].c_str(), now, w[3].c_str(), w[4].c_str());
			expectResult(c, w[3] == "=" ? fabs(d) <= 2 : compare(now, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		// OpenCNC (rules 4, E267 12-16, the fifth cycle's no. 3 "the slot turrets"; a test aid, read only) turrettarget /
		// turret2target / turret3target <cmp> <0|1>: its first / second / third turret holds an object target now (1) or none (0)
		if ((what == "turrettarget" ||
		     (what.size() == 13 && what.compare(0, 6, "turret") == 0 && what.compare(7, 6, "target") == 0 &&
		      what[6] >= '2' && what[6] <= '9')) && w.size() >= 5)
		{
			const WhichTurretType t = what == "turrettarget" ? TURRET_MAIN : (WhichTurretType)(TURRET_ALT + (what[6] - '2'));
			const Real now = (o->getAI() != nullptr && RA3AIUpdateInterface::fromAI(o->getAI())->ra3TurretHoldsTarget(t)) ? 1.0f : 0.0f;
			snprintf(text, sizeof(text), "%s %s %.0f %s %s", w[1].c_str(), what.c_str(), now, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(now, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		// OpenCNC (rules 4, E254 12-14, SLOT_TURRET_AIM; a test aid, read only) turret2..turret9 = <degrees>: its Nth turret's angle to
		// its body (the slot turrets: AltTurret / RA3Turret3..RA3Turret9), as turret's; no such turret: the expectation fails
		if (what.size() == 7 && what.compare(0, 6, "turret") == 0 && what[6] >= '2' && what[6] <= '9' && w.size() >= 5)
		{
			Real tr = 0, tp = 0;
			const WhichTurretType t = (WhichTurretType)(TURRET_ALT + (what[6] - '2'));
			const Bool has = o->getAI() != nullptr && o->getAI()->getTurretRotAndPitch(t, &tr, &tp);
			const Real now = tr * 180 / PI;
			Real d = (Real)fmod(now - (Real)atof(w[4].c_str()) + 540.0, 360.0) - 180;
			snprintf(text, sizeof(text), "%s %s %.1f %s %s%s", w[1].c_str(), what.c_str(), now, w[3].c_str(), w[4].c_str(), has ? "" : " (none)");
			expectResult(c, has && (w[3] == "=" ? fabs(d) <= 2 : compare(now, w[3], (Real)atof(w[4].c_str()))), text);
			return;
		}
		if (what == "turret" && w.size() >= 5)
		{
			// (r26 D S-6) turret = <degrees>: its main turret's angle to its body (as the reports show it) within 2 degrees
			// of that (the way round counted), or a comparison
			Real tr = 0, tp = 0;
			if (o->getAI())
				o->getAI()->getTurretRotAndPitch(TURRET_MAIN, &tr, &tp);
			const Real now = tr * 180 / PI;
			Real d = (Real)fmod(now - (Real)atof(w[4].c_str()) + 540.0, 360.0) - 180;
			snprintf(text, sizeof(text), "%s turret %.1f %s %s", w[1].c_str(), now, w[3].c_str(), w[4].c_str());
			expectResult(c, w[3] == "=" ? fabs(d) <= 2 : compare(now, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		// OpenCNC (rules 4, E178 12-06, the shields and black hole armors package; test aids, read only) expect <unit> shieldradius|
		// shieldabsorbed|shieldcatches|shieldgap|magnetpulls|magnetreached|magnetnegated|protectors <cmp> <value>: its Athena shield's
		// radius now, what it has taken, the shots it caught, the largest |distance of a catch from its middle - its radius|; its black
		// hole armor's pulls, the shots pulled onto it, the damage it negated; how many protect the unit (-1: no such module)
		if ((what == "shieldradius" || what == "shieldabsorbed" || what == "shieldcatches" || what == "shieldgap" || what == "magnetpulls" ||
			 what == "magnetreached" || what == "magnetnegated" || what == "protectors") && w.size() >= 5)
		{
			static const NameKeyType magnetKey = NAMEKEY("RA3MagneticEffectUpdate");
			const RA3ShieldSphereUpdate *s = RA3ShieldSphereUpdate::of(o);
			const RA3MagneticEffectUpdate *m = static_cast<const RA3MagneticEffectUpdate *>(o->findUpdateModule(magnetKey));
			Real v = -1.0f;
			if (what == "shieldradius" && s)
				v = s->getRadius();
			else if (what == "shieldabsorbed" && s)
				v = s->getAbsorbed();
			else if (what == "shieldcatches" && s)
				v = (Real)s->ra3Catches();
			else if (what == "shieldgap" && s)
				v = s->ra3CatchGap();
			else if (what == "magnetpulls" && m)
				v = (Real)m->ra3Pulls();
			else if (what == "magnetreached" && m)
				v = (Real)m->ra3Reached();
			else if (what == "magnetnegated" && m)
				v = (Real)m->ra3Negated();
			else if (what == "protectors")
			{
				const std::vector<ObjectID> *p = RA3WeaponStatuses::protectors(o);
				v = p ? (Real)p->size() : 0.0f;
			}
			snprintf(text, sizeof(text), "%s %s %.2f %s %s%s", w[1].c_str(), what.c_str(), v, w[3].c_str(), w[4].c_str(),
					 v < 0 ? " (no such module)" : "");
			expectResult(c, v >= 0 && compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "shield" && w.size() >= 5)
		{
			const RA3ShieldBody *sb = RA3ShieldBody::of(o);
			const Real v = sb ? sb->getShield() : -1.0f;
			snprintf(text, sizeof(text), "%s shield %.1f %s %s", w[1].c_str(), v, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if ((what == "tiberium" || what == "crystals" || what == "stored" || what == "cargo") && w.size() >= 5)
		{
			Real v = -1.0f;
			if (what == "tiberium" || what == "crystals")
			{
				if (const RA3TiberiumFieldBehavior *f = RA3TiberiumFieldBehavior::of(o))
					v = what == "tiberium" ? (Real)f->getCrystalMoney() : (Real)f->getCrystalCount();
			}
			else if (what == "stored")
			{
				if (const RA3DistributedMoney *s = RA3DistributedMoney::of(o))
					v = (Real)s->getStored();
			}
			else if (const AIUpdateInterface *ai = o->getAI())
			{
				if (const SupplyTruckAIInterface *truck = ai->getSupplyTruckAIInterface())
					v = (Real)truck->getCargoValue();
			}
			snprintf(text, sizeof(text), "%s %s %.0f %s %s", w[1].c_str(), what.c_str(), v, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		// (bridges, commit 0) z <cmp> <value>: its height (the logic's position); id <cmp> <n>: its ObjectID (the
		// construction yard's 625 in test9); layer ground|bridge|<n>: its pathfinding layer (bridge: any bridge's)
		// OpenCNC (rules 4, E146 12-04, PPW-3; reads only) idfrom <other> <cmp> <n>: its ObjectID less the other's (the objects made
		// between: the Chrono Swap's two markers)
		if (what == "idfrom" && w.size() >= 6)
		{
			const Object *other = unitByName(w[3]);
			const Real v = other ? (Real)((Int)(UnsignedInt)o->getID() - (Int)(UnsignedInt)other->getID()) : -999999.0f;
			snprintf(text, sizeof(text), "%s idfrom %s %.0f %s %s%s", w[1].c_str(), w[3].c_str(), v, w[4].c_str(), w[5].c_str(),
					 other ? "" : " (no such unit)");
			expectResult(c, other != nullptr && compare(v, w[4], (Real)atof(w[5].c_str())), text);
			return;
		}
		// OpenCNC (E150 12-05, the OCL package 2; reads only) flungto at|near <place> <cmp> <d>: how far (2D) the place its RA3FlungUpdate
		// flies to is from there (the Proton Collider's beams: OC-7); producer <unit>|none: its producer is that unit (none: it has none: OC-10)
		if (what == "flungto" && w.size() >= 6 && (w[3] == "at" || w[3] == "near"))
		{
			size_t k = 3;
			Coord3D at;
			Coord3D toPos;
			const Bool hasFlung = (RA3ProjectileUpdate::of(o) != nullptr && RA3ProjectileUpdate::of(o)->ra3FlungTo(toPos)) ||
			                      (RA3PhysicsBehavior::of(o) != nullptr && RA3PhysicsBehavior::of(o)->ra3FlungTo(toPos));
			if (!hasFlung || !parseWhere(w, k, at) || w.size() < k + 2)
			{
				snprintf(text, sizeof(text), "%s flungto (%s)", w[1].c_str(), !hasFlung ? "not flung" : "no such place");
				expectResult(c, false, text);
				return;
			}
			const Real dx = toPos.x - at.x, dy = toPos.y - at.y;
			const Real d = sqrtf(dx * dx + dy * dy);
			snprintf(text, sizeof(text), "%s flungto %.2f %.2f: to %.0f %.0f %.2f %s %s", w[1].c_str(), toPos.x, toPos.y, at.x, at.y, d,
					 w[k].c_str(), w[k + 1].c_str());
			expectResult(c, compare(d, w[k], (Real)atof(w[k + 1].c_str())), text);
			return;
		}
		if (what == "producer" && w.size() >= 4)
		{
			const Object *p = w[3] == "none" ? nullptr : unitByName(w[3]);
			const Bool ok = w[3] == "none" ? o->getProducerID() == INVALID_ID : (p != nullptr && o->getProducerID() == p->getID());
			snprintf(text, sizeof(text), "%s producer %u (%s)", w[1].c_str(), (unsigned)o->getProducerID(), w[3].c_str());
			expectResult(c, ok, text);
			return;
		}
		if ((what == "z" || what == "id") && w.size() >= 5)
		{
			const Real v = what == "z" ? o->getPosition()->z : (Real)(UnsignedInt)o->getID();
			snprintf(text, sizeof(text), "%s %s %.1f %s %s", w[1].c_str(), what.c_str(), v, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "layer" && w.size() >= 4)
		{
			const Int layer = (Int)o->getLayer();
			const bool ok = w[3] == "ground" ? layer == LAYER_GROUND :
							w[3] == "bridge" ? layer > LAYER_GROUND && layer < LAYER_WALL : layer == atoi(w[3].c_str());
			snprintf(text, sizeof(text), "%s layer %d (%s)", w[1].c_str(), (int)layer, w[3].c_str());
			expectResult(c, ok, text);
			return;
		}
		// OpenCNC (E47 11-24, the give-back / ability package; reads only) fsm: its SageMachine's path; dropped: the commands
		// RA3AIUpdateInterface::ra3DupDrops dropped for it; remembered: the filter's memory (RA3AIUpdateInterface::ra3DupRememberedType)
		if (what == "fsm" && w.size() >= 4)
		{
			char path[128] = "";
			const bool has = SageFsm::describeObject(o, path, sizeof(path)) != FALSE;
			const size_t n = w[3].size();
			const bool ok = has && strncmp(path, w[3].c_str(), n) == 0 && (path[n] == 0 || path[n] == '>');
			snprintf(text, sizeof(text), "%s fsm %s (%s)", w[1].c_str(), has ? path : "none", w[3].c_str());
			expectResult(c, ok, text);
			return;
		}
		if (what == "dropped" && w.size() >= 5)
		{
			const AIUpdateInterface *ai = o->getAI();
			const Real v = ai ? (Real)RA3AIUpdateInterface::fromAI(ai)->ra3DupDroppedCount() : -1.0f;
			snprintf(text, sizeof(text), "%s dropped %.0f %s %s", w[1].c_str(), v, w[3].c_str(), w[4].c_str());
			expectResult(c, ai && compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "remembered" && w.size() >= 4)
		{
			const AIUpdateInterface *ai = o->getAI();
			const Int t = ai ? RA3AIUpdateInterface::fromAI(ai)->ra3DupRememberedType() : -1;
			const std::string &k = w[3];
			const bool ok = ai && (k == "none" ? t == -1 : k == "some" ? t != -1 : k == "ability" ? t == RA3AIUpdateInterface::ra3DupAbilityType() :
				k == "idle" ? t == (Int)AICMD_IDLE : k == "move" ? t == (Int)AICMD_MOVE_TO_POSITION : t == atoi(k.c_str()));
			snprintf(text, sizeof(text), "%s remembered %d (%s)", w[1].c_str(), (int)t, k.c_str());
			expectResult(c, ok, text);
			return;
		}
		// (bridges, commit 4) healthpct: its health as a percentage of its full health (a bridge's centre pieces, B8)
		if (what == "healthpct" && w.size() >= 5 && o->getBodyModule() && o->getBodyModule()->getMaxHealth() > 0)
		{
			const Real p = 100.0f * o->getBodyModule()->getHealth() / o->getBodyModule()->getMaxHealth();
			snprintf(text, sizeof(text), "%s healthpct %.2f %s %s", w[1].c_str(), p, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(p, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "health" && w.size() >= 5 && o->getBodyModule())
		{
			const Real h = o->getBodyModule()->getHealth();
			snprintf(text, sizeof(text), "%s health %.1f %s %s", w[1].c_str(), h, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(h, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "airborne" || what == "grounded")
		{
			// a target in the air (for the anti-air weapons: above its locomotor's AirborneTargetingHeight), R5.6
			const bool airborne = o->isAirborneTarget() != FALSE;
			snprintf(text, sizeof(text), "%s %s", w[1].c_str(), what.c_str());
			expectResult(c, what == "airborne" ? airborne : !airborne, text);
			return;
		}
		if (what == "water" || what == "land")
		{
			// on (or under) the sea, or on land (R5.6)
			const bool water = TheTerrainLogic->isUnderwater(o->getPosition()->x, o->getPosition()->y) != FALSE;
			snprintf(text, sizeof(text), "%s %s", w[1].c_str(), what.c_str());
			expectResult(c, what == "water" ? water : !water, text);
			return;
		}
		if (what == "height" && w.size() >= 5)
		{
			// above the ground, or above the sea where there is water (R5.6: the ships at 0, the submarines under it)
			const Real h = o->getHeightAboveTerrain();
			snprintf(text, sizeof(text), "%s height %.1f %s %s", w[1].c_str(), h, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(h, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		// OpenCNC (E169 12-06, tbl47 / PT6-6; test only, reads) its turntable as drawn at this logic frame (getRA3TurnTable): the angle
		// in (-180, 180], or (tableskew) how far it is off the nearest half turn; -999 without one
		if ((what == "table" || what == "tableskew") && w.size() >= 5)
		{
			Real deg = -999.0f, skew = -999.0f;
			if (const RA3QueueDockBehavior *qDock = RA3QueueDockBehavior::of(o))
			{
				AsciiString bone;
				Real angle = 0.0f;
				if (qDock->getTurnTable(bone, (Real)TheGameLogic->getFrame(), angle))
				{
					deg = angle * 180.0f / PI;
					while (deg > 180.0f)
						deg -= 360.0f;
					while (deg <= -180.0f)
						deg += 360.0f;
					skew = (Real)fabs(deg - 180.0f * floorf(deg / 180.0f + 0.5f));
				}
			}
			const Real v = what == "table" ? deg : skew;
			snprintf(text, sizeof(text), "%s %s %.1f (table %.1f) %s %s", w[1].c_str(), what.c_str(), v, deg, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "topspeed" && w.size() >= 5)
		{
			// (R6.10 (4)) the top speed of its measurement so far (measure <unit>), units per second
			auto it = g_measures.find(w[1]);
			const Real v = it != g_measures.end() ? it->second.topStep * (Real)LOGICFRAMES_PER_SECOND : 0.0f;
			snprintf(text, sizeof(text), "%s topspeed %.2f %s %s", w[1].c_str(), v, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if ((what == "maxhealth" || what == "vision" || what == "shroud" || what == "range" || what == "radius" || what == "sphere") && w.size() >= 5)
		{
			// (R6.10 (4)) its full health, vision range, shroud clearing range, a weapon's range (range [<weapon>]: that
			// one of its weapon set, else its current one; with what its attribute modifiers bring, less the engine's
			// quarter cell)
			Real v = -1;
			size_t k = 3;
			if (what == "maxhealth")
				v = o->getBodyModule() ? o->getBodyModule()->getMaxHealth() : -1;
			else if (what == "vision")
				v = o->getVisionRange();
			else if (what == "shroud")
				v = o->getShroudClearingRange();
			else if (what == "radius")
				v = o->getGeometryInfo().getBoundingCircleRadius();	// (R11.5 (5)) its bounding circle
			else if (what == "sphere")
				v = o->getGeometryInfo().getBoundingSphereRadius();	// (P-B PF-08, GEOM_SPHERE) its bounding sphere
			else
			{
				const Weapon *weapon = o->getCurrentWeapon();
				if (w.size() >= 6)
				{
					k = 4;
					weapon = nullptr;
					for (Int i = 0; i < RA3_WEAPONSLOT_COUNT && !weapon; ++i)
						if (const Weapon *x = o->getWeaponInWeaponSlot((WeaponSlotType)i))
							if (x->getName().compareNoCase(w[3].c_str()) == 0)
								weapon = x;
				}
				if (weapon)
					v = weapon->getAttackRange(o);
			}
			snprintf(text, sizeof(text), "%s %s %.2f %s %s%s", w[1].c_str(), what.c_str(), v, w[k].c_str(), w[k + 1].c_str(),
			         v < 0 ? " (no such weapon)" : "");
			expectResult(c, v >= 0 && compare(v, w[k], (Real)atof(w[k + 1].c_str())), text);
			return;
		}
		if (what == "modifier" && w.size() >= 6)
		{
			// (R6.10 (4)) expect <unit> modifier <ATTRIBUTE> <cmp> <value>: the product of its active attribute modifiers'
			// values for that attribute (Red Alert 3's AttributeType name, as the pool numbers them, 1.3.14; 1: none)
			const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(o);
			int type = -1;
			for (const Sage::EnumName *e = Sage::Enums::RedAlert3::AttributeTypeNames; e->name && type < 0; ++e)
				if (w[3] == e->name)
					type = e->value;
			const Real v = pool && type >= 0 ? pool->multiplier(type) : 1.0f;
			snprintf(text, sizeof(text), "%s modifier %s %.3f %s %s%s", w[1].c_str(), w[3].c_str(), v, w[4].c_str(), w[5].c_str(),
			         type < 0 ? " (no such attribute)" : "");
			expectResult(c, type >= 0 && compare(v, w[4], (Real)atof(w[5].c_str())), text);
			return;
		}
		// OpenCNC (E181 12-06, the aircraft move package: a test aid) the move of this frame: where it is (the end of frame t) against
		// the last point of its measurement (the end of frame t - 1; measure <unit> first): framestep its length in the plane,
		// frameturn how far its facing turned (degrees, either way), frameslip the angle between that move and its facing now
		// (degrees; 0 when it did not move), frameradius the radius of the circle through its two last points and where it is (0 on
		// a line). No measurement yet: the expectation fails
		if ((what == "framestep" || what == "frameturn" || what == "frameslip" || what == "frameradius") && w.size() >= 5)
		{
			auto it = g_measures.find(w[1]);
			Real v = -1.0f;
			if (it != g_measures.end() && it->second.haveLast)
			{
				const Measure &m = it->second;
				const Coord3D p = *o->getPosition();
				const Real dx = p.x - m.last.x, dy = p.y - m.last.y;
				const Real d = sqrtf(dx * dx + dy * dy);
				if (what == "framestep")
					v = d;
				else if (what == "frameturn")
				{
					Real turn = o->getOrientation() - m.lastAngle;
					while (turn > PI)
						turn -= 2 * PI;
					while (turn < -PI)
						turn += 2 * PI;
					v = fabsf(turn) * 180 / PI;
				}
				else if (what == "frameslip")
				{
					v = 0.0f;
					if (d > 0.001f)
					{
						Real slip = atan2f(dy, dx) - o->getOrientation();
						while (slip > PI)
							slip -= 2 * PI;
						while (slip < -PI)
							slip += 2 * PI;
						v = fabsf(slip) * 180 / PI;
					}
				}
				else
				{
					v = 0.0f;
					if (m.trail.size() >= 2)
					{
						const Coord3D &a = m.trail[m.trail.size() - 2], &b = m.trail.back();
						const Real ab = sqrtf((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
						const Real bc = d;
						const Real ca = sqrtf((p.x - a.x) * (p.x - a.x) + (p.y - a.y) * (p.y - a.y));
						const Real cross = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
						if (fabsf(cross) > 1.0e-6f)
							v = ab * bc * ca / (2.0f * fabsf(cross));
					}
				}
			}
			snprintf(text, sizeof(text), "%s %s %.3f %s %s", w[1].c_str(), what.c_str(), v, w[3].c_str(), w[4].c_str());
			expectResult(c, v >= 0.0f && compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "speed" && w.size() >= 5)
		{
			// the mean speed while it moved, units per second, of its measurement so far (measure <unit>)
			auto it = g_measures.find(w[1]);
			const Real fps = (Real)LOGICFRAMES_PER_SECOND;
			const Real v = it != g_measures.end() && it->second.movingFrames ? it->second.moved / (it->second.movingFrames / fps) : 0.0f;
			snprintf(text, sizeof(text), "%s speed %.2f %s %s", w[1].c_str(), v, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if ((what == "moved" || what == "displacement") && w.size() >= 5)
		{
			// (R5.7) how far it went (all the way), or how far it is from where it was (straight), in its measurement so far
			auto it = g_measures.find(w[1]);
			Real v = 0;
			if (it != g_measures.end() && it->second.haveLast)
			{
				const Measure &m = it->second;
				v = what == "moved" ? m.moved
				    : sqrtf((o->getPosition()->x - m.first.x) * (o->getPosition()->x - m.first.x) +
				            (o->getPosition()->y - m.first.y) * (o->getPosition()->y - m.first.y));
			}
			snprintf(text, sizeof(text), "%s %s %.1f %s %s", w[1].c_str(), what.c_str(), v, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "rootpoint" && w.size() >= 5)
		{
			// (171_9) how far from the corner of the map, 0 0, the point of its root machine lies (SageStateKernel::point): 0 for one that has only an object
			const Coord3D *p = o->getAI() != nullptr ? SageStateKernel::point(*o->getAI()->getRootStateMachine()) : nullptr;
			const Real v = p != nullptr ? sqrtf(p->x * p->x + p->y * p->y) : -1.0f;
			snprintf(text, sizeof(text), "%s rootpoint %.1f %s %s", w[1].c_str(), v, w[3].c_str(), w[4].c_str());
			expectResult(c, p != nullptr && compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "ammo" && w.size() >= 5)
		{
			// (S-11) the rounds left in its weapons' clips (every slot whose weapon has a clip)
			Real n = 0.0f;
			for (Int k = 0; k < RA3_WEAPONSLOT_COUNT; ++k)
				if (const Weapon *wp = o->getWeaponInWeaponSlot((WeaponSlotType)k))
					if (wp->getClipSize() > 0)
						n += (Real)wp->getRemainingAmmo();
			snprintf(text, sizeof(text), "%s ammo %.0f %s %s", w[1].c_str(), n, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(n, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "scandue" && w.size() >= 5)
		{
			// OpenCNC (rules 4, E103 11-30, AP1-7; a test's look) the frames from now to its target chooser's next idle scan
			// (AIUpdateInterface::getNextMoodCheckTime; below 0: overdue, its next look scans): expect <unit> scandue <cmp> <n>
			const AIUpdateInterface *ai = o->getAI();
			const Real v = ai ? (Real)((Int)ai->getNextMoodCheckTime() - (Int)TheGameLogic->getFrame()) : 0.0f;
			snprintf(text, sizeof(text), "%s scandue %.0f %s %s", w[1].c_str(), v, w[3].c_str(), w[4].c_str());
			expectResult(c, ai && compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "shots" && w.size() >= 5)
		{
			// the shots it fired, of its measurement so far (measure <unit>)
			auto it = g_measures.find(w[1]);
			const Real n = it != g_measures.end() ? (Real)it->second.shots.size() : 0.0f;
			snprintf(text, sizeof(text), "%s shots %.0f %s %s", w[1].c_str(), n, w[3].c_str(), w[4].c_str());
			expectResult(c, compare(n, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		// OpenCNC (E192 12-07, FIRE_ROUND: a test aid) shotlag: of its measurement's shots so far (measure <unit>), the largest distance
		// from where it was at a shot to where it was at that frame's end (0 when it fires after its move, as the original's weapon set:
		// r48_result_A 1); shotframe: its last shot's frame (the scenario's). No shot yet: -1, the expectation fails
		if ((what == "shotlag" || what == "shotframe") && w.size() >= 5)
		{
			auto it = g_measures.find(w[1]);
			Real v = -1.0f;
			if (it != g_measures.end() && !it->second.shots.empty())
				v = what == "shotlag" ? it->second.maxShotLag
					: (Real)logicToScenario(it->second.lastShotAt >= g_scn.start ? it->second.lastShotAt - g_scn.start : 0);
			snprintf(text, sizeof(text), "%s %s %.4f %s %s", w[1].c_str(), what.c_str(), v, w[3].c_str(), w[4].c_str());
			expectResult(c, v >= 0.0f && compare(v, w[3], (Real)atof(w[4].c_str())), text);
			return;
		}
		if (what == "distance" && w.size() >= 6 && (w[3] == "at" || w[3] == "near"))
		{
			// (R6.3) from a place: expect <unit> distance at <x> <y> | near <unit|start> <dx> <dy> <cmp> <value>
			size_t k = 3;
			Coord3D at;
			if (!parseWhere(w, k, at) || w.size() < k + 2)
			{
				snprintf(text, sizeof(text), "%s distance (no such place)", w[1].c_str());
				expectResult(c, false, text);
				return;
			}
			const Real dx = o->getPosition()->x - at.x, dy = o->getPosition()->y - at.y;
			const Real d = sqrtf(dx * dx + dy * dy);
			snprintf(text, sizeof(text), "%s distance to %.0f %.0f %.1f %s %s", w[1].c_str(), at.x, at.y, d, w[k].c_str(), w[k + 1].c_str());
			expectResult(c, compare(d, w[k], (Real)atof(w[k + 1].c_str())), text);
			return;
		}
		if (what == "distance" && w.size() >= 6)
		{
			Object *o2 = unitByName(w[3]);
			if (!o2)
			{
				snprintf(text, sizeof(text), "%s distance %s (the unit is gone)", w[1].c_str(), w[3].c_str());
				expectResult(c, false, text);
				return;
			}
			const Real dx = o->getPosition()->x - o2->getPosition()->x, dy = o->getPosition()->y - o2->getPosition()->y;
			const Real d = sqrtf(dx * dx + dy * dy);
			snprintf(text, sizeof(text), "%s distance %s %.1f %s %s", w[1].c_str(), w[3].c_str(), d, w[4].c_str(), w[5].c_str());
			expectResult(c, compare(d, w[4], (Real)atof(w[5].c_str())), text);
			return;
		}
		scn("line %d: expect: unknown check", c.line);
		return;
	}
	// <unit> <order> ...
	if (w.size() >= 2)
	{
		std::vector<Object *> who;
		if (w[0] == "all" || w[0] == "everyone")
		{
			for (std::map<std::string, ObjectID>::const_iterator it = g_scn.units.begin(); it != g_scn.units.end(); ++it)
				if (w[0] == "everyone" || g_scn.mine[it->first])
					if (Object *o = TheGameLogic->findObjectByID(it->second))
						who.push_back(o);
		}
		else if (g_scn.groups.count(w[0]))
		{
			for (ObjectID id : g_scn.groups[w[0]])
				if (Object *o = TheGameLogic->findObjectByID(id))
					if (!o->isEffectivelyDead())
						who.push_back(o);
		}
		else if (Object *o = unitByName(w[0]))
			who.push_back(o);
		if (who.empty())
		{
			scn("t=%u line %d: %s: no such unit", t, c.line, w[0].c_str());
			return;
		}
		if (g_scn.messages && postOrders(c, t, who))
			return;
		size_t i = 2;
		Coord3D pos;
		for (Object *o : who)
		{
			AIUpdateInterface *ai = o->getAI();
			if (w[1] == "fire" && w.size() >= 4)
			{
				// fires a weapon once at once (no range, no aiming): weapons the unit has not got yet (abilities, upgrades)
				const WeaponTemplate *wt = TheWeaponStore ? TheWeaponStore->findWeaponTemplate(AsciiString(w[2].c_str())) : nullptr;
				Object *target = unitByName(w[3]);
				if (!wt || !target)
				{
					scn("t=%u line %d: fire: %s", t, c.line, !wt ? "no such weapon" : "no such unit");
					continue;
				}
				// "force": with FORCE_ATTACKING on it, as an attack by force has (6FB7D0): neutrals too. It stays on. "straight": as a ram
				// fires it (7C8940, 790F30), each nugget at the target anew (714170)
				const std::string how = w.size() >= 5 ? w[4] : std::string();
				if (how == "force")
					RA3WeaponStatuses::set(o, "FORCE_ATTACKING", TRUE);
				if (how == "straight")
				{
					Weapon *weapon = TheWeaponStore->allocateNewWeapon(wt, PRIMARY_WEAPON);
					weapon->loadAmmoNow(o);
					{
						RA3StraightShot straight(target->getID());
						RA3Weapon::orNone(weapon).ra3FireStraight(o, o->getID(), target->getID(), target->getPosition());
					}
					deleteInstance(weapon);
					continue;
				}
				TheWeaponStore->createAndFireTempWeapon(wt, o, target);
				continue;
			}
			if (w[1] == "cold" && w.size() >= 3)
			{
				// OpenCNC (rules 4, E187 12-07, the damage package: NBM-7; a test's cheat) "<unit> cold <amount>": that much cold into it
				// as a SecondaryDamageNugget puts it (RA3SecondaryDamageTracker::add: its level at once, with its entering effects)
				RA3SecondaryDamageTracker::add(o, (Real)atof(w[2].c_str()));
				continue;
			}
			if (w[1] == "cheer")
			{
				if (RA3GlobalSettings1C::emotionTrackerOn())
					RA3EmotionTrackerUpdate::ra3TriggerEmotion(o, RA3GlobalSettings1C::EMOTION_TYPE_CHEER);
				else
					o->setSpecialModelConditionState(MODELCONDITION_SPECIAL_CHEERING, LOGICFRAMES_PER_SECOND * 3);
				continue;
			}
			if (w[1] == "hit" && w.size() >= 5)
			{
				// OpenCNC (rules 4, E187 12-07, NBM-6; a test's cheat) "<unit> hit <amount> <TYPE> <DEATH> [by <unit>]": as damage, with a
				// death type (NORMAL BITTEN SHATTERED CRUSHED BURNED EXPLODED ELECTROCUTED STABBED, or the engine's number)
				static const struct { const char *name; DeathType type; } DEATHS[] = { {"NORMAL", DEATH_NORMAL}, {"BITTEN", DEATH_BITTEN},
					{"SHATTERED", DEATH_SHATTERED}, {"CRUSHED", DEATH_CRUSHED}, {"BURNED", DEATH_BURNED}, {"EXPLODED", DEATH_EXPLODED},
					{"ELECTROCUTED", DEATH_ELECTROCUTED}, {"STABBED", DEATH_STABBED} };
				const Int type = DamageTypeFlags::getSingleBitFromName(w[3].c_str());
				Int death = -1;
				for (const auto &dd : DEATHS)
					if (w[4] == dd.name)
						death = (Int)dd.type;
				if (death < 0 && !w[4].empty() && isdigit((unsigned char)w[4][0]))
					death = atoi(w[4].c_str());
				const Object *by = w.size() >= 7 && w[5] == "by" ? unitByName(w[6]) : nullptr;
				if (type < 0 || death < 0 || death >= DEATH_NUM_TYPES)
				{
					scn("t=%u line %d: %s: no damage type %s or death %s", t, c.line, w[0].c_str(), w[3].c_str(), w[4].c_str());
					continue;
				}
				DamageInfo damage;
				damage.in.m_damageType = (DamageType)type;
				damage.in.m_deathType = (DeathType)death;
				damage.in.m_sourceID = by ? by->getID() : INVALID_ID;
				if (by && by->getControllingPlayer())
					damage.in.m_sourcePlayerMask = by->getControllingPlayer()->getPlayerMask();
				damage.in.m_amount = (Real)atof(w[2].c_str());
				o->attemptDamage(&damage);
				continue;
			}
			if (w[1] == "damage" && w.size() >= 4)
			{
				// OpenCNC (rules 4, E92 11-30, AM-19; a test's cheat) "<unit> damage <amount> <TYPE> [by <unit>]": a hit of that much
				// of that damage type (the engine's names: CANNON, HEALING ...) through Object::attemptDamage, as a weapon's damage
				// comes there (no weapon's filters: the Iron Curtain's target is reached)
				const Int type = DamageTypeFlags::getSingleBitFromName(w[3].c_str());
				const Object *by = w.size() >= 6 && w[4] == "by" ? unitByName(w[5]) : nullptr;
				if (type < 0)
				{
					scn("t=%u line %d: %s: no damage type %s", t, c.line, w[0].c_str(), w[3].c_str());
					continue;
				}
				DamageInfo damage;
				damage.in.m_damageType = (DamageType)type;
				damage.in.m_deathType = DEATH_NORMAL;
				damage.in.m_sourceID = by ? by->getID() : INVALID_ID;
				if (by && by->getControllingPlayer())
					damage.in.m_sourcePlayerMask = by->getControllingPlayer()->getPlayerMask();
				damage.in.m_amount = (Real)atof(w[2].c_str());
				o->attemptDamage(&damage);
				continue;
			}
			if (w[1] == "suppress" && w.size() >= 5)
			{
				// OpenCNC (rules 4, E138 12-01, NBM-3 / NUG-1; a test's cheat) "<unit> suppress <amount> <seconds> <radius> [at|near
				// <where>]": a SuppressionNugget's entry from the unit (its player, its AREA_OF_EFFECT) where it stands or at the place, as
				// 6F9D90 adds one (RA3Suppression::addEntry: nothing unless rules 4 and GGC_RA3_SUPPRESSION_OLD not 1)
				Coord3D where = *o->getPosition();
				size_t k = 5;
				if (w.size() > 5 && !parseWhere(w, k, where))
				{
					scn("t=%u line %d: %s: suppress: no position", t, c.line, w[0].c_str());
					continue;
				}
				RA3Suppression::addEntry(o, where, (Real)atof(w[4].c_str()), (Real)atof(w[2].c_str()), (Real)atof(w[3].c_str()));
				continue;
			}
			if (w[1] == "kill")
			{
				o->kill();
				continue;
			}
			if (w[1] == "disable" && w.size() >= 4)
			{
				// (S-A3c) a test's cheat: <unit> disable <TYPE> <frames>: disabled by that type (the engine's names, as
				// "expect <unit> disabled") for that many logic frames from now
				Int type = DisabledMaskType::getSingleBitFromName(w[2].c_str());
				if (type < 0)
					type = DisabledMaskType::getSingleBitFromName(("DISABLED_" + w[2]).c_str());
				if (type < 0)
					scn("t=%u line %d: %s: no disabled type %s", t, c.line, w[0].c_str(), w[2].c_str());
				else
					o->setDisabledUntil((DisabledType)type, TheGameLogic->getFrame() + (UnsignedInt)atoi(w[3].c_str()));
				continue;
			}
			if (w[1] == "busy" && w.size() >= 3)
			{
				// OpenCNC (E226 12-11, TEST-ONLY: a test's cheat) <unit> busy <frames>: its AI's busy time from now for that many logic frames
				// (RA3AIUpdateInterface::ra3StartBusy: IGNORE_AI_COMMAND on, as an ability's BusyForDuration puts it; rules 4's)
				if (AIUpdateInterface *ai = o->getAI())
					RA3AIUpdateInterface::fromAI(ai)->ra3StartBusy(TheGameLogic->getFrame() + (UnsignedInt)atoi(w[2].c_str()));
				continue;
			}
			if (w[1] == "freeze" && w.size() >= 3)
			{
				// OpenCNC (E256 12-14, TEST-ONLY: a test's cheat, SP_DISABLED_GATE's scenario) <unit> freeze <frames>: its AI's frozen time from
				// now for that many logic frames (RA3AIUpdateInterface::ra3StartFreeze: our stand-in for the original's TEMPORARILY_BUSY, as an
				// ability's FreezeAfterTriggerDuration puts it; its commands kept meanwhile, rules 4's)
				if (AIUpdateInterface *ai = o->getAI())
					RA3AIUpdateInterface::fromAI(ai)->ra3StartFreeze(TheGameLogic->getFrame() + (UnsignedInt)atoi(w[2].c_str()));
				continue;
			}
			if (w[1] == "setstatus" && w.size() >= 3)
			{
				// OpenCNC (E79 11-29, result-A package 3; a test's cheat) Red Alert 3's status of that name on (or off: setstatus
				// NAME off) now, as a module would put it (RA3WeaponStatuses::set): USER_POWERED_DOWN, IGNORING_POWER_DOWN ...
				if (!RA3WeaponStatuses::set(o, w[2].c_str(), !(w.size() >= 4 && w[3] == "off")))
					scn("t=%u line %d: %s: no status %s", t, c.line, w[0].c_str(), w[2].c_str());
				continue;
			}
			if (w[1] == "mapbool" && w.size() >= 4)
			{
				// a yes or no property as a map gives it to what it places (78EC20): objectSleeping 1
				Dict given;
				given.setBool(NAMEKEY(w[2].c_str()), atoi(w[3].c_str()) != 0);
				o->updateObjValuesFromMapProperties(&given);
				continue;
			}
			if (w[1] == "addmodifier" && w.size() >= 3)
			{
				// OpenCNC (E83 11-29, the upgrade package; a test's cheat) the AttributeModifier of that name added now, as a
				// weapon's nugget adds it (SageAttributeModifierPool::add): AttributeModifer_CryoBeam_02 (the Cryo beam's first level)
				SageAttributeModifierPool *pool = SageAttributeModifierPool::of(o);
				if (!pool || !pool->add(AsciiString(w[2].c_str())))
					scn("t=%u line %d: %s: no modifier %s%s", t, c.line, w[0].c_str(), w[2].c_str(), pool ? "" : " (no pool)");
				continue;
			}
			if (w[1] == "aideploy")
			{
				// OpenCNC (rules 4, E149 12-05, the computer package: claude_docs/aipkg_1205.md, spec F; a test's way in: our computer
				// never deploys, the TACTIC manager's half E0) its DEPLOY record with a power: where the original's computer sends it
				// (RA3AI::deployPoint = 8A5DB0), sent as 8A5670 sends it (501 + 511: the AI player's power at a place, its per-unit
				// check). GGC_RA3_AI_DEPLOY_SPOT_OLD=1 or not rules 4: nothing (as before: never)
				const RA3AI::AbilityDef *a = nullptr;
				for (const RA3AI::AbilityDef &d : RA3AI::abilitiesOf(o->getTemplate()))
					if (a == nullptr && d.use == RA3AI::PU_DEPLOY && d.power != nullptr)
						a = &d;
				RA3SpecialPowerModule *spm = a != nullptr ? RA3ObjectExtension::specialPowerModule(o, a->power) : nullptr;
				Coord3D where;
				const char *how = nullptr;
				if (!RA3AI::deploySpotOn())
					scn("t=%u line %d: %s: aideploy: not used (GGC_RA3_AI_DEPLOY_SPOT_OLD=1 or not rules 4)", t, c.line, w[0].c_str());
				else if (spm == nullptr)
					scn("t=%u line %d: %s: aideploy: no DEPLOY power", t, c.line, w[0].c_str());
				else if (!RA3AI::deployPoint(o, *a, where, &how))
					scn("t=%u line %d: %s: aideploy: not one place (NumTargets %d)", t, c.line, w[0].c_str(), (int)a->numTargets);
				else
				{
					g_deploySpots[o->getID()] = {where, std::string(how != nullptr ? how : "?")};
					scn("t=%u line %d: %s: aideploy %s at %.2f %.2f %.2f (%s; Mn %.1f, Mx %.1f)", t, c.line, w[0].c_str(),
						a->power->getName().str(), where.x, where.y, where.z, how != nullptr ? how : "?", a->minCastRange, a->maxCastRange);
					RA3Orders::aiPlayerPowerAtLocation(o, spm, &where, INVALID_ANGLE, 0);
				}
				continue;
			}
			if (w[1] == "charge" && w.size() >= 3)
			{
				// (R6.8) its power ready now (a superweapon's long charge skipped)
				const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore ? TheRA3SpecialPowerStore->findSpecialPowerTemplate(AsciiString(w[2].c_str())) : nullptr;
				RA3SpecialPowerModule *spm = sp ? RA3ObjectExtension::specialPowerModule(o, sp) : nullptr;
				if (!spm)
					scn("t=%u line %d: %s has no ability %s", t, c.line, w[0].c_str(), w[2].c_str());
				else
					spm->setReadyNow();
				continue;
			}
			if (w[1] == "ability" && w.size() >= 3)
			{
				// (R5.9) uses one of its abilities, if it is ready: at a unit, at a place (at x y | near ...), or none
				const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore ? TheRA3SpecialPowerStore->findSpecialPowerTemplate(AsciiString(w[2].c_str())) : nullptr;
				RA3SpecialPowerModule *spm = sp ? RA3ObjectExtension::specialPowerModule(o, sp) : nullptr;
				if (!spm)
				{
					scn("t=%u line %d: %s has no ability %s", t, c.line, w[0].c_str(), w[2].c_str());
					continue;
				}
				if (!spm->isReady())
				{
					scn("t=%u line %d: %s: %s is not ready", t, c.line, w[0].c_str(), w[2].c_str());
					continue;
				}
				size_t k = 3;
				Coord3D at;
				if (w.size() >= 4 && (w[3] == "at" || w[3] == "near") && parseWhere(w, k, at))
				{
					// (R6.7) on the ground there, as a click on the map gives it; (R6.7 (4)) "facing <degrees>": the way the
					// power goes (an airstrike's bombers fly that way), else none (from where it is used)
					at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
					Real angle = INVALID_ANGLE;
					if (k + 1 < w.size() && w[k] == "facing")
						angle = (Real)atof(w[k + 1].c_str()) * PI / 180.0f;
					// (rules 4, E133 12-01, BTN-2's logic half; GGC_RA3_SWEEP_PATHLINE_OLD) "then <where>": the power at all of them
					// (doSpecialPowerAtPoints); =1: the first only, as before
					std::vector<Coord3D> more;
					thenPlaces(w, more);
					if (!more.empty() && RA3SpecialPowerModule::ra3PathLineOn())
					{
						more.insert(more.begin(), at);
						spm->doSpecialPowerAtPoints(more.data(), static_cast<Int>(more.size()), 0);
					}
					else if (RA3SpecialPowerModule::ra3FireOn())	// (as a player's order: what it needs is asked)
						RA3SpecialPowerModule::order(o, sp, nullptr, &at, angle, 0);
					else
						spm->doSpecialPowerAtLocation(&at, angle, 0);
				}
				else if (Object *target = w.size() >= 4 ? unitByName(w[3]) : nullptr)
				{
					if (!RA3SpecialPowerModule::ra3FireOn())
						spm->doSpecialPowerAtObject(target, 0);
					else if (sp->ra3TargetAllows(target))
						RA3SpecialPowerModule::order(o, sp, target, nullptr, INVALID_ANGLE, 0);
				}
				else if (RA3SpecialPowerModule::ra3FireOn())
					RA3SpecialPowerModule::order(o, sp, nullptr, nullptr, INVALID_ANGLE, 0);
				else
					spm->doSpecialPower(0);
				continue;
			}
			if (w[1] == "evacuate" && !ai && o->getContain())
			{
				// (R5.8) a building: everyone out
				o->getContain()->orderAllPassengersToExit(CMD_FROM_SCRIPT, FALSE);
				continue;
			}
			if (w[1] == "produce" && w.size() >= 3)
			{
				// (R6.3) <factory> produce <GameObject> [count]: queued as a player would (what its command set makes, the
				// prerequisites, the money)
				const ThingTemplate *what = findThing(w[2].c_str());
				ProductionUpdateInterface *pu = o->getProductionUpdateInterface();
				const Int count = w.size() >= 4 ? atoi(w[3].c_str()) : 1;
				// (rules 4, E90 11-29, R42C-9b; 757C10, E2) as the original's left click: those of them on hold there go on first;
				// any did, none queued (ProductionUpdate::ra3HoldByType; GGC_RA3_PROD_HOLD_SKIP_OLD=1: as before). The direct
				// hold / resume (ra3Hold) by the unit's type too, a hold with none left to hold taking the last of them off
				if (what && pu && RA3ProductionUpdate::holdByType() && RA3ProductionUpdate::hold(pu, what, nullptr, FALSE) == nullptr)
				{
					scn("t=%u %s produce %s: those on hold go on, none queued", t, w[0].c_str(), w[2].c_str());
					continue;
				}
				for (Int k = 0; k < count; ++k)
				{
					const CanMakeType can = what && pu ? TheBuildAssistant->canMakeUnit(o, what) : CANMAKE_NO_PREREQ;
					static const char *const CAN[] = {"ok", "no command or prerequisite", "no money", "factory disabled",
					                                  "queue full", "no parking place", "as many as allowed"};
					if (can != CANMAKE_OK)
					{
						scn("t=%u line %d: %s cannot make %s: %s", t, c.line, w[0].c_str(), w[2].c_str(),
						    !what ? "no such object" : !pu ? "not a factory" : (unsigned)can < 7 ? CAN[can] : "?");
						// (R6.10 (3)) asked for anyway, as a player's click: the factory says why (the announcer: queue full)
						if (can == CANMAKE_QUEUE_FULL)
							pu->queueCreateUnit(what, pu->requestUniqueUnitID());
						break;
					}
					pu->queueCreateUnit(what, pu->requestUniqueUnitID());
				}
				continue;
			}
			if (w[1] == "build" && w.size() >= 3)
			{
				// (R6.4) <yard> build <building>: a construction yard starts building it (its queue, command, prerequisites,
				// money)
				const ThingTemplate *what = findThing(w[2].c_str());
				RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o);
				const char *why = !cq ? "not a construction yard" : !what ? "no such object" : cq->start(what);
				if (why)
					scn("t=%u line %d: %s cannot build %s: %s", t, c.line, w[0].c_str(), w[2].c_str(), why);
				continue;
			}
			if (w[1] == "wall" && w.size() >= 5 && w[2] == "to")
			{
				size_t k = 3;
				Coord3D to;
				RA3WallHubBehavior *hub = RA3WallHubBehavior::of(o);
				if (!hub || !parseWhere(w, k, to))
					scn("t=%u line %d: %s cannot build wall: %s", t, c.line, w[0].c_str(), !hub ? "not a wall hub" : "no end point");
				else
					hub->beginWallBuild(to);
				continue;
			}
			if (w[1] == "wall" && w.size() >= 8)
			{
				// (R6.4 (3)) <yard> wall <name> <piece> <where> to <where>: puts the built wall piece down and more of them
				// along the line (the first named)
				size_t k = 4;
				Coord3D from, to;
				const ThingTemplate *what = findThing(w[3].c_str());
				RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o);
				const bool where = parseWhere(w, k, from) && k < w.size() && w[k] == "to" && parseWhere(w, ++k, to);
				Object *first = nullptr;
				Int count = 0;
				const char *why = !cq ? "not a construction yard" : !what ? "no such object" : !where ? "no line" :
				                  cq->placeLine(what, from, to, &first, &count);
				if (why)
					scn("t=%u line %d: %s cannot put down %s: %s", t, c.line, w[0].c_str(), w[3].c_str(), why);
				else
				{
					g_scn.units[w[2]] = first->getID();
					g_scn.kinds[w[2]] = first->getTemplate();
					g_scn.mine[w[2]] = TRUE;
					scn("t=%u wall %s: %d pieces of %s from %.1f %.1f", t, w[2].c_str(), (int)count, w[3].c_str(), from.x, from.y);
				}
				continue;
			}
			if ((w[1] == "hold" || w[1] == "resume") && w.size() >= 3)
			{
				// (R6.10 (3)) <yard or factory> hold|resume <building, unit or upgrade>: puts building or making it on hold (the
				// first of them), or goes on with it
				const ThingTemplate *what = findThing(w[2].c_str());
				const RA3UpgradeTemplate *u = (what || !TheRA3UpgradeCenter) ? nullptr : TheRA3UpgradeCenter->findUpgrade(w[2].c_str());
				RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o);
				ProductionUpdateInterface *pu = o->getProductionUpdateInterface();
				const Bool onHold = w[1] == "hold";
				const char *why = !what && !u ? "no such object or upgrade" :
				                  cq && what && cq->stateOf(what) != RA3ConstructionQueue::NONE ? cq->hold(what, onHold) :
				                  pu ? RA3ProductionUpdate::hold(pu, what, u, onHold) : "it makes nothing";
				if (why)
					scn("t=%u line %d: %s cannot %s %s: %s", t, c.line, w[0].c_str(), w[1].c_str(), w[2].c_str(), why);
				else
					scn("t=%u %s %s %s", t, w[0].c_str(), w[1].c_str(), w[2].c_str());
				continue;
			}
			if (w[1] == "cancel" && w.size() >= 3)
			{
				// (R6.4 (3)) <yard> cancel <building>: stops building it, the money back
				const ThingTemplate *what = findThing(w[2].c_str());
				RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o);
				const char *why = !cq ? "not a construction yard" : !what ? "no such object" : cq->cancel(what);
				if (why)
					scn("t=%u line %d: %s cannot cancel %s: %s", t, c.line, w[0].c_str(), w[2].c_str(), why);
				continue;
			}
			if (w[1] == "bone" && w.size() >= 3)
			{
				// (R6.6) <unit> bone <name>...: where those bones of its model are (Object::getSingleLogicalBonePosition, as
				// the logic finds them: the airfield's parking places)
				for (size_t k = 2; k < w.size(); ++k)
				{
					Coord3D pos;
					const Bool found = o->getSingleLogicalBonePosition(w[k].c_str(), &pos, nullptr);
					if (found)
						scn("t=%u %s bone %s at %.1f %.1f %.1f (%.1f %.1f from it)", t, w[0].c_str(), w[k].c_str(), pos.x, pos.y, pos.z,
						    pos.x - o->getPosition()->x, pos.y - o->getPosition()->y);
					else
						scn("t=%u %s bone %s: none", t, w[0].c_str(), w[k].c_str());
				}
				continue;
			}
			if (w[1] == "research" && w.size() >= 3)
			{
				// (rules 4, E83 11-29, UG-1) not the money when it is paid for as it is made (ProductionUpdate::ra3UpgradePaysAsBuilt;
				// GGC_RA3_UPGRADE_PAY_OLD=1: as before)
				// (R6.5) <building> research <RA3_Upgrade>: as the player's upgrade button (in its command set, the money, not
				// had yet; a construction yard: its main queue free), into its production queue
				const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(w[2].c_str()) : nullptr;
				RA3ProductionUpdate *ra3Pu = RA3ProductionUpdate::of(o);
				const RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o);
				Player *owner = o->getControllingPlayer();
				const char *why = !u ? "no such upgrade" : !ra3Pu ? "it researches nothing" : !RA3ObjectExtension::canProduceUpgrade(o, u) ? "no button for it" :
				                  (owner && !RA3ProductionUpdate::upgradePaysAsBuilt(o) && u->calcCostToBuild(owner) > (Int)owner->getMoney()->countMoney()) ? "not enough money" :
				                  (cq && cq->mainBusy()) ? "its queue is busy building" : !ra3Pu->queueRA3Upgrade(u) ? "cannot queue it" : nullptr;
				if (why)
					scn("t=%u line %d: %s cannot research %s: %s", t, c.line, w[0].c_str(), w[2].c_str(), why);
				else
					scn("t=%u %s research %s", t, w[0].c_str(), w[2].c_str());
				continue;
			}
			if (w[1] == "cancelresearch" && w.size() >= 3)
			{
				// (R7.5) <building> cancelresearch <RA3_Upgrade>: stops researching it, its money back
				const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(w[2].c_str()) : nullptr;
				RA3ProductionUpdate *ra3Pu = RA3ProductionUpdate::of(o);
				if (!u || !ra3Pu || !ra3Pu->cancelRA3Upgrade(u))
					scn("t=%u line %d: %s cannot cancel %s", t, c.line, w[0].c_str(), w[2].c_str());
				continue;
			}
			if (w[1] == "cancelproduce" && w.size() >= 3)
			{
				// (R7.5) <factory> cancelproduce <unit>: the last of them in its queue, its money back
				const ThingTemplate *what = findThing(w[2].c_str());
				ProductionUpdateInterface *pu = o->getProductionUpdateInterface();
				const ProductionEntry *last = nullptr;
				for (const ProductionEntry *e = pu && what ? pu->firstProduction() : nullptr; e; e = pu->nextProduction(e))
					if (e->getProductionType() == PRODUCTION_UNIT && e->getProductionObject() == what)
						last = e;
				if (!last || !pu->cancelUnitCreate(last->getProductionID()))
					scn("t=%u line %d: %s cannot cancel %s", t, c.line, w[0].c_str(), w[2].c_str());
				continue;
			}
			if (w[1] == "sell")
			{
				// (R6.4 (3)) <building> sell: as the player's sell command (BuildAssistant::sellObject)
				TheBuildAssistant->sellObject(o);
				scn("t=%u %s sell", t, w[0].c_str());
				continue;
			}
			if (w[1] == "repair")
			{
				// (R6.4 (3)) <building> repair: the player's repair switch (on, or off again)
				RA3RepairUpdate *ru = RA3RepairUpdate::of(o);
				const char *why = !ru ? "it cannot repair itself" : ru->toggle();
				if (why)
					scn("t=%u line %d: %s cannot repair: %s", t, c.line, w[0].c_str(), why);
				else
					scn("t=%u %s repair %s", t, w[0].c_str(), ru->isRepairing() ? "on" : "off");
				continue;
			}
			if (w[1] == "place" && w.size() >= 6)
			{
				// (R6.4) <yard> place <name> <building> <where> [facing <degrees>]: puts the built one down there
				size_t k = 4;
				Coord3D at;
				const ThingTemplate *what = findThing(w[3].c_str());
				RA3ConstructionQueue *cq = RA3ConstructionQueue::of(o);
				const bool where = parseWhere(w, k, at);
				Real angle = 0;
				if (k + 1 < w.size() && w[k] == "facing")
					angle = (Real)atof(w[k + 1].c_str()) * PI / 180;
				at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
				Object *placed = nullptr;
				const char *why = !cq ? "not a construction yard" : !what ? "no such object" : !where ? "no place" :
				                  cq->place(what, at, angle, &placed);
				if (why)
				{
					scn("t=%u line %d: %s cannot place %s: %s", t, c.line, w[0].c_str(), w[3].c_str(), why);
					// (2026-11-02) for fixing a scenario: the nearest place where it may stand, facing the same, on a
					// 10-unit lattice within 600 (only a log)
					if (cq && what && where)
					{
						Real best = 1e30f;
						Coord3D bestAt = at;
						for (Int dy = -60; dy <= 60; ++dy)
							for (Int dx = -60; dx <= 60; ++dx)
							{
								const Real d2 = (Real)(dx * dx + dy * dy);
								if (d2 >= best || d2 > 3600)
									continue;
								Coord3D p = at;
								p.x += 10.0f * dx;
								p.y += 10.0f * dy;
								p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
								if (!cq->whyNotHere(what, p, angle))
								{
									best = d2;
									bestAt = p;
								}
							}
						if (best < 1e29f)
							scn("t=%u line %d: the nearest place for %s: at %.0f %.0f (%.0f away)", t, c.line, w[3].c_str(),
							    bestAt.x, bestAt.y, 10.0f * sqrtf(best));
						else
							scn("t=%u line %d: no place for %s within 600", t, c.line, w[3].c_str());
					}
				}
				else
				{
					g_scn.units[w[2]] = placed->getID();
					g_scn.kinds[w[2]] = placed->getTemplate();
					g_scn.mine[w[2]] = placed->getControllingPlayer() == me;
					scn("t=%u placed %s = %s (id %u) at %.1f %.1f", t, w[2].c_str(), w[3].c_str(), (unsigned)placed->getID(), at.x, at.y);
				}
				continue;
			}
			if (w[1] == "rally" && w.size() >= 4)
			{
				// (R6.3) a factory's rally point: where what it makes goes
				size_t k = 2;
				Coord3D at;
				ExitInterface *exit = o->getObjectExitInterface();
				if (exit && parseWhere(w, k, at))
				{
					at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
					exit->setRallyPoint(&at);
				}
				else
					scn("t=%u line %d: %s: no exit or no place", t, c.line, w[0].c_str());
				continue;
			}
			if (w[1] == "ore" && w.size() >= 3)
			{
				// (R6.1) an ore mine with that many trips left (0: empty, DeliveryAmountWhenEmpty a trip from now on)
				if (RA3OreNodeBehavior *oreNode = RA3OreNodeBehavior::of(o))
					oreNode->setBoxesStored(atoi(w[2].c_str()));
				else if (SupplyWarehouseDockUpdate *dock = oreMine(o))
					dock->setBoxesStored(atoi(w[2].c_str()));
				else
					scn("t=%u line %d: %s is not an ore mine", t, c.line, w[0].c_str());
				continue;
			}
			if (w[1] == "cargo" && w.size() >= 3)
			{
				// OpenCNC (E82 11-29, MT-9; a test's cheat) a miner's load set: one box worth that much (0: none), its look with it
				if (SupplyTruckAIInterface *truck = ai ? ai->getSupplyTruckAIInterface() : nullptr)
				{
					truck->takeCargoValue();
					while (truck->loseOneBox())
						;
					const Int v = atoi(w[2].c_str());
					if (v > 0 && truck->gainOneBox(1))
						truck->addCargoValue(v);
				}
				else
					scn("t=%u line %d: %s is not a miner", t, c.line, w[0].c_str());
				continue;
			}
			if (w[1] == "warp" && (i = 2, parseWhere(w, i, pos)))
			{
				// (S3-4) put there at once, on the ground, without a command (as being pushed or thrown would)
				pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
				o->setPosition(&pos);
				continue;
			}
			if (w[1] == "heal")
			{
				if (o->getBodyModule())
				{
					const Real amt = w.size() >= 3 ? (Real)atof(w[2].c_str()) : o->getBodyModule()->getMaxHealth();
					o->attemptHealing(amt, o);
				}
				continue;
			}
			if (w[1] == "health" && w.size() >= 3)
			{
				// down to a percentage of the full health (damaged / really damaged looks); (R5.12) by <unit>: hurt by it
				BodyModuleInterface *b = o->getBodyModule();
				const Real want = b ? b->getMaxHealth() * (Real)atof(w[2].c_str()) / 100 : 0;
				const Object *by = w.size() >= 5 && w[3] == "by" ? unitByName(w[4]) : nullptr;
				if (b && b->getHealth() > want)
				{
					DamageInfo damage;
					damage.in.m_damageType = DAMAGE_UNRESISTABLE;
					damage.in.m_deathType = DEATH_NORMAL;
					damage.in.m_sourceID = by ? by->getID() : o->getID();
					if (by && by->getControllingPlayer())
						damage.in.m_sourcePlayerMask = by->getControllingPlayer()->getPlayerMask();
					damage.in.m_amount = b->getHealth() - want;
					o->attemptDamage(&damage);
				}
				continue;
			}
			if (w[1] == "level" && w.size() >= 3 && (RA3ObjectExtension::experienceTracker(o) || o->getExperienceTracker()))
			{
				// (R5.7) to that veterancy level (0 regular .. 3 heroic), with what it brings
				if (RA3ExperienceTracker *ra3Xp = RA3ObjectExtension::experienceTracker(o))
					ra3Xp->setVeterancyLevel((VeterancyLevel)atoi(w[2].c_str()));
				else
					o->getExperienceTracker()->setVeterancyLevel((VeterancyLevel)atoi(w[2].c_str()));
				continue;
			}
			if (w[1] == "experience" && w.size() >= 3 && (RA3ObjectExtension::experienceTracker(o) || o->getExperienceTracker()))
			{
				// (R5.7) gains that much experience (as from kills)
				if (RA3ExperienceTracker *ra3Xp = RA3ObjectExtension::experienceTracker(o))
					ra3Xp->addExperiencePoints(atoi(w[2].c_str()));
				else
					o->getExperienceTracker()->addExperiencePoints(atoi(w[2].c_str()));
				continue;
			}
			if (w[1] == "stance" && w.size() >= 3)
			{
				// (R5.7) AGGRESSIVE, GUARD, HOLD_POSITION, HOLD_FIRE: one its StancesBehavior allows (any, without one)
				RA3StancesBehavior *sb = RA3StancesBehavior::of(o);
				if (sb ? !sb->setStance(w[2].c_str()) : (!o->getAI() || !RA3AIUpdateInterface::fromAI(o->getAI())->setRA3Stance(w[2].c_str())))
					scn("t=%u line %d: %s: no stance %s", t, c.line, w[0].c_str(), w[2].c_str());
				continue;
			}
			if (w[1] == "upgrade" && w.size() >= 3)
			{
				// (R5.7) is given that object upgrade (its engine name: RA3_<UpgradeTemplate>); a player upgrade goes to
				// its player
				const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(AsciiString(w[2].c_str())) : nullptr;
				if (!u)
					scn("t=%u line %d: no upgrade %s", t, c.line, w[2].c_str());
				else if (u->getUpgradeType() == RA3_UPGRADE_TYPE_PLAYER && o->getControllingPlayer())
					RA3Player::of(o->getControllingPlayer())->addRA3Upgrade(u, RA3_UPGRADE_STATUS_COMPLETE);
				else
					RA3ObjectExtension::giveUpgrade(o, u);
				// (rules 4, E91 11-29, GD-5; a test's cheat) "<object> upgrade <upgrade> from <source>": its receiver of it (an Allied
				// factory's TechUpgradeReceiver) notes that one as its source, as if handed on from there (741E70: a clearance without
				// a source is code 6, what needs it not made); none named: none noted (as before)
				if (u && w.size() >= 5 && w[3] == "from" && u->getUpgradeType() == RA3_UPGRADE_TYPE_OBJECT)
					if (RA3TechUpgradeReceiver *r = RA3TechUpgradeReceiver::ra3ReceiverFor(o, u))
					{
						const Object *src = unitByName(w[4]);
						r->ra3SetSource(src ? src->getID() : INVALID_ID);
						if (!src)
							scn("t=%u line %d: upgrade from %s: no such unit", t, c.line, w[4].c_str());
					}
				continue;
			}
			if (w[1] == "removeupgrade" && w.size() >= 3)
			{
				// (rules 4, E104 11-30, UG-4; a test's cheat) Object::removeRA3Upgrade on it, whatever the upgrade's type (a player
				// upgrade stays with its player): its upgrade modules that upgrade started are reset, and under the new rules
				// undone (GGC_RA3_UPGRADE_UNDO_OLD)
				const RA3UpgradeTemplate *u = TheRA3UpgradeCenter ? TheRA3UpgradeCenter->findUpgrade(AsciiString(w[2].c_str())) : nullptr;
				if (!u)
					scn("t=%u line %d: no upgrade %s", t, c.line, w[2].c_str());
				else
					RA3ObjectExtension::removeUpgrade(o, u);
				continue;
			}
			if (w[1] == "construct" && w.size() >= 3)
			{
				// as a building under construction at a percentage (its build-up look)
				const Real pct = (Real)atof(w[2].c_str());
				o->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION), pct < 100);
				o->setConstructionPercent(pct < 100 ? pct : CONSTRUCTION_COMPLETE);
				if (pct < 100)
					o->setModelConditionState(MODELCONDITION_PARTIALLY_CONSTRUCTED);
				else
					o->clearModelConditionState(MODELCONDITION_PARTIALLY_CONSTRUCTED);
				continue;
			}
			if (w[1] == "condition" && w.size() >= 3)
			{
				// a model condition on the drawable only (what the model shows): condition NAME [off]
				Drawable *dr = o->getDrawable();
				const Int bit = ModelConditionFlags::getSingleBitFromName(w[2].c_str());
				if (dr && bit >= 0)
				{
					if (w.size() >= 4 && w[3] == "off")
						dr->clearModelConditionState((ModelConditionFlagType)bit);
					else
						dr->setModelConditionState((ModelConditionFlagType)bit);
				}
				else
					scn("t=%u %s condition %s: unknown", t, w[0].c_str(), w[2].c_str());
				continue;
			}
			if (w[1] == "voice" && w.size() >= 3)
			{
				// (R5.12) the unit's answer to an order, chosen as when the player gives it (CommandXlat):
				// voice select|move|attackmove|attack|ground|guard|enter|evacuate|dock|repair [<unit> | at x y | near ...];
				// voice ability <SpecialPowerTemplate> (told to use it)
				static const struct
				{
					const char *word;
					GameMessage::Type type;
				} ORDERS[] = {{"select", GameMessage::MSG_CREATE_SELECTED_GROUP}, {"move", GameMessage::MSG_DO_MOVETO},
				              {"attackmove", GameMessage::MSG_DO_ATTACKMOVETO}, {"attack", GameMessage::MSG_DO_ATTACK_OBJECT},
				              {"ground", GameMessage::MSG_DO_FORCE_ATTACK_GROUND}, {"guard", GameMessage::MSG_DO_GUARD_POSITION},
				              {"enter", GameMessage::MSG_ENTER}, {"evacuate", GameMessage::MSG_EVACUATE},
				              {"dock", GameMessage::MSG_DOCK}, {"repair", GameMessage::MSG_DO_REPAIR},
				              {"ability", GameMessage::MSG_DO_SPECIAL_POWER}};
				const GameMessage::Type *type = nullptr;
				for (const auto &order : ORDERS)
					if (w[2] == order.word)
						type = &order.type;
				if (!type || !o->getDrawable() || !TheInGameUI)
				{
					scn("t=%u %s voice %s: %s", t, w[0].c_str(), w[2].c_str(), !type ? "no such order" : "no drawable or UI");
					continue;
				}
				DrawableList list;
				list.push_back(o->getDrawable());
				RA3PickAndPlayInfo info;
				Coord3D dest;
				size_t at = 3;
				if (w[2] == "ability" && w.size() >= 4)
				{
					info.m_ra3SpecialPowerTemplate = TheRA3SpecialPowerStore
						? TheRA3SpecialPowerStore->findSpecialPowerTemplate(AsciiString(w[3].c_str()))
						: nullptr;
				}
				else if (w.size() >= 4 && unitByName(w[3]))
				{
					Object *target = unitByName(w[3]);
					info.m_drawTarget = target->getDrawable();
					info.m_air = target->isUsingAirborneLocomotor();
				}
				else if (parseWhere(w, at, dest))
					info.m_destination = &dest;
				const size_t before = g_heard.size();
				pickAndPlayUnitVoiceResponse(&list, *type, &info);
				std::string said;
				for (size_t k = before; k < g_heard.size(); ++k)
					said += std::string(said.empty() ? "" : ", ") + g_heard[k].name;
				scn("t=%u %s voice %s: %s", t, w[0].c_str(), w[2].c_str(), said.empty() ? "none" : said.c_str());
				continue;
			}
			if (!ai)
				continue;
			// (S-B step 2) a scenario's order goes through the repeated-command filter (the original's 787500); its spawn idle not
			RA3AIUpdateInterface::Ra3DupOrderScope ra3DupScope;
			if (w[1] == "stop")
				ai->aiIdle(CMD_FROM_SCRIPT);
			else if (w[1] == "playerstop")
				ai->aiIdle(CMD_FROM_PLAYER);	// (as the player's own order: a harvester then does not go to work by itself)
			else if (w[1] == "modulestop")
				RA3Orders::aiIdle(ai, RA3Orders::ORIGIN_EFFECT, CMD_FROM_AI);	// (171_8: as what is done to a unit stops it)
			else if (w[1] == "playerdock" && w.size() >= 3)
			{
				if (Object *dock = unitByName(w[2]))
					ai->aiDock(dock, CMD_FROM_PLAYER);
			}
			else if (w[1] == "playermove" && (i = 2, parseWhere(w, i, pos)))
			{
				pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
				ai->aiMoveToPosition(&pos, CMD_FROM_PLAYER);
			}
			else if (w[1] == "enter" && w.size() >= 3)
			{
				// (R5.8) into a transport or building
				if (Object *into = unitByName(w[2]))
					ai->aiEnter(into, CMD_FROM_SCRIPT);
			}
			else if (w[1] == "exit")
			{
				if (Object *in = o->getContainedBy())
					ai->aiExit(in, CMD_FROM_SCRIPT);
			}
			else if (w[1] == "evacuate")
			{
				// (as the player's; "evacuate now": command 0x1A to the unit itself, 5846E0)
				if ((w.size() >= 3 && w[2] == "now") || !RA3JetAIUpdate::ra3LetOutBelow(ai, CMD_FROM_SCRIPT))
					ai->aiEvacuate(FALSE, CMD_FROM_SCRIPT);
			}
			else if (w[1] == "attack" && w.size() >= 3)
			{
				Object *target = unitByName(w[2]);
				if (target)
					ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
				else if ((i = 2, parseWhere(w, i, pos)))
				{
					pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
					scnDeckZ(pos, t, w[0], "attack");
					ai->aiAttackPosition(&pos, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
				}
			}
			else if ((w[1] == "move" || w[1] == "attackmove") && (i = 2, parseWhere(w, i, pos)))
			{
				pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
				scnDeckZ(pos, t, w[0], w[1].c_str());	// (bridge package 2, SCN_DECKZ) a deck's height, rules 4
				if (w[1] == "move")
					ai->aiMoveToPosition(&pos, CMD_FROM_SCRIPT);
				else
					ai->aiAttackMoveToPosition(&pos, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
			}
			else if (w[1] == "path" && (i = 2, parseWhere(w, i, pos)))
			{
				// (rules 4, F2 part 2) through these points (AI_FOLLOW_PATH: the original's 6 with 8026D0)
				std::vector<Coord3D> points;
				do
				{
					pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
					scnDeckZ(pos, t, w[0], "path");	// (bridge package 2, SCN_DECKZ) a deck's height, rules 4
					points.push_back(pos);
				} while (i < w.size() && parseWhere(w, i, pos));
				ai->aiFollowPath(&points, nullptr, CMD_FROM_SCRIPT);
			}
			else if (w[1] == "waypath" && w.size() >= 3)
			{
				// (rules 4, F2 part 2) along the map's waypoints from this one ("linked": the first with links; the
				// original's 3 / 5 with 802830): waypath <waypoint>|linked|nearest [exact]
				Waypoint *way = nullptr;
				if (w[2] == "linked")
				{
					for (Waypoint *p = TheTerrainLogic->getFirstWaypoint(); p && way == nullptr; p = p->getNext())
						if (p->getNumLinks() > 0)
							way = p;
				}
				else if (w[2] == "nearest")
				{
					Real best = 0;
					for (Waypoint *p = TheTerrainLogic->getFirstWaypoint(); p; p = p->getNext())
					{
						const Real dx = p->getLocation()->x - o->getPosition()->x, dy = p->getLocation()->y - o->getPosition()->y;
						if (way == nullptr || dx * dx + dy * dy < best)
						{
							way = p;
							best = dx * dx + dy * dy;
						}
					}
				}
				else
					way = TheTerrainLogic->getWaypointByName(AsciiString(w[2].c_str()));
				if (way == nullptr)
					scn("line %d: no waypoint %s", c.line, w[2].c_str());
				else
				{
					const Waypoint *end = way;
					for (Int n = 0; n < 32 && end->getNumLinks() > 0; ++n)
						end = end->getLink(0);
					scn("t=%u %s waypath from %s at %.1f %.1f (%d links) to (by the first links) %s at %.1f %.1f", t,
						w[0].c_str(), way->getName().str(), way->getLocation()->x, way->getLocation()->y, (int)way->getNumLinks(),
						end->getName().str(), end->getLocation()->x, end->getLocation()->y);
					if (w.size() >= 4 && w[3] == "exact")
						ai->aiFollowWaypointPathExact(way, CMD_FROM_SCRIPT);
					else
						ai->aiFollowWaypointPath(way, CMD_FROM_SCRIPT);
				}
			}
			else
				scn("line %d: unknown order %s", c.line, w[1].c_str());
		}
		scn("t=%u %s %s", t, w[0].c_str(), w[1].c_str());
	}
}

void updateScenario()
{
	if (!g_scn.loaded || g_scn.finished)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (!g_scn.started)
	{
		if (frame < 2)
			return;
		g_scn.started = true;
		g_scn.start = frame;
		g_heard.clear();
		g_heardLast.clear();
	}
	const UnsignedInt t = frame - g_scn.start;
	g_scnNow = t;
	if (!g_scn.pendingNames.empty())
		namePlaced(t);
	// (V1) the original replay's orders of this frame
	RA3OriginalReplay::step(t);
	for (const ScnCommand &c : g_scn.commands)
	{
		if (g_scn.finished)
			break;
		if (c.every ? (t % c.every == 0) : (t == c.frame))
		{
			try
			{
				runCommand(c, t);
			}
			catch (ErrorCode ec)
			{
				scn("line %d: the command failed with error code 0x%08X", c.line, (unsigned)ec);
			}
			catch (...)
			{
				scn("line %d: the command failed with an exception", c.line);
			}
		}
	}
	if (!g_scn.finished)
		runLuaStep(t);
	if (!g_scn.finished)
		updateMeasures();
}
} // namespace

static std::vector<std::string> g_startingBuildings;   // Red Alert 3 mode: imported with the scenario's objects
static std::vector<std::string> g_spellBooks;          // (R6.7) the objects that hold the players' powers, imported too
static std::vector<std::string> g_rauStartingBuildings; // Dual RA3+RAU mode: Uprising starting buildings
static std::vector<std::string> g_rauSpellBooks;        // Dual RA3+RAU mode: Uprising spell books
static std::string g_mouseIni;                          // (R10.1) Red Alert 3 mode: the mouse and its cursors (importMouse)
static DWORD g_mapPrepared = 0;   // when the map's objects were imported (GetTickCount)

static Sage::ImportOptions importOptions(SageAssetManager *mgr = TheSageAssetManager)
{
	Sage::ImportOptions opt;
	opt.find = [mgr](const char *type, uint32_t id) { return mgr ? mgr->find(Sage::hash(type), id) : nullptr; };
	opt.knowsKindOf = [](const char *n) {
		const Int bit = KindOfMaskType::getSingleBitFromName(n);
		if (bit < 0)
			return false;
		if (bit > (Int)KINDOF_DONT_DESTROY_IF_ON_BRIDGE &&
		    (!Sage::tiberiumGame() || !RA3GameObjectTemplate::cc3KindOfModelCondOn()))
			return false;
		return true;
	};
	opt.knowsModelCondition = [](const char *n) { return ModelConditionFlags::getSingleBitFromName(n) >= 0; };
	// (bridges, commit 1) Red Alert 3's bridges (BridgeBuilder, the managed bodies) with the rules' "bridge" (set by
	// GameLogic::startNewGame before prepareMap imports the map's objects), and for RA3_IMPORT_ALL (every object anyway)
	opt.ra3Bridges = OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_BRIDGES) || GGC_LOGIC_ENV("RA3_IMPORT_ALL") != nullptr;
	// OpenCNC (rules 4, E213 12-08, 9-4) a rules-4 game (set before prepareMap imports, as the bridges' rule above): Sage::ImportOptions::ra3Rules4
	opt.ra3Rules4 = RA3Pathfinder::ra3Rules4Game();
	if (!opt.ra3Rules4 && Sage::sage2PathsOn() && TheGlobalData && TheGlobalData->m_ra3Only &&
	    (!TheGameLogic || !TheGameLogic->isInGame()))
	{
		const char *pathCapOld = GGC_LOGIC_ENV("GGC_RA3_PATHCAP_OLD");
		const char *rulesOff = getenv("GGC_RULES_OFF");
		const bool physOff = rulesOff != nullptr && (strstr(rulesOff, "physics") != nullptr || strstr(rulesOff, "all") != nullptr);
		const char *forcedVer = getenv("GGC_NEW_GAME_RULES");
		const Int upcomingVer = (forcedVer && *forcedVer) ? atoi(forcedVer) : OpenCNCRules::newGameRulesVersion();
		if (upcomingVer >= RULES_OPENCNC_4 && !physOff && !(pathCapOld != nullptr && pathCapOld[0] == '1'))
			opt.ra3Rules4 = true;
	}
	opt.directBinaryTemplates = (SageBinaryBinder::directBinaryOn() != FALSE);
	// (R6.7) the secret protocols live in TheRA3PlayerTechStore in Red Alert 3 mode
	if (TheGlobalData->m_ra3Only && TheRA3PlayerTechStore)
		opt.knowsScience = [](const char *n) { return TheRA3PlayerTechStore->findPlayerTech(n) != nullptr; };
	// (0.2.4) a weapon the engine has already (a map's object shares it with a starting building) is not written again
	opt.knowsWeapon = [](const char *n) { return TheWeaponStore && TheWeaponStore->findWeaponTemplate(AsciiString(n)) != nullptr; };
	opt.knowsSpecialPower = [](const char *n)
	{ return TheRA3SpecialPowerStore && TheRA3SpecialPowerStore->findSpecialPowerTemplate(AsciiString(n)) != nullptr; };
	// (0.4) a DisplayName whose text is empty is not accepted (INI::parseAndTranslateLabel): left out (a label the string
	// table has not got is: its text says so)
	// (R11.1) whether the string file has the label (fetch gives "MISSING: ..." for one it has not: not empty)
	opt.hasText = [](const char *label) {
		if (!TheGameText)
			return true;
		Bool exists = FALSE;
		const UnicodeString text = TheGameText->fetch(label, &exists);
		return exists != FALSE && (!Sage::sage2PathsOn() || !text.isEmpty());
	};
	opt.all = [mgr](const char *type)
	{
		std::vector<const Sage::Asset *> out;
		if (mgr)
			for (const Sage::Asset *a : mgr->database().all(Sage::hash(type)))
				out.push_back(mgr->find(a->typeId, a->instanceId));
		return out;
	};
	return opt;
}

/// (R6.3) the imported command buttons and sets, kept: the control bar may come later or be made anew
struct CommandIni
{
	std::string name, text;
	std::vector<Sage::BinaryCommandButtonItem> binaryButtons;
	std::vector<Sage::BinaryCommandSetItem> binarySets;
	bool loaded;
};
static std::vector<CommandIni> g_commandIni;

void RA3Game::importCommands(bool all)
{
	if (!TheControlBar)
		return;
	for (CommandIni &c : g_commandIni)
		if (all || !c.loaded)
		{
			c.loaded = true;
			try
			{
				if (!c.binaryButtons.empty() || !c.binarySets.empty())
					SageBinaryBinder::bindCommands(c.binaryButtons, c.binarySets);
				loadIni(c.name, c.text);
			}
			catch (INIException &e)
			{
				say("%s: the engine did not accept the command buttons: %s", c.name.c_str(), e.mFailureMessage ? e.mFailureMessage : "?");
				fprintf(stderr, "%s", c.text.c_str());
			}
			catch (...)
			{
				say("%s: the engine did not accept the command buttons", c.name.c_str());
				fprintf(stderr, "%s", c.text.c_str());
			}
		}
}

/// imports one RA3 GameObject (and what it uses) as engine definitions; verbose: report it
// OpenCNC (rules 4 data, E204 12-08, the damage leftovers 8f-1: VET_PROJECTILE) one projectile object alone (Sage::importProjectile: as a
// weapon's ProjectileNugget makes it) and what it uses, loaded in importOne's order: the weapons' veteran projectiles, last (prepareMap)
static bool importProjectileOne(const std::string &name, Sage::ImportOptions &opt, std::set<std::string> &done, SageAssetManager *mgr = TheSageAssetManager)
{
	const Sage::Asset *a = mgr ? mgr->find("GameObject", name.c_str()) : nullptr;
	Sage::ImportResult r;
	if (!a || !Sage::importProjectile(*a, opt, done, r))
	{
		say("%s: not imported (a veteran projectile)", name.c_str());
		return false;
	}
	try
	{
		SageBinaryBinder::bindUpgrades(r);
		SageBinaryBinder::bindSpecialPowers(r, opt);
		SageBinaryBinder::bindFXLists(r);
		SageBinaryBinder::bindArmors(r);
		loadIni("RA3:" + name + ".armor", r.armorIni);
		SageBinaryBinder::bindLocomotors(r, opt);
		SageBinaryBinder::bindWeapons(r);
		loadIni("RA3:" + name + ".weapon", r.weaponIni);
		SageBinaryBinder::bindProjectiles(r);
		loadIni("RA3:" + name + ".projectile", r.projectileIni);
		SageBinaryBinder::bindOCLs(r);
		SageBinaryBinder::bindCreatedObjects(r);
		loadIni("RA3:" + name + ".created", r.createdIni);
		SageBinaryBinder::bindObjects(r);
		loadIni("RA3:" + name + ".object", r.objectIni);
	}
	catch (...)
	{
		say("%s: the engine did not accept the imported definition (a veteran projectile)", name.c_str());
		return false;
	}
	return true;
}

// OpenCNC (rules 4 data, E220 12-08, the 10' leftovers 10'-e WEAPON_NONUGGET: WPN-NONUGGET-1) one weapon alone (Sage::importWeapon) and what it
// uses, loaded in importOne's order: the weapons the computer's power records name that no object made, last (prepareMap)
static bool importWeaponOne(const std::string &name, Sage::ImportOptions &opt, std::set<std::string> &done, SageAssetManager *mgr = TheSageAssetManager)
{
	const Sage::Asset *a = mgr ? mgr->find("WeaponTemplate", name.c_str()) : nullptr;
	Sage::ImportResult r;
	if (!a || !Sage::importWeapon(*a, opt, done, r))
	{
		say("%s: not imported (a computer's power weapon)", name.c_str());
		return false;
	}
	try
	{
		SageBinaryBinder::bindUpgrades(r);
		SageBinaryBinder::bindSpecialPowers(r, opt);
		SageBinaryBinder::bindFXLists(r);
		SageBinaryBinder::bindArmors(r);
		loadIni("RA3:" + name + ".armor", r.armorIni);
		SageBinaryBinder::bindLocomotors(r, opt);
		SageBinaryBinder::bindWeapons(r);
		loadIni("RA3:" + name + ".weapon", r.weaponIni);
		SageBinaryBinder::bindProjectiles(r);
		loadIni("RA3:" + name + ".projectile", r.projectileIni);
		SageBinaryBinder::bindOCLs(r);
		SageBinaryBinder::bindCreatedObjects(r);
		loadIni("RA3:" + name + ".created", r.createdIni);
		SageBinaryBinder::bindObjects(r);
		loadIni("RA3:" + name + ".object", r.objectIni);
	}
	catch (...)
	{
		say("%s: the engine did not accept the imported definition (a computer's power weapon)", name.c_str());
		return false;
	}
	return true;
}

/// the GameObjects imported by importOne and the content hash of the data each was made from (a map's own objects: two maps can
/// have different ones of the same name)
struct ImportedFrom
{
	SageAssetManager *mgr;
	uint32_t typeId, instanceId, instanceHash;
};
static std::vector<ImportedFrom> g_importedFrom;

static bool importOne(const std::string &name, Sage::ImportOptions &opt, std::set<std::string> &done, bool verbose, SageAssetManager *mgr = TheSageAssetManager)
{
	const Sage::Asset *a = mgr ? mgr->find("GameObject", name.c_str()) : nullptr;
	if (!a)
	{
		say("GameObject:%s not found", name.c_str());
		return false;
	}
	Sage::ImportResult r;
	if (!Sage::importGameObject(*a, opt, done, r))
	{
		for (const std::string &n : r.notes)
			say("%s", n.c_str());
		say("%s: not imported", name.c_str());
		return false;
	}
	g_importedFrom.push_back({ mgr, a->typeId, a->instanceId, a->instanceHash });
	// (a test aid) GGC_RA3_INI_DUMP=<part of a name>: the INI the importer made for such objects, in the log
	static const char *iniDump = getenv("GGC_RA3_INI_DUMP");
	if (iniDump && *iniDump)
	{
		// (the object's definition wherever it was made: on its own or as one another uses)
		const std::string all = r.createdIni + r.objectIni;
		const size_t at = all.find(std::string("Object ") + iniDump + "\n");
		if (at != std::string::npos)
		{
			const size_t end = all.find("\nObject ", at + 1);
			fprintf(stderr, "[ra3ini] (with %s)\n%s\n", name.c_str(), all.substr(at, end == std::string::npos ? std::string::npos : end - at).c_str());
			fflush(stderr);
			// (test10) and the locomotors named after it
			for (size_t p = r.locomotorIni.find("Locomotor "); p != std::string::npos; p = r.locomotorIni.find("Locomotor ", p + 1))
			{
				const size_t eol = r.locomotorIni.find('\n', p);
				if ((p > 0 && r.locomotorIni[p - 1] != '\n') || r.locomotorIni.substr(p, eol - p).find(iniDump) == std::string::npos)
					continue;
				const size_t stop = r.locomotorIni.find("\nEnd", p);
				fprintf(stderr, "[ra3ini] (locomotor)\n%s\nEnd\n", r.locomotorIni.substr(p, stop == std::string::npos ? std::string::npos : stop - p).c_str());
			}
			fflush(stderr);
		}
	}
	// (which part the engine did not accept, for the message)
	const char *part = "";
	auto load = [&name, &part](const char *what, const std::string &text) {
		part = what;
		loadIni("RA3:" + name + "." + what, text);
	};
	try
	{
		part = "upgrade";
		SageBinaryBinder::bindUpgrades(r);
		part = "specialpower";
		SageBinaryBinder::bindSpecialPowers(r, opt);
		part = "fx";
		SageBinaryBinder::bindFXLists(r);
		part = "armor";
		SageBinaryBinder::bindArmors(r);
		part = "locomotor";
		SageBinaryBinder::bindLocomotors(r, opt);
		part = "weapon";
		SageBinaryBinder::bindWeapons(r);
		load("weapon", r.weaponIni);
		part = "projectile";
		SageBinaryBinder::bindProjectiles(r);
		load("projectile", r.projectileIni);
		// (R5.11: the OCLs before the objects they make, which may use them in turn when they die: a falling aircraft's wreck;
		// an OCL names its objects, found when it runs)
		part = "ocl";
		SageBinaryBinder::bindOCLs(r);
		part = "created";
		SageBinaryBinder::bindCreatedObjects(r);
		load("created", r.createdIni);
		part = "object";
		SageBinaryBinder::bindObjects(r);
		load("object", r.objectIni);
		part = "command";
		// (R6.3: the command buttons name objects, which must be there; the control bar holds them, there once the game
		// client is: RA3Game::importCommands)
		if (!r.commandIni.empty() || !r.binaryCommandButtons.empty() || !r.binaryCommandSets.empty())
		{
			CommandIni cmdEntry;
			cmdEntry.name = "RA3:" + name + ".command";
			cmdEntry.text = r.commandIni;
			cmdEntry.binaryButtons = std::move(r.binaryCommandButtons);
			cmdEntry.binarySets = std::move(r.binaryCommandSets);
			cmdEntry.loaded = false;
			g_commandIni.push_back(std::move(cmdEntry));
			if (TheControlBar)
				RA3Game::importCommands();
		}
	}
	catch (INIException &e)
	{
		say("%s: the engine did not accept the imported definition (%s): %s", name.c_str(), part,
		    e.mFailureMessage ? e.mFailureMessage : "?");
		dump(r);
		return false;
	}
	catch (...)
	{
		say("%s: the engine did not accept the imported definition (%s)", name.c_str(), part);
		dump(r);
		return false;
	}
	// (R11.1) what it left out, for the gap log: each item its object's (the main one's, a projectile's, a made one's)
	if (RA3Game::gapLogging())
	{
		std::map<std::string, std::vector<std::string> > byOwner;
		size_t mark = 0;
		std::string owner = Sage::objectName(name);
		for (size_t i = 0; i < r.skipped.size(); ++i)
		{
			while (mark < r.skippedOwners.size() && r.skippedOwners[mark].first <= i)
			{
				owner = r.skippedOwners[mark].second.empty() ? Sage::objectName(name) : r.skippedOwners[mark].second;
				++mark;
			}
			byOwner[owner].push_back(r.skipped[i]);
		}
		for (const auto &e : byOwner)
			RA3Game::gapTemplate(e.first, e.second);
	}
	if (!verbose && !TheGlobalData->m_ra3Test)
		return true;
	say("imported %s (%u modules and fields left out)", a->name, (unsigned)r.skipped.size());
	for (const std::string &n : r.notes)
		say("  note: %s", n.c_str());
	if (TheGlobalData->m_ra3Test)
	{
		say("definition:");
		dump(r);
		std::string skipped;
		for (const std::string &n : r.skipped)
			skipped += "  " + n + "\n";
		say("left out:\n%s", skipped.c_str());
	}
	return true;
}

/// RA3_UNIT_REPORT: what Red Alert 3's data says about every multiplayer unit and building of the three
/// factions (their GameObjects under allied|soviet|japan/units|structures), one "[ra3unit] <JSON>" line each,
/// then the armors they use ("[ra3armor] <JSON>"): R5's reference values (tools/ra3/units.py reads them).
/// RA3_UNIT_REPORT=exit: quit right after it.
static void reportUnits()
{
	Sage::ImportOptions opt = importOptions();
	std::vector<const Sage::Asset *> armors;
	unsigned count = 0;
	for (const Sage::Asset *a : TheSageAssetManager->database().all(Sage::hash("GameObject")))
	{
		std::string src = a->source ? a->source : "";
		for (char &c : src)
			c = (char)tolower((unsigned char)c);
		std::replace(src.begin(), src.end(), '\\', '/');
		bool wanted = false;
		for (const char *side : {"allied/", "soviet/", "japan/"})
			for (const char *group : {"units/", "structures/"})
				wanted |= src.find(std::string(side) + group) != std::string::npos;
		if (!wanted || src.find("ep1/") != std::string::npos)
			continue;
		fprintf(stderr, "[ra3unit] %s\n", Sage::unitFacts(*a, opt, armors).c_str());
		++count;
	}
	for (const Sage::Asset *a : armors)
		fprintf(stderr, "[ra3armor] %s\n", Sage::armorFacts(*a).c_str());
	fflush(stderr);
	say("unit report: %u units, %u armors", count, (unsigned)armors.size());
}


void RA3Game::importGameData()
{
	if (!TheSageAssetManager || !TheGlobalData->m_ra3Only)
		return;
	// (multi-game 0.2) Command & Conquer 3 and Kane's Wrath keep their factions in an INI file of the engine's own format,
	// RefPack-compressed in the archives
	const bool iniFactions = Sage::currentGame() == Sage::Game::TiberiumWars || Sage::currentGame() == Sage::Game::KanesWrath;
	std::string playerTemplateIni, gameDataIni, mouseIni;
	if (iniFactions)
	{
		GameArchiveFiles files;
		if (!Sage::readGameIni(files, "data\\ini\\playertemplate.ini", playerTemplateIni))
			say("game data: %s has no data\\ini\\playertemplate.ini (no factions)", Sage::gameName(Sage::currentGame()));
		// (1.1.5) and their camera in the GameData block of gamedata.ini (default\gamedata.ini's first; the archives' only:
		// RA3Base has a GameData.ini of the engine's)
		std::string text;
		if (Sage::readGameIni(files, "data\\ini\\default\\gamedata.ini", text))
			gameDataIni = text + "\n";
		if (Sage::readGameIni(files, "data\\ini\\gamedata.ini", text))
			gameDataIni += text;
		Sage::readGameIni(files, "data\\ini\\mouse.ini", mouseIni);
	}
	// the game's settings assets (Common/SageSettings): the units', the camera's, the lobby's, the players' colours...
	SageSettings::loadAll(TheSageAssetManager);
	Sage::GameDataIni gd;
	Sage::writeGameDataIni(TheSageAssetManager->database(),
	                       [](const char *type, uint32_t id) { return TheSageAssetManager->find(Sage::hash(type), id); }, gd,
	                       iniFactions ? &playerTemplateIni : nullptr, iniFactions ? &gameDataIni : nullptr,
	                       (iniFactions && !mouseIni.empty()) ? &mouseIni : nullptr);
	for (const std::string &n : gd.notes)
		say("game data: %s", n.c_str());
	SageUnitAISettings::get().setFromGameDataIni(gd.gameData);
	if (!SageCameraSettings::get().isLoaded())
	{
		SageCameraSettings::get().setFromGameDataIni(gd.camera);
		SageCameraSettings::get().applyToEngine();
	}
	// the factions: Red Alert 3's and Uprising's from their PlayerTemplate assets, the other games' as INI blocks
	if (Sage::isRedAlert3Family())
	{
		RA3PlayerTemplate::EngineFactions made;
		RA3PlayerTemplate::makeEngineFactions(TheSageAssetManager, made);
		for (const std::string &n : made.notes)
			say("game data: %s", n.c_str());
		gd.startingBuildings = made.startingBuildings;
		gd.spellBooks = made.spellBooks;
		gd.startMoney = made.startMoney;
	}
	else if (!gd.startMoney && iniFactions)
		gd.startMoney = (unsigned)SageMultiplayerSettings::get().m_initialCreditsMedium;	// (their factions have none)
	if (gd.startMoney && TheMultiplayerSettings)
	{
		Money money;
		money.setStartingCash(gd.startMoney);
		TheMultiplayerSettings->addStartingMoneyChoice(money, TRUE);
	}
	const char *part = "sciences";
	try
	{
		// (R6.7) C&C3 / KW only: sciences and ranks before factions; RA3/Uprising uses standalone Stage 2 stores
		if (!gd.sciences.empty())
		{
			part = "sciences";
			loadIni("RA3:sciences", gd.sciences);
		}
		if (!gd.ranks.empty())
		{
			part = "ranks";
			loadIni("RA3:ranks", gd.ranks);
		}
		part = "playertemplates";
		loadIni("RA3:playertemplates", gd.playerTemplates);
	}
	catch (INIException &e)
	{
		say("game data: the engine did not accept the definitions (%s): %s", part, e.mFailureMessage ? e.mFailureMessage : "?");
		fprintf(stderr, "%s%s%s", gd.sciences.c_str(), gd.ranks.c_str(), gd.playerTemplates.c_str());
		return;
	}
	catch (...)
	{
		say("game data: the engine did not accept the definitions (%s)", part);
		fprintf(stderr, "%s%s%s", gd.sciences.c_str(), gd.ranks.c_str(), gd.playerTemplates.c_str());
		return;
	}
	// (R7.7) 12 players need 12 colours: after Red Alert 3's own seven
	if (TheMultiplayerSettings)
		TheMultiplayerSettings->addExtraPlayerColors();
	g_startingBuildings = gd.startingBuildings;
	g_spellBooks = gd.spellBooks;
	const unsigned protocols = (unsigned)TheSageAssetManager->database().all(Sage::hash("PlayerTech")).size();
	const unsigned ranks = (unsigned)TheSageAssetManager->database().all(Sage::hash("PlayerTechRank")).size();
	say("game data: %u secret protocols, %u ranks, %u spell books", protocols, ranks, (unsigned)g_spellBooks.size());
	g_mouseIni = gd.mouse;
	if (SageCameraSettings::get().isLoaded())
		say("game data: camera: height %.0f..%.0f, pitch %.1f, yaw %.1f, adjust speed %.2f", TheGlobalData->m_minCameraHeight,
		    TheGlobalData->m_maxCameraHeight, TheGlobalData->m_cameraPitch, TheGlobalData->m_cameraYaw, TheGlobalData->m_cameraAdjustSpeed);
	// (R10.2) RA3_CAMERA=<pitch>,<max height>: the view's settings instead of Red Alert 3's (for comparing pictures)
	if (const char *cam = getenv("RA3_CAMERA"))
	{
		float pitch = 0, height = 0;
		if (sscanf(cam, "%f,%f", &pitch, &height) >= 1)
		{
			GlobalData &g = *TheWritableGlobalData;
			if (pitch > 0)
				g.m_cameraPitch = pitch;
			if (height > 0)
				g.m_maxCameraHeight = g.m_cameraHeight = height;
			say("camera (RA3_CAMERA): pitch %.1f, height %.0f", g.m_cameraPitch, g.m_maxCameraHeight);
		}
	}
	RA3GlobalSettings1C::loadFromDatabase();
	RA3CampaignData5::loadFromDatabase();
	RA3TacticalUIData::reset();
	RA3VisualSettings6::reset();
	RA3AudioSettings4::reset();
	RA3CampaignData5::reset();
	say("game data: factions, colours, multiplayer and camera settings from %s (%u starting buildings%s); low power"
	    " production speed %.2f..%.2f, sell %.0f%%", Sage::gameName(Sage::currentGame()),
	    (unsigned)g_startingBuildings.size(), SageCameraSettings::get().isLoaded() ? "" : "; no CameraSettings",
	    TheGlobalData->m_MinLowEnergyProductionSpeed, TheGlobalData->m_MaxLowEnergyProductionSpeed, TheGlobalData->m_sellPercentage * 100);
	if (TheRauAssetManager != nullptr && Sage::isDualRauMode())
	{
		Sage::ScopedGame sg(TheRauAssetManager->game());
		// (its settings assets are not read: one game's at a time, the first's)
		RA3PlayerTemplate::EngineFactions made;
		RA3PlayerTemplate::makeEngineFactions(TheRauAssetManager, made);
		for (const std::string &n : made.notes)
			say("game data (RAU): %s", n.c_str());
		g_rauStartingBuildings = made.startingBuildings;
		g_rauSpellBooks = made.spellBooks;
		say("game data (dual RAU): %u secret protocols, %u starting buildings, %u spell books",
		    (unsigned)TheRauAssetManager->database().all(Sage::hash("PlayerTech")).size(), (unsigned)g_rauStartingBuildings.size(),
		    (unsigned)g_rauSpellBooks.size());
	}
	// RA3_ATTRIBUTE_REPORT: every AttributeModifier, one "[ra3attribute] <JSON>" line each (R5.4)
	if (getenv("RA3_ATTRIBUTE_REPORT"))
	{
		unsigned count = 0;
		for (const Sage::Asset *a : TheSageAssetManager->database().all(Sage::hash("AttributeModifier")))
		{
			fprintf(stderr, "[ra3attribute] %s\n", Sage::attributeModifierFacts(*a).c_str());
			++count;
		}
		fflush(stderr);
		say("attribute report: %u modifiers", count);
	}
	if (const char *units = getenv("RA3_UNIT_REPORT"))
	{
		reportUnits();
		if (strcmp(units, "exit") == 0)
			_exit(0);	// (nothing else wanted: the report is all; no shutdown)
	}
}

void RA3Game::importAIData()
{
	if (!TheAI || !TheGlobalData->m_ra3Only)
		return;
	if (!SageAIDataSettings::get().isLoaded())
	{
		SageAIDataSettings::get().syncFromEngine();
		return;
	}
	SageAIDataSettings::get().applyToEngine();
	say("AI data from %s (guard chase %u frames, retaliation %.0f)", Sage::gameName(Sage::currentGame()),
	    TheAI->getAiData()->m_guardChaseUnitFrames, TheAI->getAiData()->m_maxRetaliateDistance);
}

void RA3Game::importMouse()
{
	if (!TheMouse || !TheGlobalData->m_ra3Only || g_mouseIni.empty())
		return;
	try
	{
		loadIni("RA3:mouse", g_mouseIni);
	}
	catch (...)
	{
		say("mouse: the engine did not accept its settings and cursors");
		fprintf(stderr, "%s", g_mouseIni.c_str());
	}
}

extern void (*TheObjectJumpWatch)(const Object *obj, const Coord3D &from);
extern Real TheObjectJumpDistance;

void RA3Game::importAudio()
{
	if (!TheSageAssetManager || !TheAudio)
		return;
	// (R5.12) which sounds are asked for: the scenarios' "expect <unit> sound", GGC_RA3_SOUNDS=1
	TheAudioRequestObserver = &soundRequested;
	TheAudioRequestFilter = &RA3Scripts::soundAllowed;
	TheAudioLevel = &RA3Scripts::soundLevel;
	// GGC_RA3_JUMPS=<distance>: objects that move further than that in a frame (1: 100)
	if (const char *jumps = getenv("GGC_RA3_JUMPS"))
	{
		TheObjectJumpWatch = &objectJumped;
		TheObjectJumpDistance = atof(jumps) > 1 ? (Real)atof(jumps) : 100.0f;
	}
	std::vector<const Sage::Asset *> found;	// (imported after the loop: two of one name, the later one stays)
	unsigned events = 0, kept = 0, empty = 0;
	static const char *const kAudioAssetTypes[] = {
		"AudioEvent", "AudioEventOverridable",
		"Multisound", "MultisoundOverridable",
		"AmbientStream", "MP3AmbientStream",
		"DialogEvent", "MP3DialogEvent",
		"MusicTrack", "MP3MusicTrack"
	};
	for (const char *type : kAudioAssetTypes)
		for (const Sage::Asset *a : TheSageAssetManager->database().all(Sage::hash(type)))
		{
			if (TheAudio->findAudioEventInfo(a->instanceName()))
			{
				++kept;
				continue;
			}
			if (!SageAudioEventImport::hasSound(*a))
			{
				++empty;
				g_silentAudio.insert(a->instanceName());
				// GGC_RA3_AUDIO=1: why (its sound list, the references it has)
				static const bool logAudio = getenv("GGC_RA3_AUDIO") && getenv("GGC_RA3_AUDIO")[0] == '1';
				if (logAudio)
				{
					std::string refs;
					for (uint32_t i = 0; i < a->refCount && i < 6; ++i)
					{
						char b[64];
						snprintf(b, sizeof(b), " %08X:%08X%s", a->refs[i].typeId, a->refs[i].instanceId,
						         a->resolved && a->resolved[i] ? "" : "(not loaded)");
						refs += b;
					}
					say("audio event %s (%s): nothing to play; size %u, %u references%s", a->instanceName(), type, a->size,
					    a->refCount, refs.c_str());
				}
				continue;
			}
			found.push_back(a);
			++events;
		}
	for (const Sage::Asset *a : found)
		SageAudioEventImport::import(*a);
	say("audio events: %u imported, %u names the engine already has, %u without sounds", events, kept, empty);
	if (TheRauAssetManager != nullptr)
	{
		Sage::ScopedGame sg(TheRauAssetManager->game());
		std::vector<const Sage::Asset *> rauFound;
		unsigned rauEvents = 0, rauKept = 0, rauEmpty = 0;
		for (const char *type : kAudioAssetTypes)
			for (const Sage::Asset *a : TheRauAssetManager->database().all(Sage::hash(type)))
			{
				if (TheAudio->findAudioEventInfo(a->instanceName()))
				{
					++rauKept;
					continue;
				}
				if (!SageAudioEventImport::hasSound(*a))
				{
					++rauEmpty;
					continue;
				}
				rauFound.push_back(a);
				++rauEvents;
			}
		for (const Sage::Asset *a : rauFound)
			SageAudioEventImport::import(*a);
		if (!rauFound.empty())
			say("audio events (dual RAU): %u imported, %u shared with RA3, %u without sounds", rauEvents, rauKept, rauEmpty);
	}
}

void RA3Game::importEva()
{
	importEvaEvents();
}

namespace
{
void loadRA3StandaloneStoresFrom(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	Sage::ScopedGame sg(mgr->game());
	if (TheRA3ObjectFilterAssetStore)
		TheRA3ObjectFilterAssetStore->loadFromAssetManager(mgr);
	if (TheRA3AttributeModifierStore)
		TheRA3AttributeModifierStore->loadFromAssetManager(mgr);
	if (TheRA3ExperienceLevelStore)
		TheRA3ExperienceLevelStore->loadFromAssetManager(mgr);
	// (CC4 package 1) Tiberian Twilight beside Red Alert 3 brings its objects only, no faction: its player templates and
	// techs stay out
	const bool factions = !(Sage::isDualCC4Mode() && mgr == TheRauAssetManager);
	if (TheRA3PlayerTechStore && factions)
		TheRA3PlayerTechStore->loadFromAssetManager(mgr);
	if (TheRA3PlayerTechRankStore && factions)
		TheRA3PlayerTechRankStore->loadFromAssetManager(mgr);
	if (TheRA3UpgradeCenter)
		TheRA3UpgradeCenter->loadFromAssetManager(mgr);
	if (TheRA3PlayerTechUpgradeBindingStore && factions)
		TheRA3PlayerTechUpgradeBindingStore->loadFromAssetManager(mgr);
	if (TheRA3RedAlertTemplateStore && factions)
		TheRA3RedAlertTemplateStore->loadFromAssetManager(mgr);
	if (TheRA3PlayerTemplateStore && factions)
		TheRA3PlayerTemplateStore->loadFromAssetManager(mgr);
	if (TheRA3PurchasePlayerTechButtonTemplateStore && factions)
		TheRA3PurchasePlayerTechButtonTemplateStore->loadFromAssetManager(mgr);
	if (TheRA3PlayerTechStoreTemplateStore && factions)
		TheRA3PlayerTechStoreTemplateStore->loadFromAssetManager(mgr);
	if (TheRA3SpecialPowerStore)
		TheRA3SpecialPowerStore->loadFromAssetManager(mgr);
	if (TheRA3LogicCommandStore)
		TheRA3LogicCommandStore->loadFromAssetManager(mgr);
	if (TheRA3LogicCommandSetStore)
		TheRA3LogicCommandSetStore->loadFromAssetManager(mgr);
	if (TheSageFXListStore)
		TheSageFXListStore->loadFromAssetManager(mgr);
}
}

// what importObjects read in when the engine started, in its order, and where its templates and weapons begin (remakeDefinitions)
static std::vector<std::string> g_startObjects, g_rauStartObjects;
static UnsignedShort g_firstTemplateID = 0;
static size_t g_firstWeapon = 0;

static void importStartObjects()
{
	Sage::ImportOptions opt = importOptions(TheSageAssetManager);
	std::set<std::string> done;
	for (const std::string &name : g_startObjects)
		if (importOne(name, opt, done, true, TheSageAssetManager))
			g_imported.push_back(name);
	if (TheRauAssetManager != nullptr && !g_rauStartObjects.empty())
	{
		Sage::ScopedGame sg(TheRauAssetManager->game());
		Sage::ImportOptions rauOpt = importOptions(TheRauAssetManager);
		std::set<std::string> rauDone;
		for (const std::string &name : g_rauStartObjects)
			if (importOne(name, rauOpt, rauDone, true, TheRauAssetManager))
				g_imported.push_back(Sage::objectName(name));
	}
}

/** A mission's map comes with data of its own: its map.manifest has GameObjects, weapons, armors, upgrades... of the same names as
	the game's (all 27 missions and five of the lessons do; none of the skirmish maps). The assets are found so as soon as its
	streams are loaded, but the engine's definitions are made once: those of the start (the construction yards, the spell book,
	all they use) and of the maps played before stayed as they were. So when the map's data is not what the definitions were
	made from, they are all made anew, the start's in the same order; prepareMap reads in the rest. Back on a map without data of
	its own they are the game's again. GGC_RA3_MAP_DATA_OLD=1: not, as before */
static void remakeDefinitions(const std::string &map)
{
	static UnsignedInt s_madeWith = 0;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MAP_DATA_OLD");
	if ((old && old[0] == '1') || g_firstTemplateID == 0 || !TheThingFactory || !TheWeaponStore)
		return;
	std::string changed;
	UnsignedInt signature = TheSageAssetManager->mapDataSignature(&changed);
	if (TheRauAssetManager)
		signature = signature * 31u + TheRauAssetManager->mapDataSignature(&changed);
	bool same = signature == s_madeWith;
	for (size_t i = 0; same && i < g_importedFrom.size(); ++i)
	{
		const ImportedFrom &from = g_importedFrom[i];
		const Sage::Asset *now = from.mgr->database().find(from.typeId, from.instanceId);
		same = now == nullptr || now->instanceHash == from.instanceHash;
	}
	if (same)
		return;
	if (TheGameLogic && TheGameLogic->getFirstObject() != nullptr)
	{
		say("map data: %s: objects of the last game are still there, the definitions stay", map.c_str());
		return;
	}
	const DWORD start = GetTickCount();
	s_madeWith = signature;
	TheThingFactory->retireTemplates(g_firstTemplateID);
	TheWeaponStore->retireWeaponTemplates(g_firstWeapon);
	RA3WeaponTemplateStore::forgetVetProjectileNames();
	if (TheRA3LocomotorTemplateStore)
		TheRA3LocomotorTemplateStore->retireAll();
	if (TheRA3ObjectCreationListStore)
		TheRA3ObjectCreationListStore->retireAll();
	if (TheRA3ExperienceLevelStore)
		TheRA3ExperienceLevelStore->init();
	g_commandIni.clear();
	g_importedFrom.clear();
	g_imported.clear();
	RA3AI::resetData();
	loadRA3StandaloneStoresFrom(TheSageAssetManager);
	if (TheRauAssetManager)
		loadRA3StandaloneStoresFrom(TheRauAssetManager);
	importStartObjects();
	// (as GameEngine::init does once all is read: the weapons' projectiles, the objects' names)
	TheWeaponStore->postProcessLoad();
	TheThingFactory->postProcessLoad();
	const size_t count = changed.empty() ? 0 : std::count(changed.begin(), changed.end(), ' ') + 1;
	say("map data: %s: %u definitions of its own; the engine's made anew (%u start objects, %u ms)", map.c_str(), (unsigned)count,
	    (unsigned)(g_startObjects.size() + g_rauStartObjects.size()), (unsigned)(GetTickCount() - start));
	if (getenv("GGC_RA3_MAP_DATA_LOG"))
		say("map data: %s", changed.c_str());
}

/** A map can have factions of its own too (the first and ninth Allied, the first two Soviet missions, three lessons: how many
	secret protocol points a player gets). 1.12 puts a map's asset into the object the game's was made into (4A6320; a
	PlayerTemplate: 83C460) and the game's back when the map goes (4A66B0), so all that point at it have the map's. Here the
	same: the engine's factions and Red Alert 3's are filled anew in their places, before the map's players are made */
static void updateFactions()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_MAP_DATA_OLD");
	if ((old && old[0] == '1') || !Sage::isRedAlert3Family() || !TheThingFactory)
		return;
	for (SageAssetManager *mgr : { TheSageAssetManager, Sage::isDualRauMode() ? TheRauAssetManager : nullptr })
	{
		if (mgr == nullptr)
			continue;
		Sage::ScopedGame sg(mgr->game());
		RA3PlayerTemplate::EngineFactions made;
		RA3PlayerTemplate::makeEngineFactions(mgr, made, TRUE);
		if (TheRA3PlayerTemplateStore)
			TheRA3PlayerTemplateStore->loadFromAssetManager(mgr);
		Sage::ImportOptions opt = importOptions(mgr);
		std::set<std::string> done;
		for (const std::vector<std::string> *list : { &made.startingBuildings, &made.spellBooks })
			for (const std::string &name : *list)
				if (!TheThingFactory->findTemplate(Sage::objectName(name).c_str(), FALSE))
					importOne(name, opt, done, false, mgr);
	}
}

/// (a test aid) GGC_RA3_MAP_DATA_LOG=1: what the map changes, and once the map is ready the engine's objects and weapons with the
/// values such changes are mostly about: two logs can be compared
static void logDefinitions()
{
	for (const ThingTemplate *tt = TheThingFactory->firstTemplate(); tt; tt = tt->friend_getNextTemplate())
	{
		if (!RA3GameObjectTemplate::has(tt))
			continue;
		const RA3GameObjectTemplate &go = RA3GameObjectTemplate::of(tt);
		Real health = 0.0f;
		const ModuleInfo &modules = tt->getBehaviorModuleInfo();
		for (Int i = 0; i < modules.getCount(); ++i)
			if (const RA3ActiveBodyModuleData *body = dynamic_cast<const RA3ActiveBodyModuleData *>(modules.getNthData(i)))
				health = body->m_maxHealth;
		fprintf(stderr, "[ra3mapdata] object %s cost %d time %.3f vision %.1f health %.1f modules %d\n", tt->getName().str(),
		        (int)go.getResourceInfo().getBuildCost(), go.getResourceInfo().getBuildTime(), go.getVisionInfo().getVisionRange(),
		        health, (int)modules.getCount());
	}
	for (Int i = 0; TheRA3PlayerTemplateStore && i < TheRA3PlayerTemplateStore->getPlayerTemplateCount(); ++i)
	{
		const RA3PlayerTemplate *f = TheRA3PlayerTemplateStore->getNthPlayerTemplate(i);
		const PlayerTemplate *pt = ThePlayerTemplateStore->findPlayerTemplate(f->getEngineNameKey());
		fprintf(stderr, "[ra3mapdata] faction %s points %u per second %u money %u building %s engine %s color %06x\n", f->getEngineName().str(),
		        f->getInitialTechPoints(), f->getTechRankPointsPerSecond(), f->getDefaultStartingMoney(), f->getStartingBuilding().str(),
		        pt ? pt->getStartingBuilding().str() : "-", pt ? (unsigned)pt->getPreferredColor()->getAsInt() & 0xffffff : 0);
	}
	if (TheWeaponStore)
		say("map data: %d weapons without their projectile", (int)TheWeaponStore->countUnresolvedProjectiles());
}

void RA3Game::importObjects()
{
	if (TheThingFactory && TheWeaponStore)
	{
		g_firstTemplateID = TheThingFactory->friend_getNextTemplateID();
		g_firstWeapon = TheWeaponStore->getWeaponTemplateCount();
	}
	if (TheSageAssetManager)
	{
		static bool s_standaloneStoresLoaded = false;
		if (!s_standaloneStoresLoaded)
		{
			s_standaloneStoresLoaded = true;
			loadRA3StandaloneStoresFrom(TheSageAssetManager);
			if (TheRauAssetManager)
				loadRA3StandaloneStoresFrom(TheRauAssetManager);
		}
	}
	std::vector<std::string> names = spawnList();
	std::vector<std::string> rauNames;
	// Red Alert 3 mode: the factions' starting buildings, the players' spell books (R6.7)
	for (const std::vector<std::string> *list : {&g_startingBuildings, &g_spellBooks})
		for (const std::string &n : *list)
			if (std::find(names.begin(), names.end(), n) == names.end())
				names.push_back(n);
	for (const std::vector<std::string> *list : {&g_rauStartingBuildings, &g_rauSpellBooks})
		for (const std::string &n : *list)
			if (std::find(rauNames.begin(), rauNames.end(), n) == rauNames.end())
				rauNames.push_back(n);
	// -ra3scenario: the GameObjects it spawns (engine templates are used as they are)
	if (TheGlobalData && TheGlobalData->m_ra3Scenario.isNotEmpty() && !g_scn.loaded)
	{
		g_scn.loaded = loadScenario(TheGlobalData->m_ra3Scenario.str());
		for (const std::string &n : scenarioObjects())
			if (!findThing(n.c_str()))
			{
				if (TheRauAssetManager != nullptr && Sage::isDualEngineName(n.c_str()))
				{
					const std::string raw = Sage::dataObjectName(n.c_str());
					if (std::find(rauNames.begin(), rauNames.end(), raw) == rauNames.end())
						rauNames.push_back(raw);
				}
				else if (std::find(names.begin(), names.end(), n) == names.end())
					names.push_back(n);
			}
	}
	const char *all = GGC_LOGIC_ENV("RA3_IMPORT_ALL");
	if (names.empty() && rauNames.empty() && !all)
		return;
	if (!TheSageAssetManager)
	{
		say("-ra3spawn needs the RA3 data (-ra3game)");
		return;
	}
	g_startObjects = names;
	g_rauStartObjects = rauNames;
	importStartObjects();
	// (0.4) RA3_IMPORT_ALL=1 (=dump: with the definitions not accepted): every GameObject of the game through the importer
	// and the engine's INI, in name order; the ones the engine does not accept are reported with the part; then a
	// summary (tests: with -ra3aidump <file>, the engine quits after it)
	if (all)
	{
		Sage::ImportOptions opt = importOptions(TheSageAssetManager);
		std::set<std::string> done;
		std::vector<std::string> every;
		for (const Sage::Asset *a : TheSageAssetManager->database().all(Sage::hash("GameObject")))
			if (a->name && strncmp(a->name, "GameObject:", 11) == 0)
				every.push_back(a->name + 11);
		std::sort(every.begin(), every.end(), [](const std::string &a, const std::string &b) { return _stricmp(a.c_str(), b.c_str()) < 0; });
		every.erase(std::unique(every.begin(), every.end(), [](const std::string &a, const std::string &b) { return _stricmp(a.c_str(), b.c_str()) == 0; }),
		            every.end());
		g_quietImportFailures = strcmp(all, "dump") != 0;
		unsigned ok = 0, failed = 0, there = 0;
		for (const std::string &n : every)
		{
			if (TheThingFactory->findTemplate(Sage::objectName(n).c_str(), FALSE))
				++there;
			else if (importOne(n, opt, done, false))
				++ok;
			else
				++failed;
		}
		g_quietImportFailures = false;
		say("import all: %u GameObjects, %u imported, %u not accepted, %u there already", (unsigned)every.size(), ok, failed, there);
	}
}

bool RA3Game::ensureObjectImported(const char *name)
{
	if (!name || !name[0] || !TheSageAssetManager || !TheThingFactory)
		return false;
	if (TheThingFactory->findTemplate(Sage::objectName(name).c_str(), FALSE))
		return true;
	Sage::ImportOptions opt = importOptions(TheSageAssetManager);
	std::set<std::string> done;
	return importOne(name, opt, done, false, TheSageAssetManager);
}

AsciiString RA3Game::originalMap(const AsciiString &mapName)
{
	if (TheGameState && TheGameState->isInSaveDirectory(mapName) && TheGameState->getPristineMapName().isNotEmpty())
		return TheGameState->getPristineMapName();
	return mapName;
}

void RA3Game::loadMapAssets(const AsciiString &loadedMap)
{
	if (!TheSageAssetManager || !TheGlobalData || !TheGlobalData->m_ra3Only)
		return;
	const AsciiString mapName = originalMap(loadedMap);
	// the map's own assets: data\maps\official\<name>\map.manifest (its terrain textures are needed
	// when the terrain is read, its objects' art when they are made)
	// (a fresh string: AsciiString::set does nothing when given the string's own buffer)
	AsciiString folder;
	if (const char *slash = strrchr(mapName.str(), '\\'))
		folder.set(mapName.str(), (Int)(slash - mapName.str()));
	else
		folder = mapName;
	std::string manifestPath = folder.str();
	while (!manifestPath.empty() && (manifestPath.back() == '\\' || manifestPath.back() == '/'))
		manifestPath.pop_back();
	manifestPath += "\\map.manifest";
	TheSageAssetManager->unloadMapStreams();
	if (TheRauAssetManager)
		TheRauAssetManager->unloadMapStreams();
	SageAssetManager *mapMgr = TheSageAssetManager;
	if (TheRauAssetManager && !TheSageAssetManager->hasOwnFile(manifestPath) && TheRauAssetManager->hasOwnFile(manifestPath))
		mapMgr = TheRauAssetManager;
	SageAssetManager::setMapManager(mapMgr);
	Sage::ScopedGame sg(mapMgr->game());
	const bool isKWStrategic = Sage::kwMetaGameCoreOn() && KWMetaGame::isStrategicMapName(folder.str());
	mapMgr->loadMapStreams(folder, isKWStrategic ? "data\\metagame.manifest" : nullptr);
	if (Sage::kwMetaGameCoreOn())
		KWMetaGame::TheKWMetaGameLogic().onBeforeMapLoad(mapName);
	// OpenCNC (T1 / AssetTypeAudio.xsd): register map-local audio/dialog/music events AND apply map-level
	// AudioEventOverridable / MultisoundOverridable overrides (restoring any prior map's overrides first).
	if (TheAudio)
	{
		static std::map<std::string, AudioEventInfo *> s_mapAudioBackups;
		for (auto &kv : s_mapAudioBackups)
		{
			if (AudioEventInfo *live = TheAudio->findAudioEventInfo(kv.first.c_str()))
			{
				const AsciiString keepName = live->m_audioName;
				*live = *kv.second;
				live->m_audioName = keepName;
			}
			deleteInstance(kv.second);
		}
		s_mapAudioBackups.clear();

		static const char *const kMapAudioAssetTypes[] = {
			"AudioEvent", "AudioEventOverridable",
			"Multisound", "MultisoundOverridable",
			"AmbientStream", "MP3AmbientStream",
			"DialogEvent", "MP3DialogEvent",
			"MusicTrack", "MP3MusicTrack"
		};
		std::vector<const Sage::Asset *> mapAudio;
		unsigned added = 0, overridden = 0;
		for (const char *type : kMapAudioAssetTypes)
		{
			const bool isOverridableType = strcmp(type, "AudioEventOverridable") == 0 || strcmp(type, "MultisoundOverridable") == 0;
			for (const Sage::Asset *a : mapMgr->database().all(Sage::hash(type)))
			{
				if (a->data == nullptr || a->size == 0)
					continue;
				AudioEventInfo *existing = TheAudio->findAudioEventInfo(a->instanceName());
				if (existing && !isOverridableType)
					continue;
				if (!SageAudioEventImport::hasSound(*a))
					continue;
				if (existing)
				{
					if (s_mapAudioBackups.find(a->instanceName()) == s_mapAudioBackups.end())
					{
						AudioEventInfo *bak = newInstance(AudioEventInfo);
						*bak = *existing;
						s_mapAudioBackups[a->instanceName()] = bak;
					}
					++overridden;
				}
				else
				{
					++added;
				}
				mapAudio.push_back(a);
			}
		}
		for (const Sage::Asset *a : mapAudio)
			SageAudioEventImport::import(*a);
		if (!mapAudio.empty())
			say("map audio: %u events imported, %u overridden from %s", added, overridden, folder.str());
	}
	remakeDefinitions(folder.str());
	updateFactions();
}

void RA3Game::prepareMap(const AsciiString &mapName)
{
	if (!TheSageAssetManager || !TheGlobalData || !TheGlobalData->m_ra3Only)
		return;
	const DWORD start = GetTickCount();
	SageAssetManager *mapMgr = SageAssetManager::mapManager();
	if (mapMgr)
		loadRA3StandaloneStoresFrom(mapMgr);

	// the kinds of objects the map places that the engine does not know yet, in a fixed order (the
	// templates get their ids in this order, the same on every machine)
	std::set<std::string> wanted;
	for (MapObject *m = MapObject::getFirstMapObject(); m; m = m->getNext())
		if (!m->isWaypoint() && !m->getThingTemplate() && m->getName().isNotEmpty())
			wanted.insert(m->getName().str());
	Sage::ImportOptions opt = importOptions(TheSageAssetManager);
	Sage::ImportOptions rauOpt = TheRauAssetManager ? importOptions(TheRauAssetManager) : Sage::ImportOptions();
	std::set<std::string> done, rauDone;
	unsigned imported = 0, notFound = 0, failed = 0;
	std::string missing;
	// a map names its objects in any case ("CC_GRASS06"); the asset (and so the template) has its own
	// spelling ("CC_Grass06")
	std::map<std::string, std::string> spelling;
	{
		Sage::ScopedGame sg(mapMgr->game());
		Sage::ImportOptions &mOpt = (mapMgr == TheRauAssetManager) ? rauOpt : opt;
		std::set<std::string> &mDone = (mapMgr == TheRauAssetManager) ? rauDone : done;
		for (const std::string &name : wanted)
		{
			const Sage::Asset *a = mapMgr->find("GameObject", name.c_str());
			if (!a)
			{
				++notFound;
				missing += " " + name;
				continue;
			}
			const std::string own = a->instanceName();
			const std::string engOwn = Sage::objectName(own);
			spelling[name] = engOwn;
			if (TheThingFactory->findTemplate(engOwn.c_str(), FALSE))
				continue;
			if (importOne(own, mOpt, mDone, false, mapMgr))
				++imported;
			else
				++failed;
		}
	}
	// and give the map objects their templates
	unsigned resolved = 0, unresolved = 0;
	for (MapObject *m = MapObject::getFirstMapObject(); m; m = m->getNext())
		if (!m->isWaypoint() && !m->getThingTemplate() && m->getName().isNotEmpty())
		{
			std::map<std::string, std::string>::const_iterator sp = spelling.find(m->getName().str());
			const ThingTemplate *t = sp != spelling.end() ? TheThingFactory->findTemplate(sp->second.c_str(), FALSE) : nullptr;
			if (t)
			{
				m->setThingTemplate(t);
				++resolved;
			}
			else
				++unresolved;
		}
	// (R6.9 (4)) a scenario's objects that only the map's streams have (the tech buildings this map does not place)
	if (g_scn.loaded)
	{
		Sage::ScopedGame sg(mapMgr->game());
		Sage::ImportOptions &mOpt = (mapMgr == TheRauAssetManager) ? rauOpt : opt;
		std::set<std::string> &mDone = (mapMgr == TheRauAssetManager) ? rauDone : done;
		for (const std::string &n : scenarioObjects())
		{
			const std::string raw = Sage::dataObjectName(n.c_str());
			if (!findThing(n.c_str()) && mapMgr->find("GameObject", raw.c_str()))
			{
				if (importOne(raw, mOpt, mDone, true, mapMgr))
					++imported;
				else
					++failed;
			}
		}
	}
	auto importEngineSet = [&](const std::set<std::string> &engineNames, bool projectileOnly) -> unsigned
	{
		unsigned count = 0;
		std::set<std::string> primaryRaw, rauRaw;
		for (const std::string &eng : engineNames)
		{
			if (TheThingFactory->findTemplate(eng.c_str(), FALSE))
				continue;
			if (TheRauAssetManager && Sage::isDualEngineName(eng.c_str()))
				rauRaw.insert(Sage::dataObjectName(eng.c_str()));
			else
				primaryRaw.insert(Sage::dataObjectName(eng.c_str()));
		}
		for (const std::string &n : primaryRaw)
			if (TheSageAssetManager->find("GameObject", n.c_str()))
				if (projectileOnly ? importProjectileOne(n, opt, done, TheSageAssetManager) : importOne(n, opt, done, false, TheSageAssetManager))
					++count;
		if (TheRauAssetManager && !rauRaw.empty())
		{
			Sage::ScopedGame sg(TheRauAssetManager->game());
			for (const std::string &n : rauRaw)
				if (TheRauAssetManager->find("GameObject", n.c_str()))
					if (projectileOnly ? importProjectileOne(n, rauOpt, rauDone, TheRauAssetManager) : importOne(n, rauOpt, rauDone, false, TheRauAssetManager))
						++count;
		}
		return count;
	};
	// (R11.3) the flag at a selected building's rally point (drawn only: hud/selection.lua), last (the others' template
	// numbers stay as they were)
	if (!TheThingFactory->findTemplate(Sage::objectName("RallyPointMarker").c_str(), FALSE) &&
	    TheSageAssetManager->find("GameObject", "RallyPointMarker"))
		importOne("RallyPointMarker", opt, done, false, TheSageAssetManager);
	// (rules 4, base package 1 / M-43) what the placement hints show (the AssistedPlacementInfoBehaviors' HintDisplayObjects not
	// there yet: NeutralRefineryPlacementHint; drawn only, RA3PlacementAssist), last too; GGC_RA3_ASSIST_PLACE_OLD=1: not
	if (!(GGC_LOGIC_ENV("GGC_RA3_ASSIST_PLACE_OLD") && GGC_LOGIC_ENV("GGC_RA3_ASSIST_PLACE_OLD")[0] == '1'))
	{
		std::set<std::string> shown;
		for (const ThingTemplate *tt = TheThingFactory->firstTemplate(); tt; tt = tt->friend_getNextTemplate())
		{
			if (const RA3AssistedPlacementInfoBehaviorModuleData *info = RA3AssistedPlacementInfoBehavior::dataOf(tt))
				for (const RA3AssistedPlacementInfoBehaviorModuleData::HintObject &h : info->m_hints)
					if (h.displayObject.isNotEmpty() && h.displayObject != "-" && !TheThingFactory->findTemplate(h.displayObject, FALSE))
						shown.insert(h.displayObject.str());
		}
		importEngineSet(shown, false);
	}
	// the marker at each picked place of a power that has several (its button's TargetMarkerTemplate; drawn only: game.powerMarkers)
	if (!TheThingFactory->findTemplate(Sage::objectName("PlayerPowerTargetMarker").c_str(), FALSE) &&
	    TheSageAssetManager->find("GameObject", "PlayerPowerTargetMarker"))
		importOne("PlayerPowerTargetMarker", opt, done, false, TheSageAssetManager);
	// OpenCNC (rules 4 data, E48 11-27, M-31) the buildings' debris objects (RA3BuildingDestruction's RA3Debris: what a piece
	// makes when it breaks) the engine has not got yet, last too: the others' template numbers stay as they were (the
	// computers' save state, in the CRC, names templates by their numbers; e48b2b5: imported with their buildings they moved
	// the later ones' and o differed from h). GGC_RA3_BUILDING_DEBRIS_OLD=1: not (no debris then)
	if (!(GGC_LOGIC_ENV("GGC_RA3_BUILDING_DEBRIS_OLD") && GGC_LOGIC_ENV("GGC_RA3_BUILDING_DEBRIS_OLD")[0] == '1'))
	{
		std::set<std::string> debris;
		for (const ThingTemplate *tt = TheThingFactory->firstTemplate(); tt; tt = tt->friend_getNextTemplate())
			for (const AsciiString &n : RA3BuildingDestruction::debrisObjectsOf(tt))
				if (!TheThingFactory->findTemplate(n, FALSE))
					debris.insert(n.str());
		importEngineSet(debris, false);
	}
	// OpenCNC (rules 4 data, E82 11-29, MT-9) what the ore dumps make (RA3MonitorConditionUpdate's LaterObject: the Japanese
	// miners' DroppedOrePile) that the engine has not got yet, last too, as the debris above (the others' template numbers stay).
	// GGC_RA3_DUMP_ORE_OLD=1: not (nor the module)
	if (!(GGC_LOGIC_ENV("GGC_RA3_DUMP_ORE_OLD") && GGC_LOGIC_ENV("GGC_RA3_DUMP_ORE_OLD")[0] == '1'))
	{
		std::set<std::string> later;
		for (const ThingTemplate *tt = TheThingFactory->firstTemplate(); tt; tt = tt->friend_getNextTemplate())
			for (const AsciiString &n : RA3MonitorConditionUpdate::laterObjectsOf(tt))
				if (!TheThingFactory->findTemplate(n, FALSE))
					later.insert(n.str());
		importEngineSet(later, false);
	}
	// OpenCNC (rules 4 data, E128 12-01, OC-1) what the OCL nuggets kept for rules 4 make (RA3OrdersR4Only: the rising balloon)
	// that the engine has not got yet, last too, as the debris above (the others' template numbers stay). GGC_RA3_OCL_MOVE_OLD=1:
	// none (the importer drops those nuggets, as before)
	if (TheRA3ObjectCreationListStore)
	{
		std::vector<AsciiString> names;
		TheRA3ObjectCreationListStore->laterObjects(names);
		std::set<std::string> later;
		for (const AsciiString &n : names)
			if (!TheThingFactory->findTemplate(n, FALSE))
				later.insert(n.str());
		importEngineSet(later, false);
	}
	// OpenCNC (rules 4 data, E146 12-04, r45 2.1) what the chrono stores put on what they store (RA3StoreObjectsSpecialPower's RA3TargetMarker:
	// the Chrono Swap's ChronoTargetMarker) that the engine has not got yet, last too, as the debris above (the others' template numbers
	// stay). GGC_RA3_PP_CHRONOMARKER_OLD=1 or GGC_RA3_PP_CHRONOTIME_OLD=1: not (no markers then)
	if (!(GGC_LOGIC_ENV("GGC_RA3_PP_CHRONOMARKER_OLD") && GGC_LOGIC_ENV("GGC_RA3_PP_CHRONOMARKER_OLD")[0] == '1') &&
		!(GGC_LOGIC_ENV("GGC_RA3_PP_CHRONOTIME_OLD") && GGC_LOGIC_ENV("GGC_RA3_PP_CHRONOTIME_OLD")[0] == '1'))
	{
		std::set<std::string> later;
		for (const ThingTemplate *tt = TheThingFactory->firstTemplate(); tt; tt = tt->friend_getNextTemplate())
		{
			for (const AsciiString &n : RA3StoreObjectsSpecialPower::markerObjectsOf(tt))
				if (!TheThingFactory->findTemplate(n, FALSE))
					later.insert(n.str());
		}
		importEngineSet(later, false);
	}
	// OpenCNC (rules 4 data, E204 12-08, the damage leftovers 8f-1: VET_PROJECTILE) the weapons' veteran projectiles (RA3VetProjectile) the
	// engine has not got yet, last too, as the debris above (the others' template numbers stay). GGC_RA3_VET_PROJECTILE_OLD=1: none (nor
	// the lines: the importer writes them only when it is not 1)
	if (!(GGC_LOGIC_ENV("GGC_RA3_VET_PROJECTILE_OLD") && GGC_LOGIC_ENV("GGC_RA3_VET_PROJECTILE_OLD")[0] == '1'))
	{
		std::set<std::string> later;
		for (const AsciiString &n : RA3WeaponTemplate::ra3VetProjectileNames())
			if (!TheThingFactory->findTemplate(n, FALSE))
				later.insert(n.str());
		importEngineSet(later, true);
	}
	// OpenCNC (rules 4 data, E220 12-08, the 10' leftovers 10'-e WEAPON_NONUGGET: WPN-NONUGGET-1, E198 e198dg1; 898BF0 asks for its record's
	// SpecialPowerWeapon (+160), E1, the data's records name one each, E2) the weapons the computer's power records name (LogicCommand
	// AISpecialPowerInfo SpecialPowerWeapon) that no object made (the magnetic satellite's MagneticSatelliteWeaponLvl1..3: no nugget, named
	// only there), last too, as the debris above (the others' numbers stay), in a Red Alert 3 game of rules 4 only (OpenCNCRules is set
	// before prepareMap: GameLogic::startNewGame). GGC_RA3_WEAPON_NONUGGET_OLD=1: none (the records' weapon stays null, as before)
	if (TheWeaponStore && RA3Pathfinder::ra3Rules4Game() &&
		!(GGC_LOGIC_ENV("GGC_RA3_WEAPON_NONUGGET_OLD") && GGC_LOGIC_ENV("GGC_RA3_WEAPON_NONUGGET_OLD")[0] == '1'))
	{
		auto importPowerWeapons = [&](SageAssetManager *mgr, Sage::ImportOptions &wOpt, std::set<std::string> &wDone)
		{
			if (!mgr)
				return;
			Sage::ScopedGame sg(mgr->game());
			std::set<std::string> later;
			for (const Sage::XmlView &cv : RA3AI::all("LogicCommand"))
			{
				const Sage::XmlView info = cv.child("AISpecialPowerInfo");
				const Sage::XmlView w = info.valid() ? info.child("SpecialPowerWeapon") : Sage::XmlView();
				const Sage::Asset *wa = w.valid() ? w.ref("Weapon") : nullptr;
				if (wa && !TheWeaponStore->findWeaponTemplate(AsciiString((Sage::definitionPrefix() + wa->instanceName()).c_str())))
					later.insert(wa->instanceName());
			}
			std::string names;
			unsigned ok = 0;
			for (const std::string &n : later)
				if (importWeaponOne(n, wOpt, wDone, mgr))
				{
					++ok;
					names += " " + n;
				}
			if (!later.empty())
				fprintf(stderr, "[ra3weapon] the computer's power weapons no object made: %u of %u imported:%s\n", ok, (unsigned)later.size(),
						names.c_str());
		};
		importPowerWeapons(TheSageAssetManager, opt, done);
		if (TheRauAssetManager)
			importPowerWeapons(TheRauAssetManager, rauOpt, rauDone);
	}
	// OpenCNC (rules 4 data, E224 12-11, the third cycle's L1 SQUEEZE_KILL: R49-08, R49A-32; 7DDB60 makes a real object of ArmTemplate for
	// each record, E1) the magnetic singularity's arms (RA3SqueezeFlingUpdate's RA3ArmTemplate: SovietTeslaSingularity) the engine has not
	// got yet, last too, as the debris above (the others' template numbers stay), in a Red Alert 3 game of rules 4 only (rules 3 and =1
	// never make one). GGC_RA3_SQUEEZE_KILL_OLD=1: none
	if (RA3Pathfinder::ra3Rules4Game() &&
		!(GGC_LOGIC_ENV("GGC_RA3_SQUEEZE_KILL_OLD") && GGC_LOGIC_ENV("GGC_RA3_SQUEEZE_KILL_OLD")[0] == '1'))
	{
		std::set<std::string> later;
		for (const ThingTemplate *tt = TheThingFactory->firstTemplate(); tt; tt = tt->friend_getNextTemplate())
			for (const AsciiString &n : RA3SqueezeFlingUpdate::armObjectsOf(tt))
				if (!TheThingFactory->findTemplate(n, FALSE))
					later.insert(n.str());
		const unsigned ok = importEngineSet(later, false);
		if (!later.empty())
			fprintf(stderr, "[ra3squeeze] the magnetic singularity's arms: %u of %u imported\n", ok, (unsigned)later.size());
	}
	if (Sage::tiberiumCampaignMissionsOn() && RA3Tutorial::state().objectives.empty())
	{
		RA3CampaignData5::loadMapMissionObjectives(mapMgr);
	}
	if (Sage::kwMetaGameCoreOn() && KWMetaGame::isStrategicMapName(mapName.str()))
	{
		KWMetaGame::loadMapStrategicMetadata(mapMgr);
		std::vector<std::string> stratRawNames;
		KWMetaGame::collectStrategicObjectNamesToImport(mapMgr, stratRawNames);
		Sage::ScopedGame sg(mapMgr->game());
		for (const std::string &raw : stratRawNames)
		{
			if (!TheThingFactory->findTemplate(Sage::objectName(raw).c_str(), FALSE))
				importOne(raw, opt, done, false, mapMgr);
		}
	}
	if (Sage::kwMetaGameCoreOn())
		KWMetaGame::TheKWMetaGameLogic().onAfterMapLoad(mapName);
	// OpenCNC (T1): in single-player/tutorial games (where multiplayer CRC template-ID numbering does not apply),
	// import any extra GameObjects and UpgradeTemplates referenced by map or library scripts.
	if (TheGameLogic && TheGameLogic->getGameMode() == GAME_SINGLE_PLAYER && RA3Scripts::hasRA3Scripts())
	{
		std::vector<AsciiString> scriptObjs, scriptUpgrades;
		RA3Scripts::collectReferencedAssets(scriptObjs, scriptUpgrades);
		unsigned scriptObjImported = 0, scriptUpgImported = 0;
		for (const AsciiString &rawName : scriptObjs)
		{
			SageAssetManager *srcMgr = TheSageAssetManager;
			const Sage::Asset *a = nullptr;
			if (Sage::tiberiumCampaignMissionsOn() && mapMgr)
			{
				a = mapMgr->find("GameObject", rawName.str());
				if (a)
					srcMgr = mapMgr;
			}
			if (!a)
				a = TheSageAssetManager->find("GameObject", rawName.str());
			if (!a)
				continue;
			const std::string own = a->instanceName();
			if (TheThingFactory->findTemplate(Sage::objectName(own).c_str(), FALSE))
				continue;
			Sage::ImportOptions &sOpt = (srcMgr == TheRauAssetManager) ? rauOpt : opt;
			std::set<std::string> &sDone = (srcMgr == TheRauAssetManager) ? rauDone : done;
			if (importOne(own, sOpt, sDone, false, srcMgr))
				++scriptObjImported;
		}
		if (TheRA3UpgradeCenter)
		{
			for (const AsciiString &rawUpg : scriptUpgrades)
			{
				const Sage::Asset *u = nullptr;
				if (Sage::tiberiumCampaignMissionsOn() && mapMgr)
					u = mapMgr->find("UpgradeTemplate", rawUpg.str());
				if (!u)
					u = TheSageAssetManager->find("UpgradeTemplate", rawUpg.str());
				const std::string engName = Sage::definitionPrefix() + (u ? std::string(u->instanceName()) : std::string(rawUpg.str()));
				if (TheRA3UpgradeCenter->findUpgrade(AsciiString(engName.c_str())))
					continue;
				RA3UpgradeTemplate *tmpl = TheRA3UpgradeCenter->createOrGet(engName.c_str(), Sage::currentGame());
				if (tmpl && u)
					tmpl->initFromAsset(*u, Sage::currentGame(), engName.c_str());
				++scriptUpgImported;
			}
		}
		if (scriptObjImported > 0 || scriptUpgImported > 0)
			say("script assets: %u objects, %u upgrades imported", scriptObjImported, scriptUpgImported);
	}
	say("map objects: %u kinds wanted, %u imported, %u failed, %u not found; %u objects resolved, %u not (%u ms)",
	    (unsigned)wanted.size(), imported, failed, notFound, resolved, unresolved, (unsigned)(GetTickCount() - start));
	if (getenv("GGC_RA3_MAP_DATA_LOG"))
		logDefinitions();
	g_mapPrepared = GetTickCount();
	if (!missing.empty())
		say("  not found:%s", missing.c_str());
	// GGC_RA3_MAPOBJ=<text>: the map objects and waypoints whose name has that text (any case; "*" all): where the
	// map puts them (its z) and the ground there
	if (const char *want = getenv("GGC_RA3_MAPOBJ"))
	{
		std::string w = want;
		std::transform(w.begin(), w.end(), w.begin(), ::tolower);
		for (MapObject *m = MapObject::getFirstMapObject(); m; m = m->getNext())
		{
			std::string n = m->isWaypoint() ? m->getWaypointName().str() : m->getName().str();
			std::string low = n;
			std::transform(low.begin(), low.end(), low.begin(), ::tolower);
			if (w != "*" && low.find(w) == std::string::npos)
				continue;
			const Coord3D *at = m->getLocation();
			fprintf(stderr, "[ra3mapobj] %s%s at %.1f %.1f z %.1f ground %.1f angle %.0f\n", m->isWaypoint() ? "waypoint " : "",
			        n.c_str(), at->x, at->y, at->z, TheTerrainLogic ? TheTerrainLogic->getGroundHeight(at->x, at->y) : -1.0f,
			        m->getAngle() * 180 / PI);
		}
	}
}

namespace
{
/// a map of the map cache by its name there or its short name ("map_mp_2_feasel1" finds
/// data\maps\official\map_mp_2_feasel1\map_mp_2_feasel1.map); map becomes its name there
const MapMetaData *findSkirmishMap(AsciiString &map)
{
	map.toLower();
	const MapMetaData *md = TheMapCache ? TheMapCache->findMap(map) : nullptr;
	if (!md && TheMapCache)
	{
		AsciiString ending;
		ending.format("\\%s.map", map.str());
		for (MapCache::const_iterator it = TheMapCache->begin(); it != TheMapCache->end(); ++it)
			if (it->first.endsWithNoCase(ending.str()))
			{
				map = it->first;
				md = &it->second;
				break;
			}
	}
	return md;
}

AsciiString g_aiDifficulty[MAX_SLOTS], g_aiPersonality[MAX_SLOTS];	///< (R7.7) the front end's, for R8
} // namespace

// OpenCNC (rules 4, E131 2026-12-01, SD-3 of claude_docs/seed_1130.md 4.2 (6)): after Red Alert 3's start draws (GameLogic), an
// original replay scenario's known start positions and colours ("starts:", "colors:", in the order of "faction:": the
// original's, from its video or a trace): one drawn otherwise is set to the known one (the stream has gone another way
// already; the orders at least find their objects: STAND-IN) and logged. Nothing when they agree (t22d-2, t23)
void RA3Game::checkStartDraws(GameInfo *game)
{
	if (game == nullptr || !g_scn.loaded || !RA3OriginalReplay::active())
		return;
	const Int first = g_scn.observe ? 1 : 0;
	const Int colors = TheMultiplayerSettings ? max(1, TheMultiplayerSettings->getNumColors()) : MAX_SLOTS;
	for (size_t k = 0; k < g_scn.starts.size() || k < g_scn.colors.size(); ++k)
	{
		GameSlot *slot = game->getSlot((Int)k + first);
		if (slot == nullptr || !slot->isOccupied())
			continue;
		if (k < g_scn.starts.size() && slot->getStartPos() != g_scn.starts[k])
		{
			fprintf(stderr, "[ra3original] slot %d: start position drawn %d, the original's %d (STAND-IN: set to it)\n",
					(int)k + first, (int)slot->getStartPos(), (int)g_scn.starts[k]);
			slot->setStartPos(g_scn.starts[k]);
		}
		if (k < g_scn.colors.size() && slot->getColor() != g_scn.colors[k] % colors)
		{
			fprintf(stderr, "[ra3original] slot %d: colour drawn %d, the original's %d (STAND-IN: set to it)\n",
					(int)k + first, (int)slot->getColor(), (int)(g_scn.colors[k] % colors));
			slot->setColor(g_scn.colors[k] % colors);
		}
	}
}

namespace
{
std::string g_challenge;		///< the Commander's Challenge the last skirmish was started as
}

const char *RA3Game::activeChallenge()
{
	return TheGameLogic && TheGameLogic->isInSkirmishGame() ? g_challenge.c_str() : "";
}

std::vector<Int> RA3Game::skirmishMoney(Int &byDefault)
{
	std::vector<Int> list;
	byDefault = 0;
	SageAssetManager *mgr = SageAssetManager::active();
	const Sage::Asset *rules = mgr ? mgr->find("MpGameRules", "TheMpGameRules") : nullptr;
	if (!rules && mgr)
	{
		const std::vector<const Sage::Asset *> allRules = mgr->database().all(Sage::hash("MpGameRules"));
		if (!allRules.empty())
			rules = mgr->find(allRules.front()->typeId, allRules.front()->instanceId);
	}
	if (rules && mgr && mgr->database().ensureData(rules))
	{
		const Sage::XmlLayout *layout = Sage::structLayout(mgr->game());
		const Sage::XmlView rv = layout ? Sage::XmlView::of(rules, *layout) : Sage::XmlView();
		const Sage::XmlView cash = rv.valid() ? rv.child("SkirmishStartCash") : Sage::XmlView();
		if (cash.valid())
		{
			const Int lo = static_cast<Int>(cash.integer("LoCash", 0));
			const Int hi = static_cast<Int>(cash.integer("HiCash", 0));
			const Int step = static_cast<Int>(cash.integer("ChoiceStepAmount", 0));
			const Int index = static_cast<Int>(cash.integer("DefaultChoiceIndex", 1));
			for (Int v = lo; step > 0 && v <= hi && list.size() < 64; v += step)
				list.push_back(v);
			if (!list.empty())
			{
				if (Sage::tiberiumGame() && index >= 0 && index < static_cast<Int>(list.size()))
					byDefault = list[index];
				else if (index >= 1 && index <= static_cast<Int>(list.size()))
					byDefault = list[index - 1];
				else
					byDefault = list.front();
			}
		}
		else if (rules->data && rules->size >= 24)
		{
			// +8 LoCash, +12 HiCash, +16 ChoiceStepAmount, +20 DefaultChoiceIndex (from 1)
			const Int lo = static_cast<Int>(rules->u32(8)), hi = static_cast<Int>(rules->u32(12));
			const Int step = static_cast<Int>(rules->u32(16)), index = static_cast<Int>(rules->u32(20));
			for (Int v = lo; step > 0 && v <= hi && list.size() < 64; v += step)
				list.push_back(v);
			if (index >= 1 && index <= static_cast<Int>(list.size()))
				byDefault = list[index - 1];
		}
	}
	if (TheMultiplayerSettings)
	{
		if (list.empty())
			for (const Money &m : TheMultiplayerSettings->getStartingMoneyList())
				list.push_back(m.countMoney());
		if (byDefault == 0)
			byDefault = TheMultiplayerSettings->getDefaultStartingMoney().countMoney();
	}
	return list;
}

const char *RA3Game::lastChallenge()
{
	return g_challenge.c_str();
}

void RA3Game::clearChallenge()
{
	g_challenge.clear();
}

static Bool g_testMission = FALSE;

static Bool isMissionMap(const AsciiString &map)
{
	const char *slash = strrchr(map.str(), '\\');
	const char *name = slash ? slash + 1 : map.str();
	return _strnicmp(name, "camp_", 5) == 0 || _strnicmp(name, "tutorial_", 9) == 0 ||
	       _strnicmp(name, "map_sp_", 7) == 0 || _strnicmp(name, "cm_", 3) == 0;
}

Bool RA3Game::isTestMission()
{
	return g_testMission;
}

void RA3Game::startSkirmish()
{
	if (!TheGlobalData || TheGlobalData->m_ra3Skirmish.isEmpty())
		return;
	g_challenge = g_scn.challenge;
	AsciiString map = TheGlobalData->m_ra3Skirmish;
	const MapMetaData *md = findSkirmishMap(map);
	if (!md)
	{
		say("-ra3skirmish: map %s not found (%u maps known)", map.str(), TheMapCache ? (unsigned)TheMapCache->size() : 0u);
		// (2026-11-01) the maps it knows, with their players; without graphics nobody can pick one: quit
		if (TheMapCache)
			for (MapCache::const_iterator it = TheMapCache->begin(); it != TheMapCache->end(); ++it)
				say("  known: %s (%d players)", it->first.str(), it->second.m_numPlayers);
		if (getenv("RA3_MAP_REPORT_EXIT") || (TheGlobalData && TheGlobalData->m_headless))
			TheGameEngine->setQuitting(TRUE);
		return;
	}
	say("map %s: %d players, %d start positions known", map.str(), md->m_numPlayers, (Int)md->m_waypoints.size());
	if (!TheSkirmishGameInfo)
		TheSkirmishGameInfo = NEW SkirmishGameInfo;
	TheSkirmishGameInfo->init();
	TheSkirmishGameInfo->clearSlotList();
	TheSkirmishGameInfo->reset();
	TheSkirmishGameInfo->setLocalIP(TheSkirmishGameInfo->getSlot(0)->getIP());
	TheSkirmishGameInfo->enterGame();

	GameSlot human;
	human.setName(UnicodeString(L"Player"));
	human.setState(SLOT_PLAYER, UnicodeString(L"Player"));
	human.setColor(0);
	// (R6.7) the scenario's factions ("faction: Allies Soviet"), else random
	auto faction = [](size_t i) -> Int
	{
		if (i >= g_scn.factions.size() || !ThePlayerTemplateStore)
			return PLAYERTEMPLATE_RANDOM;
		const Int n = ThePlayerTemplateStore->getTemplateNumByName(AsciiString(("Faction" + g_scn.factions[i]).c_str()));
		return n >= 0 ? n : PLAYERTEMPLATE_RANDOM;
	};
	// (R8.2) "observe: on": the local player watches, the players are all computers (from slot 1, on start positions
	// 0..; p<k> the k-th of them, from p2: the slots' players)
	const Int first = g_scn.observe ? 1 : 0;
	if (g_scn.observe)
	{
		human.setPlayerTemplate(PLAYERTEMPLATE_OBSERVER);
		human.setStartPos(-1);
	}
	else
	{
		human.setPlayerTemplate(faction(0));
		human.setStartPos(g_scn.starts.empty() ? 0 : g_scn.starts[0]);
		if (!g_scn.colors.empty())
			human.setColor(g_scn.colors[0]);
		// (R8.4) "teams:" (1, 2 ...; 0 each alone)
		if (!g_scn.teams.empty())
			human.setTeamNumber(g_scn.teams[0] - 1);
	}
	TheSkirmishGameInfo->setSlot(0, human);

	// (R7.8 (4)) "players: n": n - 1 computers (each against all the others), on the next start positions; (2026-10-28)
	// "players: 1": the local player alone (no opponent needed: a game of one side goes on, VictoryConditions)
	const Int players = max(1, min(min((Int)MAX_SLOTS - first, md->m_numPlayers), g_scn.players > 0 ? (Int)g_scn.players : 2));
	if (g_scn.players > players)
		say("the scenario wants %d players: the map has %d start positions", g_scn.players, md->m_numPlayers);
	const Int colors = TheMultiplayerSettings ? max(1, TheMultiplayerSettings->getNumColors()) : MAX_SLOTS;
	for (Int i = 1; i < players + first; ++i)
	{
		GameSlot ai;
		ai.setState(SLOT_EASY_AI);
		ai.setColor(static_cast<size_t>(i - first) < g_scn.colors.size() ? g_scn.colors[i - first] % colors : i % colors);
		ai.setPlayerTemplate(faction(i - first));
		ai.setStartPos(static_cast<size_t>(i - first) < g_scn.starts.size() ? g_scn.starts[i - first] : i - first);
		// (test9) a player whose orders come from an original replay: a human's slot, no computer plays it
		if (g_scn.originals.count(i - first))
		{
			ai.setState(SLOT_PLAYER, UnicodeString(L"original"));
			TheSkirmishGameInfo->setSlot(i, ai);
			continue;
		}
		if (static_cast<size_t>(i - first) < g_scn.teams.size())
			ai.setTeamNumber(g_scn.teams[i - first] - 1);
		// (R8.2) "ai: ...": Red Alert 3's skirmish AI plays it (the engine's slot state: as the front end makes it)
		std::map<int, std::pair<int, std::string> >::const_iterator how = g_scn.ai.find(i);
		if (how == g_scn.ai.end())
			how = g_scn.ai.find(0);
		if (how != g_scn.ai.end())
		{
			static const SlotState STATES[] = {SLOT_EASY_AI, SLOT_MED_AI, SLOT_BRUTAL_AI, SLOT_BRUTAL_AI};
			ai.setState(STATES[how->second.first]);
			ai.setAIProfile(how->second.first, AsciiString(how->second.second.c_str()));
			AsciiString key;
			key.format("GUI:%sAI", RA3AI::difficultyName(how->second.first));
			Bool exists = FALSE;
			const UnicodeString name = TheGameText ? TheGameText->fetch(key, &exists) : UnicodeString();
			if (exists)
				ai.setName(name);
		}
		TheSkirmishGameInfo->setSlot(i, ai);
	}

	// (R11) "colors:": the colours there are, and those the players got
	if (!g_scn.colors.empty() && TheMultiplayerSettings)
	{
		std::string all;
		for (Int c = 0; c < colors; ++c)
			if (const MultiplayerColorDefinition *def = TheMultiplayerSettings->getColor(c))
			{
				char buf[32];
				snprintf(buf, sizeof(buf), " %d %06X", c, static_cast<unsigned>(def->getColor()) & 0xFFFFFFu);
				all += buf;
			}
		scn("colours:%s", all.c_str());
	}
	if (!g_scn.colors.empty() && TheMultiplayerSettings)
		for (Int i = 0; i < players + first; ++i)
		{
			const Int c = TheSkirmishGameInfo->getSlot(i) ? TheSkirmishGameInfo->getSlot(i)->getColor() : -1;
			const MultiplayerColorDefinition *def = c >= 0 ? TheMultiplayerSettings->getColor(c) : nullptr;
			if (def)
				scn("player %d: colour %d (%06X)", i + 1, c, static_cast<unsigned>(def->getColor()) & 0xFFFFFFu);
		}
	for (Int i = players + first; i < MAX_SLOTS; ++i)
	{
		GameSlot closed;
		closed.setState(SLOT_CLOSED);
		TheSkirmishGameInfo->setSlot(i, closed);
	}
	// OpenCNC (rules 4, E131 12-01, SD-2 of claude_docs/seed_1130.md 4.2; r44_result_A 2 (a)): an original replay's orders with
	// the header's slots ("slot ..." lines, tools/ra3/ra3orig.py; RA3OriginalReplay::originalSlot): the slots as the original's,
	// so that its start draws (61BBB0, GameLogic) draw as many: colour, start position and team as the header has them (-1:
	// drawn; the scenario's "starts:" / "colors:" checked after the draws, checkStartDraws), a commentator's slot an observer's
	// (occupied: it takes a colour and an observer's start, t44s E3); the factions stay the scenario's (the header's template
	// numbers are the original's). Rules 4 as the seed's below. GGC_RA3_START_DRAWS_OLD=1: none of it
	{
		const char *old = GGC_LOGIC_ENV("GGC_RA3_START_DRAWS_OLD");
		if (RA3OriginalReplay::originalSlotCount() > 0 && TheSkirmishGameInfo->getRulesVersion() >= RULES_OPENCNC_4 &&
			OpenCNCRules::ruleSetOf(nullptr) == OpenCNCRules::RULESET_RA3 && !(old != nullptr && old[0] == '1'))
			for (Int k = 0; k < RA3OriginalReplay::originalSlotCount(); ++k)
			{
				RA3OriginalReplay::OriginalSlot s;
				if (!RA3OriginalReplay::originalSlot(k, s) || s.index < 0 || s.index >= MAX_SLOTS)
					continue;
				static const char *KINDS[] = {"human", "computer", "commentator"};
				const char *kind = KINDS[s.kind >= 0 && s.kind <= 2 ? s.kind : 0];
				GameSlot *gs = TheSkirmishGameInfo->getSlot(s.index);
				if (s.kind == RA3OriginalReplay::OriginalSlot::COMMENTATOR && s.index >= players + first)
				{
					GameSlot c;
					c.setName(UnicodeString(L"Commentator"));
					c.setState(SLOT_PLAYER, UnicodeString(L"Commentator"));
					c.setPlayerTemplate(PLAYERTEMPLATE_OBSERVER);
					c.setColor(s.color);
					c.setStartPos(-1);
					c.setTeamNumber(s.team);
					TheSkirmishGameInfo->setSlot(s.index, c);
				}
				else if (s.kind != RA3OriginalReplay::OriginalSlot::COMMENTATOR && s.index < players + first && gs != nullptr)
				{
					// (the scenario's faction again: SLOT_PLAYER's setState above made an "original p2:" slot's random, -1)
					gs->setPlayerTemplate(faction(s.index - first));
					gs->setColor(s.color);
					gs->setStartPos(s.start);
					gs->setTeamNumber(s.team);
				}
				else
				{
					say("the original's slot %d (%s): no slot of the scenario's for it, left out", (int)s.index, kind);
					continue;
				}
				say("slot %d as the original's (rules 4): %s, colour %d, start position %d, team %d", (int)s.index, kind,
					(int)s.color, (int)s.start, (int)s.team);
			}
	}
	if (TheMultiplayerSettings)
		TheSkirmishGameInfo->setStartingCash(TheMultiplayerSettings->getDefaultStartingMoney());
	TheSkirmishGameInfo->setMap(map);
	TheSkirmishGameInfo->setMapCRC(md->m_CRC);
	TheSkirmishGameInfo->setMapSize(md->m_filesize);
	// OpenCNC (rules 4, E113 11-30, SD-1 of claude_docs/seed_1130.md): an original replay's orders with the header's seed
	// ("seed <SD>", tools/ra3/ra3orig.py; RA3OriginalReplay::originalSeed) seed the game with it, as the original plays its
	// replays (61C4C0: SD= by atoi, InitRandom(SD) right after MSG_NEW_GAME, 61C8C8 -> 600970 = our InitRandom below, the
	// three streams; E2). Rules 4 here: the new game's rules version is 4 in Red Alert 3's rule set (the logic's
	// ra3Rules4Game is not known yet: OpenCNCRules::startGame comes with the game). Orders without the line (every orders
	// file before it), GGC_RA3_ORIG_SEED_OLD=1, rules 3: 1234, as before
	UnsignedInt ra3Seed = TheGlobalData ? (UnsignedInt)TheGlobalData->m_testSkirmishSeed : 1234;
	{
		UnsignedInt sd = 0;
		const char *old = GGC_LOGIC_ENV("GGC_RA3_ORIG_SEED_OLD");
		if (RA3OriginalReplay::originalSeed(sd) && TheSkirmishGameInfo->getRulesVersion() >= RULES_OPENCNC_4 &&
		    OpenCNCRules::ruleSetOf(nullptr) == OpenCNCRules::RULESET_RA3 && !(old != nullptr && old[0] == '1'))
		{
			ra3Seed = sd;
			say("seeded with the original replay's seed %d (its header's SD=; rules 4)", (Int)sd);
		}
	}
	TheSkirmishGameInfo->setSeed((Int)ra3Seed);
	TheSkirmishGameInfo->startGame(0);

	g_testMission = isMissionMap(map);
	TheWritableGlobalData->m_mapName = map;
	TheWritableGlobalData->m_shellMapOn = FALSE;
	TheWritableGlobalData->m_playIntro = FALSE;
	InitRandom(TheSkirmishGameInfo->getSeed());
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_NEW_GAME);
	msg->appendIntegerArgument(GAME_SKIRMISH);
	msg->appendIntegerArgument(DIFFICULTY_NORMAL);
	msg->appendIntegerArgument(0);
	// the frame rate limit (as the skirmish screen sets it); none with -noFPSLimit: without graphics the logic
	// then runs as fast as it can (scenario measurements, R5)
	if (!TheGlobalData->m_noFpsLimit)
		msg->appendIntegerArgument(LOGICFRAMES_PER_SECOND);	// (R11.5 (6): Red Alert 3's 15)
	say("starting a skirmish on %s", map.str());
	RA3Game::noteStartPending();	// (E263 12-14)
}

bool RA3Game::startSkirmish(const char *mapName, unsigned money, const SkirmishSlot *slots, int count, AsciiString &why,
	const char *challenge, bool randomCrates)
{
	// (R7.7) the front end's skirmish screen: as the original's %StartGame, the game it set up starts
	AsciiString map = mapName ? mapName : "";
	const MapMetaData *md = findSkirmishMap(map);
	if (!md)
	{
		why.format("no map %s", mapName ? mapName : "");
		return false;
	}
	if (!TheGameLogic || TheGameLogic->isInGame() || !TheMessageStream)
	{
		why = "a game is going on";
		return false;
	}
	// (2026-10-28) one slot is enough: the local player alone, or with computers all on his side (no opponent needed: a
	// game of one side goes on, VictoryConditions); it took two players before
	if (count < 1 || count > MAX_SLOTS || !slots || slots[0].state != SLOT_PLAYER)
	{
		why = "the local player plays the first slot";
		return false;
	}
	Int playing = 0;
	for (Int i = 0; i < count; ++i)
	{
		if (slots[i].state == SLOT_CLOSED || slots[i].state == SLOT_OPEN)
			continue;
		if (i > 0 && slots[i].state == SLOT_PLAYER)
		{
			why = "one player only";
			return false;
		}
		if (slots[i].position >= md->m_numPlayers)
		{
			why.format("slot %d: the map has %d start positions", i + 1, md->m_numPlayers);
			return false;
		}
		if (slots[i].faction != PLAYERTEMPLATE_OBSERVER)
			++playing;
	}
	if (playing < 1 || playing > md->m_numPlayers)
	{
		why.format("%d players on a map for %d", playing, md->m_numPlayers);
		return false;
	}
	g_challenge = challenge ? challenge : "";
	if (!TheSkirmishGameInfo)
		TheSkirmishGameInfo = NEW SkirmishGameInfo;
	TheSkirmishGameInfo->init();
	TheSkirmishGameInfo->clearSlotList();
	TheSkirmishGameInfo->reset();
	TheSkirmishGameInfo->setLocalIP(TheSkirmishGameInfo->getSlot(0)->getIP());
	TheSkirmishGameInfo->enterGame();
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSlot slot;
		g_aiDifficulty[i].clear();
		g_aiPersonality[i].clear();
		if (i >= count || slots[i].state == SLOT_CLOSED || slots[i].state == SLOT_OPEN)
		{
			slot.setState(SLOT_CLOSED);
			TheSkirmishGameInfo->setSlot(i, slot);
			continue;
		}
		const SkirmishSlot &s = slots[i];
		if (s.state == SLOT_PLAYER)
		{
			UnicodeString playerName;
			playerName.translate(AsciiString(RA3Profile::currentProfile(false).c_str()));
			if (playerName.isEmpty())
				playerName = L"Player";
			slot.setName(playerName);
			slot.setState(SLOT_PLAYER, playerName);
		}
		else
		{
			slot.setState(static_cast<SlotState>(s.state));
			// (Red Alert 3's four levels: the name the game shows; the engine's AI has three, R8 its own)
			AsciiString key;
			key.format("GUI:%sAI", s.difficulty);
			Bool exists = FALSE;
			const UnicodeString name = TheGameText ? TheGameText->fetch(key, &exists) : UnicodeString();
			if (exists)
				slot.setName(name);
			g_aiDifficulty[i] = s.difficulty;
			g_aiPersonality[i] = s.personality;
			// (R8.2) Red Alert 3's skirmish AI plays it
			slot.setAIProfile(RA3AI::difficultyByName(s.difficulty), AsciiString(s.personality));
		}
		slot.setPlayerTemplate(s.faction);
		slot.setColor(s.color);
		slot.setTeamNumber(s.team);
		slot.setHandicap(s.handicap);
		slot.setStartPos(s.faction == PLAYERTEMPLATE_OBSERVER ? -1 : s.position);
		TheSkirmishGameInfo->setSlot(i, slot);
	}
	Money cash;
	cash.init();
	cash.deposit(money, FALSE, FALSE);
	g_testMission = FALSE;
	TheSkirmishGameInfo->setStartingCash(cash);
	TheSkirmishGameInfo->setRandomCrates(randomCrates);
	TheSkirmishGameInfo->setMap(map);
	TheSkirmishGameInfo->setMapCRC(md->m_CRC);
	TheSkirmishGameInfo->setMapSize(md->m_filesize);
	TheSkirmishGameInfo->setSeed(GetTickCount());
	TheSkirmishGameInfo->startGame(0);

	TheWritableGlobalData->m_mapName = map;
	TheWritableGlobalData->m_shellMapOn = FALSE;
	TheWritableGlobalData->m_playIntro = FALSE;
	InitRandom(TheSkirmishGameInfo->getSeed());
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_NEW_GAME);
	msg->appendIntegerArgument(GAME_SKIRMISH);
	msg->appendIntegerArgument(DIFFICULTY_NORMAL);
	msg->appendIntegerArgument(0);
	if (!TheGlobalData->m_noFpsLimit)
		msg->appendIntegerArgument(LOGICFRAMES_PER_SECOND);	// (R11.5 (6): Red Alert 3's 15)
	say("starting a skirmish on %s from the front end: %d players, %u to start with", map.str(), playing, money);
	RA3Game::noteStartPending();	// (E263 12-14)
	return true;
}

const char *RA3Game::skirmishAIDifficulty(int slot)
{
	return slot >= 0 && slot < MAX_SLOTS ? g_aiDifficulty[slot].str() : "";
}

const char *RA3Game::skirmishAIPersonality(int slot)
{
	return slot >= 0 && slot < MAX_SLOTS ? g_aiPersonality[slot].str() : "";
}

void RA3Game::setSkirmishAIPersonalityForTest(int slot, const char *personality)
{
	if (slot >= 0 && slot < MAX_SLOTS)
		g_aiPersonality[slot] = personality ? personality : "";
}

namespace
{
bool g_mapReported = false;

/// what a Red Alert 3 map turned into, once the game has started: terrain, water, players and their
/// start positions, the map's objects (with and without a definition) and the objects in the world
void reportMap()
{
	say("map report: %s (%u ms after the import)", TheGlobalData->m_mapName.str(), (unsigned)(GetTickCount() - g_mapPrepared));
	// RA3_SCAN_EFFECTS=1: the effects the meshes of the map's own streams use (=all: of every
	// stream), with a few meshes each (#technique); to see which effects still need converting
	if (getenv("RA3_SCAN_EFFECTS") && TheSageAssetManager)
	{
		std::map<std::string, std::pair<unsigned, std::string>> effects;
		for (Sage::AssetStream *st : TheSageAssetManager->database().streams())
		{
			std::string n = st->getName();
			std::transform(n.begin(), n.end(), n.begin(), ::tolower);
			if (n.find("maps") == std::string::npos && strcmp(getenv("RA3_SCAN_EFFECTS"), "all") != 0)
				continue;
			for (size_t i = 0; i < st->getAssetCount(); ++i)
			{
				const Sage::Asset &a = st->getAsset(i);
				if (!a.data || a.lazySource || strncmp(a.name, "W3DMesh:", 8) != 0)
					continue;
				Sage::W3DMeshData m;
				std::string err;
				if (!Sage::readMesh(a, m, err))
					continue;
				std::pair<unsigned, std::string> &e = effects[m.shaderName];
				if (e.first++ < 12)
					e.second += std::string(" ") + a.instanceName() + "#" + std::to_string(m.techniqueIndex);
			}
		}
		for (const auto &e : effects)
			say("  meshes with %s: %u:%s", e.first.c_str(), e.second.first, e.second.second.c_str());
	}
	Region3D ext;
	TheTerrainLogic->getExtent(&ext);
	say("  playable area %.0f x %.0f", ext.hi.x - ext.lo.x, ext.hi.y - ext.lo.y);
	Real lo = 1e9f, hi = -1e9f;
	Int cliffs = 0, cells = 0;
	for (Real y = ext.lo.y + 5; y < ext.hi.y; y += 10)
		for (Real x = ext.lo.x + 5; x < ext.hi.x; x += 10)
		{
			const Real z = TheTerrainLogic->getGroundHeight(x, y);
			lo = std::min(lo, z);
			hi = std::max(hi, z);
			++cells;
			if (TheTerrainLogic->isCliffCell(x, y))
				++cliffs;
		}
	say("  ground height %.1f .. %.1f, %d of %d cells impassable (%.1f%%)", lo, hi, cliffs, cells,
	    cells ? 100.0 * cliffs / cells : 0.0);
	for (PolygonTrigger *t = PolygonTrigger::getFirstPolygonTrigger(); t; t = t->getNext())
		if (t->isWaterArea())
			say("  water area %s: %d points, height %d", t->getTriggerName().str(), t->getNumPoints(),
			    t->getNumPoints() ? t->getPoint(0)->z : 0);
	Coord3D probe = { (ext.lo.x + ext.hi.x) / 2, (ext.lo.y + ext.hi.y) / 2, 0 };
	Real waterZ = 0;
	say("  map centre: ground %.1f, %s", TheTerrainLogic->getGroundHeight(probe.x, probe.y),
	    TheTerrainLogic->isUnderwater(probe.x, probe.y, &waterZ) ? "under water" : "dry");

	std::map<std::string, int> missing, known;
	int objects = 0, waypoints = 0, roadPoints = 0;
	for (MapObject *m = MapObject::getFirstMapObject(); m; m = m->getNext())
	{
		++objects;
		if (m->isWaypoint())
		{
			++waypoints;
			continue;
		}
		if (m->getFlags() & FLAG_ROAD_FLAGS)
		{
			++roadPoints;     // (the ends of road pieces: Road assets, drawn by the road buffer)
			continue;
		}
		if (m->getThingTemplate())
			++known[m->getName().str()];
		else
			++missing[m->getName().str()];
	}
	int missingCount = 0;
	for (const auto &kv : missing)
		missingCount += kv.second;
	say("  map objects: %d (%d waypoints, %d road points, %d with a definition, %d without, %u kinds)", objects, waypoints,
	    roadPoints, objects - waypoints - roadPoints - missingCount, missingCount, (unsigned)missing.size());
	std::vector<std::pair<int, std::string>> top;
	for (const auto &kv : missing)
		top.push_back(std::make_pair(kv.second, kv.first));
	std::sort(top.rbegin(), top.rend());
	std::string line;
	for (size_t i = 0; i < top.size() && i < 25; ++i)
	{
		char buf[96];
		snprintf(buf, sizeof(buf), " %s(%d)", top[i].second.c_str(), top[i].first);
		line += buf;
	}
	if (!line.empty())
		say("  without a definition:%s", line.c_str());

	std::string starts;
	for (Int n = 1; n <= 16; ++n)
	{
		AsciiString wp;
		wp.format("Player_%d_Start", n);
		if (Waypoint *w = TheTerrainLogic->getWaypointByName(wp))
		{
			char buf[48];
			snprintf(buf, sizeof(buf), " %d:%.0f,%.0f", n, w->getLocation()->x, w->getLocation()->y);
			starts += buf;
		}
	}
	say("  start positions:%s", starts.c_str());
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!p || p->getMpStartIndex() < 0 || (p->getSide().isEmpty() && i > 0))
			continue;
		if (p->getSide().compareNoCase("Civilian") == 0 || p->getSide().compareNoCase("Observer") == 0)
			continue;
		AsciiString wp;
		wp.format("Player_%d_Start", p->getMpStartIndex() + 1);
		Waypoint *w = TheTerrainLogic->getWaypointByName(wp);
		int count = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getControllingPlayer() == p)
				++count;
		say("  player %d %s (side %s, start %d%s%s): %d objects", i, p->getPlayerNameKey() ? TheNameKeyGenerator->keyToName(p->getPlayerNameKey()).str() : "",
		    p->getSide().str(), p->getMpStartIndex() + 1, w ? " at " : "",
		    w ? (std::to_string((int)w->getLocation()->x) + "," + std::to_string((int)w->getLocation()->y)).c_str() : "", count);
	}
	std::map<std::string, std::vector<std::string>> special;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		const std::string n = o->getTemplate()->getName().str();
		if (n.find("Ore") != std::string::npos || n.find("Tech") != std::string::npos || n.find("Derrick") != std::string::npos
		    || n.find("Garrison") != std::string::npos)
		{
			char buf[48];
			snprintf(buf, sizeof(buf), "%.0f,%.0f", o->getPosition()->x, o->getPosition()->y);
			special[n].push_back(buf);
		}
	}
	for (const auto &kv : special)
	{
		std::string at;
		for (const std::string &p : kv.second)
			at += " " + p;
		say("  %s x%u:%s", kv.first.c_str(), (unsigned)kv.second.size(), at.c_str());
	}
	std::map<std::string, int> worldKinds;
	int worldObjects = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		++worldObjects;
		++worldKinds[o->getTemplate()->getName().str()];
	}
	say("  objects in the world: %d of %u kinds", worldObjects, (unsigned)worldKinds.size());
	say("  game info %p (skirmish %p)", (void *)TheGameInfo, (void *)TheSkirmishGameInfo);
	if (TheGameInfo)
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			GameSlot *slot = TheGameInfo->getSlot(i);
			if (!slot || !slot->isOccupied())
				continue;
			const Int t = slot->getPlayerTemplate();
			const PlayerTemplate *pt = t >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate(t) : nullptr;
			say("  slot %d: template %d %s, start %d, starting building %s (%s)", i, t, pt ? pt->getName().str() : "-",
			    slot->getStartPos(), pt ? pt->getStartingBuilding().str() : "-",
			    pt && TheThingFactory->findTemplate(pt->getStartingBuilding()) ? "defined" : "not defined");
		}
	int shown = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		Player *p = o->getControllingPlayer();
		if (shown < 20 && p != ThePlayerList->getNeutralPlayer())
		{
			++shown;
			say("  object %s of %s at %.0f %.0f %.0f%s", o->getTemplate()->getName().str(),
			    p ? TheNameKeyGenerator->keyToName(p->getPlayerNameKey()).str() : "nobody", o->getPosition()->x,
			    o->getPosition()->y, o->getPosition()->z, o->isEffectivelyDead() ? " (dead)" : "");
		}
	}
}
} // namespace

// --- (R7.7) how the game went (the front end's statistics) -------------------------------------------------------------
namespace
{
RA3Game::PostGame g_postGame;
bool g_postGameLive = false;			// a game is being recorded (until RA3Game::reset)
int g_postGameOf[MAX_PLAYER_COUNT];		// a player's (getPlayerIndex) record in g_postGame.players; -1: none
const size_t POSTGAME_SAMPLES = 512;	// legacy cap: then every other one goes, the interval doubles
const size_t POSTGAME_SAMPLES_RA3 = 2501;	// RA3 1.12 0x00853DF0 ring buffer capacity (0x9C5 @ 45-frame cadence)

/// the record of a game starting: its players (the playable, not observers), as in its slots
void startPostGame()
{
	RA3Game::PostGame &pg = g_postGame;
	pg = RA3Game::PostGame();
	pg.recorded = true;
	if (ScoreKeeper::ra3PostGameStatsOn())
		pg.every = 45;	// (RA3 1.12 0x00842780: 45 logic frames = 3.0s at 15 FPS, E1)
	if (TheGameInfo)
		pg.map = TheGameInfo->getMap().str();
	for (int &k : g_postGameOf)
		k = -1;
	Player *local = ThePlayerList->getLocalPlayer();
	std::vector<std::pair<RA3Game::PostGamePlayer, Int>> found;	// (and its player's index)
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!p || !p->isPlayableSide() || p->isPlayerObserver() || p->getPlayerIndex() < 0 || p->getPlayerIndex() >= MAX_PLAYER_COUNT)
			continue;
		RA3Game::PostGamePlayer r;
		const Int slot = ThePlayerList->getSlotIndex(p->getPlayerIndex());
		r.slot = slot;
		AsciiString text;
		text.translate(RA3Player::pausePersonalityOn() ? RA3Player::ra3SlotDisplayName(p) : p->getPlayerDisplayName());
		r.name = text.str();
		r.side = p->getSide().str();
		if (const PlayerTemplate *pt = p->getPlayerTemplate())
		{
			r.templateName = pt->getName().str();
			text.translate(pt->getDisplayName());
			r.faction = text.str();
		}
		r.color = static_cast<unsigned>(p->getPlayerColor()) & 0x00ffffffu;
		const GameSlot *gs = TheGameInfo && slot >= 0 && slot < MAX_SLOTS ? TheGameInfo->getConstSlot(slot) : nullptr;
		r.team = gs && gs->getTeamNumber() >= 0 ? gs->getTeamNumber() + 1 : 0;
		r.local = p == local;
		r.human = p->getPlayerType() == PLAYER_HUMAN;
		found.push_back(std::make_pair(r, p->getPlayerIndex()));
	}
	// by slot (the load screen's order); players without one after them
	std::stable_sort(found.begin(), found.end(), [](const std::pair<RA3Game::PostGamePlayer, Int> &a,
	                                                 const std::pair<RA3Game::PostGamePlayer, Int> &b) {
		return static_cast<unsigned>(a.first.slot) < static_cast<unsigned>(b.first.slot);
	});
	for (const std::pair<RA3Game::PostGamePlayer, Int> &f : found)
	{
		g_postGameOf[f.second] = static_cast<int>(pg.players.size());
		pg.players.push_back(f.first);
	}
}

/// a sample of the players' units and structures (alive, those that count for the score) and the money they have earned
void samplePostGame()
{
	RA3Game::PostGame &pg = g_postGame;
	const Bool ra3Stats = ScoreKeeper::ra3PostGameStatsOn();
	std::vector<int> units(pg.players.size(), 0), structures(pg.players.size(), 0);
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead())
			continue;
		if (ra3Stats)
		{
			// (RA3 1.12 0x008513A0 / 0x0084DF90, E1) live structures (+304) and live units (+300)
			if (o->isKindOf(KINDOF_IGNORED_IN_GUI) || RA3WeaponStatuses::isOn(o, "DO_NOT_SCORE") || RA3WeaponStatuses::isOn(o, "CLONED"))
				continue;
			const Player *p = o->getControllingPlayer();
			const int k = p && p->getPlayerIndex() >= 0 && p->getPlayerIndex() < MAX_PLAYER_COUNT ? g_postGameOf[p->getPlayerIndex()] : -1;
			if (k < 0)
				continue;
			if (ScoreKeeper::isRA3ScoringStructure(o->getTemplate()))
				++structures[k];
			else if (ScoreKeeper::isRA3ScoringUnit(o->getTemplate()))
				++units[k];
		}
		else
		{
			if (!o->isKindOf(KINDOF_SCORE))
				continue;
			const Player *p = o->getControllingPlayer();
			const int k = p && p->getPlayerIndex() >= 0 && p->getPlayerIndex() < MAX_PLAYER_COUNT ? g_postGameOf[p->getPlayerIndex()] : -1;
			if (k < 0)
				continue;
			if (o->isKindOf(KINDOF_STRUCTURE))
				++structures[k];
			else if (o->isKindOf(KINDOF_INFANTRY) || o->isKindOf(KINDOF_VEHICLE) || o->isKindOf(KINDOF_AIRCRAFT) ||
			         RA3GameObjectTemplate::isNamedKindOf(o->getTemplate(), "SHIP"))
				++units[k];
		}
	}
	for (size_t k = 0; k < pg.players.size(); ++k)
	{
		RA3Game::PostGamePlayer &r = pg.players[k];
		// (RA3 1.12 0x00842780 -> 0x00838E70 Player_bothClear, E1) once a player is defeated, their graph series stops growing
		if (ra3Stats && r.defeated && !r.units.empty())
			continue;
		r.units.push_back(units[k]);
		r.structures.push_back(structures[k]);
		r.money.push_back(r.moneyEarned);
	}
	pg.sampleFrames.push_back(TheGameLogic->getFrame());
	const size_t maxSamples = ra3Stats ? POSTGAME_SAMPLES_RA3 : POSTGAME_SAMPLES;
	if (pg.sampleFrames.size() >= maxSamples)
	{
		// every other one (the first kept)
		for (RA3Game::PostGamePlayer &r : pg.players)
			for (std::vector<int> *series : {&r.units, &r.structures, &r.money})
			{
				std::vector<int> half;
				for (size_t i = 0; i < series->size(); i += 2)
					half.push_back((*series)[i]);
				series->swap(half);
			}
		std::vector<unsigned> half;
		for (size_t i = 0; i < pg.sampleFrames.size(); i += 2)
			half.push_back(pg.sampleFrames[i]);
		pg.sampleFrames.swap(half);
		pg.every *= 2;
	}
}

/// each logic frame of a game (reads only): its record started on its first, what the players have done, a sample
/// every so often
void recordPostGame()
{
	if (!TheGlobalData->m_ra3Only || !TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || !ThePlayerList
	    || !TheNameKeyGenerator)
		return;
	if (!g_postGameLive)
	{
		startPostGame();
		g_postGameLive = true;
	}
	RA3Game::PostGame &pg = g_postGame;
	const UnsignedInt frame = TheGameLogic->getFrame();
	const Bool ra3Stats = ScoreKeeper::ra3PostGameStatsOn();
	pg.frames = frame;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		const int k = p && p->getPlayerIndex() >= 0 && p->getPlayerIndex() < MAX_PLAYER_COUNT ? g_postGameOf[p->getPlayerIndex()] : -1;
		if (k < 0)
			continue;
		RA3Game::PostGamePlayer &r = pg.players[k];
		if (RA3Player::pausePersonalityOn())
		{
			// (0x625130 -> 0x645900, E1) refresh slot display name once random AI personality is chosen at frame 1
			AsciiString text;
			text.translate(RA3Player::ra3SlotDisplayName(p));
			r.name = text.str();
		}
		ScoreKeeper *s = p->getScoreKeeper();
		r.unitsBuilt = s->getTotalUnitsBuilt();
		r.unitsLost = s->getTotalUnitsLost();
		r.unitsKilled = s->getTotalUnitsDestroyed();
		r.structuresBuilt = s->getTotalBuildingsBuilt();
		r.structuresLost = s->getTotalBuildingsLost();
		r.structuresKilled = s->getTotalBuildingsDestroyed();
		r.structuresCaptured = s->getTotalTechBuildingsCaptured() + s->getTotalFactionBuildingsCaptured();
		r.moneyEarned = s->getTotalMoneyEarned();
		r.moneySpent = s->getTotalMoneySpent();
		if (ra3Stats)
		{
			r.structuresCapturedByEnemy = s->getTotalBuildingsCapturedByEnemy();
			r.structuresSold = s->getTotalStructuresSold();
			r.enemyStructuresInfiltrated = s->getTotalEnemyStructuresInfiltrated();
			r.unitAbilitiesUsed = s->getTotalUnitAbilitiesUsed();
			r.commanderPowersUsed = s->getTotalCommanderPowersUsed();
			r.valueOfUnitsKilled = s->getValueOfUnitsKilled();
			r.valueOfUnitsLost = s->getValueOfUnitsLost();
			r.superWeaponsBuilt = s->getTotalSuperWeaponsBuilt();
			r.superweaponFrames = s->getSuperWeaponFrames();
		}
		if (!r.defeated && p->isPlayerDead())
		{
			r.defeated = true;
			r.defeatedAt = frame;
		}
		r.sessionFrames = (ra3Stats && r.defeated) ? r.defeatedAt : frame;
		if (!r.won && TheVictoryConditions && TheVictoryConditions->hasAchievedVictory(p))
			r.won = true;
	}
	if (ra3Stats)
	{
		// (RA3 1.12 0x00601B60, E1) keep live outcome updated once players are defeated or victory is achieved
		bool anyWon = false;
		for (const RA3Game::PostGamePlayer &r : pg.players)
			if (r.won)
				anyWon = true;
		for (RA3Game::PostGamePlayer &r : pg.players)
			r.outcome = r.defeated ? 1 : (anyWon ? 0 : 3);
	}
	if (frame % pg.every == 0)
		samplePostGame();
}

/// the game ended: its record is kept (with its last sample) for the front end
void endPostGame()
{
	if (!g_postGameLive)
		return;
	g_postGameLive = false;
	RA3Game::PostGame &pg = g_postGame;
	const Bool ra3Stats = ScoreKeeper::ra3PostGameStatsOn();
	pg.over = true;
	if (ra3Stats)
	{
		// (RA3 1.12 0x00601B60, E1) outcome: 0 = Victory, 1 = Defeat, 2 = Disconnected, 3 = None
		bool anyWon = false;
		for (const RA3Game::PostGamePlayer &r : pg.players)
			if (r.won)
				anyWon = true;
		for (RA3Game::PostGamePlayer &r : pg.players)
		{
			r.sessionFrames = r.defeated ? r.defeatedAt : pg.frames;
			r.outcome = (r.defeated || !anyWon) ? 1 : 0;
		}
	}
	if (pg.frames > 0 && TheGlobalData && !TheGlobalData->m_headless && TheGlobalData->m_ra3Scenario.isEmpty()
	    && (!RA3Tutorial::isActive() || RA3CampaignData5::isMissionActive()) && !(TheRecorder && TheRecorder->isPlaybackMode()))
	{
		for (const RA3Game::PostGamePlayer &r : pg.players)
		{
			if (r.local && r.human && !r.side.empty())
			{
				RA3Profile::MatchRecord rec;
				if (RA3CampaignData5::isMissionActive())
				{
					rec.bucket = "campaign";
					rec.campaignMission = true;
				}
				else
				{
					rec.bucket = (TheGameInfo && TheGameInfo != TheSkirmishGameInfo) ? "unranked" : "skirmish";
				}
				rec.side = r.side;
				rec.won = r.won;
				rec.seconds = static_cast<int>((ra3Stats ? r.sessionFrames : pg.frames) / LOGICFRAMES_PER_SECOND);
				rec.structuresBuilt = r.structuresBuilt;
				rec.structuresLost = r.structuresLost;
				rec.structuresDestroyed = r.structuresKilled;
				rec.structuresCaptured = r.structuresCaptured;
				if (ra3Stats)
				{
					rec.structuresCapturedByEnemy = r.structuresCapturedByEnemy;
					rec.superWeaponsBuilt = r.superWeaponsBuilt;
					rec.structuresSold = r.structuresSold;
					rec.valueOfUnitsLost = r.valueOfUnitsLost;
					rec.valueOfUnitsKilled = r.valueOfUnitsKilled;
					rec.activatedUnitAbilities = r.unitAbilitiesUsed;
					rec.activatedCommanderPowers = r.commanderPowersUsed;
					rec.structuresInfiltrated = r.enemyStructuresInfiltrated;
				}
				rec.unitsBuilt = r.unitsBuilt;
				rec.unitsLost = r.unitsLost;
				rec.unitsKilled = r.unitsKilled;
				rec.resourcesGathered = r.moneyEarned;
				rec.resourcesSpent = r.moneySpent;
				RA3Profile::recordMatch(rec, false);
				break;
			}
		}
	}
	if (ra3Stats)
	{
		// (RA3 1.12 0x00842780 & 0x00625130, E1) samples remain strictly on 45-frame ticks (unless none was taken yet)
		if (pg.sampleFrames.empty())
			samplePostGame();
		return;
	}
	if (pg.sampleFrames.empty() || pg.sampleFrames.back() >= pg.frames)
		return;
	// a last sample when it ended: what the last one counted, the money as it ended
	for (RA3Game::PostGamePlayer &r : pg.players)
	{
		r.units.push_back(r.units.empty() ? 0 : r.units.back());
		r.structures.push_back(r.structures.empty() ? 0 : r.structures.back());
		r.money.push_back(r.moneyEarned);
	}
	pg.sampleFrames.push_back(pg.frames);
}
} // namespace

const RA3Game::PostGame &RA3Game::postGame()
{
	return g_postGame;
}

// --- (E263 12-14, the tester's reports 2 and 3) what game.mode() says ---------------------------------------------------
// Data/Lua/main.lua asks every 100 ms and shows the front end, the load screen or the in-game interface by the answer.
// (a) A game about to start: between the request and the load's beginning the logic is neither loading nor in a game for
// a frame or more (a tutorial lesson's restart: the game cleared, then RA3Tutorial::update starts the lesson; the command
// line's skirmish: the first frame is drawn before MSG_NEW_GAME is handled), and a poll in that gap showed the main menu.
// "loading" is said from the request on, 5 s at most (a start that fails). GGC_RA3_START_PENDING_OLD=1: as before.
// (b) After a load the first drawn frames are held under the load screen: the first frame drawn after a load (logic frame
// 1) is without the scene's shadows and lighting and the start's building stands low, the second (logic frame 2) and all
// after it are right, the camera right from the first (diag/e263/runs/e263dg2: E3, ours). That is our renderer's own, so is
// the remedy, not a copy of 1.12: 4 drawn frames and logic frame 2, 1 s at most (why our first frame is so: not found yet). GGC_RA3_LOAD_HOLD_OLD=1: as before.
namespace
{
enum { UI_PEND_NONE = 0, UI_PEND_CLEAR, UI_PEND_LOAD };
int g_uiPending = UI_PEND_NONE;
DWORD g_uiPendingSince = 0;
bool g_uiLaunchLooked = false;
bool g_uiWasLoading = false;
bool g_uiWasInGame = false;	// (a load may pass between two drawn frames: then the game is simply there)
bool g_uiHold = false;
DWORD g_uiHoldSince = 0;
unsigned g_uiHoldFrames = 0;

bool uiEnvOne(const char *name)
{
	const char *e = getenv(name);
	return e && e[0] == '1';
}

bool uiOff()
{
	return !TheGlobalData || !TheGlobalData->m_ra3Only || TheGlobalData->m_headless || TheGlobalData->m_ra3Scenario.isNotEmpty();
}

bool uiLoading()
{
	return TheGameLogic && (TheGameLogic->isLoadingMap() || TheGameLogic->isLoadingSave());
}

void uiStep()
{
	static const bool holdOld = uiEnvOne("GGC_RA3_LOAD_HOLD_OLD");
	const DWORD now = GetTickCount();
	const bool loading = uiLoading();
	const bool inGame = TheGameLogic && TheGameLogic->isInGame();
	if (g_uiPending != UI_PEND_NONE)
	{
		if (now - g_uiPendingSince > 5000)
			g_uiPending = UI_PEND_NONE;
		else if (g_uiPending == UI_PEND_CLEAR)
		{
			if (loading)
				g_uiPending = UI_PEND_NONE;
			else if (!inGame)
				g_uiPending = UI_PEND_LOAD;
		}
		else if (loading || inGame)
			g_uiPending = UI_PEND_NONE;
	}
	if ((g_uiWasLoading || !g_uiWasInGame) && !loading && inGame && !holdOld)
	{
		g_uiHold = true;
		g_uiHoldSince = now;
		g_uiHoldFrames = 0;
	}
	g_uiWasLoading = loading;
	g_uiWasInGame = inGame;
	if (g_uiHold && (!inGame || loading || now - g_uiHoldSince > 1000
					 || (g_uiHoldFrames >= 4 && TheGameLogic->getFrame() >= 2)))
		g_uiHold = false;
}
}

void RA3Game::noteStartPending(bool afterClear)
{
	static const bool old = uiEnvOne("GGC_RA3_START_PENDING_OLD");
	if (old || uiOff())
		return;
	g_uiPending = afterClear ? UI_PEND_CLEAR : UI_PEND_LOAD;
	g_uiPendingSince = GetTickCount();
}

void RA3Game::noteUiFrame()
{
	if (uiOff())
		return;
	uiStep();
	if (g_uiHold)
		++g_uiHoldFrames;
}

bool RA3Game::uiHold()
{
	return g_uiHold;
}

const char *RA3Game::uiMode()
{
	const bool loading = uiLoading();
	const char *mode = loading ? "loading" : (TheGameLogic && TheGameLogic->isInGame()) ? "game" : "shell";	// (the HEAD's)
	if (uiOff())
		return mode;
	// the command line's replay or map: the engine starts it, as -ra3skirmish above
	if (!g_uiLaunchLooked)
	{
		g_uiLaunchLooked = true;
		if (g_uiPending == UI_PEND_NONE && !loading && !(TheGameLogic && TheGameLogic->isInGame())
			&& (TheGlobalData->m_loadReplayGame.isNotEmpty() || TheGlobalData->m_initialFile.isNotEmpty()))
			noteStartPending();
	}
	uiStep();
	if (!loading && (g_uiPending != UI_PEND_NONE || g_uiHold))
		mode = "loading";
	return mode;
}
void RA3Game::update()
{
	// the intro leaves rendering off until the engine's main menu turns it back on; Red Alert 3 mode has
	// no such menu, so a game turns it back on (the intro may end after the game has started), and so
	// does the interface shown without a game (-ra3apt, -ra3ui: GameClient/RA3UI.h; R7.7: in a window always, the
	// front end is Red Alert 3's main menu)
	if (TheGlobalData->m_ra3Only && TheGlobalData->m_breakTheMovie
	    && ((TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame()) || TheGlobalData->m_ra3Apt.isNotEmpty()
	        || TheGlobalData->m_ra3UI.isNotEmpty() || !TheGlobalData->m_headless))
		TheWritableGlobalData->m_breakTheMovie = FALSE;
	if (TheGlobalData->m_ra3Only && TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame())
	{
		RA3AudioSettings4::update();
		if (!TheGameLogic->isGamePaused())
			RA3Scripts::updateSoundLevel(TheFramePacer->getUpdateTime());
	}
	if (TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame())
		updateScenario();
	recordPostGame();	// (R7.7)
	if (TheGlobalData->m_ra3Only)
	{
		RA3Tutorial::update();
		RA3CampaignData5::update();
		RAUChallenge::update();
		RA3Commander::update();
		if (Sage::kwMetaGameCoreOn())
			KWMetaGame::TheKWMetaGameLogic().update();
	}
	// (R5.12) the weapons' firing loops that should stop
	if (TheGlobalData->m_ra3Only && TheGameLogic && TheGameLogic->isInGame())
		RA3WeaponSounds::update();
	// RA3_HOLD_CAMERA=1: the view stays on the local player's start position; RA3_HOLD_CAMERA=x,y: on that
	// point of the map; RA3_HOLD_CAMERA=x,y,zoom: closer (zoom < 1) or further (pictures for tests: the view
	// scrolls when the mouse is at the edge of the window)
	const char *hold = getenv("RA3_HOLD_CAMERA");
	if (TheGlobalData->m_ra3Only && hold && TheTacticalView && TheGameLogic && TheGameLogic->isInGame()
	    && ThePlayerList && ThePlayerList->getLocalPlayer())
	{
		Coord3D at;
		Real zoom = 0;
		const int got = sscanf(hold, "%f,%f,%f", &at.x, &at.y, &zoom);
		if (got >= 2)
		{
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
			TheTacticalView->lookAt(&at);
			if (got == 3 && zoom > 0)
				TheTacticalView->setZoom(zoom);
		}
		else
		{
			AsciiString wp;
			wp.format("Player_%d_Start", ThePlayerList->getLocalPlayer()->getMpStartIndex() + 1);
			if (Waypoint *w = TheTerrainLogic->getWaypointByName(wp))
				TheTacticalView->lookAt(w->getLocation());
		}
	}
	// RA3_SCROLL_CAMERA=dx,dy: the view scrolls by that much every frame as the player scrolls it (through the
	// camera's limits: pictures of the edges of a map)
	const char *scroll = getenv("RA3_SCROLL_CAMERA");
	if (TheGlobalData->m_ra3Only && scroll && TheTacticalView && TheGameLogic && TheGameLogic->isInGame())
	{
		Coord2D delta;
		static int refused = 0;
		if (sscanf(scroll, "%f,%f", &delta.x, &delta.y) == 2 && !TheTacticalView->userScrollBy(&delta) && refused++ < 3)
			say("RA3_SCROLL_CAMERA: the camera is locked (frame %u)", TheGameClient ? TheGameClient->getFrame() : 0);
	}
	if (!g_mapReported && TheGlobalData->m_ra3Only && TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame()
	    && TheGameLogic->getFrame() >= 2)
	{
		g_mapReported = true;
		reportMap();
		// RA3_MAP_REPORT_EXIT=1: quit after the report (tools/ra3/maps.sh goes through every map this way)
		if (getenv("RA3_MAP_REPORT_EXIT"))
			TheGameEngine->setQuitting(TRUE);
	}
	if (g_imported.empty() || !TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (!g_spawned)
	{
		if (frame < 2)
			return;
		g_startFrame = frame;
		if (spawnList().empty())   // (only scenario objects)
		{
			g_spawned = true;
			return;
		}
		try
		{
			spawn();
		}
		catch (INIException &e)
		{
			say("spawning failed: %s", e.mFailureMessage ? e.mFailureMessage : "INI exception");
			g_units.clear();
		}
		catch (ErrorCode ec)
		{
			say("spawning failed with error code 0x%08X", (unsigned)ec);
			g_units.clear();
		}
		catch (int code)
		{
			say("spawning failed with code %d", code);
			g_units.clear();
		}
		catch (...)
		{
			say("spawning failed with an exception");
			g_units.clear();
		}
		return;
	}
	if (!TheGlobalData->m_ra3Test || g_units.empty())
		return;
	const UnsignedInt t = frame - g_startFrame;
	Object *t0 = g_target != INVALID_ID ? TheGameLogic->findObjectByID(g_target) : nullptr;
	if (t == 60 && t0)   // 2 s: drive towards the target, stopping short of it
	{
		for (ObjectID id : g_units)
			if (Object *o = TheGameLogic->findObjectByID(id))
				if (o->getAI())
				{
					Coord3D p = *o->getPosition();
					const Coord3D &q = *t0->getPosition();
					p.x += (q.x - p.x) * 0.45f;
					p.y += (q.y - p.y) * 0.45f;
					o->getAI()->aiMoveToPosition(&p, CMD_FROM_SCRIPT);
					say("order: move to %.0f %.0f", p.x, p.y);
				}
	}
	if (t == 270 && t0)  // 9 s: attack
	{
		for (ObjectID id : g_units)
			if (Object *o = TheGameLogic->findObjectByID(id))
				if (o->getAI())
				{
					o->getAI()->aiAttackObject(t0, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
					say("order: attack the target");
				}
	}
	if (t == 150)   // 5 s: click on the first unit where it is drawn, as the mouse would
	{
		Object *o = TheGameLogic->findObjectByID(g_units[0]);
		ICoord2D screen;
		if (o && TheTacticalView)
		{
			Coord3D c = *o->getPosition();
			c.z += o->getGeometryInfo().getMaxHeightAbovePosition() / 2;
			if (TheTacticalView->worldToScreen(&c, &screen))
			{
				Drawable *picked = TheTacticalView->pickDrawable(&screen, FALSE, PICK_TYPE_SELECTABLE);
				say("pick at screen %d %d: %s", screen.x, screen.y,
				    picked ? picked->getTemplate()->getName().str() : "nothing");
				if (picked && picked == o->getDrawable() && TheInGameUI)
				{
					TheInGameUI->deselectAllDrawables();
					TheInGameUI->selectDrawable(picked);
					say("selected it");
				}
			}
			else
				say("pick: the unit is not on screen");
		}
	}
	if (t == 600)   // 20 s: an enemy tank right behind the first unit (RA3 rear armor)
	{
		Object *o = TheGameLogic->findObjectByID(g_units[0]);
		Player *me = ThePlayerList->getLocalPlayer();
		Player *enemy = me ? enemyOf(me) : nullptr;
		if (o && enemy)
		{
			const Real a = o->getOrientation();
			Coord3D p = *o->getPosition();
			p.x -= Cos(a) * 110;
			p.y -= Sin(a) * 110;
			o->attemptHealing(1000.0f, o);   // back to full health, so the rear hits can be counted
			Object *t2 = create("AmericaTankCrusader", enemy, p, a);
			if (t2)
			{
				g_target = t2->getID();
				if (t2->getAI())
					t2->getAI()->aiAttackObject(o, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
				say("test: second target behind the unit, attacking it (rear hits should do 110%%)");
			}
		}
	}
	if (t % 30 == 0)
	{
		report(frame);
		if (TheTacticalView && !g_units.empty())
			if (Object *o = TheGameLogic->findObjectByID(g_units[0]))
				TheTacticalView->lookAt(o->getPosition());
	}
}

void RA3Game::reset()
{
	RA3AI::resetData();
	RA3Plan::reset();	// (R11.3) the planning mode's plan, the unit profile's movie
	RA3CampaignData5::capturePreResetSummary();
	RA3Tutorial::onGameReset();
	RA3Movie::stop();
	endPostGame();
	RA3WeaponSounds::reset();
	RA3VisualSettings6::reset();
	RA3AudioSettings4::reset();
	RA3CameraEngine::probeCommand("destroy", nullptr, 0);
	RA3CampaignData5::onGameReset();
	RAUChallenge::onGameReset();
	RA3Commander::reset();
	if (Sage::kwMetaGameCoreOn())
		KWMetaGame::TheKWMetaGameLogic().reset();
	if (g_scn.started && !g_scn.finished)
		scn("game ended: expectations %u passed, %u failed", g_scn.passed, g_scn.failed);
	// (R11.1) the gap log of the game that ended (nothing when it was written already, or nothing happened)
	RA3Game::gapReport("game ended");
	g_scn.started = false;
	g_scn.finished = false;
	g_scn.units.clear();
	g_scn.kinds.clear();
	g_scn.mine.clear();
	g_heard.clear();
	g_heardLast.clear();
	g_measures.clear();
	g_spawned = false;
	g_units.clear();
	g_target = INVALID_ID;
	g_mapReported = false;
}

// --- (R11.1) the gap log ([ra3gap], RA3Game.h) ---------------------------------------------------------------------
namespace
{

struct GapCount
{
	unsigned count = 0;
	std::string first;      ///< the first object or definition it came with
};

struct GapLog
{
	std::map<std::string, std::vector<std::string> > templates;   ///< engine template -> what the importer left out
	std::map<std::string, GapCount> imported;                      ///< item -> objects made with it
	std::set<std::string> seenTemplates;                           ///< (counted once per template's first object)
	enum { STATUSES = 256 };
	GapCount statusChecked[STATUSES];
	bool statusSet[STATUSES] = {};
	std::map<int, GapCount> conditionsNeeded;                      ///< model condition bit -> the models needing it
	ModelConditionFlags conditionsSeen;
	std::map<std::string, GapCount> unknownConditions;
	std::map<std::string, GapCount> notes;                         ///< "<kind>\t<what>" -> where
	std::set<std::string> firsts;                                  ///< what "first" was written for
};

GapLog &gapLog()
{
	static GapLog s_log;
	return s_log;
}

void gapFirst(const std::string &key, const char *fmt, ...)
{
	if (!gapLog().firsts.insert(key).second)
		return;
	char text[1024];
	va_list args;
	va_start(args, fmt);
	vsnprintf(text, sizeof(text), fmt, args);
	va_end(args);
	fprintf(stderr, "[ra3gap] first (frame %u): %s\n", TheGameLogic ? TheGameLogic->getFrame() : 0u, text);
}

const char *statusName(int index)
{
	for (const Sage::EnumName *e = Sage::ObjectStatusNames; e->name; ++e)
		if (e->value == index)
			return e->name;
	return "?";
}

} // namespace

bool RA3Game::gapLogging()
{
	static const bool on = getenv("GGC_RA3_GAP") && getenv("GGC_RA3_GAP")[0] == '1';
	return on;
}

void RA3Game::gapTemplate(const std::string &templateName, const std::vector<std::string> &items)
{
	if (!gapLogging())
		return;
	GapLog &g = gapLog();
	for (const std::string &item : items)
	{
		// an item of an object the definition made too ("<name>: Behaviors/..."): that object's
		const size_t colon = item.find(": ");
		std::string owner = templateName, what = item;
		if (colon != std::string::npos && colon > 0 && item.find_first_of(" /(", 0) > colon)
		{
			owner = Sage::objectName(item.substr(0, colon));
			what = item.substr(colon + 2);
		}
		std::vector<std::string> &list = g.templates[owner];
		if (std::find(list.begin(), list.end(), what) == list.end())
			list.push_back(what);
	}
}

void RA3Game::gapObjectCreated(const Object *obj)
{
	if (!gapLogging() || !obj)
		return;
	GapLog &g = gapLog();
	const std::string name = obj->getTemplate()->getName().str();
	auto it = g.templates.find(name);
	if (it == g.templates.end())
		return;
	const bool firstOfTemplate = g.seenTemplates.insert(name).second;
	for (const std::string &item : it->second)
	{
		GapCount &c = g.imported[item];
		++c.count;
		if (c.first.empty())
			c.first = name;
		if (firstOfTemplate)
			gapFirst("import\t" + item, "import %s (%s)", item.c_str(), name.c_str());
	}
}

void RA3Game::gapStatusChecked(int index, const Object *obj)
{
	if (!gapLogging() || index < 0 || index >= GapLog::STATUSES)
		return;
	GapLog &g = gapLog();
	if (g.statusSet[index])
		return;
	GapCount &c = g.statusChecked[index];
	++c.count;
	if (c.first.empty() && obj)
		c.first = obj->getTemplate()->getName().str();
}

void RA3Game::gapStatusSet(int index)
{
	if (gapLogging() && index >= 0 && index < GapLog::STATUSES)
		gapLog().statusSet[index] = true;
}

void RA3Game::gapConditionNeeded(int bit, const char *where)
{
	if (!gapLogging() || bit < 0)
		return;
	GapCount &c = gapLog().conditionsNeeded[bit];
	++c.count;
	if (c.first.empty() && where)
		c.first = where;
}

void RA3Game::gapConditionUnknown(const std::string &name)
{
	if (!gapLogging())
		return;
	GapCount &c = gapLog().unknownConditions[name.empty() ? std::string("(a bit with no name)") : name];
	++c.count;
}

void RA3Game::gapConditionsSet(const ModelConditionFlags &flags)
{
	if (gapLogging())
		gapLog().conditionsSeen.set(flags);
}

void RA3Game::gapNote(const char *kind, const char *what, const char *where)
{
	if (!gapLogging())
		return;
	const std::string key = std::string(kind ? kind : "rule") + "\t" + (what ? what : "?");
	GapCount &c = gapLog().notes[key];
	++c.count;
	if (c.first.empty() && where)
		c.first = where;
	gapFirst(key, "%s %s (%s)", kind ? kind : "rule", what ? what : "?", where ? where : "?");
}

void RA3Game::gapReport(const char *when)
{
	if (!gapLogging())
		return;
	GapLog &g = gapLog();
	// (nothing happened since the last one: nothing to write)
	bool any = !g.imported.empty() || !g.notes.empty();
	for (int i = 0; !any && i < GapLog::STATUSES; ++i)
		any = g.statusChecked[i].count && !g.statusSet[i];
	if (!any && !g.conditionsSeen.any())
		return;
	fprintf(stderr, "[ra3gap] summary (%s, frame %u)\n", when ? when : "", TheGameLogic ? TheGameLogic->getFrame() : 0u);
	for (const auto &e : g.imported)
		fprintf(stderr, "[ra3gap] import\t%s\t%u\t%s\n", e.first.c_str(), e.second.count, e.second.first.c_str());
	for (int i = 0; i < GapLog::STATUSES; ++i)
		if (g.statusChecked[i].count && !g.statusSet[i])
			fprintf(stderr, "[ra3gap] status\t%s\t%u\t%s\n", statusName(i), g.statusChecked[i].count,
			        g.statusChecked[i].first.c_str());
	for (const auto &e : g.conditionsNeeded)
		if (!g.conditionsSeen.test(e.first))
			fprintf(stderr, "[ra3gap] condition\t%s\t%u\t%s\n", ModelConditionFlags::getNameFromSingleBit(e.first), e.second.count,
			        e.second.first.c_str());
	for (const auto &e : g.unknownConditions)
		fprintf(stderr, "[ra3gap] condition-unknown\t%s\t%u\t\n", e.first.c_str(), e.second.count);
	for (const auto &e : g.notes)
		fprintf(stderr, "[ra3gap] %s\t%u\t%s\n", e.first.c_str(), e.second.count, e.second.first.c_str());
	// (what was set and seen in this game: a status or condition missing from one game's log may be in another's)
	std::string set, seen;
	for (int i = 0; i < GapLog::STATUSES; ++i)
		if (g.statusSet[i])
			set += std::string(set.empty() ? "" : " ") + statusName(i);
	for (Int bit = 0; bit < ModelConditionFlags::NumBits; ++bit)
		if (g.conditionsSeen.test(bit))
			if (const char *n = ModelConditionFlags::getNameFromSingleBit(bit))
				seen += std::string(seen.empty() ? "" : " ") + n;
	fprintf(stderr, "[ra3gap] set-statuses\t%s\n", set.c_str());
	fprintf(stderr, "[ra3gap] seen-conditions\t%s\n", seen.c_str());
	fprintf(stderr, "[ra3gap] end\n");
	fflush(stderr);
	// (forgotten: the next game counts afresh; what was imported stays)
	g.imported.clear();
	g.seenTemplates.clear();
	for (int i = 0; i < GapLog::STATUSES; ++i)
	{
		g.statusChecked[i] = GapCount();
		g.statusSet[i] = false;
	}
	g.conditionsSeen.clear();
	g.notes.clear();
	g.firsts.clear();
}
