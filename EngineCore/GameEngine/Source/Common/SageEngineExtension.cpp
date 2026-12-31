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

// SageEngineExtension.cpp -- SAGE 2.0 implementation of EngineExtension.

#include "PreRTS.h"

#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "Common/crc.h"
#include "Common/Debug.h"
#include "Common/EngineExtension.h"
#include "Common/File.h"
#include "Common/FileSystem.h"
#include "Common/GameType.h"
#include "Common/GlobalData.h"
#include "Common/LocalFileSystem.h"
#include "Common/LogicSwitch.h"
#include "Common/OptionPreferences.h"
#include "Common/RAMFile.h"
#include "Common/SageAssetDatabase.h"
#include "Common/SageAssetManager.h"
#include "Common/SageAudio.h"
#include "Common/SageGame.h"
#include "GameClient/Mouse.h"
#include "GameNetwork/LANAPI.h"
#include "GameNetwork/LANAPICallbacks.h"

namespace
{

const EngineExtension::AudioDeviceMusicBridge *s_musicBridge = nullptr;

void bridgeQueue( void *sink, Sage::PlayableSound &&sound, int tag )
{
	if (!s_musicBridge || !s_musicBridge->queue)
		return;
	EngineExtension::MusicStreamSound s;
	s.data.swap( sound.data );
	s.prefix.swap( sound.prefix );
	s.channels = sound.channels;
	s.sampleRate = sound.sampleRate;
	s.skip = sound.skip;
	s.frames = sound.frames;
	s.tag = tag;
	s_musicBridge->queue( sink, std::move( s ), tag );
}

void *bridgeOpen() { return s_musicBridge && s_musicBridge->open ? s_musicBridge->open() : nullptr; }
void bridgeClear( void *sink ) { if (s_musicBridge && s_musicBridge->clear) s_musicBridge->clear( sink ); }
void bridgeState( void *sink, int *playing, int *waiting, unsigned *playedMs )
{
	if (s_musicBridge && s_musicBridge->state)
		s_musicBridge->state( sink, playing, waiting, playedMs );
}
void bridgeVolume( void *sink, float v ) { if (s_musicBridge && s_musicBridge->volume) s_musicBridge->volume( sink, v ); }
void bridgeFade( void *sink, float v, unsigned ms ) { if (s_musicBridge && s_musicBridge->fade) s_musicBridge->fade( sink, v, ms ); }
void bridgeClose( void *sink ) { if (s_musicBridge && s_musicBridge->close) s_musicBridge->close( sink ); }

class SageEngineExtension final : public EngineExtension
{
public:
	virtual Bool requiresAllEngineINIDirectories() const override { return FALSE; }
	virtual void onMissingEngineINIDirectory( const AsciiString &fileDirName ) const override
	{
		fprintf( stderr, "[ra3only] no INI files for %s\n", fileDirName.str() );
	}
	// CustomSageEngine: Red Alert 3 mode drives the Generals stores from Red Alert 3's assets
	// (RA3Game::import* and the RA3*Store classes, called from GameEngine::init), so their engine
	// INI directories are not read at all. What stays is the project's own base data in
	// EngineCore\RA3Base\Data\INI (written in the engine's INI syntax; several of its values are
	// overridden by the assets again at runtime) -- and not the Generals "Default" override layer,
	// which RA3Base does not carry. Everything else under Data\ (Data\INI\... and
	// Data\<language>\...) is skipped; a map's map.ini and other user paths are not engine INIs
	// and pass through.
	virtual Bool keepsEngineINIDirectory( const AsciiString &fileDirName ) const override
	{
		static const char *const KEPT[] = {
			"data\\ini\\gamedata",
			"data\\ini\\water",
			"data\\ini\\weather",
			"data\\ini\\gamelod",
			"data\\ini\\aidata",
			"data\\ini\\audiosettings",
		};
		AsciiString p = fileDirName;
		p.toLower();
		if (!p.startsWith( "data\\" ) && !p.startsWith( "data/" ))
			return TRUE;
		for ( const char *k : KEPT )
			if ( p == k )
				return TRUE;
		return FALSE;
	}
	virtual Bool assertsUniqueAudioEvents() const override { return FALSE; }

