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

// EngineExtension.h -- neutral engine-level boundary for archive/asset mounting, platform hooks,
// LOD preferences, audio/video/mouse resource fallbacks, and LAN fingerprint checks.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Common/AsciiString.h"
#include "Common/GameLOD.h"
#include "Lib/BaseType.h"

class CRC;
class CursorInfo;
class File;
class OptionPreferences;
struct LANMessage;

class EngineExtension
{
public:
	virtual ~EngineExtension() { }
	static EngineExtension &get();

	// Mounted asset / archive helpers
	static void enableStandaloneMode();
	static Bool isMountedGameFile( const AsciiString &filename );
	static File *openVirtualAudioFile( const char *filename );
	typedef void (*AddStringFileFn)( void *ctx, const char *filename, void *fileSource );
	static void loadMountedStringFiles( AddStringFileFn addFile, void *ctx );
	static File *openTextResourceFile( const char *filename, void *fileSource = nullptr );
	static void expandCompressedStream( char *&buffer, Int &size, const AsciiString &path );
	static Bool openExternalMovie( const AsciiString &movieTitle, File *&outVideo, File *&outSound );
	static Bool decompressBufferIfNeeded( std::vector<uint8_t> &bytes );

	// Audio decoder / music sink bridge
	typedef bool (*MpegDecodeFn)( const uint8_t *frames, size_t size, std::vector<int16_t> &pcm, unsigned &channels,
	                              unsigned &sampleRate );
	struct MusicStreamSound
	{
		std::vector<uint8_t> data;
		std::vector<int16_t> prefix;
		unsigned channels = 0;
		unsigned sampleRate = 0;
		unsigned skip = 0;
		unsigned frames = 0;
		int tag = 0;
	};
	struct AudioDeviceMusicBridge
	{
		void *(*open)();
		void (*queue)( void *sink, MusicStreamSound &&sound, int tag );
		void (*clear)( void *sink );
		void (*state)( void *sink, int *playing, int *waiting, unsigned *playedMs );
		void (*volume)( void *sink, float volume );
		void (*fade)( void *sink, float volume, unsigned milliseconds );
		void (*close)( void *sink );
	};
	static void registerAudioDeviceBridge( MpegDecodeFn mpegDecoder, const AudioDeviceMusicBridge *musicBridge );
	static void unregisterAudioDeviceBridge();

	// Mode-dependent policies (Zero Hour default vs standalone SAGE 2.0 mode)
	virtual Bool requiresAllEngineINIDirectories() const { return TRUE; }
	virtual void onMissingEngineINIDirectory( const AsciiString &fileDirName ) const { }
	// CustomSageEngine: whether INI::loadFileDirectory still reads this engine INI directory.
	// Red Alert 3 mode replaces the Generals stores with the game's assets; only the project's own
	// base data directories remain.
	virtual Bool keepsEngineINIDirectory( const AsciiString &fileDirName ) const { return TRUE; }
	virtual Bool assertsUniqueAudioEvents() const { return TRUE; }
	virtual void appendMapAssetCRC( const AsciiString &mapFilename, CRC &theCRC ) const { }
	virtual const char *getOfficialMapDir() const { return "Maps"; }
	virtual Bool usesMapCacheINI() const { return TRUE; }
	virtual Bool overrideLanguage( AsciiString &outLang ) const { return FALSE; }
	virtual void overrideStaticLODChoice( OptionPreferences &pref, GameLODManager &mgr, StaticGameLODLevel &userSetDetail ) const { }
	virtual Bool applyCustomStaticLODOptions( OptionPreferences &pref, GameLODManager &mgr ) const { return FALSE; }
	virtual Bool usesTerrainCloudAndLightMaps() const { return TRUE; }
	virtual UnsignedInt getNetworkDataCRC() const { return 0; }
	virtual UnsignedInt getNetworkSwitchCRC() const { return 0; }
	virtual Bool acceptsLobbyHandicap() const { return FALSE; }
	virtual Bool checkNetworkJoinCRCs( const LANMessage *msg, UnsignedInt localIP, UnsignedInt senderIP, LANMessage &reply ) const { return TRUE; }
	virtual void logNetworkJoinMismatch( const LANMessage *msg ) const { }
	virtual Bool usesStandard3DSampleDistanceOrder() const { return FALSE; }
	virtual Bool allowsStereoPositionalAudio() const { return FALSE; }
	virtual void *loadFallbackCursor( const CursorInfo &info, Int direction ) const { return nullptr; }
	virtual void logLoadedCursors( Int loaded, Int wanted ) const { }
};
