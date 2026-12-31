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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: INIAudioEventInfo.cpp ////////////////////////////////////////////////////////////////////////
// Author: Colin Day, July 2002
// Desc:   Parsing AudioEvent, MusicTrack and DialogEvent INI entries
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/INI.h"
#include "Common/GameAudio.h"
#include "Common/AudioEventInfo.h"

AudioEventInfo::~AudioEventInfo()
{

}
// @todo: Get these functions unified.

//-------------------------------------------------------------------------------------------------
void INI::parseMusicTrackDefinition( INI* ini )
{
	AsciiString name;
	AudioEventInfo *track;

	// read the name
	const char* c = ini->getNextToken();
	name.set( c );

	track = TheAudio->newAudioEventInfo( name );
	if (!track) {
		return;
	}

	AudioEventInfo *defaultInfo = TheAudio->findAudioEventInfo("DefaultMusicTrack");
	if (defaultInfo) {
		(*track) = (*defaultInfo);
		TheAudio->addTrackName( name );
	}

	track->m_audioName = name;
	track->m_soundType = AT_Music;

	// parse the ini definition
	ini->initFromINI( track, track->getFieldParse() );
}

//-------------------------------------------------------------------------------------------------
void INI::parseAudioEventDefinition( INI* ini )
{
	AsciiString name;
	AudioEventInfo *track;

	// read the name
	const char* c = ini->getNextToken();
	name.set( c );

	track = TheAudio->newAudioEventInfo( name );
	if (!track) {
		return;
	}

	AudioEventInfo *defaultInfo = TheAudio->findAudioEventInfo("DefaultSoundEffect");
	if (defaultInfo) {
		(*track) = (*defaultInfo);
	}

	track->m_audioName = name;
	track->m_soundType = AT_SoundEffect;

	// parse the ini definition
	ini->initFromINI( track, track->getFieldParse() );
}

//-------------------------------------------------------------------------------------------------
void INI::parseDialogDefinition( INI* ini )
{
	AsciiString name;
	AudioEventInfo *track;

	// read the name
	const char* c = ini->getNextToken();
	name.set( c );

	track = TheAudio->newAudioEventInfo( name );
	if (!track) {
		return;
	}

	AudioEventInfo *defaultInfo = TheAudio->findAudioEventInfo("DefaultDialog");
	if (defaultInfo) {
		(*track) = (*defaultInfo);
	}

	track->m_audioName = name;
	track->m_soundType = AT_Streaming;

	// parse the ini definition
	ini->initFromINI( track, track->getFieldParse() );
}


//-------------------------------------------------------------------------------------------------
static void parseDelay( INI* ini, void *instance, void *store, const void* /*userData*/ );
static void parseInitialDelay( INI* ini, void *instance, void *store, const void* /*userData*/ );
static void parsePitchShift( INI* ini, void *instance, void *store, const void* /*userData*/ );
static void parsePerFilePitchShift( INI* ini, void *instance, void *store, const void* /*userData*/ );
static void parseRealRangePair( INI* ini, void *instance, void *store, const void* userData );
static void parseUnsignedIntVector( INI* ini, void *instance, void *store, const void* /*userData*/ );
static void parsePercentRealVector( INI* ini, void *instance, void *store, const void* /*userData*/ );
static void parseLimitGroup( INI* ini, void *instance, void *store, const void* /*userData*/ );
static void parseVolumeSliderMultiplier( INI* ini, void *instance, void *store, const void* /*userData*/ );
static void parseSubsoundEntry( INI* ini, void *instance, void *store, const void* /*userData*/ );

