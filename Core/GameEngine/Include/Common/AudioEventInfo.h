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

// FILE: AudioEventInfo.h /////////////////////////////////////////////////////////////////////////
// AudioEventInfo structure
// Author: John K. McDonald, March 2002

#pragma once

#include "Common/AsciiString.h"
#include "Common/GameMemory.h"
#include "Common/STLTypedefs.h"

// DEFINES
#define NO_INTENSIVE_AUDIO_DEBUG

// FORWARD DECLARATIONS ///////////////////////////////////////////////////////////////////////////
struct FieldParse;

// USEFUL DECLARATIONS ////////////////////////////////////////////////////////////////////////////
enum AudioType CPP_11(: Int)
{
	AT_Music,
	AT_Streaming,
	AT_SoundEffect
};

extern const char* const theAudioPriorityNames[];
enum AudioPriority CPP_11(: Int)
{
	AP_LOWEST,
	AP_LOW,
	AP_NORMAL,
	AP_HIGH,
	AP_HIGHEST,
	AP_CRITICAL,

	AP_COUNT
};

extern const char *const theSoundTypeNames[];
enum SoundType CPP_11(: Int)
{
	ST_UI										= 0x0001,
	ST_WORLD								= 0x0002,
	ST_SHROUDED							= 0x0004,
	ST_GLOBAL								= 0x0008,
	ST_VOICE								= 0x0010,
	ST_PLAYER								= 0x0020,
	ST_ALLIES								= 0x0040,
	ST_ENEMIES							= 0x0080,
	ST_EVERYONE							= 0x0100,
};

extern const char *const theAudioControlNames[];
enum AudioControl CPP_11(: Int)
{
	AC_LOOP											= 0x0001,
	AC_RANDOM										= 0x0002,
	AC_ALL											= 0x0004,
	AC_POSTDELAY								= 0x0008,
	AC_INTERRUPT								= 0x0010,
	AC_RANDOMSTART							= 0x0020,
	AC_SMART_LIMITING						= 0x0040,
	AC_FADE_ON_KILL							= 0x0080,
	AC_FADE_ON_START						= 0x0100,
	AC_ALLOW_KILL_MID_FILE			= 0x0200,
	AC_IMMEDIATE_DECAY_ON_KILL	= 0x0400,
	AC_PLAY_ONE									= 0x0800,
};

extern const char *const theAudioVolumeSliderNames[];
enum AudioVolumeSlider CPP_11(: Int)
{
	AVS_DEFAULT	= -1,
	AVS_SOUNDFX	= 0,
	AVS_VOICE		= 1,
	AVS_MUSIC		= 2,
	AVS_AMBIENT	= 3,
	AVS_MOVIE		= 4,
	AVS_NONE		= 5,

	AVS_COUNT
};

struct MultisoundSubsoundEntry
{
	AsciiString m_name;
	UnsignedInt m_weight = 1000;
	Bool m_hasPitchShiftLow = FALSE;
	Real m_pitchShiftLow = 1.0f;
	Bool m_hasPitchShiftHigh = FALSE;
	Real m_pitchShiftHigh = 1.0f;
	Bool m_hasVolume = FALSE;
	Real m_volume = 1.0f;
	Bool m_hasPlayPercent = FALSE;
	Real m_playPercent = 1.0f;
	Bool m_hasVolumeShift = FALSE;
	Real m_volumeShift = 0.0f;
};

struct AudioVolumeSliderMultiplierEntry
{
	Int m_slider = AVS_NONE;
	Real m_multiplier = 1.0f;
};

struct AudioLimitGroupEntry
{
	AsciiString m_name;
	Int m_limit = 0;
};

class DynamicAudioEventInfo;

struct AudioEventInfo : public MemoryPoolObject
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( AudioEventInfo, "AudioEventInfo" )