	virtual void appendMapAssetCRC( const AsciiString &mapFilename, CRC &theCRC ) const override
	{
		if (!TheFileSystem)
			return;
		std::string base = mapFilename.str();
		const size_t slash = base.find_last_of( "\\/" );
		base = (slash == std::string::npos ? std::string() : base.substr( 0, slash + 1 )) + "map";
		const std::string versionFile = base + ".version";
		if (TheFileSystem->doesFileExist( versionFile.c_str() ))
		{
			if (File *vf = TheFileSystem->openFile( versionFile.c_str(), File::READ | File::BINARY ))
			{
				char v[32] = {};
				const Int n = vf->read( v, sizeof( v ) - 1 );
				vf->close();
				std::string ver( v, n > 0 ? (size_t)n : 0 );
				while (!ver.empty() && (ver.back() == '\r' || ver.back() == '\n' || ver.back() == ' ' || ver.back() == 0))
					ver.pop_back();
				base += ver;
			}
		}
		const std::string manifest = base + ".manifest";
		if (TheFileSystem->doesFileExist( manifest.c_str() ))
		{
			if (File *mf = TheFileSystem->openFile( manifest.c_str(), File::READ | File::BINARY ))
			{
				UnsignedByte buf[4096];
				Int num = 0;
				while ((num = mf->read( buf, sizeof( buf ) )) > 0)
					theCRC.computeCRC( buf, num );
				mf->close();
			}
		}
	}

	virtual const char *getOfficialMapDir() const override { return "data\\maps"; }
	virtual Bool usesMapCacheINI() const override { return FALSE; }

	virtual Bool overrideLanguage( AsciiString &outLang ) const override
	{
		AsciiString lang = TheGlobalData->m_ra3Language;
		lang.toLower();
		outLang = lang.startsWith( "chinese" ) ? AsciiString( "chinese" ) : AsciiString( "english" );
		return TRUE;
	}

	virtual void overrideStaticLODChoice( OptionPreferences &pref, GameLODManager &mgr, StaticGameLODLevel &userSetDetail ) const override
	{
		const AsciiString ra3Detail = pref["RA3StaticGameLOD"];
		const Int index = ra3Detail.isEmpty() ? (Int)STATIC_GAME_LOD_UNKNOWN : mgr.getStaticGameLODIndex( ra3Detail );
		userSetDetail = index == STATIC_GAME_LOD_UNKNOWN ? STATIC_GAME_LOD_VERY_HIGH : (StaticGameLODLevel)index;
	}

	virtual Bool applyCustomStaticLODOptions( OptionPreferences &pref, GameLODManager &mgr ) const override
	{
		const AsciiString texture = pref["RA3TextureQuality"], shadows = pref["RA3ShadowDetail"];
		const AsciiString water = pref["RA3WaterDetail"], shader = pref["RA3ShaderDetail"];
		const AsciiString animation = pref["RA3AnimationDetail"], vfx = pref["RA3VfxDetail"];
		const Int textureQuality = texture.isEmpty() ? 2 : atoi( texture.str() );
		const Int shadowDetail = shadows.isEmpty() ? 2 : atoi( shadows.str() );
		const Int vfxDetail = vfx.isEmpty() ? 2 : atoi( vfx.str() );
		TheWritableGlobalData->m_textureReductionFactor = 2 - (textureQuality < 0 ? 0 : (textureQuality > 2 ? 2 : textureQuality));
		TheWritableGlobalData->m_useShadowVolumes = shadowDetail >= 2;
		TheWritableGlobalData->m_useShadowDecals = shadowDetail >= 1;
		TheWritableGlobalData->m_showSoftWaterEdge = water.isEmpty() || atoi( water.str() ) != 0;
		TheWritableGlobalData->m_useHeatEffects = shader.isEmpty() || atoi( shader.str() ) != 0;
		TheWritableGlobalData->m_useDrawModuleLOD = !(animation.isEmpty() || atoi( animation.str() ) != 0);
		TheWritableGlobalData->m_useTreeSway = !TheWritableGlobalData->m_useDrawModuleLOD;
		TheWritableGlobalData->m_maxParticleCount =
			mgr.m_staticGameLODInfo[vfxDetail <= 0 ? STATIC_GAME_LOD_LOW : (vfxDetail == 1 ? STATIC_GAME_LOD_MEDIUM : STATIC_GAME_LOD_HIGH)].m_maxParticleCount;
		return TRUE;
	}

