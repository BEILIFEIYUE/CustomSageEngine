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
// RA3AudioSettings4.h -- CustomSageEngine (Red Alert 3, Phase 4 Audio, EVA & PathMusic):
// Client-only loader and IDA-verified runtime driver for all 17 Phase 4 dynamic
// music, condition nugget, EVA settings, animation sound settings, audio LOD,
// and LargeGroupAudioMap assets + LargeGroupAudioClientUpdate 4-grid driver
// (strictly 0-CRC).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameType.h"
#include "Lib/BaseType.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class Drawable;
class Object;
class Player;
class WeaponTemplate;

namespace RA3AudioSettings4
{

// Master Phase 4 gates (rules 4 + RA3 only, 0-CRC).
Bool pathMusicDynamicOn(); // CSE_RA3_PATH_MUSIC_DYNAMIC_OLD
Bool audioSettingsOn();    // CSE_RA3_AUDIO_SETTINGS_P4_OLD

/// whether a drawable is in the view (set by the view that draws; none: headless)
typedef bool (*OnScreenQuery)(const Drawable *draw);
void setOnScreenQuery(OnScreenQuery query);

void ensureLoaded();
void reset();
void update();

// 1. EvaSettings (0x8CC42BF2, TheEvaSettings) + AudioSettings enemy-sighted gate
struct EvaSettingsSpec
{
	bool valid = false;
	int enemySightedMaxVoicePositionScanRange = 1100;
	float maxTimeToKeepJumpToEventsSec = 60.0f;
	float maxTimeBeforeResettingLastJumpToSec = 3.0f;
	int minDistanceBetweenJumpToEvents = 400;
	bool playEnemySightedEventsOnlyFromNearbyUnits = false;
};

/// AudioSettings' TimeSinceLastAttackForVoiceRetreatToCastle (seconds) and DistanceToLookForEnemiesForVoiceRetreatToCastle: a unit
/// answers as one under attack when hurt within that time (7188A0) with an enemy that near (877870)
float voiceAttackSeconds();
float voiceEnemyRange();
/// (87A8F0) how much of a base there may be where a unit comes from, and must be where it goes, for it to be going back to one
int mostCampAtStart();
int leastCampAtEnd();
/// AudioSettings' MinVolumeBeforeFade (1: full volume; 0: not in the data)
float quietestSoundBegun();

// 2. AnimationSoundSettings (0x4D9B7C79, TheAnimationSound, 0x51DB70)
struct AnimationSoundSettingsSpec
{
	bool valid = false;
	int minMicrophoneDistanceToDirty = 75;
	float dirtyDistanceSq = 5625.0f;
};

// 3. AudioLOD (0x11D8BAC7, Low & High in GameLOD.xml)
struct AudioProcessorReq
{
	int processorType = 0;
	int minMHz = 0;
};

struct AudioLODEntry
{
	std::string name;
	int level = 0; // 0 = LOW, 1 = HIGH
	int maximumAmbientStreams = 0;
	float cpuLimiterLevel = 0.0f;
	float cpuLimiterLevelDebug = 0.0f;
	int maxVoices = 20;
	int outputBitRate = 22050;
	uint32_t minimumLogicalProcessors = 0;
	bool allowReverb = false;
	bool allowCPULimiter = false;
	bool allowVolumeCompressor = false;
	std::vector<AudioProcessorReq> processors;
};

// 4. LargeGroupAudioMap (0x1FD451BF, 0x9283C0)
struct LargeGroupSoundKeyPair
{
	uint32_t nameHash = 0;
	std::string soundName;
	std::vector<uint32_t> keys;
};

struct LargeGroupAudioMapEntry
{
	std::string name;
	uint32_t size = 250;
	float handOffModeTimeSec = 1.0f;
	float maximumAudioSpeed = 100.0f;
	uint16_t startThreshold = 5;
	uint16_t stopThreshold = 4;
	bool ignoreStealthedUnits = true;
	bool excludeDying = false;
	std::vector<uint32_t> reqModelCondWords;
	std::vector<uint32_t> excModelCondWords;
	std::vector<uint32_t> reqStatusWords;
	std::vector<uint32_t> excStatusWords;
	std::vector<LargeGroupSoundKeyPair> sounds;
};

struct LargeGroupRuntimeStatus
{
	bool anyPlaying = false;
	int activeMaxWeight = 0;
	int totalStarts = 0;
	int totalStops = 0;
	int registeredUnits = 0;
	std::string activeSoundName;
};

// 5. PathMusic dynamic state machine status
struct PathMusicDynamicStatus
{
	bool enabled = false;
	bool initialized = false;
	std::string stateSetName;
	std::string currentStateName;
	std::string factionEventName;
	std::string lastEventName;
	int transitionCount = 0;
	int eventCount = 0;
};

struct SummaryStats
{
	int loadedAssetTypes = 0; // out of 17 Phase 4 newly wired asset types
	int stateSets = 0;
	int dynamicStates = 0;
	int dynamicTransitions = 0;
	int eventSets = 0;
	int conditionNuggets = 0;
	int audioLODs = 0;
	int largeGroupMaps = 0;
};

SummaryStats summaryStats();
const EvaSettingsSpec &evaSettings();
const AnimationSoundSettingsSpec &animationSoundSettings();
const std::vector<AudioLODEntry> &audioLODs();
const AudioLODEntry *audioLODByLevel(int level);
const std::vector<LargeGroupAudioMapEntry> &largeGroupAudioMaps();
LargeGroupRuntimeStatus largeGroupStatus();
PathMusicDynamicStatus pathMusicStatus();

// Check whether an enemy sighted EVA should pass the EvaSettings nearby-unit range filter.
Bool shouldAllowEnemySightedEva(const Object *sightedEnemy, const Player *localPlayer);

// Runtime event notifications (strictly client-side 0-CRC).
void notifyCombatDamage(const Object *attacker, const Object *victim, const WeaponTemplate *weapon, Real damageDealt);
void notifyObjectKilled(const Object *victim, const Object *killer);
void notifyEvaEventPlayed(const char *evaEventName, const Coord3D *pos = nullptr);

// Script / scenario control over PathMusic dynamic state system (0x5565F0..0x556640).
Bool setDynamicStateSet(const char *stateSetName);
void setDynamicSystemEnabled(Bool enable);
Bool enableDefaultDynamicSystem();
Bool resumeDynamicSystem();
void suspendDynamicMusic();			///< (0x916420) the game chooses no music until it is let go on, and starts afresh then
void letDynamicMusicGoOn();			///< (0x556600) if it had begun
void stopDynamicMusic(unsigned fadeMs = 1000);
void fadeDynamicMusic(Bool fadeIn, Real durationSec);
Bool triggerPathMusicEvent(const char *eventName);
Bool hasTriggeredPathMusicEvent(const char *eventName);

// Hook installed into TheRA3LargeGroupAudioUpdate (RA3SoundClientUpdate.h).
void onLargeGroupUnitUpdate(const Drawable *draw, const UnsignedInt *keys, size_t keyCount, UnsignedShort unitWeight, Bool active);

} // namespace RA3AudioSettings4