public:
	AsciiString m_audioName;	// This name matches the name of the AudioEventRTS
	AsciiString m_filename;		// For music tracks, this is the filename of the track

	Real m_volume = 1.0f;						// Desired volume of this audio
	Real m_volumeShift = 0.0f;			// Desired volume shift of the audio
	Real m_minVolume = 0.0f;				// Clamped minimum value, useful when muting sound effects
	Real m_pitchShiftMin = 1.0f;		// minimum pitch shift value
	Real m_pitchShiftMax = 1.0f;		// maximum pitch shift value
	Int m_delayMin = 0;							// minimum delay before we'll fire up another one of these
	Int m_delayMax = 0;							// maximum delay before we'll fire up another one of these
	Int m_limit = 0;								// Limit to the number of these sounds that can be fired up simultaneously
	Int m_loopCount = 1;						// number of times to loop this sound

	AudioPriority m_priority = AP_NORMAL;	// Priority of this sound
	UnsignedInt m_type = 0;								// Type of sound
	UnsignedInt m_control = 0;						// control of sound

	std::vector<AsciiString> m_soundsMorning;	// Sounds to play in the wee hours of the morning
	std::vector<AsciiString> m_sounds;				// Default sounds to play
	std::vector<AsciiString> m_soundsNight;		// Sounds to play at night
	std::vector<AsciiString> m_soundsEvening;	// Sounds to play in the evening

	std::vector<AsciiString> m_attackSounds;
	std::vector<AsciiString> m_decaySounds;

	std::vector<AsciiString> m_subsounds;	// CustomSageEngine: other events played together with this one (Red Alert 3 "Multisound")

	// CustomSageEngine (AssetTypeAudio.xsd): full Red Alert 3 / Uprising BaseSingleSound, AudioFileRefWithWeight & Multisound fields
	std::vector<UnsignedInt> m_soundsWeights;
	std::vector<Real> m_soundsVolumes;
	std::vector<UnsignedInt> m_attackWeights;
	std::vector<Real> m_attackVolumes;
	std::vector<UnsignedInt> m_decayWeights;
	std::vector<Real> m_decayVolumes;

	Real m_perFileVolumeShift = 0.0f;
	Real m_perFilePitchShiftMin = 1.0f;
	Real m_perFilePitchShiftMax = 1.0f;
	Real m_shrunkenPitchModifier = 1.0f;
	Real m_shrunkenVolumeModifier = 1.0f;
	Real m_playPercent = 1.0f;

	Bool m_hasInitialDelay = FALSE;
	Int m_initialDelayMin = 0;
	Int m_initialDelayMax = 0;

	Real m_minRangeShiftMin = 0.0f;
	Real m_minRangeShiftMax = 0.0f;
	Real m_maxRangeShiftMin = 0.0f;
	Real m_maxRangeShiftMax = 0.0f;

	Real m_nonInterruptibleTimeMinMs = 0.0f;
	Real m_nonInterruptibleTimeMaxMs = 0.0f;

	std::vector<AudioLimitGroupEntry> m_limitGroups;
	Int m_submixSlider = AVS_DEFAULT;
	Bool m_isAmbientStream = FALSE;		///< a SAGE 2.0 AmbientStream asset
	std::vector<AudioVolumeSliderMultiplierEntry> m_volumeSliderMultipliers;

	Real m_zoomedInOffscreenVolumePercent = 0.5f;
	Real m_zoomedInOffscreenMinVolumePercent = 1.0f;
	Real m_zoomedInOffscreenOcclusionPercent = 0.2f;
	Real m_reverbEffectLevel = 0.0f;
	Real m_dryLevel = 1.0f;

	std::vector<MultisoundSubsoundEntry> m_subsoundEntries;
	mutable Int m_lastMultisoundIndex = -1;

	Real m_lowPassFreq = 0.0f;			// When performing low pass filters, what is the maximum frequency heard, expressed as a percentage?
	Real m_minDistance = 0.0f;			// less than this distance and the sound behaves as though it is at minDistance
	Real m_maxDistance = 0.0f;			// greater than this distance and the sound behaves as though it is muted

	AudioType m_soundType = AT_SoundEffect;	// This should be either Music, Streaming or SoundEffect


  // DynamicAudioEventInfo interfacing functions
  virtual Bool isLevelSpecific() const { return false; } ///< If true, this sound is only defined on the current level and can be deleted when that level ends
  virtual DynamicAudioEventInfo * getDynamicAudioEventInfo() { return nullptr; }  ///< If this object is REALLY a DynamicAudioEventInfo, return a pointer to the derived class
  virtual const DynamicAudioEventInfo * getDynamicAudioEventInfo() const { return nullptr; } ///< If this object is REALLY a DynamicAudioEventInfo, return a pointer to the derived class

  /// Is this a permanent sound? That is, if I start this sound up, will it ever end
  /// "on its own" or only if I explicitly kill it?
  Bool isPermanentSound() const { return BitIsSet( m_control, AC_LOOP ) && (m_loopCount == 0 );  }

	static const FieldParse m_audioEventInfo[];		///< the parse table for INI definition
	const FieldParse *getFieldParse() const { return m_audioEventInfo; }
};