	virtual Bool usesTerrainCloudAndLightMaps() const override { return FALSE; }

	virtual UnsignedInt getNetworkDataCRC() const override { return LogicSwitch::dataFingerprint(); }
	virtual UnsignedInt getNetworkSwitchCRC() const override { return LogicSwitch::fingerprint(); }
	virtual Bool acceptsLobbyHandicap() const override { return TRUE; }

	virtual Bool checkNetworkJoinCRCs( const LANMessage *msg, UnsignedInt localIP, UnsignedInt senderIP, LANMessage &reply ) const override
	{
		const UnsignedInt dataCRC = LogicSwitch::dataFingerprint();
		const UnsignedInt switchCRC = LogicSwitch::fingerprint();
		const char *what = nullptr;
		if (msg->GameToJoin.exeCRC != TheGlobalData->m_exeCRC)
			what = "program (exe)";
		else if (msg->GameToJoin.iniCRC != TheGlobalData->m_iniCRC)
			what = "engine INI files";
		else if (msg->GameToJoin.dataCRC != dataCRC)
			what = "game data (asset streams)";
		else if (msg->GameToJoin.switchCRC != switchCRC)
			what = "logic switches used (Common/LogicSwitch.h)";
		if (what == nullptr)
			return TRUE;
		fprintf( stderr, "[net] join refused: not the same %s (them / us: exe %08X / %08X, ini %08X / %08X, "
			"data %08X / %08X, switches %08X / %08X%s%s)\n", what, msg->GameToJoin.exeCRC, TheGlobalData->m_exeCRC,
			msg->GameToJoin.iniCRC, TheGlobalData->m_iniCRC, msg->GameToJoin.dataCRC, dataCRC,
			msg->GameToJoin.switchCRC, switchCRC, switchCRC != 0 ? ": ours " : "", LogicSwitch::fingerprintText() );
		reply.messageType = LANMessage::MSG_JOIN_DENY;
		reply.GameNotJoined.reason = LANAPIInterface::RET_CRC_MISMATCH;
		reply.GameNotJoined.gameIP = localIP;
		reply.GameNotJoined.playerIP = senderIP;
		reply.GameNotJoined.exeCRC = TheGlobalData->m_exeCRC;
		reply.GameNotJoined.iniCRC = TheGlobalData->m_iniCRC;
		reply.GameNotJoined.dataCRC = dataCRC;
		reply.GameNotJoined.switchCRC = switchCRC;
		return FALSE;
	}

	virtual void logNetworkJoinMismatch( const LANMessage *msg ) const override
	{
		const UnsignedInt dataCRC = LogicSwitch::dataFingerprint();
		const UnsignedInt switchCRC = LogicSwitch::fingerprint();
		fprintf( stderr, "[net] the host refused us: not the same %s%s%s%s(host / us: exe %08X / %08X, ini %08X / %08X, "
			"data %08X / %08X, switches %08X / %08X%s%s)\n",
			msg->GameNotJoined.exeCRC != TheGlobalData->m_exeCRC ? "program (exe), " : "",
			msg->GameNotJoined.iniCRC != TheGlobalData->m_iniCRC ? "engine INI files, " : "",
			msg->GameNotJoined.dataCRC != dataCRC ? "game data (asset streams), " : "",
			msg->GameNotJoined.switchCRC != switchCRC ? "logic switches used, " : "",
			msg->GameNotJoined.exeCRC, TheGlobalData->m_exeCRC, msg->GameNotJoined.iniCRC, TheGlobalData->m_iniCRC,
			msg->GameNotJoined.dataCRC, dataCRC, msg->GameNotJoined.switchCRC, switchCRC,
			switchCRC != 0 ? ": ours " : "", LogicSwitch::fingerprintText() );
	}

	virtual Bool usesStandard3DSampleDistanceOrder() const override
	{
		static const Bool orderOn = !getenv( "CSE_RA3_MILES_ORDER" ) || getenv( "CSE_RA3_MILES_ORDER" )[0] != '0';
		return orderOn;
	}

