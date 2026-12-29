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
// RA3SpecialPowerTemplate.h -- Standalone 1:1 Red Alert 3 / Uprising
// SpecialPowerTemplate and RA3SpecialPowerStore
// (AssetTypeSpecialPowerTemplate.xsd: SpecialPowerTemplate 0x81D85EFA,
// RA3 sizeof=552B / EP1 sizeof=584B; retail IDA 0x0070A610 availability &
// independent RequiredPlayerTech/ForbiddenPlayerTech check, 0x0083FA00 user
// conditions, 0x006FB480 scramble check, 0x006EC6D0 target status, 0x00839C50
// reload time).
// Completely independent of Zero Hour SpecialPower / SpecialPowerTemplate /
// SpecialPowerStore and ScienceType.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/AudioEventRTS.h"
#include "Common/GameCommon.h"
#include "Common/ModelState.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/SubsystemInterface.h"
#include "GameLogic/RA3GameDependency.h"
#include "GameLogic/RA3ObjectFilter.h"

#include <map>
#include <string>
#include <vector>

class INI;
class Object;
class Player;
class RA3PlayerTech;
class SageAssetManager;
namespace Sage { struct Asset; }

enum RA3SpecialPowerTargetType CPP_11(: Int)
{
	RA3_SPTARGET_INVALID = -1,
	RA3_SPTARGET_LOCATION = 0,
	RA3_SPTARGET_LOCATION_AND_ANGLE = 1,
	RA3_SPTARGET_OBJECT = 2,
	RA3_SPTARGET_OBJECT_OR_LOCATION = 3,
	RA3_SPTARGET_NONE = 4
};

/// Native 32-bit SpecialPowerTemplateBitFlag mask (+28 Flags)
enum RA3SpecialPowerBitFlag : UnsignedInt
{
	RA3_SPFLAG_NEEDS_TARGET                        = (1u << 0),
	RA3_SPFLAG_NEEDS_OBJECT_FILTER                 = (1u << 1),
	RA3_SPFLAG_NO_FORBIDDEN_OBJECTS                = (1u << 2),
	RA3_SPFLAG_NO_FORBIDDEN_MODEL_STATES           = (1u << 3),
	RA3_SPFLAG_WATER_OK                            = (1u << 4),
	RA3_SPFLAG_LIMIT_DISTANCE                      = (1u << 5),
	RA3_SPFLAG_RESPECT_RECHARGE_TIME_DISCOUNT      = (1u << 6),
	RA3_SPFLAG_PATHABLE_ONLY                       = (1u << 7),
	RA3_SPFLAG_NOT_CLIFF_CELL                      = (1u << 8),
	RA3_SPFLAG_FOGGED_SHROUDED_CELLS_OK            = (1u << 9),
	RA3_SPFLAG_KILL_SPECIAL_OBJECTS                = (1u << 10),
	RA3_SPFLAG_TARGET_NEEDS_OBJECT_STATUS          = (1u << 11),
	RA3_SPFLAG_SHARED_SYNC                         = (1u << 12),
	RA3_SPFLAG_HAS_PUBLIC_TIMER                    = (1u << 13),
	RA3_SPFLAG_IS_PLAYER_POWER                     = (1u << 14),
	RA3_SPFLAG_FIND_REACHABLE_TARGETS              = (1u << 15),
	RA3_SPFLAG_IGNORE_MAP_EXTENTS                  = (1u << 16),
	RA3_SPFLAG_IGNORE_SELF_IN_NEEDED_OBJECT_FILTER = (1u << 17),
	RA3_SPFLAG_NOT_IN_NANOSWARM                    = (1u << 18),
	RA3_SPFLAG_NOT_ON_BRIDGE                       = (1u << 19),
	RA3_SPFLAG_NOT_BENEATH_BRIDGE                  = (1u << 20),
	RA3_SPFLAG_NOT_WHILE_BENEATH_BRIDGE            = (1u << 21),
	RA3_SPFLAG_DISABLE_FOR_MULTIPLE_SELECTION      = (1u << 22),
	RA3_SPFLAG_CHECK_SPECIALPOWERSTORE_CANUSE      = (1u << 23),
	RA3_SPFLAG_USE_CHAINED_COMMAND_MONEY           = (1u << 24),
	RA3_SPFLAG_CANNOT_LEAVE_ENCLOSURE              = (1u << 25),
	RA3_SPFLAG_DO_NOT_REACQUIRE_TARGET             = (1u << 26),
	RA3_SPFLAG_NOT_ON_OBSTACLES                    = (1u << 27),
	RA3_SPFLAG_CAN_NOT_BE_SCRAMBLED                = (1u << 28),
	RA3_SPFLAG_CANNOT_TARGET_SELF                  = (1u << 29),
	RA3_SPFLAG_TREAT_BRIDGES_AS_LOCATIONS          = (1u << 30),
	RA3_SPFLAG_PATHABLE_ONLY_NO_LOCOMOTOR_CHECK    = (1u << 31)
};