//-------------------------------------------------------------------------------------------------
const FieldParse AudioEventInfo::m_audioEventInfo[] =
{
	{ "Filename",													INI::parseAsciiString,		nullptr,										offsetof( AudioEventInfo, m_filename) },
	{ "Volume",														INI::parsePercentToReal,	nullptr,										offsetof( AudioEventInfo, m_volume ) },
	{ "VolumeShift",											INI::parsePercentToReal,	nullptr,										offsetof( AudioEventInfo, m_volumeShift ) },
	{ "PerFileVolumeShift",								INI::parsePercentToReal,	nullptr,										offsetof( AudioEventInfo, m_perFileVolumeShift ) },
	{ "MinVolume",												INI::parsePercentToReal,	nullptr,										offsetof( AudioEventInfo, m_minVolume ) },
	{ "ShrunkenPitchModifier",						INI::parseReal,						nullptr,										offsetof( AudioEventInfo, m_shrunkenPitchModifier ) },
	{ "ShrunkenVolumeModifier",						INI::parsePercentToReal,	nullptr,										offsetof( AudioEventInfo, m_shrunkenVolumeModifier ) },
	{ "PlayPercent",											INI::parsePercentToReal,	nullptr,										offsetof( AudioEventInfo, m_playPercent ) },
	{ "PitchShift",												parsePitchShift,					nullptr,										0 },
	{ "PerFilePitchShift",								parsePerFilePitchShift,		nullptr,										0 },
	{ "Delay",														parseDelay,								nullptr,										0 },
	{ "InitialDelay",											parseInitialDelay,				nullptr,										0 },
	{ "MinRangeShift",										parseRealRangePair,				(const void *)1,						0 },
	{ "MaxRangeShift",										parseRealRangePair,				(const void *)2,						0 },
	{ "NonInterruptibleTimeMs",						parseRealRangePair,				(const void *)3,						0 },
	{ "Limit",														INI::parseInt,						nullptr,										offsetof( AudioEventInfo, m_limit ) },
	{ "LimitGroup",												parseLimitGroup,					nullptr,										0 },
	{ "LoopCount",												INI::parseInt,						nullptr,										offsetof( AudioEventInfo, m_loopCount ) },
	{ "Priority",													INI::parseIndexList,			theAudioPriorityNames,			offsetof( AudioEventInfo, m_priority ) },
	{ "Type",															INI::parseBitString32,		theSoundTypeNames,					offsetof( AudioEventInfo, m_type ) },
	{ "Control",													INI::parseBitString32,		theAudioControlNames,				offsetof( AudioEventInfo, m_control ) },
	{ "SubmixSlider",											INI::parseIndexList,			theAudioVolumeSliderNames,	offsetof( AudioEventInfo, m_submixSlider ) },
	{ "VolumeSliderMultiplier",						parseVolumeSliderMultiplier, nullptr,									0 },
	{ "Sounds",														INI::parseSoundsList,			nullptr,										offsetof( AudioEventInfo, m_sounds ) },
	{ "SoundsWeights",										parseUnsignedIntVector,		nullptr,										offsetof( AudioEventInfo, m_soundsWeights ) },
	{ "SoundsVolumes",										parsePercentRealVector,		nullptr,										offsetof( AudioEventInfo, m_soundsVolumes ) },
	{ "SoundsNight",											INI::parseSoundsList,			nullptr,										offsetof( AudioEventInfo, m_soundsNight ) },
	{ "SoundsEvening",										INI::parseSoundsList,			nullptr,										offsetof( AudioEventInfo, m_soundsEvening ) },
	{ "SoundsMorning",										INI::parseSoundsList,			nullptr,										offsetof( AudioEventInfo, m_soundsMorning ) },
	{ "Attack",														INI::parseSoundsList,			nullptr,										offsetof( AudioEventInfo, m_attackSounds ) },
	{ "AttackWeights",										parseUnsignedIntVector,		nullptr,										offsetof( AudioEventInfo, m_attackWeights ) },
	{ "AttackVolumes",										parsePercentRealVector,		nullptr,										offsetof( AudioEventInfo, m_attackVolumes ) },
	{ "Decay",														INI::parseSoundsList,			nullptr,										offsetof( AudioEventInfo, m_decaySounds ) },
	{ "DecayWeights",											parseUnsignedIntVector,		nullptr,										offsetof( AudioEventInfo, m_decayWeights ) },
	{ "DecayVolumes",											parsePercentRealVector,		nullptr,										offsetof( AudioEventInfo, m_decayVolumes ) },
	{ "MinRange",													INI::parseReal,						nullptr,										offsetof( AudioEventInfo, m_minDistance) },
	{ "MaxRange",													INI::parseReal,						nullptr,										offsetof( AudioEventInfo, m_maxDistance) },
	{ "LowPassCutoff",										INI::parsePercentToReal,	nullptr,										offsetof( AudioEventInfo, m_lowPassFreq) },
	{ "ZoomedInOffscreenVolumePercent",		INI::parsePercentToReal,	nullptr,										offsetof( AudioEventInfo, m_zoomedInOffscreenVolumePercent ) },
	{ "ZoomedInOffscreenMinVolumePercent",INI::parsePercentToReal,	nullptr,										offsetof( AudioEventInfo, m_zoomedInOffscreenMinVolumePercent ) },
	{ "ZoomedInOffscreenOcclusionPercent",INI::parsePercentToReal,	nullptr,										offsetof( AudioEventInfo, m_zoomedInOffscreenOcclusionPercent ) },
	{ "ReverbEffectLevel",								INI::parsePercentToReal,	nullptr,										offsetof( AudioEventInfo, m_reverbEffectLevel ) },
	{ "DryLevel",													INI::parsePercentToReal,	nullptr,										offsetof( AudioEventInfo, m_dryLevel ) },
	{ "Subsounds",												INI::parseSoundsList,			nullptr,										offsetof( AudioEventInfo, m_subsounds ) },	// CustomSageEngine
	{ "SubsoundEntry",										parseSubsoundEntry,				nullptr,										0 },
	{ nullptr, nullptr, nullptr, 0 }
};

