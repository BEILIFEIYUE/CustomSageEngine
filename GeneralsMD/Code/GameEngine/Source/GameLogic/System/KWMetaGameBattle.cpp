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

// ---------------------------------------------------------------------------
// KWMetaGameBattle.cpp -- OpenCNC SAGE 2.0 Kane's Wrath 1.02 Global Conquest
// Auto-Resolve combat simulation (0x00511771 / 0x004C020C / 0x004EEC2E /
// 0x004D09ED / 0x00512047 / 0x0050E04B), MapZone + Tiberium arena selector
// (0x004D91F0 / 0x004D90F4), Strategic <-> Real-Time Tactical Arena roundtrip
// (0x00510AAC / 0x004EF0E8 / 0x004C075C / 0x004D8ADD / 0x0050E261), and
// Global Conquest save/load persistence.
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/KWMetaGameLogic.h"

#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RA3Game.h"
#include "Common/RandomValue.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/KWMetaGameModules.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameNetwork/GameInfo.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>

#ifdef _WIN32
#include <windows.h>
#endif

namespace KWMetaGame
{

namespace
{

float dist2DBattle(const Coord3D &a, const Coord3D &b)
{
	const float dx = a.x - b.x;
	const float dy = a.y - b.y;
	return std::sqrt(dx * dx + dy * dy);
}

std::string savesDirectoryPath()
{
	if (TheGameState && TheGameState->getSaveDirectory().isNotEmpty())
	{
		std::string dir = TheGameState->getSaveDirectory().str();
		while (!dir.empty() && (dir.back() == '\\' || dir.back() == '/'))
			dir.pop_back();
		return dir;
	}
	return ".";
}

std::string normalizeMetaSaveLeaf(const char *saveFileName)
{
	std::string clean = saveFileName ? saveFileName : "GlobalConquest";
	const size_t slash = clean.find_last_of("\\/");
	if (slash != std::string::npos)
		clean = clean.substr(slash + 1);
	if (_strnicmp(clean.c_str(), "KW_MG_", 6) != 0 && _strnicmp(clean.c_str(), "_KWTacticalTransitionTemp", 25) != 0)
		clean = "KW_MG_" + clean;
	if (clean.size() < 4 || _stricmp(clean.c_str() + clean.size() - 4, ".sav") != 0)
		clean += ".sav";
	return clean;
}

float veterancyCombatMult(int vet)
{
	switch (vet)
	{
		case 1: return 1.15f;
		case 2: return 1.30f;
		case 3: return 1.60f;
		default: return 1.0f;
	}
}

} // namespace

MetaBattleState *Logic::findBattle(int battleUid)
{
	for (MetaBattleState &b : m_battles)
		if (b.uid == battleUid)
			return &b;
	return nullptr;
}

const MetaBattleState *Logic::findBattle(int battleUid) const
{
	for (const MetaBattleState &b : m_battles)
		if (b.uid == battleUid)
			return &b;
	return nullptr;
}

// IDA 0x004D91F0 + 0x004D90F4: MapZone polygon + 50.0-radius Tiberium averaging arena selector
std::string Logic::selectTacticalArenaMap(const Coord3D &pos, int participantCount, int &outTibZone, std::string &outZoneName)
{
	outTibZone = classifyTiberiumZone(pos);
	outZoneName = findMapZoneAtPosition(pos);
	const int pg = std::max(0, std::min(2, participantCount - 2)); // 0=2P, 1=3P, 2=4P

	const MapZoneSpec *zone = !outZoneName.empty() ? findMapZone(outZoneName.c_str()) : nullptr;
	if (!zone && !allMapZones().empty())
		zone = &allMapZones().front();

	if (zone)
	{
		const std::vector<std::string> *candidates = &zone->maps[pg][outTibZone];
		if (candidates->empty())
			candidates = &zone->maps[0][outTibZone];
		if (candidates->empty())
		{
			for (int t = 0; t < 3 && candidates->empty(); ++t)
				candidates = &zone->maps[0][t];
		}
		if (!candidates->empty())
		{
			const int pick = GameLogicRandomValue(0, static_cast<Int>(candidates->size()) - 1);
			const std::string &mapShort = (*candidates)[static_cast<size_t>(pick)];
			return "data\\maps\\official\\" + mapShort + "\\" + mapShort + ".map";
		}
	}
	return "data\\maps\\official\\bamap_ew01_2\\bamap_ew01_2.map";
}

void Logic::detectAndCreateBattles()
{
	if (!TheGameLogic || !Sage::kwMetaGameBattleOn())
		return;

	// Clean resolved battles from previous turns
	for (MetaBattleState &oldB : m_battles)
		destroyMapPawn(oldB.markerObjectID);
	m_battles.clear();
	for (MetaStrikeForceState &sf : m_strikeForces)
		sf.engagedBattleUid = 0;

	// Cluster hostile StrikeForces & Bases within engagement radius
	std::set<ObjectID> assigned;
	for (size_t i = 0; i < m_strikeForces.size(); ++i)
	{
		MetaStrikeForceState &sfA = m_strikeForces[i];
		if (sfA.aliveUnitCount() == 0 || assigned.count(sfA.objectID))
			continue;
		const Object *objA = TheGameLogic->findObjectByID(sfA.objectID);
		if (!objA || objA->isEffectivelyDead())
			continue;
		const KWMetaGameAIUpdate *aiA = KWMetaGameAIUpdate::of(objA);
		const float engageRad = (aiA && aiA->getEngageRadius() > 0.0f) ? aiA->getEngageRadius() : 65.0f;

		std::vector<MetaBattleCombatant> group;
		std::set<int> distinctOwners;
		Coord3D battlePos = *objA->getPosition();

		// Check hostile bases first so battle anchors on defending base
		for (const MetaBaseState &b : m_bases)
		{
			if (assigned.count(b.objectID)) continue;
			const Object *bo = TheGameLogic->findObjectByID(b.objectID);
			if (!bo || bo->isEffectivelyDead()) continue;
			if (dist2DBattle(*objA->getPosition(), *bo->getPosition()) <= engageRad + 25.0f)
			{
				battlePos = *bo->getPosition();
				MetaBattleCombatant bc;
				bc.ownerSlot = b.ownerSlot;
				bc.subfaction = b.subfaction;
				bc.isBase = true;
				bc.strategicObjectID = b.objectID;
				bc.displayName = b.customName.empty() ? subfactionBaseObjectName(b.subfaction) : b.customName;
				bc.initialValue = 2000 * b.tier + (b.hasDefenses ? 1500 : 0);
				group.push_back(std::move(bc));
				distinctOwners.insert(b.ownerSlot);
			}
		}

		// Collect all StrikeForces (friendly + hostile) within cluster radius of battlePos
		for (MetaStrikeForceState &sfB : m_strikeForces)
		{
			if (sfB.aliveUnitCount() == 0 || assigned.count(sfB.objectID)) continue;
			const Object *objB = TheGameLogic->findObjectByID(sfB.objectID);
			if (!objB || objB->isEffectivelyDead()) continue;
			if (dist2DBattle(battlePos, *objB->getPosition()) <= engageRad + 30.0f)
			{
				MetaBattleCombatant sc;
				sc.ownerSlot = sfB.ownerSlot;
				sc.subfaction = sfB.subfaction;
				sc.isBase = false;
				sc.strategicObjectID = sfB.objectID;
				sc.displayName = sfB.customName;
				sc.initialValue = sfB.currentTotalValue();
				group.push_back(std::move(sc));
				distinctOwners.insert(sfB.ownerSlot);
			}
		}

		if (distinctOwners.size() < 2)
			continue; // No hostile contact

		MetaBattleState battle;
		battle.uid = m_nextBattleUid++;
		battle.position = battlePos;
		battle.combatants = std::move(group);
		battle.arenaMapPath = selectTacticalArenaMap(battlePos, static_cast<int>(distinctOwners.size()), battle.tiberiumZone, battle.mapZoneName);

		bool humanPresent = false;
		int forcedRestriction = 0;
		for (const MetaBattleCombatant &c : battle.combatants)
		{
			assigned.insert(c.strategicObjectID);
			if (!c.isBase)
				if (MetaStrikeForceState *sf = findStrikeForce(c.strategicObjectID))
					sf->engagedBattleUid = battle.uid;
			if (const MetaGamePlayerState *ps = player(c.ownerSlot))
				if (ps->isHuman)
					humanPresent = true;
			const int r = battleRestriction(c.strategicObjectID);
			if (r != 0)
				forcedRestriction = r;
		}
		battle.restrictionMode = forcedRestriction;

		const std::string &markerName = staticData().battleMarker.empty() ? std::string("Marker_Battle") : staticData().battleMarker;
		if (Object *marker = spawnMapPawn(markerName.c_str(), localHumanSlot(), battlePos, 0.0f))
			battle.markerObjectID = marker->getID();

		// IDA 0x00512047: AI-vs-AI battles auto-resolve instantly without popping human choice dialog!
		const bool headlessAuto = TheGlobalData && TheGlobalData->m_headless;
		if (!humanPresent || headlessAuto)
		{
			battle.awaitingHumanChoice = false;
			battle.autoResolving = true;
		}
		else
		{
			battle.awaitingHumanChoice = true;
			battle.autoResolving = false;
		}

		const int uid = battle.uid;
		m_battles.push_back(std::move(battle));
		if (!humanPresent || headlessAuto)
			startAutoResolveBattle(uid, /*instant=*/true);
	}
}

bool Logic::startAutoResolveBattle(int battleUid, bool instant)
{
	MetaBattleState *battle = findBattle(battleUid);
	if (!battle || battle->resolved)
		return false;
	battle->awaitingHumanChoice = false;
	battle->autoResolving = true;
	battle->nextAutoResolveStepFrame = TheGameLogic ? TheGameLogic->getFrame() : 0u;

	if (instant)
	{
		int safety = 0;
		while (!battle->resolved && safety++ < 256)
		{
			battle->nextAutoResolveStepFrame = 0;
			updateBattlePhase();
			battle = findBattle(battleUid);
			if (!battle)
				break;
		}
	}
	return true;
}

bool Logic::requestAutoResolveRetreat(int battleUid, int ownerSlot)
{
	MetaBattleState *battle = findBattle(battleUid);
	if (!battle || battle->resolved)
		return false;
	bool found = false;
	for (MetaBattleCombatant &c : battle->combatants)
	{
		if (c.ownerSlot == ownerSlot && !c.isBase && !c.retreating)
		{
			c.retreating = true;
			c.retreatFramesLeft = 2; // +30% incoming damage penalty during retreat disengage (0x00511771)
			found = true;
		}
	}
	return found;
}

// IDA 0x00511771 + 0x004C020C + 0x004EEC2E + 0x004D09ED + 0x0050E04B:
// Auto-Resolve combat round simulation (3-frame UI step pacing when human watches, instant for AI-vs-AI)
void Logic::updateBattlePhase()
{
	if (!TheGameLogic)
	{
		advanceToPhase(MG_PHASE_UPKEEP);
		return;
	}

	const StaticDataSpec &sd = staticData();
	const UnsignedInt now = TheGameLogic->getFrame();
	bool anyPending = false;

	for (MetaBattleState &battle : m_battles)
	{
		if (battle.resolved)
			continue;
		anyPending = true;
		if (battle.awaitingHumanChoice)
			continue; // Waiting for UI choice (Play Tactical Battle vs Auto-Resolve)
		if (!battle.autoResolving || now < battle.nextAutoResolveStepFrame)
			continue;

		battle.nextAutoResolveStepFrame = now + 3; // 3-frame step pacing (0x00511771)
		++battle.autoResolveRound;

		// Gather active owner slots still fighting in this battle
		std::set<int> activeSides;
		for (MetaBattleCombatant &c : battle.combatants)
		{
			if (c.retreating)
			{
				if (--c.retreatFramesLeft <= 0)
					continue; // Retreated out of combat
			}
			if (c.isBase)
			{
				if (findBase(c.strategicObjectID) != nullptr)
					activeSides.insert(c.ownerSlot);
			}
			else
			{
				if (const MetaStrikeForceState *sf = findStrikeForce(c.strategicObjectID))
					if (sf->aliveUnitCount() > 0)
						activeSides.insert(c.ownerSlot);
			}
		}

		if (activeSides.size() <= 1 || battle.autoResolveRound > 120)
		{
			battle.resolved = true;
			battle.autoResolving = false;
			battle.winnerOwnerSlot = activeSides.empty() ? -1 : *activeSides.begin();

			// Writeback survivors, remove wiped StrikeForces/Bases, displace retreated StrikeForces (0x0050E04B)
			std::vector<ObjectID> wipedSFs;
			std::vector<ObjectID> wipedBases;
			for (const MetaBattleCombatant &c : battle.combatants)
			{
				if (c.isBase)
				{
					if (c.ownerSlot != battle.winnerOwnerSlot && battle.winnerOwnerSlot >= 0)
						wipedBases.push_back(c.strategicObjectID);
				}
				else if (MetaStrikeForceState *sf = findStrikeForce(c.strategicObjectID))
				{
					sf->engagedBattleUid = 0;
					if (sf->aliveUnitCount() == 0)
						wipedSFs.push_back(sf->objectID);
					else if (c.retreating || c.ownerSlot != battle.winnerOwnerSlot)
					{
						if (Object *pawn = TheGameLogic->findObjectByID(sf->objectID))
						{
							Coord3D retreatPos = *pawn->getPosition();
							retreatPos.x += (c.ownerSlot % 2 == 0) ? -65.0f : 65.0f;
							retreatPos.y += -40.0f;
							retreatPos.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(retreatPos.x, retreatPos.y) : retreatPos.z;
							pawn->setPosition(&retreatPos);
						}
					}
				}
			}
			for (ObjectID sid : wipedSFs)
				decommissionStrikeForce(sid, false);
			for (ObjectID bid : wipedBases)
				decommissionBase(bid, false);
			destroyMapPawn(battle.markerObjectID);
			recalculateAOIAndAuras();
			continue;
		}

		// Execute one combat exchange round (0x004EEC2E / 0x004C020C / 0x004D09ED)
		std::map<int, float> outgoingDamageBySide;
		for (const MetaBattleCombatant &c : battle.combatants)
		{
			if (!activeSides.count(c.ownerSlot))
				continue;
			if (c.isBase)
			{
				MetaBaseState *b = findBase(c.strategicObjectID);
				if (!b || b->isDecoy)
					continue;
				if (b->boobyTrapped)
				{
					outgoingDamageBySide[c.ownerSlot] += 800.0f;
					b->boobyTrapped = false;
				}
				const uint32_t maxBaseShots = sd.maxAutoresolveAttacksPerBase > 0 ? sd.maxAutoresolveAttacksPerBase : 15u;
				if (b->autoResolveAttacksThisTurn < maxBaseShots)
				{
					++b->autoResolveAttacksThisTurn;
					const float baseDmg = (sd.autoresolveDamageOfBase > 0.0f ? sd.autoresolveDamageOfBase : 1500.0f) * 0.20f
						* (b->hasDefenses ? 1.5f : 0.75f) * static_cast<float>(b->tier);
					outgoingDamageBySide[c.ownerSlot] += baseDmg;
				}
			}
			else if (const MetaStrikeForceState *sf = findStrikeForce(c.strategicObjectID))
			{
				if (c.retreating)
					continue; // Retreating units don't fire
				float sfRoundPower = 0.0f;
				for (const MetaStrikeForceUnitEntry &u : sf->units)
				{
					if (u.healthFraction <= 0.001f)
						continue;
					const float variance = GameLogicRandomValueReal(0.90f, 1.10f);
					sfRoundPower += static_cast<float>(u.maxCost) * 0.14f * u.healthFraction
						* veterancyCombatMult(u.veterancy) * sf->damageBonusMult * variance;
				}
				outgoingDamageBySide[c.ownerSlot] += sfRoundPower;
			}
		}

		// Distribute damage across opposing sides' units (with +30% retreat penalty & veterancy gain on kills)
		for (const auto &kv : outgoingDamageBySide)
		{
			const int attackerSlot = kv.first;
			const int numEnemySides = std::max(1, static_cast<int>(activeSides.size()) - 1);
			const float dmgPerSide = kv.second / static_cast<float>(numEnemySides);

			for (MetaBattleCombatant &victimC : battle.combatants)
			{
				if (victimC.ownerSlot == attackerSlot || !activeSides.count(victimC.ownerSlot))
					continue;
				if (victimC.isBase)
				{
					MetaBaseState *vb = findBase(victimC.strategicObjectID);
					if (!vb) continue;
					// Base absorbs damage if no friendly StrikeForces remain protecting it
					bool hasFriendlySF = false;
					for (const MetaBattleCombatant &ally : battle.combatants)
						if (!ally.isBase && ally.ownerSlot == victimC.ownerSlot)
							if (const MetaStrikeForceState *asf = findStrikeForce(ally.strategicObjectID))
								if (asf->aliveUnitCount() > 0) { hasFriendlySF = true; break; }
					if (!hasFriendlySF && dmgPerSide > 450.0f * static_cast<float>(vb->tier))
					{
						if (!vb->tacticalStructures.empty())
							vb->tacticalStructures.pop_back();
						if (vb->tacticalStructures.empty())
							decommissionBase(vb->objectID, false);
					}
					continue;
				}

				MetaStrikeForceState *vsf = findStrikeForce(victimC.strategicObjectID);
				if (!vsf || vsf->aliveUnitCount() == 0)
					continue;
				float remainingPool = dmgPerSide * (victimC.retreating ? 1.30f : 1.0f) / std::max(0.5f, vsf->armorBonusMult);
				int killsScored = 0;
				for (MetaStrikeForceUnitEntry &vu : vsf->units)
				{
					if (vu.healthFraction <= 0.001f || remainingPool <= 1.0f)
						continue;
					const float unitMaxHpEquiv = std::max(100.0f, static_cast<float>(vu.maxCost) * veterancyCombatMult(vu.veterancy));
					const float curHp = vu.healthFraction * unitMaxHpEquiv;
					if (remainingPool >= curHp)
					{
						remainingPool -= curHp;
						vu.healthFraction = 0.0f;
						battle.casualtiesValue[victimC.ownerSlot] += vu.maxCost;
						++killsScored;
					}
					else
					{
						vu.healthFraction = std::max(0.01f, (curHp - remainingPool) / unitMaxHpEquiv);
						remainingPool = 0.0f;
					}
				}

				// Award veterancy promotions to attacker units for kills (0x004D09ED)
				if (killsScored > 0)
				{
					for (const MetaBattleCombatant &atkC : battle.combatants)
					{
						if (atkC.ownerSlot != attackerSlot || atkC.isBase)
							continue;
						if (MetaStrikeForceState *asf = findStrikeForce(atkC.strategicObjectID))
						{
							for (MetaStrikeForceUnitEntry &au : asf->units)
							{
								if (killsScored <= 0) break;
								if (au.healthFraction > 0.001f && au.veterancy < 3)
								{
									++au.veterancy;
									--killsScored;
								}
							}
						}
					}
				}
			}
		}
	}

	if (!anyPending)
		advanceToPhase(MG_PHASE_UPKEEP);
}

// ---------------------------------------------------------------------------
// Strategic <-> Real-Time Tactical Arena Transition (0x00510AAC / 0x004EF0E8)
// ---------------------------------------------------------------------------
bool Logic::beginTacticalArenaBattle(int battleUid)
{
	if (!Sage::kwMetaGameBattleOn() || !TheGameState)
		return false;
	MetaBattleState *battle = findBattle(battleUid);
	if (!battle || battle->resolved)
		return false;

	battle->awaitingHumanChoice = false;
	m_transition = BattleTransitionState();
	m_transition.inTacticalBattle = true;
	m_transition.returningToStrategic = false;
	m_transition.battleUid = battleUid;
	m_transition.strategicMapPath = m_activeMapName.str();
	m_transition.arenaMapPath = battle->arenaMapPath;
	m_transition.tiberiumZone = battle->tiberiumZone;
	m_transition.strategicTurn = m_turn;
	m_transition.humanStrategicSlot = localHumanSlot();

	// Group combatants by strategic ownerSlot
	std::map<int, BattleTransitionState::ArenaSideSpec> sideMap;
	for (const MetaBattleCombatant &c : battle->combatants)
	{
		const MetaGamePlayerState *ps = player(c.ownerSlot);
		if (!ps) continue;
		auto &side = sideMap[c.ownerSlot];
		side.strategicSlot = c.ownerSlot;
		side.subfaction = c.subfaction;
		side.isHuman = ps->isHuman;
		side.aiDifficulty = ps->aiDifficulty;
		if (c.isBase)
		{
			if (const MetaBaseState *b = findBase(c.strategicObjectID))
			{
				side.hasBase = true;
				side.strategicBaseID = b->objectID;
				side.baseTier = b->tier;
				side.baseHasPower = b->hasPower;
				side.baseHasDefenses = b->hasDefenses;
				side.baseStratMask = b->stratBuildingMask;
				side.baseStructures = b->tacticalStructures;
			}
		}
		else if (const MetaStrikeForceState *sf = findStrikeForce(c.strategicObjectID))
		{
			side.strikeForceIDs.push_back(sf->objectID);
			side.strikeForceUnits.push_back(sf->units);
		}
	}
	for (auto &kv : sideMap)
		m_transition.arenaSides.push_back(std::move(kv.second));

	// Ensure human side is placed at slot 0 so RA3Game::startSkirmish assigns local player to slot 0
	for (size_t i = 1; i < m_transition.arenaSides.size(); ++i)
	{
		if (m_transition.arenaSides[i].isHuman)
		{
			std::swap(m_transition.arenaSides[0], m_transition.arenaSides[i]);
			break;
		}
	}

	// Save full strategic world snapshot so returning restores 100% of world cities, Tiberium, scripts, and armies!
	std::string savedPath;
	saveGlobalConquest("_KWTacticalTransitionTemp", &savedPath);
	m_transition.strategicTempSavePath = savedPath;

	RA3Game::SkirmishSlot skSlots[MAX_SLOTS];
	const int slotCount = std::min<int>(MAX_SLOTS, static_cast<int>(m_transition.arenaSides.size()));
	for (int i = 0; i < slotCount; ++i)
	{
		const auto &side = m_transition.arenaSides[static_cast<size_t>(i)];
		if (i == 0 && side.isHuman)
		{
			skSlots[i].state = SLOT_PLAYER;
			std::strncpy(skSlots[i].difficulty, "medium", sizeof(skSlots[i].difficulty) - 1);
		}
		else
		{
			const int diff = std::max(0, std::min(3, side.aiDifficulty));
			skSlots[i].state = (diff == 0) ? SLOT_EASY_AI : ((diff == 1) ? SLOT_MED_AI : SLOT_BRUTAL_AI);
			const char *diffName = (diff == 0) ? "easy" : ((diff == 1) ? "medium" : ((diff == 2) ? "hard" : "brutal"));
			std::strncpy(skSlots[i].difficulty, diffName, sizeof(skSlots[i].difficulty) - 1);
		}
		int ptIdx = -1;
		if (ThePlayerTemplateStore)
		{
			const char *ptRaw = subfactionPlayerTemplateName(side.subfaction);
			AsciiString prefixed("PlayerTemplate:");
			prefixed.concat(ptRaw);
			ptIdx = ThePlayerTemplateStore->getTemplateNumByName(prefixed);
			if (ptIdx < 0)
				ptIdx = ThePlayerTemplateStore->getTemplateNumByName(AsciiString(ptRaw));
		}
		skSlots[i].faction = ptIdx;
		skSlots[i].color = i;
		skSlots[i].team = -1;
		skSlots[i].position = i;
	}

	if (TheGameLogic && TheGameLogic->isInGame())
	{
		TheGameLogic->clearGameData(FALSE);
		if (TheGameEngine)
			TheGameEngine->setQuitting(FALSE);
	}
	AsciiString why;
	return RA3Game::startSkirmish(m_transition.arenaMapPath.c_str(), 10000, skSlots, slotCount, why);
}

// IDA 0x004EF0E8 + 0x004C075C + 0x004D8ADD: Spawn StrikeForce units, floor((N_air+3)/4) temp Airfields, and Base structures!
Bool Logic::placeTacticalArenaStart(Int slotNum, Int startPos, Player *player, const PlayerTemplate *pt)
{
	(void)pt;
	if (!m_transition.inTacticalBattle || !player || !TheTerrainLogic || !TheThingFactory)
		return TRUE;

	const int sideIdx = (slotNum >= 0 && slotNum < static_cast<int>(m_transition.arenaSides.size()))
		? slotNum : -1;
	if (sideIdx < 0)
		return TRUE;

	BattleTransitionState::ArenaSideSpec &side = m_transition.arenaSides[static_cast<size_t>(sideIdx)];
	side.tacticalPlayerIndex = player->getPlayerIndex();
	side.spawnedUnitObjectIDs.clear();
	side.spawnedUnitSFIndex.clear();
	side.spawnedUnitEntryIndex.clear();
	side.spawnedBaseStructureIDs.clear();

	AsciiString wpName;
	wpName.format("Player_%d_Start", startPos + 1);
	const Waypoint *startWp = TheTerrainLogic->getFirstWaypoint();
	while (startWp && !(startWp->getName() == wpName))
		startWp = startWp->getNext();
	if (!startWp)
		startWp = TheTerrainLogic->getFirstWaypoint();
	if (!startWp)
		return TRUE;

	const Coord3D origin = *startWp->getLocation();
	Team *team = player->getDefaultTeam();
	const StaticDataSpec &sd = staticData();

	auto spawnTacticalObj = [&](const std::string &rawName, float ox, float oy) -> Object *
	{
		if (rawName.empty())
			return nullptr;
		SageAssetManager *mgr = SageAssetManager::mapManager() ? SageAssetManager::mapManager() : TheSageAssetManager;
		const std::string engName = Sage::objectName(rawName);
		const ThingTemplate *tt = TheThingFactory->findTemplate(AsciiString(engName.c_str()), FALSE);
		if (!tt && mgr)
		{
			RA3Game::ensureObjectImported(rawName.c_str());
			tt = TheThingFactory->findTemplate(AsciiString(engName.c_str()), FALSE);
		}
		if (!tt)
			tt = TheThingFactory->findTemplate(AsciiString(rawName.c_str()), FALSE);
		if (!tt)
			return nullptr;
		Object *obj = TheThingFactory->newObject(tt, team);
		if (!obj)
			return nullptr;
		Coord3D p;
		p.x = origin.x + ox;
		p.y = origin.y + oy;
		p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
		obj->setPosition(&p);
		return obj;
	};

	// 1. Defending MetaGameBase structures (0x004D8ADD)
	if (side.hasBase)
	{
		int bIdx = 0;
		for (const std::string &stName : side.baseStructures)
		{
			const float angle = static_cast<float>(bIdx) * 0.85f;
			const float ring = 70.0f + 45.0f * static_cast<float>(bIdx / 6);
			if (Object *bObj = spawnTacticalObj(stName, std::cos(angle) * ring, std::sin(angle) * ring))
			{
				player->onStructureCreated(nullptr, bObj);
				player->onStructureConstructionComplete(nullptr, bObj, FALSE);
				side.spawnedBaseStructureIDs.push_back(bObj->getID());
				++bIdx;
			}
		}
	}

	// 2. Count aircraft & spawn floor((N_air + 3) / 4) temporary Airfields (0x004C075C)
	int aircraftCount = 0;
	for (const auto &sfVec : side.strikeForceUnits)
		for (const MetaStrikeForceUnitEntry &u : sfVec)
			if (u.healthFraction > 0.001f && u.isAircraft)
				++aircraftCount;
	const int tempAirfieldsNeeded = (aircraftCount + 3) / 4;
	if (tempAirfieldsNeeded > 0 && side.subfaction >= 0 && side.subfaction < SUBFACTION_COUNT)
	{
		std::string afName = sd.tempAirfieldBySubfaction[side.subfaction];
		if (afName.empty())
		{
			const ParentFaction pf = parentFactionOf(side.subfaction);
			afName = pf == PARENT_FACTION_NOD ? "NODAirTower" : (pf == PARENT_FACTION_ALIEN ? "ALIENGravityStabilizer" : "GDIAirTower");
		}
		for (int a = 0; a < tempAirfieldsNeeded; ++a)
		{
			if (Object *af = spawnTacticalObj(afName, -90.0f - 55.0f * a, -60.0f))
			{
				player->onStructureCreated(nullptr, af);
				player->onStructureConstructionComplete(nullptr, af, FALSE);
			}
		}
	}

	// 3. Spawn StrikeForce units in grid formation with exact HP fraction and veterancy rank (0x004EF0E8)
	int uPlaced = 0;
	for (size_t sfIdx = 0; sfIdx < side.strikeForceUnits.size(); ++sfIdx)
	{
		const auto &uVec = side.strikeForceUnits[sfIdx];
		for (size_t uIdx = 0; uIdx < uVec.size(); ++uIdx)
		{
			const MetaStrikeForceUnitEntry &ue = uVec[uIdx];
			if (ue.healthFraction <= 0.001f)
				continue;
			const int col = uPlaced % 6;
			const int row = uPlaced / 6;
			Object *uObj = spawnTacticalObj(ue.objectName, 35.0f * (col - 2.5f), 35.0f * (row + 1));
			if (!uObj)
				continue;
			if (ue.veterancy > 0 && uObj->getExperienceTracker())
				uObj->getExperienceTracker()->setVeterancyLevel(static_cast<VeterancyLevel>(std::min(3, ue.veterancy)), FALSE);
			if (ue.healthFraction < 0.999f)
			{
				if (BodyModuleInterface *bm = uObj->getBodyModule())
				{
					const Real targetHp = std::max(1.0f, bm->getMaxHealth() * ue.healthFraction);
					bm->internalChangeHealth(targetHp - bm->getHealth());
				}
			}
			side.spawnedUnitObjectIDs.push_back(uObj->getID());
			side.spawnedUnitSFIndex.push_back(static_cast<int>(sfIdx));
			side.spawnedUnitEntryIndex.push_back(static_cast<int>(uIdx));
			++uPlaced;
		}
	}

	return TRUE;
}

void Logic::updateTacticalArenaMonitor()
{
	if (!m_transition.inTacticalBattle || !TheGameLogic || TheGameLogic->getFrame() < 45)
		return;

	int aliveSides = 0;
	int lastAliveStrategicSlot = -1;
	for (const BattleTransitionState::ArenaSideSpec &side : m_transition.arenaSides)
	{
		bool hasLivingAsset = false;
		for (ObjectID uid : side.spawnedUnitObjectIDs)
		{
			const Object *o = TheGameLogic->findObjectByID(uid);
			if (o && !o->isEffectivelyDead()) { hasLivingAsset = true; break; }
		}
		if (!hasLivingAsset)
		{
			for (ObjectID bid : side.spawnedBaseStructureIDs)
			{
				const Object *o = TheGameLogic->findObjectByID(bid);
				if (o && !o->isEffectivelyDead()) { hasLivingAsset = true; break; }
			}
		}
		if (hasLivingAsset)
		{
			++aliveSides;
			lastAliveStrategicSlot = side.strategicSlot;
		}
	}

	if (aliveSides <= 1)
		completeTacticalArenaAndReturn(lastAliveStrategicSlot);
}

// IDA 0x0050E261 + 0x0050DDDC: Record tactical survivors' HP/veterancy & return to strategic world map
void Logic::completeTacticalArenaAndReturn(int winnerStrategicSlot)
{
	if (!m_transition.inTacticalBattle || !TheGameLogic)
		return;

	m_transition.tacticalWinnerStrategicSlot = winnerStrategicSlot;

	// Capture surviving unit HP fractions & veterancy ranks before leaving tactical arena
	for (BattleTransitionState::ArenaSideSpec &side : m_transition.arenaSides)
	{
		for (auto &sfVec : side.strikeForceUnits)
			for (MetaStrikeForceUnitEntry &ue : sfVec)
				ue.healthFraction = 0.0f;

		for (size_t i = 0; i < side.spawnedUnitObjectIDs.size(); ++i)
		{
			const Object *o = TheGameLogic->findObjectByID(side.spawnedUnitObjectIDs[i]);
			if (!o || o->isEffectivelyDead())
				continue;
			const int sfIdx = side.spawnedUnitSFIndex[i];
			const int uIdx = side.spawnedUnitEntryIndex[i];
			if (sfIdx >= 0 && sfIdx < static_cast<int>(side.strikeForceUnits.size())
				&& uIdx >= 0 && uIdx < static_cast<int>(side.strikeForceUnits[sfIdx].size()))
			{
				MetaStrikeForceUnitEntry &ue = side.strikeForceUnits[sfIdx][uIdx];
				const BodyModuleInterface *bm = o->getBodyModule();
				ue.healthFraction = (bm && bm->getMaxHealth() > 0.0f)
					? std::max(0.05f, std::min(1.0f, bm->getHealth() / bm->getMaxHealth())) : 1.0f;
				if (const ExperienceTracker *et = o->getExperienceTracker())
					ue.veterancy = std::max(ue.veterancy, static_cast<int>(et->getVeterancyLevel()));
			}
		}

		if (side.hasBase)
		{
			std::vector<std::string> survivingStructures;
			for (size_t i = 0; i < side.spawnedBaseStructureIDs.size() && i < side.baseStructures.size(); ++i)
			{
				const Object *o = TheGameLogic->findObjectByID(side.spawnedBaseStructureIDs[i]);
				if (o && !o->isEffectivelyDead())
					survivingStructures.push_back(side.baseStructures[i]);
			}
			side.baseStructures = std::move(survivingStructures);
		}
	}

	m_transition.inTacticalBattle = false;
	m_transition.returningToStrategic = true;

	// Restore strategic world snapshot and apply tactical battle outcome!
	if (loadGlobalConquest("_KWTacticalTransitionTemp"))
	{
		if (MetaBattleState *battle = findBattle(m_transition.battleUid))
		{
			battle->resolved = true;
			battle->awaitingHumanChoice = false;
			battle->autoResolving = false;
			battle->winnerOwnerSlot = winnerStrategicSlot;
			destroyMapPawn(battle->markerObjectID);
		}
		for (const BattleTransitionState::ArenaSideSpec &side : m_transition.arenaSides)
		{
			for (size_t sfIdx = 0; sfIdx < side.strikeForceIDs.size(); ++sfIdx)
			{
				if (MetaStrikeForceState *sf = findStrikeForce(side.strikeForceIDs[sfIdx]))
				{
					sf->units = side.strikeForceUnits[sfIdx];
					sf->engagedBattleUid = 0;
					if (sf->aliveUnitCount() == 0)
						decommissionStrikeForce(sf->objectID, false);
				}
			}
			if (side.hasBase)
			{
				if (side.baseStructures.empty() || (winnerStrategicSlot >= 0 && side.strategicSlot != winnerStrategicSlot))
					decommissionBase(side.strategicBaseID, false);
				else if (MetaBaseState *b = findBase(side.strategicBaseID))
					b->tacticalStructures = side.baseStructures;
			}
		}
		recalculateAOIAndAuras();
		syncAllVisualConditions();
	}
	m_transition.returningToStrategic = false;
}

// ---------------------------------------------------------------------------
// Global Conquest Save / Load Persistence
// ---------------------------------------------------------------------------
bool Logic::saveGlobalConquest(const char *saveFileName, std::string *outPath)
{
	if (!saveFileName || !*saveFileName || !TheGameState)
		return false;
	const std::string leaf = normalizeMetaSaveLeaf(saveFileName);
	if (outPath)
		*outPath = leaf;
	UnicodeString desc;
	desc.translate(saveFileName);
	const SaveResult res = TheGameState->saveGame(AsciiString(leaf.c_str()), desc, SAVE_FILE_TYPE_NORMAL);
	return res.saveCode == SC_OK;
}

bool Logic::loadGlobalConquest(const char *saveFileName)
{
	if (!saveFileName || !*saveFileName || !TheGameState)
		return false;
	const std::string leaf = normalizeMetaSaveLeaf(saveFileName);
	if (TheGameLogic && TheGameLogic->isInGame())
	{
		TheGameLogic->clearGameData(FALSE);
		if (TheGameEngine)
			TheGameEngine->setQuitting(FALSE);
	}
	AvailableGameInfo agi;
	agi.filename = AsciiString(leaf.c_str());
	return TheGameState->loadGame(agi) == SC_OK;
}

std::vector<std::string> Logic::listGlobalConquestSaves() const
{
	std::vector<std::string> out;
#ifdef _WIN32
	const std::string pattern = savesDirectoryPath() + "\\KW_MG_*.sav";
	WIN32_FIND_DATAA fd;
	HANDLE h = FindFirstFileA(pattern.c_str(), &fd);
	if (h != INVALID_HANDLE_VALUE)
	{
		do
		{
			if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
				out.push_back(fd.cFileName);
		} while (FindNextFileA(h, &fd));
		FindClose(h);
	}
#endif
	std::sort(out.begin(), out.end());
	return out;
}

} // namespace KWMetaGame