class RA3SpecialPowerTemplate
{
public:
	RA3SpecialPowerTemplate();

	Bool initFromAsset(const Sage::Asset &asset, Sage::Game game, const char *engineKeyName = nullptr);

	AsciiString getName() const { return m_name; }
	const AsciiString &getNameRef() const { return m_name; }
	const AsciiString &getRawName() const { return m_rawName; }
	NameKeyType getNameKey() const { return m_nameKey; }
	UnsignedInt getID() const { return m_id; }
	UnsignedInt getInstanceId() const { return m_instanceId; }
	Sage::Game getGame() const { return m_game; }

	// Strings & metadata
	const AsciiString &getDisplayName() const { return m_displayName; }
	const AsciiString &getDescription() const { return m_description; }
	Int getTargetType() const { return m_targetType; }
	Int getRA3TargetType() const { return m_targetType; }
	Int getNumTargets() const { return m_numTargets; }
	Int getRestrictionType() const { return m_restrictionType; }
	Bool getWaypointModeTerminal() const { return m_waypointModeTerminal; }

	// Native 32-bit Flags (+28)
	UnsignedInt getFlags() const { return m_flags; }
	Bool hasFlag(UnsignedInt flagMask) const { return (m_flags & flagMask) != 0; }

	Bool needsTarget() const { return hasFlag(RA3_SPFLAG_NEEDS_TARGET); }
	Bool needsObjectFilter() const { return hasFlag(RA3_SPFLAG_NEEDS_OBJECT_FILTER); }
	Bool noForbiddenObjects() const { return hasFlag(RA3_SPFLAG_NO_FORBIDDEN_OBJECTS); }
	Bool ra3NoForbiddenModelStates() const { return hasFlag(RA3_SPFLAG_NO_FORBIDDEN_MODEL_STATES); }
	Bool ra3WaterOK() const { return hasFlag(RA3_SPFLAG_WATER_OK); }
	Bool ra3HasCastRange() const { return hasFlag(RA3_SPFLAG_LIMIT_DISTANCE); }
	Bool ra3RespectRechargeDiscount() const { return hasFlag(RA3_SPFLAG_RESPECT_RECHARGE_TIME_DISCOUNT); }
	Bool ra3PathableOnly() const { return hasFlag(RA3_SPFLAG_PATHABLE_ONLY); }
	Bool ra3NotCliffCell() const { return hasFlag(RA3_SPFLAG_NOT_CLIFF_CELL); }
	Bool ra3FoggedCellsOK() const { return hasFlag(RA3_SPFLAG_FOGGED_SHROUDED_CELLS_OK); }
	Bool ra3KillSpecialObjects() const { return hasFlag(RA3_SPFLAG_KILL_SPECIAL_OBJECTS); }
	Bool targetNeedsObjectStatus() const { return hasFlag(RA3_SPFLAG_TARGET_NEEDS_OBJECT_STATUS); }
	Bool isSharedNSync() const { return ra3SharedSync(); }
	Bool ra3SharedSync() const;
	Bool hasPublicTimer() const { return hasFlag(RA3_SPFLAG_HAS_PUBLIC_TIMER); }
	Bool hasRA3PublicTimer() const { return hasFlag(RA3_SPFLAG_HAS_PUBLIC_TIMER); }
	Bool ra3IsPlayerPower() const { return hasFlag(RA3_SPFLAG_IS_PLAYER_POWER); }
	Bool ra3FindReachableTargets() const { return hasFlag(RA3_SPFLAG_FIND_REACHABLE_TARGETS); }
	Bool ra3IgnoreMapExtents() const { return hasFlag(RA3_SPFLAG_IGNORE_MAP_EXTENTS); }
	Bool ra3IgnoreSelfInFilter() const { return hasFlag(RA3_SPFLAG_IGNORE_SELF_IN_NEEDED_OBJECT_FILTER); }
	Bool ra3NotInNanoswarm() const { return hasFlag(RA3_SPFLAG_NOT_IN_NANOSWARM); }
	Bool ra3NotOnBridge() const { return hasFlag(RA3_SPFLAG_NOT_ON_BRIDGE); }
	Bool ra3NotBeneathBridge() const { return hasFlag(RA3_SPFLAG_NOT_BENEATH_BRIDGE); }
	Bool ra3NotWhileBeneathBridge() const { return hasFlag(RA3_SPFLAG_NOT_WHILE_BENEATH_BRIDGE); }
	Bool ra3DisableForMultipleSelection() const { return hasFlag(RA3_SPFLAG_DISABLE_FOR_MULTIPLE_SELECTION); }
	Bool ra3CheckSpecialPowerStoreCanUse() const { return hasFlag(RA3_SPFLAG_CHECK_SPECIALPOWERSTORE_CANUSE); }
	Bool ra3UseChainedCommandMoney() const { return hasFlag(RA3_SPFLAG_USE_CHAINED_COMMAND_MONEY); }
	Bool ra3CannotLeaveEnclosure() const { return hasFlag(RA3_SPFLAG_CANNOT_LEAVE_ENCLOSURE); }
	Bool ra3DoNotReacquireTarget() const { return hasFlag(RA3_SPFLAG_DO_NOT_REACQUIRE_TARGET); }
	Bool ra3NotOnObstacles() const { return hasFlag(RA3_SPFLAG_NOT_ON_OBSTACLES); }
	Bool ra3CannotBeScrambled() const { return hasFlag(RA3_SPFLAG_CAN_NOT_BE_SCRAMBLED); }
	Bool ra3CannotTargetSelf() const { return hasFlag(RA3_SPFLAG_CANNOT_TARGET_SELF); }
	Bool ra3TreatBridgesAsLocations() const { return hasFlag(RA3_SPFLAG_TREAT_BRIDGES_AS_LOCATIONS); }
	Bool ra3PathableOnlyNoLoco() const { return hasFlag(RA3_SPFLAG_PATHABLE_ONLY_NO_LOCOMOTOR_CHECK); }
	Bool kwRechargeAllObjectPowersOnUse() const { return m_kwRechargeAllObjectPowersOnUse; }