//-------------------------------------------------------------------------------------------------
static void parseDelay( INI* ini, void *instance, void *store, const void* /*userData*/ )
{
	AudioEventInfo *attribs = (AudioEventInfo*) store;

	Int min = ini->scanInt(ini->getNextToken());
	Int max = ini->scanInt(ini->getNextToken());

	if (min < 0)
	{
		min = 0;
		if (max < 0)
			max = 0;
	}
	if (min > max)
	{
		const Int tmp = min;
		min = max;
		max = tmp;
	}
	attribs->m_delayMax = max;
	attribs->m_delayMin = min;
}

//-------------------------------------------------------------------------------------------------
static void parseInitialDelay( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	AudioEventInfo *attribs = (AudioEventInfo*) instance;

	Int min = ini->scanInt(ini->getNextToken());
	Int max = ini->scanInt(ini->getNextToken());

	if (min < 0)
	{
		min = 0;
		if (max < 0)
			max = 0;
	}
	if (min > max)
	{
		const Int tmp = min;
		min = max;
		max = tmp;
	}
	attribs->m_hasInitialDelay = TRUE;
	attribs->m_initialDelayMin = min;
	attribs->m_initialDelayMax = max;
}

//-------------------------------------------------------------------------------------------------
static void parsePitchShift( INI* ini, void *instance, void *store, const void* /*userData*/ )
{
	AudioEventInfo *attribs = (AudioEventInfo*) store;

	Real min = ini->scanReal(ini->getNextToken());
	Real max = ini->scanReal(ini->getNextToken());

	if (min <= -100.0f)
	{
		min = -99.0f;
		if (max <= -100.0f)
			max = -99.0f;
	}
	if (min > max)
	{
		const Real tmp = min;
		min = max;
		max = tmp;
	}
	attribs->m_pitchShiftMin = 1.0f + min/100.0f;
	attribs->m_pitchShiftMax = 1.0f + max/100.0f;
}

//-------------------------------------------------------------------------------------------------
static void parsePerFilePitchShift( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	AudioEventInfo *attribs = (AudioEventInfo*) instance;

	Real min = ini->scanReal(ini->getNextToken());
	Real max = ini->scanReal(ini->getNextToken());

	if (min <= -100.0f)
	{
		min = -99.0f;
		if (max <= -100.0f)
			max = -99.0f;
	}
	if (min > max)
	{
		const Real tmp = min;
		min = max;
		max = tmp;
	}
	attribs->m_perFilePitchShiftMin = 1.0f + min/100.0f;
	attribs->m_perFilePitchShiftMax = 1.0f + max/100.0f;
}

//-------------------------------------------------------------------------------------------------
static void parseRealRangePair( INI* ini, void *instance, void * /*store*/, const void* userData )
{
	AudioEventInfo *attribs = (AudioEventInfo*) instance;
	Real low = ini->scanReal(ini->getNextToken());
	Real high = ini->scanReal(ini->getNextToken());
	if (low > high)
	{
		const Real tmp = low;
		low = high;
		high = tmp;
	}
	const intptr_t kind = reinterpret_cast<intptr_t>(userData);
	if (kind == 1)
	{
		attribs->m_minRangeShiftMin = low;
		attribs->m_minRangeShiftMax = high;
	}
	else if (kind == 2)
	{
		attribs->m_maxRangeShiftMin = low;
		attribs->m_maxRangeShiftMax = high;
	}
	else if (kind == 3)
	{
		attribs->m_nonInterruptibleTimeMinMs = low;
		attribs->m_nonInterruptibleTimeMaxMs = high;
	}
}

//-------------------------------------------------------------------------------------------------
static void parseUnsignedIntVector( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	std::vector<UnsignedInt> *vec = static_cast<std::vector<UnsignedInt>*>(store);
	vec->clear();
	for (const char *tok = ini->getNextTokenOrNull(); tok; tok = ini->getNextTokenOrNull())
		vec->push_back(static_cast<UnsignedInt>(strtoul(tok, nullptr, 10)));
}

//-------------------------------------------------------------------------------------------------
static void parsePercentRealVector( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	std::vector<Real> *vec = static_cast<std::vector<Real>*>(store);
	vec->clear();
	for (const char *tok = ini->getNextTokenOrNull(); tok; tok = ini->getNextTokenOrNull())
		vec->push_back(INI::scanPercentToReal(tok));
}