	virtual Bool allowsStereoPositionalAudio() const override { return TRUE; }

	virtual void *loadFallbackCursor( const CursorInfo &info, Int direction ) const override
	{
		std::string baseTex = info.textureName.str();
		if (baseTex.size() > 4)
		{
			const char *tail = baseTex.c_str() + baseTex.size() - 4;
			if (_stricmp( tail, ".cur" ) == 0 || _stricmp( tail, ".ani" ) == 0)
				baseTex.resize( baseTex.size() - 4 );
		}

		HCURSOR result = nullptr;
		const AsciiString *gameDirs[] = { &TheGlobalData->m_ra3GameDir, &TheGlobalData->m_rauGameDir };
		for (const AsciiString *gameDir : gameDirs)
		{
			if (result != nullptr || gameDir->isEmpty())
				continue;
			std::vector<std::string> folders = { "\\Data\\Data\\Cursors\\", "\\Data\\Cursors\\" };
			std::string retailSearch = std::string( gameDir->str() ) + "\\RetailExe\\*";
			WIN32_FIND_DATAA fd;
			HANDLE hFind = FindFirstFileA( retailSearch.c_str(), &fd );
			if (hFind != INVALID_HANDLE_VALUE)
			{
				std::vector<std::string> vers;
				do
				{
					if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 &&
					    strcmp( fd.cFileName, "." ) != 0 && strcmp( fd.cFileName, ".." ) != 0)
					{
						vers.push_back( fd.cFileName );
					}
				} while (FindNextFileA( hFind, &fd ));
				FindClose( hFind );
				std::sort( vers.begin(), vers.end(), std::greater<std::string>() );
				for (const std::string &ver : vers)
					folders.push_back( "\\RetailExe\\" + ver + "\\Data\\Cursors\\" );
			}
			for (const std::string &folder : folders)
			{
				if (result != nullptr)
					break;
				for (const char *ext : { ".ani", ".cur" })
				{
					AsciiString fname;
					if (info.numDirections > 1)
						fname.format( "%s%s%s%d%s", gameDir->str(), folder.c_str(), baseTex.c_str(), direction, ext );
					else
						fname.format( "%s%s%s%s", gameDir->str(), folder.c_str(), baseTex.c_str(), ext );
					char path[_MAX_PATH * 2];
					strlcpy( path, fname.str(), ARRAY_SIZE( path ) );
					for (char *c = path; *c; ++c)
						if (*c == '/')
							*c = '\\';
					wchar_t wpath[_MAX_PATH * 2];
					if (MultiByteToWideChar( CP_UTF8, 0, path, -1, wpath, ARRAY_SIZE( wpath ) ) > 0 &&
					    GetFileAttributesW( wpath ) != INVALID_FILE_ATTRIBUTES)
					{
						result = LoadCursorFromFileW( wpath );
						if (result != nullptr)
							break;
					}
					if (TheLocalFileSystem && TheLocalFileSystem->doesFileExist( path ))
					{
						result = LoadCursorFromFileA( path );
						if (result != nullptr)
							break;
					}
				}
			}
		}

		if (result == nullptr && TheFileSystem)
		{
			char tempDir[_MAX_PATH] = {};
			const DWORD tlen = GetTempPathA( ARRAY_SIZE( tempDir ), tempDir );
			if (tlen > 0 && tlen < ARRAY_SIZE( tempDir ) - 32)
			{
				std::string cacheDir = std::string( tempDir ) + "CustomSageEngine_Cursors";
				CreateDirectoryA( cacheDir.c_str(), nullptr );
				for (const char *ext : { ".ani", ".cur" })
				{
					AsciiString vpath, leaf;
					if (info.numDirections > 1)
					{
						leaf.format( "%s%d%s", baseTex.c_str(), direction, ext );
						vpath.format( "data\\cursors\\%s", leaf.str() );
					}
					else
					{
						leaf.format( "%s%s", baseTex.c_str(), ext );
						vpath.format( "data\\cursors\\%s", leaf.str() );
					}
					File *f = TheFileSystem->openFile( vpath.str(), File::READ | File::BINARY );
					if (!f)
						continue;
					const Int sz = f->size();
					std::vector<uint8_t> bytes( sz > 0 ? static_cast<size_t>(sz) : 1 );
					const bool ok = sz > 0 && f->read( bytes.data(), sz ) == sz;
					f->close();
					if (!ok)
						continue;
					decompressBufferIfNeeded( bytes );
					std::string outPath = cacheDir + "\\" + leaf.str();
					if (FILE *wf = fopen( outPath.c_str(), "wb" ))
					{
						fwrite( bytes.data(), 1, bytes.size(), wf );
						fclose( wf );
						result = LoadCursorFromFileA( outPath.c_str() );
						if (result != nullptr)
							break;
					}
				}
			}
		}