	// Timing, money, ranges, cursor, view object
	Real getReloadSeconds() const { return m_reloadSeconds; }
	Real getRA3ReloadSeconds() const { return m_reloadSeconds; }
	UnsignedInt getReloadTime() const { return getReloadFrames(); }
	UnsignedInt getReloadFrames() const;
	Int getMoney() const { return m_money; }
	Int getRA3Money() const { return m_money; }
	const AsciiString &getTimerImage() const { return m_timerImage; }
	const AsciiString &getRA3TimerImage() const { return m_timerImage; }

	Real getRadiusCursorRadius() const { return m_radiusCursorRadius; }
	Real getRA3RadiusLogic() const { return m_radiusCursorRadius; }
	Real getReachableTargetsRadius() const { return m_reachableTargetsRadius; }
	Real getRA3SearchRadius() const { return ra3FindReachableTargets() ? m_reachableTargetsRadius : m_radiusCursorRadius; }

	Real getRA3MaxCastRange() const { return ra3HasCastRange() ? m_maxCastRange : -1.0f; }
	Real getRA3MinCastRange() const { return m_minCastRange; }
	Real getRA3ForbiddenObjectRange() const { return m_forbiddenObjectRange; }

	UnsignedInt getViewObjectDuration() const { return m_viewObjectDurationFrames; }
	Real getViewObjectRange() const { return m_viewObjectRange; }

	// Audio, Eva & Voice hashes
	const AudioEventRTS *getInitiateSound() const { return &m_initiateSound; }
	const AudioEventRTS *getInitiateAtTargetSound() const { return &m_initiateAtLocationSound; }
	const AsciiString &getRA3EvaInitiate(Int toWhom) const
	{
		return toWhom == 0 ? m_evaInitiateOwner : toWhom == 1 ? m_evaInitiateAlly : m_evaInitiateEnemy;
	}
	const AsciiString &getRA3EvaSuccess() const { return m_evaSuccess; }
	const AsciiString &getRA3EvaSelectingTarget() const { return m_evaSelectingTarget; }
	UnsignedInt getRA3VoiceHash(Int slot) const { return (slot >= 0 && slot < 8) ? m_voiceHashes[slot] : 0u; }

	// Native PlayerTech & GameDependency & ObjectFilter references
	const RA3PlayerTech *getRequiredPlayerTech() const { return m_requiredPlayerTech; }
	const std::vector<const RA3PlayerTech *> &getForbiddenPlayerTechs() const { return m_forbiddenPlayerTechs; }
	const RA3GameDependency &getGameDependency() const { return m_dependency; }

	const RA3ObjectFilter *getRA3ObjectFilter() const { return (needsObjectFilter() && m_objectFilter.isSet()) ? &m_objectFilter : nullptr; }
	const RA3ObjectFilter *getRA3ForbiddenObjectFilter() const { return (noForbiddenObjects() && m_forbiddenObjectFilter.isSet()) ? &m_forbiddenObjectFilter : nullptr; }
	const std::vector<AsciiString> &getRA3DisallowedTargetModelStates() const { return m_disallowedTargetModelStates; }

