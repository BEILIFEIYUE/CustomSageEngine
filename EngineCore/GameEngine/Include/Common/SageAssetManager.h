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
// SageAssetManager.h -- loading layer for the data of a SAGE game (engine side).
//
// Command line:
//   -ra3game <RA3 folder>      the original game (newest patch found there)
//   -cncgame <folder>          the same for any SAGE game (Red Alert 3, Uprising, Command & Conquer 3,
//                              Kane's Wrath, Tiberian Twilight: its .skudef says which)
//   -ra3mod  <file.skudef>     a mod; its "mod-game" line pulls in the game from -ra3game
//   -ra3skudef <file.skudef>   the game's own .skudef to load (the one picked in the portable exe's
//                              dialog); without it the newest complete one in -ra3game is used
//   -ra3lang <language>        e.g. english, chinese_t (default: first complete one)
// The archives of the .skudef chain are mounted into the normal archive file
// system (earlier ones win), then the streams are loaded: data\mod.manifest
// for a mod, otherwise data\static.manifest, global and audio. Their
// dependencies, patch versions and linked assets are handled by
// Sage::AssetDatabase (SageAssetDatabase.h).
//
// Nothing in the game uses the assets yet; they are available through
// TheSageAssetManager->find().
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/file.h"
#include "Common/SageAssetDatabase.h"
#include "Common/SageGame.h"

#include <map>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

class ArchiveFile;

namespace Sage
{
class ScopedGame
{
public:
	explicit ScopedGame(Game g);
	~ScopedGame();
	ScopedGame(const ScopedGame &) = delete;
	ScopedGame &operator=(const ScopedGame &) = delete;

private:
	Game m_prev;
};
} // namespace Sage

class SageAssetManager
{
public:
	SageAssetManager();
	~SageAssetManager();

	/// mounts the archives and loads the streams; false when nothing could be loaded.
	/// dualSecondary: keeps this manager's file reads isolated to its own archives (dual RA3+RAU mode).
	/// baseSkuDef: the game's .skudef to load when modSkuDef is empty (default: newest complete one in gameDir).
	Bool load(const AsciiString &gameDir, const AsciiString &modSkuDef, const AsciiString &language, Bool dualSecondary = FALSE,
		const AsciiString &baseSkuDef = AsciiString::TheEmptyString);

	Sage::Game game() const { return m_game; }
	Bool ownsStream(const Sage::AssetStream *stream) const;
	Bool hasOwnFile(const std::string &path) const;

	static bool activeIsRau();
	/// the assets of one of the loaded games (the first game's when it is not the second one of a dual load)
	static SageAssetManager *forGame(Sage::Game game);
	static SageAssetManager *active();
	static SageAssetManager *forEngineName(const char *name);
	static Sage::Game gameForEngineName(const char *name);
	static SageAssetManager *mapManager();
	static void setMapManager(SageAssetManager *mgr);
	static SageAssetManager *ownerOf(const Sage::Asset *a);
	static const Sage::Asset *findAny(UnsignedInt typeId, UnsignedInt instanceId, bool preferRau = activeIsRau());
	static const Sage::Asset *findAny(const char *typeName, const char *instanceName, bool preferRau = activeIsRau());

	/// (R10.7) the language the game's launcher chose for this user (HKEY_CURRENT_USER\Software\Electronic
	/// Arts\Electronic Arts\Red Alert 3 or ...\Red Alert 3 Uprising, "Language": "chinese_t", "english"...), when
	/// the game in gameDir has its data in that language; empty when there is none
	static AsciiString installedLanguage(const AsciiString &gameDir);

	const Sage::Asset *find(UnsignedInt typeId, UnsignedInt instanceId) const { return m_db.find(typeId, instanceId); }
	const Sage::Asset *find(const char *typeName, const char *instanceName) const { return m_db.find(typeName, instanceName); }
	Sage::AssetDatabase &database() { return m_db; }
	Sage::FileSource &files() { return m_files; }

	/// "<folder>\<AudioFile name>.wav": the sound of that AudioFile asset, decoded into a WAV
	/// file in memory (Common/SageAudio.h); nullptr for other names. FileSystem::openFile asks
	/// here when no file of that name exists, so the engine's audio events can name RA3 sounds.
	File *openAudioFile(const Char *path);

