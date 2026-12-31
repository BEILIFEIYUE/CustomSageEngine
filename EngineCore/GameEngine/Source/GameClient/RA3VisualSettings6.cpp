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
// RA3VisualSettings6.cpp -- CustomSageEngine (Red Alert 3, Phase 6 Visual & Draw Parity):
// Client-only loader and IDA-verified runtime query implementation for all 13
// Phase 6 global visual, lighting, water, breeze, hardware LOD, auto-particle,
// and dynamics contact-tag mapping assets (strictly 0-CRC).
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3VisualSettings6.h"

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageAssetManager.h"
#include "Common/SageXmlView.h"
#include "GameLogic/RA3Pathfinder.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace RA3VisualSettings6
{

namespace
{

struct Cache
{
	bool loaded = false;
	AutoParticleSystemSpec autoParticles;
	BreezeInfoSpec breeze;
	DamageFXSettingsSpec damageFX;
	bool hasContactMappings = false;
	std::vector<ContactTagMappingEntry> contactMappings;
	EnvironmentSpec environment;
	bool hasLodPresets = false;
	std::vector<GameLODPresetEntry> lodPresets;
	bool hasGraphicsHardware = false;
	std::vector<GraphicsDeviceEntry> graphicsDevices;
	LightingSettingsSpec lighting;
	bool hasMeshInstances = false;
	std::vector<MeshInstanceRule> meshInstanceRules;
	ModelSettingsSpec modelSettings;
	TerrainVisualSettingsSpec terrainVisual;
	W3DDeviceSettingsSpec w3dDevice;
	bool hasWaterSettings = false;
	std::vector<WaterSettingEntry> waterSettings;
};

Cache g_cache;

const Sage::Asset *newestAsset(Sage::AssetDatabase &db, const Sage::Asset *listed)
{
	if (!listed)
		return nullptr;
	const Sage::Asset *a = db.find(listed->typeId, listed->instanceId);
	if (!a || !db.ensureData(a))
		return nullptr;
	return a;
}

const Sage::Asset *singleOfType(Sage::AssetDatabase &db, const char *typeName, const char *preferredName = nullptr)
{
	if (preferredName && *preferredName)
	{
		if (const Sage::Asset *a = db.find(typeName, preferredName))
			if (db.ensureData(a))
				return a;
	}
	const std::vector<const Sage::Asset *> &all = db.all(Sage::hash(typeName));
	if (all.empty())
		return nullptr;
	return newestAsset(db, all.back());
}

std::string resolveRefName(Sage::AssetDatabase &db, const Sage::XmlView &v, const char *field, const char *weakTypeName = nullptr)
{
	if (const Sage::Asset *r = v.ref(field))
	{
		const char *in = r->instanceName();
		if (in && *in)
			return std::string(in);
		if (r->name && *r->name)
			return std::string(r->name);
	}
	const uint32_t iid = v.id(field);
	if (iid != 0)
	{
		if (v.asset())
		{
			for (uint32_t i = 0; i < v.asset()->refCount; ++i)
			{
				if (v.asset()->refs[i].instanceId == iid)
				{
					if (const Sage::Asset *found = db.find(v.asset()->refs[i].typeId, iid))
					{
						if (found->instanceName() && *found->instanceName())
							return std::string(found->instanceName());
						if (found->name && *found->name)
							return std::string(found->name);
					}
				}
			}
		}
		if (weakTypeName && *weakTypeName)
		{
			if (const Sage::Asset *found = db.find(Sage::hash(weakTypeName), iid))
			{
				if (found->instanceName() && *found->instanceName())
					return std::string(found->instanceName());
				if (found->name && *found->name)
					return std::string(found->name);
			}
		}
	}
	return std::string();
}

void readRGBColor(const Sage::XmlView &c, float out[3], float defVal = 0.0f)
{
	if (c.valid())
	{
		out[0] = c.real("R", defVal);
		out[1] = c.real("G", defVal);
		out[2] = c.real("B", defVal);
	}
	else
	{
		out[0] = out[1] = out[2] = defVal;
	}
}

void readLightingTimeGroup(const Sage::XmlView &lt, LightingTimeGroupSpec &out)
{
	out = LightingTimeGroupSpec();
	if (!lt.valid())
		return;
	out.timeOfDay = lt.integer("TimeOfDay", 1);
	for (const Sage::XmlView &li : lt.list("Lighting"))
	{
		LightRigEntry rig;
		readRGBColor(li.child("Ambient"), rig.ambient, 0.0f);
		readRGBColor(li.child("Diffuse"), rig.diffuse, 0.0f);
		const Sage::XmlView lp = li.child("LightPos");
		if (lp.valid())
		{
			rig.lightPos[0] = lp.real("x", 0.0f);
			rig.lightPos[1] = lp.real("y", 0.0f);
			rig.lightPos[2] = lp.real("z", -1.0f);
		}
		out.lights.push_back(rig);
	}
}

} // namespace

Bool visualSettingsOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = CSE_LOGIC_ENV("CSE_RA3_VISUAL_SETTINGS_P6_OLD");
	return !(v != nullptr && v[0] == '1');
}

