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
// RA3VisualSettings6.h -- CustomSageEngine (Red Alert 3, Phase 6 Visual & Draw Parity):
// Client-only loader and IDA-verified runtime query API for all 13 Phase 6
// global visual, lighting, water, breeze, hardware LOD, auto-particle, and
// dynamics contact-tag mapping assets (strictly 0-CRC).
// ---------------------------------------------------------------------------

#pragma once

#include "Lib/BaseType.h"

#include <cstdint>
#include <string>
#include <vector>

namespace RA3VisualSettings6
{

// Master Phase 6 gates (rules 4 + RA3 only, 0-CRC).
Bool visualSettingsOn(); // CSE_RA3_VISUAL_SETTINGS_P6_OLD
Bool drawParityOn();     // CSE_RA3_DRAW_PARITY_P6_OLD

void ensureLoaded();
void reset();

// DynamicsContactTag enum 103 (0x8DD3A0 / 0x8ED6B0)
enum DynamicsContactTag
{
	CONTACT_TAG_NONE = 0,
	CONTACT_TAG_GROUND = 1,
	CONTACT_TAG_WATER = 2,
	CONTACT_TAG_VEHICLE = 3,
	CONTACT_TAG_PROP = 4,
	CONTACT_TAG_WALL = 5,
	CONTACT_TAG_TREE = 6,
	CONTACT_TAG_DEBRIS = 7
};

// 1. AutoParticleSystemSettings (0xC36CC13E, Settings_ParticleSystem, 0x90BAC0)
struct AutoParticleEntry
{
	std::string slotName;
	std::string particlePrefix;
	std::string particleSystemName;
	uint32_t particleSystemId = 0;
	int particleMax = 1;
};

struct AutoParticleSystemSpec
{
	bool valid = false;
	float particleScale = 1.0f;
	int maxParticleCount = 3000;
	AutoParticleEntry entries[7]; // FireSmall..SmokeLarge, Aflame
};

// 2. BreezeInfo (0x60F120B8, TheBreezeInfo)
struct BreezeInfoSpec
{
	bool valid = false;
	float direction = 1.0471976f;
	float intensity = 0.027488125f;
	float lean = 0.0157075f;
	float randomness = 0.2f;
	float breezePeriodSec = 10.0f;
};

// 3. DamageFXSettings (0x04878391, Settings_DamageFX)
struct DamageFXSettingsSpec
{
	bool valid = false;
	std::string groundDamageFXName;
	uint32_t groundDamageFXId = 0;
};

// 4. DynamicsContactTagMapping (0x3E3CE4BA, Settings_DynamicsContactTagMapping, 0x8DD3A0)
struct ContactTagMappingEntry
{
	int contactA = 0;
	int contactB = 0;
	float minForce = 0.0f;
	std::string fxName;
	uint32_t fxId = 0;
};

// 5. Environment (0x2893E309, Environment -> CloudEffect)
struct EnvironmentSpec
{
	bool valid = false;
	std::string cloudTexture;
	std::string darkCloudTexture;
	std::string alphaTexture;
	std::string dissipateTexture;
	std::string lightningFXName;
	uint32_t lightningFXId = 0;
	float propagateSpeed = 0.06f;
	int angle = -30;
	int darkeningRate = 300;
	int lighteningRate = 100;
	float cloudScrollSpeed = 3.0f;
	float dissipateStartLevel = 1.0f;
	float dissipateSpeed = 0.01f;
	float dissipateRateScale = 10.0f;
	float lightningChance = 0.02f;
	float lightningFrequency = 0.3f;
	float lightningShadowIntensity = 1.0f;
	bool lightningShadows = true;
	bool jitterLightningLightIntensity = true;
	bool jitterLightningLightPosition = true;
};

// 6. GameLODPreset (0x151D037C, x4 presets)
struct GameLODPresetEntry
{
	std::string name;
	int level = 0;
	int systemMemory = 0;
	int xRes = 0;
	int yRes = 0;
	int processorCount = 0;
	int firstMinMHz = 0;
};

// 7. GraphicsHardware (0xA9A98B43, 0x99E080)
struct GraphicsDeviceEntry
{
	int vendorId = 0;
	int deviceId = 0;
	std::string name;
	int level = 0;
};

// 8. LightingSettings (0xBCEDA263, Settings_DefaultLighting)
struct LightRigEntry
{
	float ambient[3] = {0.0f, 0.0f, 0.0f};
	float diffuse[3] = {0.0f, 0.0f, 0.0f};
	float lightPos[3] = {0.0f, 0.0f, -1.0f};
};

struct LightingTimeGroupSpec
{
	int timeOfDay = 1; // AFTERNOON
	std::vector<LightRigEntry> lights;
};

struct LightingSettingsSpec
{
	bool valid = false;
	int timeOfDay = 1; // 0=MORNING, 1=AFTERNOON, 2=EVENING, 3=NIGHT, 4=INTERPOLATE
	float occludedLuminanceScale = 0.5f;
	float noCloudMultiplier[3] = {1.0f, 1.0f, 1.0f};
	LightingTimeGroupSpec currentObjectLighting;
	std::vector<LightingTimeGroupSpec> terrainLightingGroups;
};

// 9. MeshInstanceTemplate (0x309E61A1, GlobalMeshInstanceTemplate)
struct MeshInstanceRule
{
	std::string meshId;
	int instances = 1;
};

// 10. ModelSettings (0x7559AD25, Settings_ModelInfo)
struct ModelSettingsSpec
{
	bool valid = false;
	int animationSharingCap = 100;
	float animationSharingFrameTolerance = 5.0f;
	float animationSharingDrasticThreshold = 0.5f;
	bool forceModelsToFollowTimeOfDay = true;
	bool forceModelsToFollowWeather = true;
};

// 11. TerrainVisualSettings (0x4696A138, Settings_TerrainVisual)
struct TerrainVisualSettingsSpec
{
	bool valid = false;
	float waterPosition[3] = {0.0f, 0.0f, 7.0f};
	float waterExtents[2] = {2000.0f, 2000.0f};
};

// 12. W3DDeviceSettings (0x57900170, Settings_W3DDevice)
struct W3DDeviceSettingsSpec
{
	bool valid = false;
	int maxTerrainTracks = 100;
	float opacityOfSimpleMergeDecals = 0.7f;
	float occludedColorLuminanceScale = 0.5f;
	int maxRoadSegments = 500;
	int maxRoadVertex = 2000;
	int maxRoadIndex = 5000;
	int defaultShroudStatus = 1; // CLEAR
	float shroudColor[3] = {1.0f, 1.0f, 1.0f};
	int treeFadeFilterRule = 0;
	std::vector<std::string> standardPublicBones;
	bool useSimpleHordeDecals = false;
	uint8_t fogAlpha = 128;
	uint8_t shroudAlpha = 0;
	uint8_t clearAlpha = 255;
};

// 13. WaterSetting (0xA2A3374C, x4 time-of-day water presets)
struct WaterSettingEntry
{
	std::string name;
	int timeOfDay = 1;
	uint8_t diffuseRGBA[4] = {185, 185, 185, 255}; // R, G, B, A
};

struct SummaryStats
{
	int loadedAssetTypes = 0;
	int contactMappings = 0;
	int lodPresets = 0;
	int graphicsDevices = 0;
	int meshInstanceRules = 0;
	int waterSettings = 0;
	int autoParticleGroups = 0;
	int terrainLightGroups = 0;
};

SummaryStats summaryStats();

const AutoParticleSystemSpec &autoParticles();
const BreezeInfoSpec &breezeInfo();
const DamageFXSettingsSpec &damageFXSettings();
const std::vector<ContactTagMappingEntry> &contactTagMappings();
const EnvironmentSpec &environmentSettings();
const std::vector<GameLODPresetEntry> &gameLODPresets();
const std::vector<GraphicsDeviceEntry> &graphicsDevices();
const LightingSettingsSpec &lightingSettings();
const std::vector<MeshInstanceRule> &meshInstanceRules();
const ModelSettingsSpec &modelSettings();
const TerrainVisualSettingsSpec &terrainVisualSettings();
const W3DDeviceSettingsSpec &w3dDeviceSettings();
const std::vector<WaterSettingEntry> &waterSettings();

// 0x8DD3A0: returns FXList instance hash (0 if none / force below MinForce).
uint32_t lookupContactFX(int contactTagA, int contactTagB, float force, std::string *outFXName = nullptr);

// 0x99E080: returns hardware LOD level for PCI vendorId/deviceId (-1 if unknown).
int lookupGraphicsDeviceLevel(int vendorId, int deviceId);

// WaterSetting DiffuseColor lookup by RA3 TimeOfDayType (0=MORNING..3=NIGHT).
bool waterDiffuseForTimeOfDay(int ra3TimeOfDay, uint8_t rgbaOut[4]);

// Configured EffectsLODType (0=VERY_LOW..4=ULTRA_HIGH; default 4 ULTRA_HIGH, overridable via CSE_RA3_EFFECTS_LOD).
int configuredEffectsLOD();

} // namespace RA3VisualSettings6