		return result;
	}

	virtual void logLoadedCursors( Int loaded, Int wanted ) const override
	{
		fprintf( stderr, "[ra3game] cursors: %d of %d loaded\n", loaded, wanted );
	}
};

} // namespace

EngineExtension &EngineExtension::get()
{
	static EngineExtension s_zeroHour;
	static SageEngineExtension s_sage;
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return s_sage;
	return s_zeroHour;
}

void EngineExtension::enableStandaloneMode()
{
	TheWritableGlobalData->m_ra3Only = TRUE;
	Int fps = 15;
	if (const char *e = CSE_LOGIC_ENV( "CSE_RA3_LOGIC_FPS" ))
		if (atoi( e ) > 0)
			fps = atoi( e );
	SetLogicFramesPerSecond( fps );
	fprintf( stderr, "[sage] the logic runs at %d frames a second\n", (int)fps );
	TheWritableGlobalData->m_viewportHeightScale = 1.0f;
}

Bool EngineExtension::isMountedGameFile( const AsciiString &filename )
{
	return TheSageAssetManager != nullptr && TheSageAssetManager->isGameFile( filename );
}

File *EngineExtension::openVirtualAudioFile( const char *filename )
{
	if (TheSageAssetManager == nullptr)
		return nullptr;
	File *file = TheSageAssetManager->openAudioFile( filename );
	if (file == nullptr && TheRauAssetManager != nullptr)
		file = TheRauAssetManager->openAudioFile( filename );
	return file;
}

void EngineExtension::loadMountedStringFiles( AddStringFileFn addFile, void *ctx )
{
	if (!addFile)
		return;
	if (TheSageAssetManager)
		addFile( ctx, Sage::stringFileName( Sage::currentGame() ), nullptr );
	if (TheRauAssetManager)
		addFile( ctx, Sage::stringFileName( TheRauAssetManager->game() ), &TheRauAssetManager->files() );
}

File *EngineExtension::openTextResourceFile( const char *filename, void *fileSource )
{
	if (fileSource != nullptr)
	{
		Sage::FileSource *src = static_cast<Sage::FileSource *>( fileSource );
		std::vector<uint8_t> raw;
		if (!src->read( filename, raw ) || raw.empty())
			return nullptr;
		const uint8_t *bytes = raw.data();
		size_t byteCount = raw.size();
		std::vector<uint8_t> expanded;
		if (byteCount >= 5 && Sage::isRefPack( bytes, 5 ))
		{
			std::string error;
			if (!Sage::refPackDecompress( bytes, byteCount, expanded, error ))
			{
				DEBUG_LOG(( "GameText: cannot expand %s: %s", filename, error.c_str() ));
				return nullptr;
			}
			bytes = expanded.data();
			byteCount = expanded.size();
		}
		RAMFile *ramFile = newInstance( RAMFile );
		if (!ramFile->openFromMemory( filename, (const char *)bytes, (Int)byteCount ))
		{
			deleteInstance( ramFile );
			return nullptr;
		}
		ramFile->deleteOnClose();
		return ramFile;
	}
	File *file = TheFileSystem->openFile( filename, File::READ | File::BINARY );
	if (file == nullptr)
		return nullptr;
	UnsignedByte head[5] = { 0, 0, 0, 0, 0 };
	const Int got = file->read( head, 5 );
	file->seek( 0, File::START );
	if (got != 5 || !Sage::isRefPack( head, 5 ))
		return file;

	const Int size = file->size();
	std::vector<uint8_t> packed( size > 0 ? size : 1 );
	const Bool readAll = file->read( packed.data(), size ) == size;
	file->close();
	std::vector<uint8_t> expanded;
	std::string error;
	if (!readAll || !Sage::refPackDecompress( packed.data(), (size_t)size, expanded, error ))
	{
		DEBUG_LOG(( "GameText: cannot expand %s: %s", filename, error.c_str() ));
		return nullptr;
	}
	RAMFile *ramFile = newInstance( RAMFile );
	if (!ramFile->openFromMemory( filename, (const char *)expanded.data(), (Int)expanded.size() ))
	{
		deleteInstance( ramFile );
		return nullptr;
	}
	ramFile->deleteOnClose();
	return ramFile;
}