	/// a map's own assets (objects, textures and models used only there): the stream
	/// <mapFolder>\map.manifest (newest version), on top of the game's streams; replaces the
	/// streams of the map loaded before. False when the map has no stream of its own.
	/// extraManifestPath: optional pre-map stream (KW 1.02 0x004F2A83 / 0x0051BBBA "data\\metagame.manifest").
	Bool loadMapStreams(const AsciiString &mapFolder, const char *extraManifestPath = nullptr);
	/// back to the game's streams only
	void unloadMapStreams();

	/// (2026-10-28) told just before the map's streams are unloaded (the next game's map is loaded): every asset in them.
	/// Their pointers dangle once they go, and nearly all the art a game draws is in them (the map's stream reads it from
	/// the world builder's library), so what was made from them and kept by pointer lets go of it: the renderer's
	/// textures, models and animations, the draw modules' states, the particle systems' templates
	typedef void (*MapAssetsGoing)(const std::unordered_set<const Sage::Asset *> &going);
	void onMapAssetsGoing(MapAssetsGoing f);
	/// (2026-10-28) counts up each time the map's streams are unloaded: an asset found by name and kept is found again
	/// when this has changed
	UnsignedInt mapStreamsGeneration() const { return m_mapGeneration; }

	/// the definitions (objects, weapons, armors, upgrades...) the loaded map's streams have instead of the game's own: a
	/// number that is the same only while they are; 0: none (no map, or a map that changes nothing). names: which, if asked
	UnsignedInt mapDataSignature(std::string *names = nullptr) const;

	/// (R10.14) whether the game's GameObject an engine object (its template's name) is made from has a KindOf, by the
	/// game's name of it (also one the engine has not got: NOT_SELLABLE, REFINERY); false when there is no such object or
	/// KindOf. Per name and KindOf once (till the map's streams change); the data only, the same on every machine
	Bool gameObjectKindOf(const char *engineObjectName, const char *kind) const;

	/// writes a summary to the debug log and stderr
	void report() const;

	/// (R11.1 (4)) the streams data\\additionalmaps\\mapmetadata_*.manifest (Red Alert 3's last patch, a mod's), on top
	/// of the game's
	void loadAdditionalMaps();

	/// whether a file is read from one of the game's archives (no loose file of that name). The INI files of
	/// Command & Conquer 3 and Kane's Wrath (their data\ini) are such files: the game's own, not in the engine's
	/// dialect, so INI::load leaves them out (the engine's settings for these games are in its base folder)
	Bool isGameFile(const AsciiString &path) const;

	/// Opens a file from the game's directory (<gameDir>\<path>) or mounted game archives (skipping RA3Base's working directory).
	File *openGameFile(const char *path, Int access = File::READ | File::BINARY) const;

private:
	class Files : public Sage::FileSource
	{
	public:
		virtual bool read(const std::string &path, std::vector<uint8_t> &out) override;
		virtual int64_t size(const std::string &path) override;
		virtual bool readRange(const std::string &path, uint64_t offset, uint32_t length, std::vector<uint8_t> &out) override;
		~Files();

	private:
		friend class SageAssetManager;
		File *openPrivate(const std::string &path, Int access) const;
		File *openLooseOrStream(const std::string &path, Int access) const;
		std::string m_gameDir;   ///< normalized trailing backslash when set
		std::vector<ArchiveFile *> m_privateArchives;   ///< non-owning; set when loaded as dualSecondary
		File *m_rangeFile = nullptr;   ///< the file readRange read last (kept open)
		std::string m_rangePath;
	};

	Files m_files;
	Sage::AssetDatabase m_db;
	Sage::Game m_game = Sage::Game::RedAlert3;
	size_t m_mounted;
	size_t m_gameStreams;   ///< streams loaded before any map's
	std::set<std::string> m_archives;   ///< the archives mounted, as the archive file system names them
	mutable std::map<std::string, bool> m_kindOfs;   ///< gameObjectKindOf's answers, "<name>|<KindOf>"
	std::vector<MapAssetsGoing> m_mapAssetsGoing;
	UnsignedInt m_mapGeneration = 0;
};

extern SageAssetManager *TheSageAssetManager;
extern SageAssetManager *TheRauAssetManager;	///< the second game of a dual load: Uprising (-raugame) or Tiberian Twilight (-cc4game)
