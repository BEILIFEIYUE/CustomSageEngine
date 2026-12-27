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
// CC3GettingBuiltBehavior.h -- Command & Conquer 3 1.9 GettingBuiltBehavior
// (0x66E105 / 0x5F6B7E ctor, 0x665228 dtor, 0x6075FC onObjectCreated,
// 0x6655D5 onDelete, 0x613025 startBuilding, 0x6132F9 spawnWorkerAndStartBuilding,
// 0x5CF57E recalcRebuildFrames, 0x65A8E0 stopBuilding, 0x5F6C97 pauseBuilding,
// 0x665274 update, 0x65ABB1 checkCompletion, 0x65AA82 checkWorker,
// 0x5C02DE getRebuildCost, 0x5C0364 canAffordRebuild, 0x5CF52A canStartRebuild,
// 0x5F6D3D addLinkedObject, 0x5E360F hasLinkedObject, 0x5F6E15 canCancelLinkedWall,
// 0x65A715 cancelLinkedWall, 0x5F71BB xfer).
// ---------------------------------------------------------------------------

#pragma once

#include <vector>

#include "Common/AsciiString.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/DisabledTypes.h"
#include "Common/GameAudio.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

class Object;
class Player;
class ThingTemplate;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class CC3GettingBuiltBehaviorModuleData : public UpdateModuleData
{
public:
	AsciiString m_workerTemplate;          ///< +8
	AsciiString m_evilWorkerTemplate;      ///< +12
	Real m_spawnTimerSeconds = -1.0f;      ///< +16
	const WeaponTemplate *m_healWeapon = nullptr; ///< +20
	Real m_rebuildTimeSeconds = 0.0f;      ///< +24
	Real m_disallowRebuildRange = 0.0f;    ///< +28
	Real m_rebuildCostPercent[BODYDAMAGETYPE_COUNT]; ///< +32..44 (Pristine, Damaged, ReallyDamaged, Rubble)
	AsciiString m_selfBuildingLoop;        ///< +48
	AsciiString m_selfRepairFromDamageLoop; ///< +52
	AsciiString m_selfRepairFromRubbleLoop; ///< +56
	Bool m_hasDisallowRebuildFilter = FALSE; ///< +60
	WeaponObjectFilter m_disallowRebuildFilter;
	Bool m_testFaction = FALSE;            ///< +64
	Bool m_rebuildWhenDead = FALSE;        ///< +65
	Bool m_useSpawnTimerWithoutWorker = FALSE; ///< +66

	CC3GettingBuiltBehaviorModuleData();

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3GettingBuiltBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3GettingBuiltBehavior, "CC3GettingBuiltBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(CC3GettingBuiltBehavior, CC3GettingBuiltBehaviorModuleData)

public:
	struct LinkedWallEntry
	{
		ObjectID id = INVALID_ID;
		Coord3D pos;
		Real angle = 0.0f;
	};

	CC3GettingBuiltBehavior(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static CC3GettingBuiltBehavior *of(const Object *obj);

	virtual void onObjectCreated() override;
	virtual void onDelete() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;

	// GettingBuiltBehaviorInterface contract (0xA8FE94 slots 1..26)
	Bool spawnWorkerAndStartBuilding(Bool isFreeBuild);
	void recalcRebuildFrames();
	void stopBuilding(Object *canceller);
	Bool startBuilding(Bool isFreeBuild);
	void pauseBuilding();
	Bool isActivelyBuilding() const { return m_isActivelyBuilding; }
	Bool canAffordRebuild(const Player *player) const;
	Bool canStartRebuild() const;
	Bool hasNoWorkerTemplate() const { return getCC3GettingBuiltBehaviorModuleData()->m_workerTemplate.isEmpty(); }
	void setInstantBuild(Bool instant) { m_isInstantBuild = instant; }
	Bool isInstantBuild() const { return m_isInstantBuild; }
	Real getRebuildCost(const Player *player) const;
	UnsignedInt getTotalBuildFrames() const { return m_totalBuildFrames; }
	Bool isRepairingFromDead() const { return m_isRepairingFromDead; }
	Bool isRepairingFromAlive() const { return m_isRepairingFromAlive; }
	Bool hasSpawnedWorker() const { return m_spawnedWorker; }
	void setDelayFrames(UnsignedInt frames);
	void addLinkedObject(const Object *other);
	Bool isPartOfWallGroupActivelyBuilding() const;
	Real getWallGroupRebuildCost(const Player *player) const;
	void startWallGroupBuilding(Bool isFreeBuild);
	Bool canAffordWallGroupRebuild(const Player *player) const;
	Bool hasLinkedObject(ObjectID id) const;
	Int getLinkedObjectState(Int index, LinkedWallEntry *outEntry) const;
	Bool canCancelLinkedWall() const;
	void cancelLinkedWall();

private:
	const ThingTemplate *resolveWorkerTemplate(const Player *player) const;
	Bool isRebuildBlockedByNearbyObjects() const;
	Bool checkWorkerAndTimer(Real frameSeconds);
	void checkCompletion();
	void stopLoopSound();
	void startLoopSound();

	AudioHandle m_loopSound = AHSV_NoSound;      ///< +44
	Real m_spawnTimerRemaining = 0.0f;           ///< +48
	UnsignedInt m_totalBuildFrames = 0;          ///< +52
	Bool m_workerRetreating = FALSE;             ///< +56
	Bool m_wasDeadState = FALSE;                 ///< +57
	Bool m_isActivelyBuilding = FALSE;           ///< +58
	Bool m_hasEverCompleted = FALSE;             ///< +59
	Bool m_healWeaponFired = FALSE;              ///< +60
	Bool m_isRepairingFromDead = FALSE;          ///< +61
	Bool m_isInstantBuild = FALSE;               ///< +62
	Int m_moneySpentSoFar = 0;                   ///< +64
	Bool m_spawnedWorker = FALSE;                ///< +68
	Bool m_needsCompletionCheck = TRUE;          ///< +69
	Bool m_isFreeBuild = FALSE;                  ///< +70
	Int m_rebuildTotalCost = 0;                  ///< +72
	Real m_startHealthFraction = 0.0f;           ///< +76
	Bool m_isRepairingFromAlive = FALSE;         ///< +80
	std::vector<LinkedWallEntry> m_linkedObjects; ///< +84
};