void EngineExtension::expandCompressedStream( char *&buffer, Int &size, const AsciiString &path )
{
	if (!buffer || size <= 0 || !Sage::isRefPack( reinterpret_cast<const uint8_t *>( buffer ), size ))
		return;
	std::vector<uint8_t> expanded;
	std::string error;
	if (Sage::refPackDecompress( reinterpret_cast<const uint8_t *>( buffer ), size, expanded, error ) && !expanded.empty())
	{
		delete[] buffer;
		buffer = NEW char[expanded.size()];
		memcpy( buffer, expanded.data(), expanded.size() );
		size = static_cast<Int>( expanded.size() );
	}
	else
	{
		DEBUG_LOG(( "CachedFileInputStream::open() - %s: %s", path.str(), error.c_str() ));
	}
}

Bool EngineExtension::openExternalMovie( const AsciiString &movieTitle, File *&outVideo, File *&outSound )
{
	outVideo = nullptr;
	outSound = nullptr;
	if (movieTitle.isEmpty() || !TheGlobalData || (TheGlobalData->m_ra3GameDir.isEmpty() && TheGlobalData->m_rauGameDir.isEmpty()))
		return FALSE;
	char videoPath[_MAX_PATH] = "";
	File *video = nullptr;
	const AsciiString *gameDirs[] = { &TheGlobalData->m_ra3GameDir, &TheGlobalData->m_rauGameDir };
	for (const AsciiString *gameDir : gameDirs)
	{
		if (gameDir->isEmpty())
			continue;
		snprintf( videoPath, ARRAY_SIZE( videoPath ), "%s\\Data\\Movies\\%s.vp6", gameDir->str(), movieTitle.str() );
		video = TheFileSystem->openFile( videoPath, File::READ | File::BINARY );
		if (video != nullptr)
			break;
	}
	if (video == nullptr)
	{
		snprintf( videoPath, ARRAY_SIZE( videoPath ), "data\\movies\\%s.vp6", movieTitle.str() );
		video = TheFileSystem->openFile( videoPath, File::READ | File::BINARY );
	}
	if (video == nullptr)
		return FALSE;
	char soundPath[_MAX_PATH];
	snprintf( soundPath, ARRAY_SIZE( soundPath ), "data\\movies\\%s.snd", movieTitle.str() );
	outVideo = video;
	outSound = TheFileSystem->openFile( soundPath, File::READ | File::BINARY );
	return TRUE;
}

Bool EngineExtension::decompressBufferIfNeeded( std::vector<uint8_t> &bytes )
{
	if (!Sage::isRefPack( bytes.data(), bytes.size() ))
		return FALSE;
	std::vector<uint8_t> plain;
	std::string err;
	if (!Sage::refPackDecompress( bytes.data(), bytes.size(), plain, err ))
		return FALSE;
	bytes.swap( plain );
	return TRUE;
}

void EngineExtension::registerAudioDeviceBridge( MpegDecodeFn mpegDecoder, const AudioDeviceMusicBridge *musicBridge )
{
	Sage::setMpegDecoder( mpegDecoder );
	s_musicBridge = musicBridge;
	if (musicBridge != nullptr)
	{
		static const Sage::MusicOutput kMusic = {
			&bridgeOpen, &bridgeQueue, &bridgeClear, &bridgeState, &bridgeVolume, &bridgeFade, &bridgeClose
		};
		Sage::setMusicOutput( &kMusic );
	}
	else
	{
		Sage::setMusicOutput( nullptr );
	}
}

void EngineExtension::unregisterAudioDeviceBridge()
{
	s_musicBridge = nullptr;
	Sage::setMusicOutput( nullptr );
}
