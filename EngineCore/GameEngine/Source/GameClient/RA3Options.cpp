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

// RA3Options.cpp -- CustomSageEngine (Red Alert 3, R7.7): see RA3Options.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3Options.h"

#include "Common/AudioAffect.h"
#include "Common/AudioSettings.h"
#include "Common/GameAudio.h"
#include "Common/GameLOD.h"
#include "Common/GlobalData.h"
#include "Common/OptionPreferences.h"
#include "Common/SageSettings/SageAudioSettings.h"
#include "Common/version.h"
#include "GameClient/Display.h"
#include "GameClient/GameClient.h"
#include "GameClient/HeaderTemplate.h"
#include "GameClient/Mouse.h"
#include "GameNetwork/IPEnumeration.h"

#include <cstdio>
#include <cstdlib>
#include <map>

namespace
{
using RA3Options::Setting;

std::vector<Setting> g_settings;
bool g_begun = false;
int g_showSubtitlesCached = -1;

struct Mode
{
	Int x, y, bits;
};
std::vector<Mode> g_modes;		// GFX_RESOLUTION's entries

// the anti-aliasing modes (Options.ini's "AntiAliasing", as Zero Hour's options menu writes it: CustomSageEngine's), those the
// device can use
struct AntiAliasing
{
	const char *value;
	const char *label;		// a string key or a text
};
const AntiAliasing ANTI_ALIASING[] = {
	{"0", "APT:ADVANCEDOPTION_ANTIALIASINGLOD_0"}, {"FXAA", "FXAA"}, {"SMAA", "SMAA"}, {"TAA", "TAA"},
	{"2", "APT:ADVANCEDOPTION_ANTIALIASINGLOD_2X"}, {"4", "APT:ADVANCEDOPTION_ANTIALIASINGLOD_4X"},
	{"8", "APT:ADVANCEDOPTION_ANTIALIASINGLOD_8X"},
};

// the levels of the details (their entries' labels). (R10.7) Red Alert 3's own words for each setting's levels
// (APT:ADVANCEDOPTION_<setting>LOD_<level>, the preset's APT:MASTEROPTION_<level>): the engine's top level of a detail
// is the one this engine draws Red Alert 3 at (its effects' high quality techniques), so it is shown as Red Alert 3's
// top one (Ultra High; textures and models: High, as Red Alert 3's Ultra High preset has them)
const char *const TERRAIN[] = {"APT:ADVANCEDOPTION_TERRAINLOD_LOW", "APT:ADVANCEDOPTION_TERRAINLOD_MEDIUM",
                               "APT:ADVANCEDOPTION_TERRAINLOD_ULTRAHIGH"};
const char *const WATER[] = {"APT:ADVANCEDOPTION_WATERLOD_LOW", "APT:ADVANCEDOPTION_WATERLOD_ULTRAHIGH"};
const char *const MODEL[] = {"APT:ADVANCEDOPTION_MODELLOD_LOW", "APT:ADVANCEDOPTION_MODELLOD_MEDIUM",
                             "APT:ADVANCEDOPTION_MODELLOD_HIGH"};
const char *const TEXTURE[] = {"APT:ADVANCEDOPTION_TEXTUREQUALITYLOD_LOW", "APT:ADVANCEDOPTION_TEXTUREQUALITYLOD_MEDIUM",
                               "APT:ADVANCEDOPTION_TEXTUREQUALITYLOD_HIGH"};
const char *const SHADER[] = {"APT:ADVANCEDOPTION_SHADERLOD_LOW", "APT:ADVANCEDOPTION_SHADERLOD_ULTRAHIGH"};
const char *const EFFECTS[] = {"APT:ADVANCEDOPTION_EFFECTSLOD_LOW", "APT:ADVANCEDOPTION_EFFECTSLOD_MEDIUM",
                               "APT:ADVANCEDOPTION_EFFECTSLOD_ULTRAHIGH"};
const char *const SHADOWS[] = {"APT:ADVANCEDOPTION_SHADOWLOD_OFF", "APT:ADVANCEDOPTION_SHADOWLOD_MEDIUM",
                               "APT:ADVANCEDOPTION_SHADOWLOD_ULTRAHIGH"};
const char *const ANIMATION[] = {"APT:ADVANCEDOPTION_ANIMATIONLOD_LOW", "APT:ADVANCEDOPTION_ANIMATIONLOD_ULTRAHIGH"};
const char *const OFF_ON[] = {"APT:OFF", "APT:ON"};
// GFX_PRESET's entries: the static detail levels (StaticGameLODLevel's order; Very High: Red Alert 3's Ultra High)
const char *const PRESETS[] = {"APT:MASTEROPTION_LOW", "APT:MASTEROPTION_MEDIUM", "APT:MASTEROPTION_HIGH",
                               "APT:MASTEROPTION_ULTRAHIGH", "APT:MASTEROPTION_CUSTOM"};

Setting *find(const std::string &id)
{
	for (Setting &s : g_settings)
		if (s.id == id)
			return &s;
	return nullptr;
}

int valueOf(const char *id)
{
	const Setting *s = find(id);
	return s ? s->value : 0;
}

Setting &add(const char *id, const char *group, RA3Options::Kind kind)
{
	Setting s;
	s.id = id;
	s.group = group;
	s.kind = kind;
	g_settings.push_back(s);
	return g_settings.back();
}

Setting &addList(const char *id, const char *group, const char *const *labels, int count, int value)
{
	Setting &s = add(id, group, RA3Options::KIND_LIST);
	for (int i = 0; i < count; ++i)
	{
		s.labels.push_back(labels[i]);
		char v[16];
		snprintf(v, sizeof(v), "%d", i);
		s.values.push_back(v);
	}
	s.value = s.saved = value < 0 ? 0 : (value >= count ? count - 1 : value);
	return s;
}

Setting &addSlider(const char *id, const char *group, int value)
{
	Setting &s = add(id, group, RA3Options::KIND_SLIDER);
	s.value = s.saved = value < 0 ? 0 : (value > 100 ? 100 : value);
	return s;
}

Setting &addCheck(const char *id, const char *group, bool on)
{
	Setting &s = add(id, group, RA3Options::KIND_CHECK);
	s.value = s.saved = on ? 1 : 0;
	return s;
}

int percent(Real v)
{
	return static_cast<int>(v + 0.5f);
}

bool yes(OptionPreferences &pref, const char *key, bool otherwise)
{
	const AsciiString v = pref[key];
	if (v.isEmpty())
		return otherwise;
	return v.compareNoCase("yes") == 0 || v.compareNoCase("true") == 0 || v == "1";
}

int number(OptionPreferences &pref, const char *key, int otherwise)
{
	const AsciiString v = pref[key];
	return v.isEmpty() ? otherwise : atoi(v.str());
}

/// the particle cap of a VFX level (Low, Medium, High: the static detail levels' own)
int particlesOf(int level)
{
	const int caps[3] = {STATIC_GAME_LOD_LOW, STATIC_GAME_LOD_MEDIUM, STATIC_GAME_LOD_HIGH};
	return TheGameLODManager ? TheGameLODManager->m_staticGameLODInfo[caps[level < 0 ? 0 : (level > 2 ? 2 : level)]].m_maxParticleCount
	                         : 2500;
}

/// the VFX level nearest a particle cap
int vfxLevelOf(int particles)
{
	int best = 2, bestDiff = 1 << 30;
	for (int level = 0; level < 3; ++level)
	{
		const int d = abs(particlesOf(level) - particles);
		if (d < bestDiff)
		{
			best = level;
			bestDiff = d;
		}
	}
	return best;
}

/// the details as a static detail level has them (the graphics preset chosen)
void detailsOf(int level)
{
	if (!TheGameLODManager || level < STATIC_GAME_LOD_LOW || level >= STATIC_GAME_LOD_CUSTOM)
		return;
	const StaticGameLODInfo &info = TheGameLODManager->m_staticGameLODInfo[level];
	const int reduction = TheGameLODManager->getLevelTextureReduction(static_cast<StaticGameLODLevel>(level));
	find("GFX_WATER_DETAIL")->value = info.m_showSoftWaterEdge ? 1 : 0;
	find("GFX_TEXTURE_QUALITY")->value = 2 - (reduction < 0 ? 0 : (reduction > 2 ? 2 : reduction));
	find("GFX_SHADER_DETAIL")->value = info.m_useHeatEffects ? 1 : 0;
	find("GFX_VFX_DETAIL")->value = vfxLevelOf(info.m_maxParticleCount);
	find("GFX_SHADOW_DETAIL")->value = info.m_useShadowVolumes ? 2 : (info.m_useShadowDecals ? 1 : 0);
	find("GFX_ANIMATION_DETAIL")->value = (info.m_useTreeSway || info.m_useBuildupScaffolds) ? 1 : 0;
}

// the details' Options.ini keys (Red Alert 3 mode's custom level)
struct DetailKey
{
	const char *id;
	const char *key;
};
const DetailKey DETAIL_KEYS[] = {
	{"GFX_WATER_DETAIL", "RA3WaterDetail"}, {"GFX_TEXTURE_QUALITY", "RA3TextureQuality"},
	{"GFX_SHADER_DETAIL", "RA3ShaderDetail"}, {"GFX_VFX_DETAIL", "RA3VfxDetail"},
	{"GFX_SHADOW_DETAIL", "RA3ShadowDetail"}, {"GFX_ANIMATION_DETAIL", "RA3AnimationDetail"},
};

bool isDetail(const std::string &id)
{
	return id == "GFX_WATER_DETAIL" || id == "GFX_TEXTURE_QUALITY" || id == "GFX_SHADER_DETAIL" || id == "GFX_VFX_DETAIL"
	       || id == "GFX_SHADOW_DETAIL" || id == "GFX_ANIMATION_DETAIL";
}

/// the sound effects' volumes (2D, 3D) of the one setting, as the engine's options menu has them: the audio settings'
/// relative 2D volume lowers one of them
void soundVolumes(int v, Real &sound2D, Real &sound3D)
{
	sound2D = sound3D = v / 100.0f;
	Real relative = TheAudio ? TheAudio->getAudioSettings()->m_relative2DVolume : 0.0f;
	relative = relative < -1.0f ? -1.0f : (relative > 1.0f ? 1.0f : relative);
	if (relative < 0.0f)
		sound2D *= 1.0f + relative;
	else
		sound3D *= 1.0f - relative;
}

/// a volume heard: what the engine's options menu does with it
void applyVolume(const std::string &id, int v)
{
	if (!TheAudio)
		return;
	const Real f = v / 100.0f;
	if (id == "AUDIO_MUSIC_LEVEL")
		TheAudio->setVolume(f, static_cast<AudioAffect>(AudioAffect_Music | AudioAffect_SystemSetting));
	else if (id == "AUDIO_SOUNDFX_LEVEL")
	{
		Real sound2D, sound3D;
		soundVolumes(v, sound2D, sound3D);
		TheAudio->setVolume(sound2D, static_cast<AudioAffect>(AudioAffect_Sound | AudioAffect_SystemSetting));
		TheAudio->setVolume(sound3D, static_cast<AudioAffect>(AudioAffect_Sound3D | AudioAffect_SystemSetting));
	}
	else if (id == "AUDIO_VOICE_LEVEL")
		TheAudio->setVolume(f, static_cast<AudioAffect>(AudioAffect_Speech | AudioAffect_SystemSetting));
	else if (id == "AUDIO_AMBIENT_LEVEL" && RA3AudioEngine::isActive())
		RA3AudioEngine::setSubmixVolume(AVS_AMBIENT, f, TRUE);
	else if (id == "AUDIO_MOVIE_LEVEL" && RA3AudioEngine::isActive())
		RA3AudioEngine::setSubmixVolume(AVS_MOVIE, f, TRUE);
}

bool isVolume(const std::string &id)
{
	if (RA3AudioEngine::isActive() && (id == "AUDIO_AMBIENT_LEVEL" || id == "AUDIO_MOVIE_LEVEL"))
		return true;
	return id == "AUDIO_MUSIC_LEVEL" || id == "AUDIO_SOUNDFX_LEVEL" || id == "AUDIO_VOICE_LEVEL";
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3Options::begin()
{
	g_settings.clear();
	g_modes.clear();
	g_begun = true;
	OptionPreferences pref;
	const GlobalData *g = TheGlobalData;

	// --- graphics
	const int level = TheGameLODManager ? TheGameLODManager->getStaticLODLevel() : STATIC_GAME_LOD_CUSTOM;
	addList("GFX_PRESET", "graphics", PRESETS, 5, level < 0 ? STATIC_GAME_LOD_CUSTOM : level);
	{
		Setting &s = add("GFX_RESOLUTION", "graphics", KIND_LIST);
		const Int w = TheDisplay ? TheDisplay->getWidth() : 0, h = TheDisplay ? TheDisplay->getHeight() : 0;
		int current = -1;
		for (Int i = 0; TheDisplay && i < TheDisplay->getDisplayModeCount(); ++i)
		{
			Mode m;
			TheDisplay->getDisplayModeDescription(i, &m.x, &m.y, &m.bits);
			bool known = false;
			for (const Mode &o : g_modes)
				known = known || (o.x == m.x && o.y == m.y);
			if (known)
				continue;
			if (m.x == w && m.y == h)
				current = static_cast<int>(g_modes.size());
			g_modes.push_back(m);
		}
		if (current < 0 && w > 0)
		{
			// (the window's own size, not one of the card's modes)
			Mode m = {w, h, static_cast<Int>(TheDisplay->getBitDepth())};
			current = static_cast<int>(g_modes.size());
			g_modes.push_back(m);
		}
		for (const Mode &m : g_modes)
		{
			char text[32];
			snprintf(text, sizeof(text), "%d x %d", m.x, m.y);	// (R10.7: as Red Alert 3 writes it)
			s.labels.push_back(text);
			snprintf(text, sizeof(text), "%d %d", m.x, m.y);
			s.values.push_back(text);
		}
		s.value = s.saved = current < 0 ? 0 : current;
		s.enabled = !s.labels.empty();
	}
	{
		Setting &s = add("GFX_ANTIALIASING", "graphics", KIND_LIST);
		const AsciiString now = g && g->m_antiAliasing.isNotEmpty() ? g->m_antiAliasing : pref["AntiAliasing"];
		int current = 0;
		for (const AntiAliasing &aa : ANTI_ALIASING)
		{
			if (s.values.size() > 0 && !(TheDisplay && TheDisplay->isAntiAliasingAvailable(aa.value)))
				continue;
			if (now.compareNoCase(aa.value) == 0)
				current = static_cast<int>(s.values.size());
			s.labels.push_back(aa.label);
			s.values.push_back(aa.value);
		}
		s.value = s.saved = current;
	}
	addList("GFX_TERRAIN_DETAIL", "graphics", TERRAIN, 3, 2).enabled = false;
	addList("GFX_WATER_DETAIL", "graphics", WATER, 2, g && g->m_showSoftWaterEdge ? 1 : 0);
	addList("GFX_MODEL_DETAIL", "graphics", MODEL, 3, 2).enabled = false;
	addList("GFX_TEXTURE_QUALITY", "graphics", TEXTURE, 3, 2 - (g ? g->m_textureReductionFactor : 0));
	addSlider("GFX_BRIGHTNESS_LEVEL", "graphics", percent(pref.getGammaValue()));
	addList("GFX_SHADER_DETAIL", "graphics", SHADER, 2, g && g->m_useHeatEffects ? 1 : 0);
	addList("GFX_VFX_DETAIL", "graphics", EFFECTS, 3, vfxLevelOf(g ? g->m_maxParticleCount : 2500));
	addList("GFX_SHADOW_DETAIL", "graphics", SHADOWS, 3, g && g->m_useShadowVolumes ? 2 : (g && g->m_useShadowDecals ? 1 : 0));
	addList("GFX_ANIMATION_DETAIL", "graphics", ANIMATION, 2, g && !g->m_useDrawModuleLOD ? 1 : 0);
	addList("GFX_CONTROL_VSYNC", "graphics", OFF_ON, 2, yes(pref, "VSync", true) ? 1 : 0).afterRestart = true;

	// --- audio
	addSlider("AUDIO_MUSIC_LEVEL", "audio", percent(pref.getMusicVolume()));
	{
		// (the one setting of both: the louder, as the engine's options menu shows it)
		const Real sound2D = pref.getSoundVolume(), sound3D = pref.get3DSoundVolume();
		addSlider("AUDIO_SOUNDFX_LEVEL", "audio", percent(sound2D > sound3D ? sound2D : sound3D));
	}
	addSlider("AUDIO_VOICE_LEVEL", "audio", percent(pref.getSpeechVolume()));
	if (RA3AudioEngine::isActive())
	{
		const int defAmb = percent(SageAudioSettings::get().m_defaultAmbientVolume * 100.0f);
		const int defMov = percent(SageAudioSettings::get().m_defaultMovieVolume * 100.0f);
		addSlider("AUDIO_AMBIENT_LEVEL", "audio", number(pref, "AmbientVolume", defAmb));
		addSlider("AUDIO_MOVIE_LEVEL", "audio", number(pref, "MovieVolume", defMov));
	}
	else
	{
		addSlider("AUDIO_AMBIENT_LEVEL", "audio", number(pref, "AmbientVolume", 100)).enabled = false;
		addSlider("AUDIO_MOVIE_LEVEL", "audio", number(pref, "MovieVolume", 100)).enabled = false;
	}
	addCheck("AUDIO_HIGH_AQ", "audio", true).enabled = false;
	addCheck("AUDIO_VOIP_ENABLE", "audio", false).enabled = false;
	addSlider("AUDIO_VOIP_RECEIVE_LEVEL", "audio", 50).enabled = false;
	addSlider("AUDIO_VOIP_TRANSMIT_LEVEL", "audio", 50).enabled = false;
	addCheck("AUDIO_VOIP_BOOST_MIC_GAIN", "audio", false).enabled = false;

	// --- general (the control options)
	addSlider("GAME_MOUSE_SENSITIVITY", "general", percent((g ? g->m_keyboardScrollFactor : 0.5f) * 100.0f));
	addSlider("GAME_TOOLTIP_DELAY", "general", number(pref, "ToolTipDelay", 50));
	// (Red Alert 3's "alternate mouse setup": the left button gives orders, as Zero Hour's does without its own
	// alternate mouse; GlobalData reads it in Red Alert 3 mode)
	addCheck("GAME_CLASSIC_MOUSE", "general", yes(pref, "RA3ClassicMouse", false));
	addCheck("GAME_SHOW_SUBTITLES", "general", yes(pref, "ShowSubtitles", true));

	// --- (R11.3) the network: the local network's address (one of this computer's), the port, what the engine has
	// nothing for (the send delay, telemetry)
	{
		Setting &s = add("NETWORK_SETTING_IPS", "network", KIND_LIST);
		const UnsignedInt chosen = g && g->m_defaultIP ? g->m_defaultIP : pref.getLANIPAddress();
		IPEnumeration ips;
		int current = 0;
		for (EnumeratedIP *ip = ips.getAddresses(); ip; ip = ip->getNext())
		{
			if (ip->getIP() == chosen)
				current = static_cast<int>(s.labels.size());
			s.labels.push_back(ip->getIPstring().str());
			s.values.push_back(ip->getIPstring().str());
		}
		if (s.labels.empty())
		{
			s.labels.push_back("APT:NONETWORKIP");
			s.values.push_back("");
			s.enabled = false;
		}
		s.value = s.saved = current;
	}
	{
		Setting &s = add("NETWORK_SETTING_PORT", "network", KIND_TEXT);
		char text[16];
		snprintf(text, sizeof(text), "%u", static_cast<unsigned>(pref.getFirewallPortOverride()));
		s.text = s.savedText = text;
	}
	addCheck("NETWORK_SETTING_SENDDELAY", "network", false).enabled = false;
	addCheck("NETWORK_SETTING_TELEMETRY", "network", false).enabled = false;
}

//-------------------------------------------------------------------------------------------------
const std::vector<RA3Options::Setting> &RA3Options::settings()
{
	if (!g_begun)
		begin();
	return g_settings;
}

//-------------------------------------------------------------------------------------------------
bool RA3Options::set(const std::string &id, int value)
{
	if (!g_begun)
		begin();
	Setting *s = find(id);
	if (!s || !s->enabled)
		return false;
	if (s->kind == KIND_LIST && (value < 0 || value >= static_cast<int>(s->labels.size())))
		return false;
	if (s->kind == KIND_SLIDER && (value < s->min || value > s->max))
		return false;
	if (s->kind == KIND_CHECK)
		value = value ? 1 : 0;
	s->value = value;
	if (id == "GFX_PRESET")
		detailsOf(value);
	else if (isDetail(id))
		find("GFX_PRESET")->value = STATIC_GAME_LOD_CUSTOM;
	else if (isVolume(id))
		applyVolume(id, value);
	return true;
}

//-------------------------------------------------------------------------------------------------
bool RA3Options::setText(const std::string &id, const std::string &text)
{
	if (!g_begun)
		begin();
	Setting *s = find(id);
	if (!s || !s->enabled || s->kind != KIND_TEXT)
		return false;
	if (id == "NETWORK_SETTING_PORT")
	{
		if (text.empty() || text.size() > 5 || text.find_first_not_of("0123456789") != std::string::npos ||
		    atoi(text.c_str()) > 65535)
			return false;
	}
	s->text = text;
	return true;
}

//-------------------------------------------------------------------------------------------------
void RA3Options::defaults(const std::string &group)
{
	if (!g_begun)
		begin();
	if (group == "graphics")
	{
		// (the most detail: the hardware this engine runs on draws it)
		find("GFX_PRESET")->value = STATIC_GAME_LOD_VERY_HIGH;
		detailsOf(STATIC_GAME_LOD_VERY_HIGH);
		find("GFX_BRIGHTNESS_LEVEL")->value = 50;
		find("GFX_CONTROL_VSYNC")->value = 1;
	}
	else if (group == "audio")
	{
		const AudioSettings *a = TheAudio ? TheAudio->getAudioSettings() : nullptr;
		const int music = a ? percent(a->m_defaultMusicVolume * 100.0f) : 100;
		const int sfx = a ? percent(a->m_default3DSoundVolume * 100.0f) : 100;
		const int voice = a ? percent(a->m_defaultSpeechVolume * 100.0f) : 100;
		set("AUDIO_MUSIC_LEVEL", music);
		set("AUDIO_SOUNDFX_LEVEL", sfx);
		set("AUDIO_VOICE_LEVEL", voice);
		if (RA3AudioEngine::isActive())
		{
			set("AUDIO_AMBIENT_LEVEL", percent(SageAudioSettings::get().m_defaultAmbientVolume * 100.0f));
			set("AUDIO_MOVIE_LEVEL", percent(SageAudioSettings::get().m_defaultMovieVolume * 100.0f));
		}
	}
	else if (group == "network")
	{
		find("NETWORK_SETTING_PORT")->text = "0";
	}
	else if (group == "general")
	{
		find("GAME_MOUSE_SENSITIVITY")->value = percent((TheGlobalData ? TheGlobalData->m_keyboardDefaultScrollFactor : 0.5f) * 100.0f);
		find("GAME_TOOLTIP_DELAY")->value = 50;
		find("GAME_CLASSIC_MOUSE")->value = 0;
		find("GAME_SHOW_SUBTITLES")->value = 1;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3Options::cancel()
{
	if (!g_begun)
		return;
	for (Setting &s : g_settings)
	{
		if (isVolume(s.id) && s.value != s.saved)
			applyVolume(s.id, s.saved);
		s.value = s.saved;
		s.text = s.savedText;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3Options::save()
{
	if (!g_begun)
		return;
	OptionPreferences pref;
	AsciiString text;
	// (only what changed is written and put in effect: Options.ini is Zero Hour's too)
	auto changed = [](const char *id) {
		const Setting *st = find(id);
		return st && st->enabled && st->value != st->saved;
	};

	// --- the static detail level (Red Alert 3 mode's own: RA3StaticGameLOD) and, Custom, its details
	bool details = changed("GFX_PRESET");
	for (const char *id : {"GFX_WATER_DETAIL", "GFX_TEXTURE_QUALITY", "GFX_SHADER_DETAIL", "GFX_VFX_DETAIL", "GFX_SHADOW_DETAIL",
	                       "GFX_ANIMATION_DETAIL"})
		details = details || changed(id);
	const int preset = valueOf("GFX_PRESET");
	if (details && TheGameLODManager)
	{
		if (preset == STATIC_GAME_LOD_CUSTOM)
		{
			const int reduction = 2 - valueOf("GFX_TEXTURE_QUALITY");
			const int shadows = valueOf("GFX_SHADOW_DETAIL");
			TheWritableGlobalData->m_textureReductionFactor = reduction;
			TheWritableGlobalData->m_useShadowVolumes = shadows == 2;
			TheWritableGlobalData->m_useShadowDecals = shadows >= 1;
			TheWritableGlobalData->m_showSoftWaterEdge = valueOf("GFX_WATER_DETAIL") == 1;
			TheWritableGlobalData->m_useDrawModuleLOD = valueOf("GFX_ANIMATION_DETAIL") == 0;
			TheWritableGlobalData->m_useTreeSway = !TheGlobalData->m_useDrawModuleLOD;
			TheWritableGlobalData->m_useHeatEffects = valueOf("GFX_SHADER_DETAIL") == 1;
			TheWritableGlobalData->m_maxParticleCount = particlesOf(valueOf("GFX_VFX_DETAIL"));
			// (GameLOD.cpp reads them for Red Alert 3 mode's custom level)
			for (const DetailKey &k : DETAIL_KEYS)
			{
				text.format("%d", valueOf(k.id));
				pref[k.key] = text;
			}
		}
		// (the custom level takes the details above: always applied; shadows, water, textures made again)
		TheGameLODManager->setStaticLODLevel(static_cast<StaticGameLODLevel>(preset));
		pref["RA3StaticGameLOD"] = TheGameLODManager->getStaticGameLODLevelName(static_cast<StaticGameLODLevel>(preset));
	}

	// --- anti-aliasing (from the next frame), brightness, vertical sync (when the game starts again)
	if (changed("GFX_ANTIALIASING"))
	{
		const Setting *aa = find("GFX_ANTIALIASING");
		const char *mode = aa->values[aa->value].c_str();
		TheWritableGlobalData->m_antiAliasLevel = atoi(mode);
		TheWritableGlobalData->m_antiAliasing = mode;
		pref["AntiAliasing"] = mode;
		if (TheDisplay)
			TheDisplay->setAntiAliasing(mode);
	}
	if (changed("GFX_BRIGHTNESS_LEVEL"))
	{
		const int v = valueOf("GFX_BRIGHTNESS_LEVEL");
		// (as the engine's options menu: 0.6 .. 1 .. 2)
		Real gamma = 1.0f;
		if (v < 50)
			gamma = 1.0f - 0.4f * (50 - v) / 50.0f;
		else if (v > 50)
			gamma = 1.0f + (v - 50) / 50.0f;
		text.format("%d", v);
		pref["Gamma"] = text;
		TheWritableGlobalData->m_displayGamma = gamma;
		if (TheDisplay)
			TheDisplay->setGamma(gamma, 0.0f, 1.0f, FALSE);
	}
	if (changed("GFX_CONTROL_VSYNC"))
		pref["VSync"] = valueOf("GFX_CONTROL_VSYNC") ? "yes" : "no";

	// --- audio (heard already)
	if (changed("AUDIO_MUSIC_LEVEL"))
	{
		text.format("%d", valueOf("AUDIO_MUSIC_LEVEL"));
		pref["MusicVolume"] = text;
	}
	if (changed("AUDIO_SOUNDFX_LEVEL"))
	{
		Real sound2D, sound3D;
		soundVolumes(valueOf("AUDIO_SOUNDFX_LEVEL"), sound2D, sound3D);
		text.format("%d", percent(sound2D * 100.0f));
		pref["SFXVolume"] = text;
		text.format("%d", percent(sound3D * 100.0f));
		pref["SFX3DVolume"] = text;
	}
	if (changed("AUDIO_VOICE_LEVEL"))
	{
		text.format("%d", valueOf("AUDIO_VOICE_LEVEL"));
		pref["VoiceVolume"] = text;
	}
	if (RA3AudioEngine::isActive())
	{
		if (changed("AUDIO_AMBIENT_LEVEL"))
		{
			text.format("%d", valueOf("AUDIO_AMBIENT_LEVEL"));
			pref["AmbientVolume"] = text;
		}
		if (changed("AUDIO_MOVIE_LEVEL"))
		{
			text.format("%d", valueOf("AUDIO_MOVIE_LEVEL"));
			pref["MovieVolume"] = text;
		}
		for (const char *id : {"AUDIO_AMBIENT_LEVEL", "AUDIO_MOVIE_LEVEL"})
			applyVolume(id, valueOf(id));
	}
	for (const char *id : {"AUDIO_MUSIC_LEVEL", "AUDIO_SOUNDFX_LEVEL", "AUDIO_VOICE_LEVEL"})
		applyVolume(id, valueOf(id));

	// --- the controls
	if (changed("GAME_MOUSE_SENSITIVITY") && valueOf("GAME_MOUSE_SENSITIVITY") > 0)
	{
		TheWritableGlobalData->m_keyboardScrollFactor = valueOf("GAME_MOUSE_SENSITIVITY") / 100.0f;
		text.format("%d", valueOf("GAME_MOUSE_SENSITIVITY"));
		pref["ScrollFactor"] = text;
	}
	if (changed("GAME_CLASSIC_MOUSE"))
	{
		TheWritableGlobalData->m_useAlternateMouse = valueOf("GAME_CLASSIC_MOUSE") == 0;
		pref["RA3ClassicMouse"] = valueOf("GAME_CLASSIC_MOUSE") ? "yes" : "no";
	}
	if (changed("GAME_TOOLTIP_DELAY"))
	{
		text.format("%d", valueOf("GAME_TOOLTIP_DELAY"));
		pref["ToolTipDelay"] = text;
		if (TheMouse)	// (applied at once, not just saved: Mouse reads it back at startup)
			TheMouse->setCursorTooltipDelay(valueOf("GAME_TOOLTIP_DELAY"));
	}
	if (changed("GAME_SHOW_SUBTITLES"))
		pref["ShowSubtitles"] = valueOf("GAME_SHOW_SUBTITLES") ? "yes" : "no";
	g_showSubtitlesCached = valueOf("GAME_SHOW_SUBTITLES") ? 1 : 0;

	// --- (R11.3) the network
	if (changed("NETWORK_SETTING_IPS"))
	{
		const Setting *ip = find("NETWORK_SETTING_IPS");
		const AsciiString chosen = ip->values[ip->value].c_str();
		IPEnumeration ips;
		for (EnumeratedIP *e = ips.getAddresses(); e; e = e->getNext())
			if (chosen.compareNoCase(e->getIPstring()) == 0)
			{
				TheWritableGlobalData->m_defaultIP = e->getIP();
				pref.setLANIPAddress(chosen);
				pref.setOnlineIPAddress(chosen);
			}
	}
	{
		const Setting *port = find("NETWORK_SETTING_PORT");
		if (port && port->text != port->savedText)
		{
			pref["FirewallPortOverride"] = port->text.c_str();
			TheWritableGlobalData->m_firewallPortOverride = static_cast<UnsignedInt>(atoi(port->text.c_str()));
		}
	}

	// --- the display mode, last (as the engine's options menu)
	if (changed("GFX_RESOLUTION") && TheDisplay)
	{
		const Setting *r = find("GFX_RESOLUTION");
		if (r->value < static_cast<int>(g_modes.size()))
		{
			const Mode &m = g_modes[r->value];
			if (TheDisplay->setDisplayMode(m.x, m.y, m.bits, TheDisplay->getWindowed()))
			{
				TheWritableGlobalData->m_xResolution = m.x;
				TheWritableGlobalData->m_yResolution = m.y;
				if (TheHeaderTemplateManager)
					TheHeaderTemplateManager->onResolutionChanged();
				if (TheMouse)
					TheMouse->onResolutionChanged();
				text.format("%d %d", m.x, m.y);
				pref["Resolution"] = text;
			}
		}
	}
	pref.write();
	for (Setting &st : g_settings)
	{
		st.saved = st.value;
		st.savedText = st.text;
	}
}

//-------------------------------------------------------------------------------------------------
std::string RA3Options::version()
{
	return TheVersion ? TheVersion->getAsciiVersion().str() : std::string();
}

//-------------------------------------------------------------------------------------------------
bool RA3Options::showSubtitles()
{
	if (g_begun)
	{
		if (const Setting *s = find("GAME_SHOW_SUBTITLES"))
			return s->value != 0;
	}
	if (g_showSubtitlesCached < 0)
	{
		OptionPreferences pref;
		g_showSubtitlesCached = yes(pref, "ShowSubtitles", true);
	}
	return g_showSubtitlesCached != 0;
}
