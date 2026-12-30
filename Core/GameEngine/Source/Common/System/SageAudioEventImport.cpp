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

// FILE: SageAudioEventImport.cpp
// Desc: AudioEvent, Multisound, AmbientStream, DialogEvent and MusicTrack assets into the engine's AudioEventInfo

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventInfo.h"
#include "Common/GameAudio.h"
#include "Common/SageAudioEventImport.h"
#include "Common/SageAssetDatabase.h"
#include "Common/SageSettings/SageAudioSettings.h"
#include "Common/SageTokenized.h"

namespace
{
using Sage::Asset;
using Sage::TokenObject;
using Sage::hash;

/// (the engine's Type bits by the assets' numbers: they have no GLOBAL)
const UnsignedInt AUDIO_TYPE[] = { ST_UI, ST_WORLD, ST_SHROUDED, ST_VOICE, ST_PLAYER, ST_ALLIES, ST_ENEMIES, ST_EVERYONE };
const struct { const char *name; UnsignedInt bit; } AUDIO_CONTROL[] = {
	{ "POSTDELAY", AC_POSTDELAY }, { "INTERRUPT", AC_INTERRUPT }, { "RANDOMSTART", AC_RANDOMSTART }, { "SMART_LIMITING", AC_SMART_LIMITING },
	{ "FADE_ON_KILL", AC_FADE_ON_KILL }, { "FADE_ON_START", AC_FADE_ON_START }, { "ALLOW_KILL_MID_FILE", AC_ALLOW_KILL_MID_FILE },
	{ "IMMEDIATE_DECAY_ON_KILL", AC_IMMEDIATE_DECAY_ON_KILL } };

struct SoundRefs
{
	std::vector<AsciiString> names;
	std::vector<UnsignedInt> weights;
	std::vector<Real> volumes;
	Bool ownWeights = FALSE, ownVolumes = FALSE;	///< any not the default (1000, 1)
};

SoundRefs readRefs( const TokenObject &t, const char *field )
{
	SoundRefs out;
	for (const TokenObject &item : t.list( field ))
		if (const Asset *r = item.getRef( "<text>" ))
		{
			const UnsignedInt w = item.has( "Weight" ) ? item.getU32( "Weight" ) : 1000u;
			const Real vol = item.has( "Volume" ) ? item.getFloat( "Volume" ) : 1.0f;
			out.names.push_back( r->instanceName() );
			out.weights.push_back( w );
			out.volumes.push_back( vol );
			out.ownWeights = out.ownWeights || w != 1000u;
			out.ownVolumes = out.ownVolumes || vol < 0.9999f || vol > 1.0001f;
		}
	return out;
}

void setRefs( const TokenObject &t, const char *field, std::vector<AsciiString> &names, std::vector<UnsignedInt> &weights, std::vector<Real> &volumes )
{
	const SoundRefs refs = readRefs( t, field );
	if (refs.names.empty())
		return;
	names = refs.names;
	if (refs.ownWeights)
		weights = refs.weights;
	if (refs.ownVolumes)
		volumes = refs.volumes;
}

/// a pitch shift in percent as a factor, not down to nothing
Real pitchFactor( Real percent )
{
	return 1.0f + (percent <= -100.0f ? -99.0f : percent) / 100.0f;
}

void readPair( const TokenObject &t, uint32_t at, Real scale, Real &low, Real &high )
{
	low = t.floatAt( at ) * scale;
	high = t.floatAt( at + 4 ) * scale;
	if (low > high)
		std::swap( low, high );
}

void readDelay( const TokenObject &t, uint32_t at, Int &low, Int &high )
{
	low = max( 0, (Int)t.u32At( at ) );
	high = max( 0, (Int)t.u32At( at + 4 ) );
	if (low > high)
		std::swap( low, high );
}

Bool fillMultisound( const TokenObject &t, AudioEventInfo &e )
{
	std::vector<AsciiString> subs;
	std::vector<MultisoundSubsoundEntry> entries;
	for (const TokenObject &item : t.list( "Subsound" ))
		if (const Asset *r = item.getRef( "<text>" ))
		{
			MultisoundSubsoundEntry s;
			s.m_name = r->instanceName();
			s.m_weight = item.has( "Weight" ) ? item.getU32( "Weight" ) : 1000u;
			if ((s.m_hasPitchShiftLow = item.has( "PitchShiftLow" )) != FALSE)
				s.m_pitchShiftLow = pitchFactor( item.getFloat( "PitchShiftLow" ) );
			if ((s.m_hasPitchShiftHigh = item.has( "PitchShiftHigh" )) != FALSE)
				s.m_pitchShiftHigh = pitchFactor( item.getFloat( "PitchShiftHigh" ) );
			if ((s.m_hasVolume = item.has( "Volume" )) != FALSE)
				s.m_volume = item.getFloat( "Volume" );
			if ((s.m_hasPlayPercent = item.has( "PlayPercent" )) != FALSE)
				s.m_playPercent = item.getFloat( "PlayPercent" );
			if ((s.m_hasVolumeShift = item.has( "VolumeShift" )) != FALSE)
				s.m_volumeShift = item.getFloat( "VolumeShift" );
			subs.push_back( s.m_name );
			entries.push_back( s );
		}
	if (subs.empty())
		return FALSE;
	const Bool loop = t.flagNamed( "Control", "LOOP" ), playOne = t.flagNamed( "Control", "PLAY_ONE" );
	if (loop || playOne)
		e.m_control = (loop ? AC_LOOP : 0) | (playOne ? AC_PLAY_ONE : 0);
	if (loop)
		e.m_loopCount = 0;
	e.m_subsounds = subs;
	e.m_subsoundEntries.insert( e.m_subsoundEntries.end(), entries.begin(), entries.end() );
	return TRUE;
}

Bool fill( const Asset &a, AudioEventInfo &e )
{
	if (a.data == nullptr)
		return FALSE;
	const TokenObject t = TokenObject::root( a );
	if (!t.isStructure())
		return FALSE;
	if (a.typeId == hash( "Multisound" ) || a.typeId == hash( "MultisoundOverridable" ))
		return fillMultisound( t, e );
	const Bool isAmbient = a.typeId == hash( "AmbientStream" ) || a.typeId == hash( "MP3AmbientStream" );
	const Bool isDialog = a.typeId == hash( "DialogEvent" ) || a.typeId == hash( "MP3DialogEvent" );
	const Bool isMusic = a.typeId == hash( "MusicTrack" ) || a.typeId == hash( "MP3MusicTrack" );
	const Bool stream = isAmbient || isDialog || isMusic;
	e.m_isAmbientStream = isAmbient;
	if (stream)
	{
		const Asset *r = t.getRef( "Filename" );
		if (r == nullptr)
			return FALSE;
		e.m_sounds.assign( 1, r->instanceName() );
	}
	else
	{
		if (readRefs( t, "Sound" ).names.empty())
			return FALSE;
		setRefs( t, "Sound", e.m_sounds, e.m_soundsWeights, e.m_soundsVolumes );
	}
	e.m_volume = t.getFloat( "Volume" );
	e.m_volumeShift = t.getFloat( "VolumeShift" );
	if (t.has( "PerFileVolumeShift" ) && t.getFloat( "PerFileVolumeShift" ) != 0.0f)
		e.m_perFileVolumeShift = t.getFloat( "PerFileVolumeShift" );
	e.m_minVolume = t.getFloat( "MinVolume" );
	if (t.has( "ShrunkenPitchModifier" ) && t.getFloat( "ShrunkenPitchModifier" ) > 0.0f)
		e.m_shrunkenPitchModifier = t.getFloat( "ShrunkenPitchModifier" );
	if (t.has( "ShrunkenVolumeModifier" ) && t.getFloat( "ShrunkenVolumeModifier" ) >= 0.0f)
		e.m_shrunkenVolumeModifier = t.getFloat( "ShrunkenVolumeModifier" );
	if (t.has( "PlayPercent" ))
		e.m_playPercent = t.getFloat( "PlayPercent" );
	e.m_limit = (Int)t.getU32( "Limit" );
	for (uint32_t off : t.valueList( "LimitGroup" ))
		if (const Asset *lg = a.reference( off ))
		{
			AudioLimitGroupEntry g;
			g.m_name = lg->instanceName();
			if (lg->data)
			{
				const TokenObject lgt = TokenObject::root( *lg );
				if (lgt.isStructure())
					g.m_limit = lgt.getInt( "Limit" );
			}
			e.m_limitGroups.push_back( g );
		}
	const uint32_t priority = t.getU32( "Priority" );
	e.m_priority = priority < AP_COUNT ? (AudioPriority)priority : AP_NORMAL;
	const uint32_t types = t.getU32( "Type" );
	UnsignedInt type = 0;
	for (Int b = 0; b < ARRAY_SIZE( AUDIO_TYPE ); ++b)
		if (types & (1u << b))
			type |= AUDIO_TYPE[b];
	if (type != 0)
		e.m_type = type;
	const Bool loop = t.flagNamed( "Control", "LOOP" );
	UnsignedInt control = loop ? AC_LOOP : 0;
	if (!t.flagNamed( "Control", "SEQUENTIAL" ))
		control |= AC_RANDOM;
	if (!stream && t.flagNamed( "Control", "ALL" ))
		control |= AC_ALL;
	for (const auto &c : AUDIO_CONTROL)
		if (t.flagNamed( "Control", c.name ))
			control |= c.bit;
	if (control != 0)
		e.m_control = control;
	if (loop)
		e.m_loopCount = 0;
	// 0x005B1140 Point_Accessor_5B1140: explicit SubmixSlider wins; otherwise ST_VOICE (bit 3 = 0x8)
	// defaults to AVS_VOICE (1) before falling back to asset kind (Music=2, Dialog=1, Ambient=3, AudioEvent=0).
	uint32_t submix = (RA3AudioEngine::duckingOn() && BitIsSet( e.m_type, ST_VOICE )) ? AVS_VOICE
		: (isMusic ? AVS_MUSIC : isDialog ? AVS_VOICE : isAmbient ? AVS_AMBIENT : AVS_SOUNDFX);
	if (t.has( "SubmixSlider" ))
		submix = t.getU32( "SubmixSlider" );
	if (submix < AVS_COUNT)
		e.m_submixSlider = (Int)submix;
	for (const TokenObject &vm : t.list( "VolumeSliderMultiplier" ))
	{
		AudioVolumeSliderMultiplierEntry m;
		m.m_slider = (Int)vm.getU32( "Slider" );
		m.m_multiplier = vm.getFloat( "Multiplier" );
		if (m.m_slider >= 0 && m.m_slider < AVS_COUNT)
			e.m_volumeSliderMultipliers.push_back( m );
	}
	e.m_minDistance = t.getFloat( "MinRange" );
	e.m_maxDistance = t.getFloat( "MaxRange" );
	if (t.getFloat( "LowPassCutoff" ) > 0)
		e.m_lowPassFreq = t.getFloat( "LowPassCutoff" );
	const struct { const char *name; Real *to; } REALS[] = {
		{ "ZoomedInOffscreenVolumePercent", &e.m_zoomedInOffscreenVolumePercent }, { "ZoomedInOffscreenMinVolumePercent", &e.m_zoomedInOffscreenMinVolumePercent },
		{ "ZoomedInOffscreenOcclusionPercent", &e.m_zoomedInOffscreenOcclusionPercent }, { "ReverbEffectLevel", &e.m_reverbEffectLevel }, { "DryLevel", &e.m_dryLevel } };
	for (const auto &x : REALS)
		if (t.has( x.name ))
			*x.to = t.getFloat( x.name );
	Real low, high;
	if (const uint32_t p = t.offset( "PitchShift" ))
	{
		readPair( t, p, 1.0f, low, high );
		e.m_pitchShiftMin = pitchFactor( low );
		e.m_pitchShiftMax = pitchFactor( high );
	}
	if (const uint32_t p = t.offset( "PerFilePitchShift" ))
	{
		readPair( t, p, 1.0f, low, high );
		e.m_perFilePitchShiftMin = pitchFactor( low );
		e.m_perFilePitchShiftMax = pitchFactor( high );
	}
	if (const uint32_t p = t.offset( "Delay" ))
		readDelay( t, p, e.m_delayMin, e.m_delayMax );
	if (const uint32_t p = t.offset( "InitialDelay" ))
	{
		e.m_hasInitialDelay = TRUE;
		readDelay( t, p, e.m_initialDelayMin, e.m_initialDelayMax );
	}
	if (const uint32_t p = t.offset( "MinRangeShift" ))
		readPair( t, p, 1.0f, e.m_minRangeShiftMin, e.m_minRangeShiftMax );
	if (const uint32_t p = t.offset( "MaxRangeShift" ))
		readPair( t, p, 1.0f, e.m_maxRangeShiftMin, e.m_maxRangeShiftMax );
	if (const uint32_t p = t.offset( "NonInterruptibleTime" ))
		readPair( t, p, 1000.0f, e.m_nonInterruptibleTimeMinMs, e.m_nonInterruptibleTimeMaxMs );
	if (!stream)
	{
		setRefs( t, "Attack", e.m_attackSounds, e.m_attackWeights, e.m_attackVolumes );
		setRefs( t, "Decay", e.m_decaySounds, e.m_decayWeights, e.m_decayVolumes );
	}
	return TRUE;
}
}

//-------------------------------------------------------------------------------------------------
Bool SageAudioEventImport::import( const Sage::Asset &asset )
{
	const AudioEventInfo *defaults = TheAudio->findAudioEventInfo( "DefaultSoundEffect" );
	AudioEventInfo *made = newInstance(AudioEventInfo);
	if (defaults != nullptr)
		*made = *defaults;
	made->m_audioName = asset.instanceName();
	made->m_soundType = AT_SoundEffect;
	const Bool ok = fill( asset, *made );
	if (ok)
		if (AudioEventInfo *info = TheAudio->newAudioEventInfo( asset.instanceName() ))
			*info = *made;
	deleteInstance(made);
	return ok;
}

//-------------------------------------------------------------------------------------------------
Bool SageAudioEventImport::hasSound( const Sage::Asset &asset )
{
	AudioEventInfo *made = newInstance(AudioEventInfo);
	const Bool ok = fill( asset, *made );
	deleteInstance(made);
	return ok;
}