	// Runtime validation helpers (0x0070A610 / 0x0083FA00 / 0x006FB480 / 0x006EC6D0)
	Bool playerTechAllows(const Player *player) const;
	Bool ra3DepAllows(const Object *user) const;
	Bool ra3UserAllows(const Object *user) const;
	Bool ra3ScrambleBlocks(const Object *user) const;
	Bool ra3TargetAllows(const Object *target) const;
	/// (795680) the objects in its area are of its kind: ObjectFilter, statuses, model states. None of its flags matters here
	Bool ra3Affects(const Object *target, const Object *user) const;
	static Bool ra3ScrambleAbilityOld();

private:
	friend class RA3SpecialPowerStore;

	Bool ra3StatusesAllow(const Object *target) const;

	AsciiString m_name;
	AsciiString m_rawName;
	NameKeyType m_nameKey;
	UnsignedInt m_id;
	UnsignedInt m_instanceId;
	Sage::Game m_game;

	AsciiString m_displayName;
	AsciiString m_description;
	Int m_targetType;
	Int m_numTargets;
	UnsignedInt m_flags;
	Real m_reloadSeconds;
	AudioEventRTS m_initiateSound;
	AudioEventRTS m_initiateAtLocationSound;
	UnsignedInt m_viewObjectDurationFrames;
	Real m_viewObjectRange;
	Real m_radiusCursorRadius;

	std::vector<AsciiString> m_preventConditions;
	std::vector<AsciiString> m_requiredConditions;
	std::vector<AsciiString> m_disallowedTargetModelStates;
	std::vector<AsciiString> m_requiredTargetStatus;
	std::vector<AsciiString> m_disallowedTargetStatus;

	Real m_maxCastRange;
	Real m_minCastRange;
	Real m_forbiddenObjectRange;

	AsciiString m_evaSuccess;
	AsciiString m_evaSelectingTarget;
	AsciiString m_evaInitiateOwner;
	AsciiString m_evaInitiateAlly;
	AsciiString m_evaInitiateEnemy;
	UnsignedInt m_voiceHashes[8];

	Int m_restrictionType;
	Int m_money;
	AsciiString m_timerImage;
	Real m_reachableTargetsRadius;
	Bool m_waypointModeTerminal;

	UnsignedInt m_requiredPlayerTechId;
	std::vector<UnsignedInt> m_forbiddenPlayerTechIds;
	const RA3PlayerTech *m_requiredPlayerTech;
	std::vector<const RA3PlayerTech *> m_forbiddenPlayerTechs;

	RA3ObjectFilter m_objectFilter;
	RA3ObjectFilter m_forbiddenObjectFilter;
	RA3GameDependency m_dependency;
	Bool m_kwRechargeAllObjectPowersOnUse = FALSE;
};

class RA3SpecialPowerStore : public SubsystemInterface
{
public:
	RA3SpecialPowerStore();
	virtual ~RA3SpecialPowerStore() override;

	virtual void init() override {}
	virtual void reset() override {}
	virtual void update() override {}

	void clear();
	void loadFromAssetManager(SageAssetManager *mgr);
	void resolveTechReferences();

	RA3SpecialPowerTemplate *createOrGet(const char *engineName, Sage::Game game = Sage::currentGame());

	const RA3SpecialPowerTemplate *findSpecialPowerTemplate(const char *name, Sage::Game preferredGame = Sage::currentGame()) const;
	const RA3SpecialPowerTemplate *findSpecialPowerTemplate(const AsciiString &name, Sage::Game preferredGame = Sage::currentGame()) const
	{
		return findSpecialPowerTemplate(name.str(), preferredGame);
	}
	const RA3SpecialPowerTemplate *findSpecialPowerTemplateByID(UnsignedInt id) const;
	const RA3SpecialPowerTemplate *findSpecialPowerTemplateByAssetId(UnsignedInt instanceId, Sage::Game game = Sage::currentGame()) const;

	/// Retail IDA 0x0070A610: full availability check for `obj` and its controlling player
	Bool canUseSpecialPower(Object *obj, const RA3SpecialPowerTemplate *specialPowerTemplate) const;

	static void parseRA3SpecialPowerTemplateINI(INI *ini, void *instance, void *store, const void *userData);

private:
	std::vector<RA3SpecialPowerTemplate *> m_all;
	std::map<std::string, RA3SpecialPowerTemplate *> m_byLowerName;
	std::map<unsigned long long, RA3SpecialPowerTemplate *> m_byGameAndAssetId;
};

extern RA3SpecialPowerStore *TheRA3SpecialPowerStore;