Bool drawParityOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = CSE_LOGIC_ENV("CSE_RA3_DRAW_PARITY_P6_OLD");
	return !(v != nullptr && v[0] == '1');
}

void reset()
{
	g_cache = Cache();
}

void ensureLoaded()
{
	if (g_cache.loaded)
		return;
	SageAssetManager *mgr = TheSageAssetManager ? TheSageAssetManager : SageAssetManager::active();
	if (!mgr)
		return;
	Sage::ScopedGame sg(Sage::Game::RedAlert3);
	const Sage::XmlLayout *layout = Sage::structLayout(Sage::Game::RedAlert3);
	if (!layout)
		return;
	Sage::AssetDatabase &db = mgr->database();
	g_cache.loaded = true;

	// 1. AutoParticleSystemSettings (0xC36CC13E, Settings_ParticleSystem)
	if (const Sage::Asset *a = singleOfType(db, "AutoParticleSystemSettings", "Settings_ParticleSystem"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			g_cache.autoParticles.valid = true;
			g_cache.autoParticles.particleScale = v.real("ParticleScale", 1.0f);
			g_cache.autoParticles.maxParticleCount = v.integer("MaxParticleCount", 3000);
			static const char *const SLOTS[7] = {
				"FireSmall", "FireMedium", "FireLarge",
				"SmokeSmall", "SmokeMedium", "SmokeLarge", "Aflame"
			};
			for (int i = 0; i < 7; ++i)
			{
				AutoParticleEntry &e = g_cache.autoParticles.entries[i];
				e.slotName = SLOTS[i];
				const Sage::XmlView sub = v.child(SLOTS[i]);
				if (sub.valid())
				{
					e.particlePrefix = sub.string("ParticlePrefix");
					e.particleSystemId = sub.id("ParticleSystemId");
					e.particleSystemName = resolveRefName(db, sub, "ParticleSystemId", "FXParticleSystemTemplate");
					e.particleMax = sub.integer("ParticleMax", 1);
				}
			}
		}
	}

	// 2. BreezeInfo (0x60F120B8, TheBreezeInfo)
	if (const Sage::Asset *a = singleOfType(db, "BreezeInfo", "TheBreezeInfo"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			g_cache.breeze.valid = true;
			g_cache.breeze.direction = v.real("Direction", 1.0471976f);
			g_cache.breeze.intensity = v.real("Intensity", 0.027488125f);
			g_cache.breeze.lean = v.real("Lean", 0.0157075f);
			g_cache.breeze.randomness = v.real("Randomness", 0.2f);
			g_cache.breeze.breezePeriodSec = v.real("BreezePeriod", 10.0f);
		}
	}

	// 3. DamageFXSettings (0x04878391, Settings_DamageFX)
	if (const Sage::Asset *a = singleOfType(db, "DamageFXSettings", "Settings_DamageFX"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			g_cache.damageFX.valid = true;
			g_cache.damageFX.groundDamageFXId = v.id("GroundDamageFX");
			g_cache.damageFX.groundDamageFXName = resolveRefName(db, v, "GroundDamageFX", "DamageFX");
		}
	}

	// 4. DynamicsContactTagMapping (0x3E3CE4BA, Settings_DynamicsContactTagMapping)
	if (const Sage::Asset *a = singleOfType(db, "DynamicsContactTagMapping", "Settings_DynamicsContactTagMapping"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			g_cache.hasContactMappings = true;
			for (const Sage::XmlView &mv : v.list("Mapping"))
			{
				ContactTagMappingEntry e;
				e.contactA = mv.integer("ContactA", 0);
				e.contactB = mv.integer("ContactB", 0);
				e.minForce = mv.real("MinForce", 0.0f);
				e.fxId = mv.id("FX");
				e.fxName = resolveRefName(db, mv, "FX", "FXList");
				g_cache.contactMappings.push_back(e);
			}
		}
	}

	// 5. Environment (0x2893E309, Environment)
	if (const Sage::Asset *a = singleOfType(db, "Environment", "Environment"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		const Sage::XmlView ce = v.valid() ? v.child("CloudEffect") : Sage::XmlView();
		if (ce.valid())
		{
			g_cache.environment.valid = true;
			g_cache.environment.cloudTexture = resolveRefName(db, ce, "CloudTexture", "Texture");
			g_cache.environment.darkCloudTexture = resolveRefName(db, ce, "DarkCloudTexture", "Texture");
			g_cache.environment.alphaTexture = resolveRefName(db, ce, "AlphaTexture", "Texture");
			g_cache.environment.dissipateTexture = resolveRefName(db, ce, "DissipateTexture", "Texture");
			g_cache.environment.lightningFXId = ce.id("LightningFX");
			g_cache.environment.lightningFXName = resolveRefName(db, ce, "LightningFX", "FXList");
			g_cache.environment.propagateSpeed = ce.real("PropagateSpeed", 0.06f);
			g_cache.environment.angle = ce.integer("Angle", -30);
			g_cache.environment.darkeningRate = ce.integer("DarkeningRate", 300);
			g_cache.environment.lighteningRate = ce.integer("LighteningRate", 100);
			g_cache.environment.cloudScrollSpeed = ce.real("CloudScrollSpeed", 3.0f);
			g_cache.environment.dissipateStartLevel = ce.real("DissipateStartLevel", 1.0f);
			g_cache.environment.dissipateSpeed = ce.real("DissipateSpeed", 0.01f);
			g_cache.environment.dissipateRateScale = ce.real("DissipateRateScale", 10.0f);
			g_cache.environment.lightningChance = ce.real("LightningChance", 0.02f);
			g_cache.environment.lightningFrequency = ce.real("LightningFrequency", 0.3f);
			g_cache.environment.lightningShadowIntensity = ce.real("LightningShadowIntensity", 1.0f);
			g_cache.environment.lightningShadows = ce.boolean("LightningShadows", true);
			g_cache.environment.jitterLightningLightIntensity = ce.boolean("JitterLightningLightIntensity", true);
			g_cache.environment.jitterLightningLightPosition = ce.boolean("JitterLightningLightPosition", true);
		}
	}

	// 6. GameLODPreset (0x151D037C, x4 presets)
	{
		for (const Sage::Asset *listed : db.all(Sage::hash("GameLODPreset")))
		{
			const Sage::Asset *a = newestAsset(db, listed);
			if (!a)
				continue;
			const Sage::XmlView v = Sage::XmlView::of(a, *layout);
			if (!v.valid())
				continue;
			g_cache.hasLodPresets = true;
			GameLODPresetEntry e;
			e.name = a->instanceName() ? a->instanceName() : "";
			e.level = v.integer("Level", 0);
			e.systemMemory = v.integer("SystemMemory", 0);
			e.xRes = v.integer("Xres", 0);
			e.yRes = v.integer("YRes", 0);
			const std::vector<Sage::XmlView> procs = v.list("Processor");
			e.processorCount = static_cast<int>(procs.size());
			if (!procs.empty())
				e.firstMinMHz = procs[0].integer("MinMHz", 0);
			g_cache.lodPresets.push_back(e);
		}
	}

	// 7. GraphicsHardware (0xA9A98B43)
	if (const Sage::Asset *a = singleOfType(db, "GraphicsHardware"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			g_cache.hasGraphicsHardware = true;
			for (const Sage::XmlView &dv : v.list("Device"))
			{
				GraphicsDeviceEntry e;
				e.vendorId = dv.integer("VendorId", 0);
				e.deviceId = dv.integer("DeviceId", 0);
				e.name = dv.string("Name");
				e.level = dv.integer("Level", 0);
				g_cache.graphicsDevices.push_back(e);
			}
		}
	}

	// 8. LightingSettings (0xBCEDA263, Settings_DefaultLighting)
	if (const Sage::Asset *a = singleOfType(db, "LightingSettings", "Settings_DefaultLighting"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			g_cache.lighting.valid = true;
			g_cache.lighting.timeOfDay = v.integer("TimeOfDay", 1);
			g_cache.lighting.occludedLuminanceScale = v.real("OccludedLuminanceScale", 0.5f);
			readRGBColor(v.child("LightingMultiplierIfNoClouds"), g_cache.lighting.noCloudMultiplier, 1.0f);
			readLightingTimeGroup(v.child("CurrentLightingSettings"), g_cache.lighting.currentObjectLighting);
			const Sage::XmlView tg = v.child("TerrainLighting");
			if (tg.valid())
			{
				for (const Sage::XmlView &ltg : tg.list("LightingTimeGroup"))
				{
					LightingTimeGroupSpec grp;
					readLightingTimeGroup(ltg, grp);
					g_cache.lighting.terrainLightingGroups.push_back(grp);
				}
			}
		}
	}

	// 9. MeshInstanceTemplate (0x309E61A1, GlobalMeshInstanceTemplate)
	if (const Sage::Asset *a = singleOfType(db, "MeshInstanceTemplate", "GlobalMeshInstanceTemplate"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			g_cache.hasMeshInstances = true;
			for (const Sage::XmlView &rv : v.list("Rule"))
			{
				MeshInstanceRule r;
				r.meshId = rv.string("MeshID");
				r.instances = rv.integer("Instances", 1);
				g_cache.meshInstanceRules.push_back(r);
			}
		}
	}

	// 10. ModelSettings (0x7559AD25, Settings_ModelInfo)
	if (const Sage::Asset *a = singleOfType(db, "ModelSettings", "Settings_ModelInfo"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			g_cache.modelSettings.valid = true;
			g_cache.modelSettings.animationSharingCap = v.integer("AnimationSharingCap", 100);
			g_cache.modelSettings.animationSharingFrameTolerance = v.real("AnimationSharingFrameTolerance", 5.0f);
			g_cache.modelSettings.animationSharingDrasticThreshold = v.real("AnimationSharingDrasticThreshold", 0.5f);
			g_cache.modelSettings.forceModelsToFollowTimeOfDay = v.boolean("ForceModelsToFollowTimeOfDay", true);
			g_cache.modelSettings.forceModelsToFollowWeather = v.boolean("ForceModelsToFollowWeather", true);
		}
	}

	// 11. TerrainVisualSettings (0x4696A138, Settings_TerrainVisual)
	if (const Sage::Asset *a = singleOfType(db, "TerrainVisualSettings", "Settings_TerrainVisual"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			g_cache.terrainVisual.valid = true;
			const Sage::XmlView wp = v.child("WaterPosition");
			if (wp.valid())
			{
				g_cache.terrainVisual.waterPosition[0] = wp.real("x", 0.0f);
				g_cache.terrainVisual.waterPosition[1] = wp.real("y", 0.0f);
				g_cache.terrainVisual.waterPosition[2] = wp.real("z", 7.0f);
			}
			const Sage::XmlView we = v.child("WaterExtents");
			if (we.valid())
			{
				g_cache.terrainVisual.waterExtents[0] = we.real("x", 2000.0f);
				g_cache.terrainVisual.waterExtents[1] = we.real("y", 2000.0f);
			}
		}
	}

	// 12. W3DDeviceSettings (0x57900170, Settings_W3DDevice)
	if (const Sage::Asset *a = singleOfType(db, "W3DDeviceSettings", "Settings_W3DDevice"))
	{
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
		{
			g_cache.w3dDevice.valid = true;
			g_cache.w3dDevice.maxTerrainTracks = v.integer("MaxTerrainTracks", 100);
			g_cache.w3dDevice.opacityOfSimpleMergeDecals = v.real("OpacityOfSimpleMergeDecals", 0.7f);
			g_cache.w3dDevice.occludedColorLuminanceScale = v.real("OccludedColorLuminanceScale", 0.5f);
			g_cache.w3dDevice.maxRoadSegments = v.integer("MaxRoadSegments", 500);
			g_cache.w3dDevice.maxRoadVertex = v.integer("MaxRoadVertex", 2000);
			g_cache.w3dDevice.maxRoadIndex = v.integer("MaxRoadIndex", 5000);
			g_cache.w3dDevice.defaultShroudStatus = v.integer("DefaultShroudStatus", 1);
			readRGBColor(v.child("ShroudColor"), g_cache.w3dDevice.shroudColor, 1.0f);
			const Sage::XmlView tf = v.child("TreeFadeObjectFilter");
			if (tf.valid())
				g_cache.w3dDevice.treeFadeFilterRule = tf.integer("Rule", 0);
			for (uint32_t off : v.itemOffsets("StandardPublicBone"))
			{
				const uint32_t len = a->u32(off);
				const uint32_t strOff = a->u32(off + 4);
				if (len > 0 && strOff > 0 && strOff + len <= a->size)
					g_cache.w3dDevice.standardPublicBones.emplace_back(reinterpret_cast<const char *>(a->data + strOff), len);
			}
			g_cache.w3dDevice.useSimpleHordeDecals = v.boolean("UseSimpleHordeDecals", false);
			g_cache.w3dDevice.fogAlpha = static_cast<uint8_t>(v.integer("FogAlpha", 128) & 0xFF);
			g_cache.w3dDevice.shroudAlpha = static_cast<uint8_t>(v.integer("ShroudAlpha", 0) & 0xFF);
			g_cache.w3dDevice.clearAlpha = static_cast<uint8_t>(v.integer("ClearAlpha", 255) & 0xFF);
		}
	}

	// 13. WaterSetting (0xA2A3374C, x4 presets)
	{
		for (const Sage::Asset *listed : db.all(Sage::hash("WaterSetting")))
		{
			const Sage::Asset *a = newestAsset(db, listed);
			if (!a)
				continue;
			const Sage::XmlView v = Sage::XmlView::of(a, *layout);
			if (!v.valid())
				continue;
			g_cache.hasWaterSettings = true;
			WaterSettingEntry e;
			e.name = a->instanceName() ? a->instanceName() : "";
			e.timeOfDay = v.integer("TimeOfDay", 1);
			const Sage::XmlView dc = v.child("DiffuseColor");
			if (dc.valid())
			{
				e.diffuseRGBA[0] = static_cast<uint8_t>(dc.integer("R", 185) & 0xFF);
				e.diffuseRGBA[1] = static_cast<uint8_t>(dc.integer("G", 185) & 0xFF);
				e.diffuseRGBA[2] = static_cast<uint8_t>(dc.integer("B", 185) & 0xFF);
				e.diffuseRGBA[3] = static_cast<uint8_t>(dc.integer("A", 255) & 0xFF);
			}
			g_cache.waterSettings.push_back(e);
		}
	}
}

SummaryStats summaryStats()
{
	ensureLoaded();
	SummaryStats st;
	if (g_cache.autoParticles.valid) ++st.loadedAssetTypes;
	if (g_cache.breeze.valid) ++st.loadedAssetTypes;
	if (g_cache.damageFX.valid) ++st.loadedAssetTypes;
	if (g_cache.hasContactMappings) ++st.loadedAssetTypes;
	if (g_cache.environment.valid) ++st.loadedAssetTypes;
	if (g_cache.hasLodPresets) ++st.loadedAssetTypes;
	if (g_cache.hasGraphicsHardware) ++st.loadedAssetTypes;
	if (g_cache.lighting.valid) ++st.loadedAssetTypes;
	if (g_cache.hasMeshInstances) ++st.loadedAssetTypes;
	if (g_cache.modelSettings.valid) ++st.loadedAssetTypes;
	if (g_cache.terrainVisual.valid) ++st.loadedAssetTypes;
	if (g_cache.w3dDevice.valid) ++st.loadedAssetTypes;
	if (g_cache.hasWaterSettings) ++st.loadedAssetTypes;

	st.contactMappings = static_cast<int>(g_cache.contactMappings.size());
	st.lodPresets = static_cast<int>(g_cache.lodPresets.size());
	st.graphicsDevices = static_cast<int>(g_cache.graphicsDevices.size());
	st.meshInstanceRules = static_cast<int>(g_cache.meshInstanceRules.size());
	st.waterSettings = static_cast<int>(g_cache.waterSettings.size());
	if (g_cache.autoParticles.valid)
	{
		for (int i = 0; i < 7; ++i)
			if (!g_cache.autoParticles.entries[i].particlePrefix.empty())
				++st.autoParticleGroups;
	}
	st.terrainLightGroups = static_cast<int>(g_cache.lighting.terrainLightingGroups.size());
	return st;
}

const AutoParticleSystemSpec &autoParticles()
{
	ensureLoaded();
	return g_cache.autoParticles;
}

const BreezeInfoSpec &breezeInfo()
{
	ensureLoaded();
	return g_cache.breeze;
}

const DamageFXSettingsSpec &damageFXSettings()
{
	ensureLoaded();
	return g_cache.damageFX;
}

const std::vector<ContactTagMappingEntry> &contactTagMappings()
{
	ensureLoaded();
	return g_cache.contactMappings;
}

const EnvironmentSpec &environmentSettings()
{
	ensureLoaded();
	return g_cache.environment;
}

const std::vector<GameLODPresetEntry> &gameLODPresets()
{
	ensureLoaded();
	return g_cache.lodPresets;
}

const std::vector<GraphicsDeviceEntry> &graphicsDevices()
{
	ensureLoaded();
	return g_cache.graphicsDevices;
}

const LightingSettingsSpec &lightingSettings()
{
	ensureLoaded();
	return g_cache.lighting;
}

const std::vector<MeshInstanceRule> &meshInstanceRules()
{
	ensureLoaded();
	return g_cache.meshInstanceRules;
}

const ModelSettingsSpec &modelSettings()
{
	ensureLoaded();
	return g_cache.modelSettings;
}

const TerrainVisualSettingsSpec &terrainVisualSettings()
{
	ensureLoaded();
	return g_cache.terrainVisual;
}

const W3DDeviceSettingsSpec &w3dDeviceSettings()
{
	ensureLoaded();
	return g_cache.w3dDevice;
}

const std::vector<WaterSettingEntry> &waterSettings()
{
	ensureLoaded();
	return g_cache.waterSettings;
}

uint32_t lookupContactFX(int contactTagA, int contactTagB, float force, std::string *outFXName)
{
	if (outFXName)
		outFXName->clear();
	if (contactTagA <= 0 || contactTagB <= 0 || !visualSettingsOn())
		return 0;
	ensureLoaded();
	for (const ContactTagMappingEntry &m : g_cache.contactMappings)
	{
		const bool match = (m.contactA == contactTagA && m.contactB == contactTagB) ||
		                   (m.contactA == contactTagB && m.contactB == contactTagA);
		if (match && force > m.minForce && m.fxId != 0)
		{
			if (outFXName)
				*outFXName = m.fxName;
			return m.fxId;
		}
	}
	return 0;
}

int lookupGraphicsDeviceLevel(int vendorId, int deviceId)
{
	if (!visualSettingsOn())
		return -1;
	ensureLoaded();
	for (const GraphicsDeviceEntry &d : g_cache.graphicsDevices)
	{
		if (d.vendorId == vendorId && d.deviceId == deviceId)
			return d.level;
	}
	return -1;
}

bool waterDiffuseForTimeOfDay(int ra3TimeOfDay, uint8_t rgbaOut[4])
{
	if (!visualSettingsOn())
		return false;
	ensureLoaded();
	for (const WaterSettingEntry &w : g_cache.waterSettings)
	{
		if (w.timeOfDay == ra3TimeOfDay)
		{
			memcpy(rgbaOut, w.diffuseRGBA, 4);
			return true;
		}
	}
	return false;
}

int configuredEffectsLOD()
{
	if (const char *e = getenv("CSE_RA3_EFFECTS_LOD"))
	{
		const int v = atoi(e);
		if (v >= 0 && v <= 4)
			return v;
	}
	return 4; // ULTRA_HIGH (EffectsLODType default in CustomSageEngine)
}

} // namespace RA3VisualSettings6