//-------------------------------------------------------------------------------------------------
static void parseLimitGroup( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	AudioEventInfo *attribs = (AudioEventInfo*) instance;
	const char *name = ini->getNextTokenOrNull();
	const char *lim = name ? ini->getNextTokenOrNull() : nullptr;
	if (!name || !lim)
		return;
	AudioLimitGroupEntry e;
	e.m_name = name;
	e.m_limit = ini->scanInt(lim);
	attribs->m_limitGroups.push_back(e);
}

//-------------------------------------------------------------------------------------------------
static void parseVolumeSliderMultiplier( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	AudioEventInfo *attribs = (AudioEventInfo*) instance;
	const char *sliderTok = ini->getNextTokenOrNull();
	const char *multTok = sliderTok ? ini->getNextTokenOrNull() : nullptr;
	if (!sliderTok || !multTok)
		return;
	AudioVolumeSliderMultiplierEntry e;
	e.m_slider = INI::scanIndexList(sliderTok, theAudioVolumeSliderNames);
	e.m_multiplier = ini->scanReal(multTok);
	attribs->m_volumeSliderMultipliers.push_back(e);
}

//-------------------------------------------------------------------------------------------------
static void parseSubsoundEntry( INI* ini, void *instance, void * /*store*/, const void* /*userData*/ )
{
	AudioEventInfo *attribs = (AudioEventInfo*) instance;
	const char *name = ini->getNextTokenOrNull();
	if (!name)
		return;
	MultisoundSubsoundEntry e;
	e.m_name = name;
	for (const char *tok = ini->getNextTokenOrNull(); tok; tok = ini->getNextTokenOrNull())
	{
		if (strncmp(tok, "Weight=", 7) == 0)
			e.m_weight = static_cast<UnsignedInt>(strtoul(tok + 7, nullptr, 10));
		else if (strncmp(tok, "PitchLow=", 9) == 0)
		{
			Real v = static_cast<Real>(atof(tok + 9));
			if (v <= -100.0f)
				v = -99.0f;
			e.m_pitchShiftLow = 1.0f + v / 100.0f;
			e.m_hasPitchShiftLow = TRUE;
		}
		else if (strncmp(tok, "PitchHigh=", 10) == 0)
		{
			Real v = static_cast<Real>(atof(tok + 10));
			if (v <= -100.0f)
				v = -99.0f;
			e.m_pitchShiftHigh = 1.0f + v / 100.0f;
			e.m_hasPitchShiftHigh = TRUE;
		}
		else if (strncmp(tok, "Volume=", 7) == 0)
		{
			e.m_volume = static_cast<Real>(atof(tok + 7)) / 100.0f;
			e.m_hasVolume = TRUE;
		}
		else if (strncmp(tok, "PlayPercent=", 12) == 0)
		{
			e.m_playPercent = static_cast<Real>(atof(tok + 12)) / 100.0f;
			e.m_hasPlayPercent = TRUE;
		}
		else if (strncmp(tok, "VolumeShift=", 12) == 0)
		{
			e.m_volumeShift = static_cast<Real>(atof(tok + 12)) / 100.0f;
			e.m_hasVolumeShift = TRUE;
		}
	}
	attribs->m_subsoundEntries.push_back(e);
}

// STATIC DEFINIITIONS ////////////////////////////////////////////////////////////////////////////

const char *const theAudioPriorityNames[] =
{
	"LOWEST",
	"LOW",
	"NORMAL",
	"HIGH",
	"HIGHEST",
	"CRITICAL",
	nullptr
};
static_assert(ARRAY_SIZE(theAudioPriorityNames) == AP_COUNT + 1, "Incorrect array size");

const char *const theSoundTypeNames[] =
{
	"UI",
	"WORLD",
	"SHROUDED",
	"GLOBAL",
	"VOICE",
	"PLAYER",
	"ALLIES",
	"ENEMIES",
	"EVERYONE",
	nullptr
};

const char *const theAudioControlNames[] =
{
	"LOOP",
	"RANDOM",
	"ALL",
	"POSTDELAY",
	"INTERRUPT",
	"RANDOMSTART",
	"SMART_LIMITING",
	"FADE_ON_KILL",
	"FADE_ON_START",
	"ALLOW_KILL_MID_FILE",
	"IMMEDIATE_DECAY_ON_KILL",
	"PLAY_ONE",
	nullptr
};

const char *const theAudioVolumeSliderNames[] =
{
	"SOUNDFX",
	"VOICE",
	"MUSIC",
	"AMBIENT",
	"MOVIE",
	"NONE",
	nullptr
};
static_assert(ARRAY_SIZE(theAudioVolumeSliderNames) == AVS_COUNT + 1, "Incorrect array size");

