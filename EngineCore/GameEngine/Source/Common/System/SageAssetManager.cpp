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

// SageAssetManager.cpp -- loading layer for Red Alert 3 data, see SageAssetManager.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "Common/SageAssetManager.h"

#include "Common/ArchiveFile.h"
#include "Common/ArchiveFileSystem.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/LocalFileSystem.h"
#include "Common/RAMFile.h"
#include "Common/SageAudio.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"

#include <algorithm>
#include <cstdarg>
#include <vector>
#include <cstdio>
#include <string>

SageAssetManager *TheSageAssetManager = nullptr;
SageAssetManager *TheRauAssetManager = nullptr;

namespace Sage
{
ScopedGame::ScopedGame(Game g) : m_prev(currentGame())
{
	if (g != m_prev)
		selectGame(g);
}

ScopedGame::~ScopedGame()
{
	if (currentGame() != m_prev)
		selectGame(m_prev);
}
} // namespace Sage

namespace
{
SageAssetManager *g_mapManager = nullptr;

// Messages go to the debug log and to stderr, so they are visible in release builds too
// (build/claude-rungame.sh captures stderr).
void say(const char *fmt, ...)
{
	char buf[1024];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	DEBUG_LOG(("%s", buf));
	fprintf(stderr, "[ra3] %s\n", buf);
	fflush(stderr);
}
} // namespace

File *SageAssetManager::Files::openPrivate(const std::string &path, Int access) const
{
	for (ArchiveFile *af : m_privateArchives)
		if (af != nullptr)
			if (File *f = af->openFile(path.c_str(), access))
				return f;
	return nullptr;
}

bool SageAssetManager::Files::read(const std::string &path, std::vector<uint8_t> &out)
{
	// streaming access reads straight from the archive instead of copying the file into RAM first
	File *f = !m_privateArchives.empty()
		? openPrivate(path, File::READ | File::BINARY | File::STREAMING)
		: openLooseOrStream(path, File::READ | File::BINARY | File::STREAMING);
	if (f == nullptr)
		return false;
	const Int size = f->size();
	out.resize(size > 0 ? static_cast<size_t>(size) : 0);
	Int got = 0;
	while (got < size)
	{
		Int n = f->read(out.data() + got, size - got);
		if (n <= 0)
			break;
		got += n;
	}
	f->close();
	return got == size;
}

// FileSystem::openFile does not pass the access flags on to the archives, so an archived file would be
// read whole into memory; for sizes and parts of files the archive is asked directly (streaming).
static File *openStreaming(const std::string &path)
{
	File *f = TheArchiveFileSystem ? TheArchiveFileSystem->openFile(path.c_str(), File::READ | File::BINARY | File::STREAMING, 0) : nullptr;
	return f ? f : TheFileSystem->openFile(path.c_str(), File::READ | File::BINARY | File::STREAMING);
}

File *SageAssetManager::Files::openLooseOrStream(const std::string &path, Int access) const
{
	if (!m_gameDir.empty() && TheLocalFileSystem)
	{
		std::string rel = path;
		while (!rel.empty() && (rel[0] == '\\' || rel[0] == '/'))
			rel.erase(rel.begin());
		const std::string full = m_gameDir + rel;
		if (TheLocalFileSystem->doesFileExist(full.c_str()))
			if (File *lf = TheLocalFileSystem->openFile(full.c_str(), access))
				return lf;
	}
	return openStreaming(path);
}

int64_t SageAssetManager::Files::size(const std::string &path)
{
	File *f = !m_privateArchives.empty()
		? openPrivate(path, File::READ | File::BINARY | File::STREAMING)
		: openLooseOrStream(path, File::READ | File::BINARY | File::STREAMING);
	if (f == nullptr)
		return -1;
	const Int n = f->size();
	f->close();
	return n;
}

SageAssetManager::Files::~Files()
{
	if (m_rangeFile)
		m_rangeFile->close();
}

bool SageAssetManager::Files::readRange(const std::string &path, uint64_t offset, uint32_t length, std::vector<uint8_t> &out)
{
	if (offset + length > 0x7FFFFFFFull)
		return false;   // (the engine's files have 32-bit positions; the largest stream is 1.3 GB)
	// a lazy stream reads many parts of one file: it stays open
	if (m_rangeFile && m_rangePath != path)
	{
		m_rangeFile->close();
		m_rangeFile = nullptr;
	}
	if (!m_rangeFile)
	{
		m_rangeFile = !m_privateArchives.empty()
			? openPrivate(path, File::READ | File::BINARY | File::STREAMING)
			: openLooseOrStream(path, File::READ | File::BINARY | File::STREAMING);
		m_rangePath = path;
	}
	File *f = m_rangeFile;
	if (f == nullptr)
		return false;
	bool ok = f->seek(static_cast<Int>(offset), File::START) == static_cast<Int>(offset);
	out.resize(length);
	Int got = 0;
	while (ok && got < static_cast<Int>(length))
	{
		const Int n = f->read(out.data() + got, static_cast<Int>(length) - got);
		if (n <= 0)
			break;
		got += n;
	}
	return ok && got == static_cast<Int>(length);
}

SageAssetManager::SageAssetManager() : m_db(m_files), m_mounted(0), m_gameStreams(0)
{
}

SageAssetManager::~SageAssetManager()
{
	if (g_mapManager == this)
		g_mapManager = nullptr;
}

Bool SageAssetManager::ownsStream(const Sage::AssetStream *stream) const
{
	if (!stream)
		return FALSE;
	for (const Sage::AssetStream *s : m_db.streams())
		if (s == stream)
			return TRUE;
	return FALSE;
}

Bool SageAssetManager::hasOwnFile(const std::string &path) const
{
	if (!m_files.m_privateArchives.empty())
	{
		FileInfo info;
		for (ArchiveFile *af : m_files.m_privateArchives)
			if (af && af->getFileInfo(AsciiString(path.c_str()), &info))
				return TRUE;
		return FALSE;
	}
	if (!m_files.m_gameDir.empty() && TheLocalFileSystem)
	{
		std::string rel = path;
		while (!rel.empty() && (rel[0] == '\\' || rel[0] == '/'))
			rel.erase(rel.begin());
		if (TheLocalFileSystem->doesFileExist((m_files.m_gameDir + rel).c_str()))
			return TRUE;
	}
	if (TheLocalFileSystem && TheLocalFileSystem->doesFileExist(path.c_str()))
		return TRUE;
	if (!TheArchiveFileSystem)
		return FALSE;
	const AsciiString archive = TheArchiveFileSystem->getArchivePathForFile(AsciiString(path.c_str()));
	return !archive.isEmpty() && m_archives.count(archive.str()) != 0;
}

bool SageAssetManager::activeIsRau()
{
	return TheRauAssetManager != nullptr && Sage::inDualGame();
}

SageAssetManager *SageAssetManager::active()
{
	return activeIsRau() ? TheRauAssetManager : TheSageAssetManager;
}

SageAssetManager *SageAssetManager::forEngineName(const char *name)
{
	return (TheRauAssetManager != nullptr && Sage::isDualEngineName(name)) ? TheRauAssetManager : TheSageAssetManager;
}

Sage::Game SageAssetManager::gameForEngineName(const char *name)
{
	if (TheRauAssetManager != nullptr && Sage::isDualEngineName(name))
		return Sage::dualGame();
	return TheSageAssetManager ? TheSageAssetManager->game() : Sage::currentGame();
}

SageAssetManager *SageAssetManager::forGame(Sage::Game game)
{
	return (TheRauAssetManager != nullptr && Sage::isDualMode() && game == Sage::dualGame()) ? TheRauAssetManager : TheSageAssetManager;
}

SageAssetManager *SageAssetManager::mapManager()
{
	return g_mapManager ? g_mapManager : TheSageAssetManager;
}

void SageAssetManager::setMapManager(SageAssetManager *mgr)
{
	g_mapManager = mgr;
}

SageAssetManager *SageAssetManager::ownerOf(const Sage::Asset *a)
{
	if (TheRauAssetManager && a && TheRauAssetManager->ownsStream(a->stream))
		return TheRauAssetManager;
	return TheSageAssetManager;
}

const Sage::Asset *SageAssetManager::findAny(UnsignedInt typeId, UnsignedInt instanceId, bool preferRau)
{
	SageAssetManager *first = (preferRau && TheRauAssetManager) ? TheRauAssetManager : TheSageAssetManager;
	SageAssetManager *second = (first == TheRauAssetManager) ? TheSageAssetManager : TheRauAssetManager;
	if (first)
		if (const Sage::Asset *a = first->find(typeId, instanceId))
			return a;
	if (g_mapManager && g_mapManager != first)
		if (const Sage::Asset *a = g_mapManager->find(typeId, instanceId))
			return a;
	if (second)
		if (const Sage::Asset *a = second->find(typeId, instanceId))
			return a;
	return nullptr;
}

const Sage::Asset *SageAssetManager::findAny(const char *typeName, const char *instanceName, bool preferRau)
{
	SageAssetManager *first = (preferRau && TheRauAssetManager) ? TheRauAssetManager : TheSageAssetManager;
	SageAssetManager *second = (first == TheRauAssetManager) ? TheSageAssetManager : TheRauAssetManager;
	if (first)
		if (const Sage::Asset *a = first->find(typeName, instanceName))
			return a;
	if (g_mapManager && g_mapManager != first)
		if (const Sage::Asset *a = g_mapManager->find(typeName, instanceName))
			return a;
	if (second)
		if (const Sage::Asset *a = second->find(typeName, instanceName))
			return a;
	return nullptr;
}

AsciiString SageAssetManager::installedLanguage(const AsciiString &gameDir)
{
	// (1.3.4) the keys are Red Alert 3's and Uprising's: the other games keep their newest data in the language it is
	// in (findGameSkuDef). Command & Conquer 3 here has chinese_s up to 1.9 and a chinese_t 1.0 only, Kane's Wrath
	// english 1.2 and a chinese_t 1.0: Red Alert 3's chinese_t took them back to their 1.0 data.
	const std::string newest = Sage::findGameSkuDef(gameDir.str(), "", "");
	if (!newest.empty())
	{
		const Sage::Game game = Sage::gameOfSkuDef(newest);
		if (game != Sage::Game::RedAlert3 && game != Sage::Game::Uprising)
			return AsciiString::TheEmptyString;
	}
	static const char *const KEYS[] = {"Software\\Electronic Arts\\Electronic Arts\\Red Alert 3",
	                                   "Software\\Electronic Arts\\Electronic Arts\\Red Alert 3 Uprising"};
	for (const char *key : KEYS)
	{
		HKEY h = nullptr;
		if (RegOpenKeyExA(HKEY_CURRENT_USER, key, 0, KEY_READ, &h) != ERROR_SUCCESS)
			continue;
		char value[64] = {};
		DWORD size = sizeof(value) - 1, type = 0;
		const LONG got = RegQueryValueExA(h, "Language", nullptr, &type, reinterpret_cast<BYTE *>(value), &size);
		RegCloseKey(h);
		if (got != ERROR_SUCCESS || type != REG_SZ || !value[0])
			continue;
		// (the data must be there in that language: its .skudef chain)
		if (!Sage::findGameSkuDef(gameDir.str(), "", value).empty())
			return AsciiString(value);
	}
	return AsciiString::TheEmptyString;
}

Bool SageAssetManager::load(const AsciiString &gameDir, const AsciiString &modSkuDef, const AsciiString &language, Bool dualSecondary,
	const AsciiString &baseSkuDef)
{
	m_files.m_gameDir = gameDir.str();
	for (char &c : m_files.m_gameDir)
		if (c == '/')
			c = '\\';
	if (!m_files.m_gameDir.empty() && m_files.m_gameDir.back() != '\\')
		m_files.m_gameDir.push_back('\\');

	std::string skuDef = modSkuDef.str();
	if (skuDef.empty())
	{
		skuDef = baseSkuDef.str();
		if (skuDef.empty())
			skuDef = Sage::findGameSkuDef(gameDir.str(), "", language.str());
		if (skuDef.empty())
		{
			say("no complete installation of a SAGE game (an RA3_, RA3EP1_, CNC3_ or CNC3EP1_<language>_<version>.SkuDef or "
			    "a CNC4_<language>.SkuDef chain) in \"%s\"", gameDir.str());
			return FALSE;
		}
	}
	say("loading %s", skuDef.c_str());
	Sage::SkuDefResult sku = Sage::expandSkuDef(skuDef, gameDir.str(), language.str());
	for (const std::string &m : sku.messages)
		say("%s", m.c_str());
	if (!sku.gameSkuDef.empty())
		say("game: %s", sku.gameSkuDef.c_str());
	m_game = sku.game;
	// the game's enumeration numbers and asset layouts (Common/SageGame.h)
	const Sage::Game prevGame = Sage::currentGame();
	Sage::selectGame(sku.game);
	say("data of %s%s", Sage::gameName(sku.game), dualSecondary ? " (dual-load secondary)" : "");

	// earlier archives take priority, so none of them overwrites what is already mounted
	for (const std::string &a : sku.archives)
	{
		if (TheArchiveFileSystem->loadArchive(a.c_str(), FALSE))
		{
			++m_mounted;
			m_archives.insert(a);
			if (dualSecondary)
				if (ArchiveFile *af = TheArchiveFileSystem->findLoadedArchive(a.c_str()))
					m_files.m_privateArchives.push_back(af);
		}
		else
			say("could not mount %s", a.c_str());
	}
	say("mounted %u of %u archives", static_cast<unsigned>(m_mounted), static_cast<unsigned>(sku.archives.size()));
	if (m_mounted == 0)
	{
		if (dualSecondary)
			Sage::selectGame(prevGame);
		return FALSE;
	}

	Bool ok;
	if (!modSkuDef.isEmpty())
		ok = m_db.loadStream("data\\mod.manifest") != nullptr;
	else
	{
		ok = m_db.loadStream("data\\static.manifest") != nullptr;
		m_db.loadStream("data\\global.manifest");
		m_db.loadStream("data\\audio.manifest");
		m_db.loadStream("data\\locale.manifest");   // the interface images of the language
	}
	if (ok && sku.game == Sage::Game::RedAlert3 && !dualSecondary)
		loadAdditionalMaps();
	m_db.resolveReferences();
	m_gameStreams = m_db.streamCount();
	report();
	if (dualSecondary)
		Sage::selectGame(prevGame);
	return ok;
}

/** (R11.1 (4)) Red Alert 3 loads every data\\additionalmaps\\mapmetadata_*.manifest when it starts (its stream setup
	at 0x60B5D0: mapmetadata.manifest, then these, then audio, global and locale). 1.12's own archives have none: they
	come with a mod (EVA events, camera, game rules, its maps' data, campaign...), or with a later patch built as a mod
	(Core13.big, not named by 1.12's skudefs: "patchfinal", nine AI personalities, UnitAISettings, the health bars, the
	targeting comparisons, the credits). They are meant to replace the global stream's assets of the same names: loaded
	after them here, the newest of a name being the one found. A mod's archives come first, so its own
	mapmetadata_mod.manifest stands in for another's. CSE_RA3_ADDMAPS_OLD=1: not loaded (as before). */
void SageAssetManager::loadAdditionalMaps()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_ADDMAPS_OLD") && CSE_LOGIC_ENV("CSE_RA3_ADDMAPS_OLD")[0] == '1';
	if (old || !TheFileSystem)
		return;
	// (the archives' search takes "*.<extension>" patterns only)
	FilenameList list;
	TheFileSystem->getFileListInDirectory("data\\additionalmaps\\", "*.manifest", list, FALSE);
	std::vector<std::string> paths;
	for (FilenameList::const_iterator it = list.begin(); it != list.end(); ++it)
	{
		std::string p = it->str();
		for (char &c : p)
			if (c == '/')
				c = '\\';
		// (the manifest of a stream, not one of its versions: "mapmetadata_mod.12.manifest" is not loaded on its own)
		const size_t slash = p.rfind('\\');
		const std::string file = slash == std::string::npos ? p : p.substr(slash + 1);
		if (std::count(file.begin(), file.end(), '.') != 1 || _strnicmp(file.c_str(), "mapmetadata_", 12) != 0)
			continue;
		bool known = false;
		for (const std::string &q : paths)
			known = known || _stricmp(q.c_str(), p.c_str()) == 0;
		if (!known)
			paths.push_back(p);
	}
	std::sort(paths.begin(), paths.end(), [](const std::string &a, const std::string &b) { return _stricmp(a.c_str(), b.c_str()) < 0; });
	for (const std::string &p : paths)
	{
		const size_t before = m_db.streamCount();
		Sage::AssetStream *stream = m_db.loadStream(p);
		if (!stream)
		{
			say("%s: could not be loaded", p.c_str());
			continue;
		}
		// what it replaces (an asset of the same type and name in a stream loaded before)
		size_t replaced = 0;
		std::string names;
		for (size_t i = 0; i < stream->getAssetCount(); ++i)
		{
			const Sage::Asset &a = stream->getAsset(i);
			if (a.data && m_db.replacesOlder(a))
			{
				++replaced;
				if (names.size() < 600)
					names += std::string(names.empty() ? "" : ", ") + a.name;
			}
		}
		say("%s: %u assets in %u streams, %u replace older ones%s%s", p.c_str(), static_cast<unsigned>(stream->getAssetCount()),
		    static_cast<unsigned>(m_db.streamCount() - before), static_cast<unsigned>(replaced), names.empty() ? "" : ": ",
		    names.c_str());
	}
}

Bool SageAssetManager::loadMapStreams(const AsciiString &mapFolder, const char *extraManifestPath)
{
	unloadMapStreams();
	std::string path = mapFolder.str();
	while (!path.empty() && (path.back() == '\\' || path.back() == '/'))
		path.pop_back();
	const size_t before = m_db.messages().size();
	if (extraManifestPath != nullptr && extraManifestPath[0] != '\0')
	{
		if (m_db.loadStream(extraManifestPath) == nullptr)
			say("extra stream %s: could not be loaded", extraManifestPath);
	}
	if (m_db.loadStream(path + "\\map.manifest") == nullptr)
	{
		say("map %s: no stream of its own", path.c_str());
		return FALSE;
	}
	m_db.resolveReferences();
	// the art the map shares with other maps comes from the world builder's library, read lazily
	m_db.fetchAfter(m_gameStreams);
	size_t fetched = 0;
	for (size_t i = m_gameStreams; i < m_db.streams().size(); ++i)
		fetched += m_db.streams()[i]->fetchedCount();
	for (size_t i = before; i < m_db.messages().size(); ++i)
		say("%s", m_db.messages()[i].c_str());
	const std::vector<std::string> unresolved = m_db.unresolvedAfter(m_gameStreams);
	size_t assets = 0;
	for (size_t i = m_gameStreams; i < m_db.streams().size(); ++i)
		assets += m_db.streams()[i]->getAssetCount();
	say("map %s: %u streams, %u assets, %u read from the library, %u references unresolved", path.c_str(),
	    static_cast<unsigned>(m_db.streamCount() - m_gameStreams), static_cast<unsigned>(assets),
	    static_cast<unsigned>(fetched), static_cast<unsigned>(unresolved.size()));
	for (size_t i = 0; i < unresolved.size() && i < 10; ++i)
		say("  unresolved: %s", unresolved[i].c_str());
	return TRUE;
}

void SageAssetManager::unloadMapStreams()
{
	m_kindOfs.clear();
	if (m_db.streamCount() > m_gameStreams)
	{
		if (!m_mapAssetsGoing.empty())
		{
			std::unordered_set<const Sage::Asset *> going;
			for (size_t i = m_gameStreams; i < m_db.streams().size(); ++i)
				for (size_t k = 0; k < m_db.streams()[i]->getAssetCount(); ++k)
					going.insert(&m_db.streams()[i]->getAsset(k));
			for (MapAssetsGoing f : m_mapAssetsGoing)
				f(going);
		}
		m_db.unloadStreamsAfter(m_gameStreams);
		++m_mapGeneration;
	}
}

UnsignedInt SageAssetManager::mapDataSignature(std::string *names) const
{
	if (m_db.streamCount() <= m_gameStreams)
		return 0;
	// (what the importer makes the engine's definitions from; not the art, nor what is read anew for each map)
	static const char *const types[] = {
		"GameObject", "WeaponTemplate", "ArmorTemplate", "LocomotorTemplate", "ObjectCreationList", "UpgradeTemplate",
		"SpecialPowerTemplate", "AttributeModifier", "ObjectFilterAsset", "ExperienceLevelTemplate", "LogicCommand",
		"LogicCommandSet", "InvisibilityTemplate", "PlayerTech"
	};
	UnsignedInt sig = 0;
	for (const char *type : types)
	{
		const std::vector<const Sage::Asset *> changed = m_db.replacedAfter(m_gameStreams, Sage::hash(type));
		for (const Sage::Asset *a : changed)
		{
			for (UnsignedInt v : { a->typeId, a->instanceId, a->instanceHash })
				sig = (sig ^ v) * 16777619u + 1;
			if (names)
				*names += std::string(names->empty() ? "" : " ") + a->name;
		}
	}
	return sig;
}

void SageAssetManager::onMapAssetsGoing(MapAssetsGoing f)
{
	if (f && std::find(m_mapAssetsGoing.begin(), m_mapAssetsGoing.end(), f) == m_mapAssetsGoing.end())
		m_mapAssetsGoing.push_back(f);
}

Bool SageAssetManager::gameObjectKindOf(const char *engineObjectName, const char *kind) const
{
	if (!engineObjectName || !kind)
		return FALSE;
	if (this == TheSageAssetManager && TheRauAssetManager != nullptr && Sage::isDualEngineName(engineObjectName))
		return TheRauAssetManager->gameObjectKindOf(engineObjectName, kind);
	Sage::ScopedGame sg(m_game);
	const std::string key = std::string(engineObjectName) + "|" + kind;
	const auto it = m_kindOfs.find(key);
	if (it != m_kindOfs.end())
		return it->second ? TRUE : FALSE;
	int bit = -1;
	for (const Sage::EnumName *e = Sage::KindOfNames; e && e->name; ++e)
		if (strcmp(e->name, kind) == 0)
			bit = static_cast<int>(e->value);
	bool has = false;
	const Sage::Asset *go = bit >= 0 ? find("GameObject", Sage::dataObjectName(engineObjectName).c_str()) : nullptr;
	if (go)
	{
		const std::vector<uint32_t> kinds = Sage::TokenObject::root(*go).getFlags("KindOf", Sage::KindOfWords);
		has = static_cast<size_t>(bit / 32) < kinds.size() && ((kinds[bit / 32] >> (bit % 32)) & 1) != 0;
	}
	m_kindOfs[key] = has;
	return has ? TRUE : FALSE;
}

Bool SageAssetManager::isGameFile(const AsciiString &path) const
{
	if (m_archives.empty() || TheArchiveFileSystem == nullptr || TheLocalFileSystem == nullptr ||
	    TheLocalFileSystem->doesFileExist(path.str()))
		return FALSE;
	const AsciiString archive = TheArchiveFileSystem->getArchivePathForFile(path);
	return !archive.isEmpty() && m_archives.count(archive.str()) != 0;
}

File *SageAssetManager::openGameFile(const char *path, Int access) const
{
	if (!path || !*path)
		return nullptr;
	if (!m_files.m_privateArchives.empty())
		return m_files.openPrivate(path, access);
	if (!m_files.m_gameDir.empty() && TheLocalFileSystem)
	{
		std::string rel = path;
		while (!rel.empty() && (rel[0] == '\\' || rel[0] == '/'))
			rel.erase(rel.begin());
		const std::string full = m_files.m_gameDir + rel;
		if (TheLocalFileSystem->doesFileExist(full.c_str()))
			if (File *lf = TheLocalFileSystem->openFile(full.c_str(), access))
				return lf;
	}
	return TheArchiveFileSystem ? TheArchiveFileSystem->openFile(path, access, 0) : nullptr;
}

File *SageAssetManager::openAudioFile(const Char *path)
{
	// "...\<name>.wav"
	const size_t len = path ? strlen(path) : 0;
	if (len < 5 || _stricmp(path + len - 4, ".wav") != 0)
		return nullptr;
	const char *name = path;
	for (const char *c = path; *c; ++c)
		if (*c == '\\' || *c == '/')
			name = c + 1;
	const std::string id(name, path + len - 4 - name);
	const Sage::Asset *a = m_db.find("AudioFile", id.c_str());
	if (a == nullptr)
		a = m_db.find("AudioFileMP3Passthrough", id.c_str());
	if (a == nullptr)
		return nullptr;

	Sage::DecodedAudio audio;
	std::string error;
	if (!Sage::decodeAudioFile(*a, m_files, audio, error))
	{
		say("audio %s: %s", id.c_str(), error.c_str());
		return nullptr;
	}
	std::vector<uint8_t> wav;
	Sage::makeWav(audio, wav);
	static unsigned s_reported = 0;
	if (s_reported < 40)
	{
		++s_reported;
		say("audio %s: %s, %u ch, %u Hz, %.2f s", id.c_str(), audio.codec, audio.channels, audio.sampleRate,
		    audio.sampleRate ? double(audio.pcm.size() / audio.channels) / audio.sampleRate : 0.0);
	}
	RAMFile *file = newInstance(RAMFile);
	if (!file->openFromMemory(path, reinterpret_cast<const char *>(wav.data()), static_cast<Int>(wav.size())))
	{
		deleteInstance(file);
		return nullptr;
	}
	file->deleteOnClose();
	return file;
}

void SageAssetManager::report() const
{
	for (const std::string &m : m_db.messages())
		say("%s", m.c_str());
	for (const std::string &m : m_db.missingStreams())
		say("not found: %s (references into it stay unresolved)", m.c_str());
	Sage::AssetDatabase::Stats st = m_db.stats();
	say("%u streams, %u assets, %u MB, %u linked to older versions, %u without data", static_cast<unsigned>(st.streams),
	    static_cast<unsigned>(st.assets), static_cast<unsigned>(st.dataBytes >> 20), static_cast<unsigned>(st.linked),
	    static_cast<unsigned>(st.unlinked));
	say("%u pointer slots, %u references (%u unresolved)", static_cast<unsigned>(st.pointerSlots),
	    static_cast<unsigned>(st.references), static_cast<unsigned>(st.unresolved));
	for (std::map<std::string, size_t>::const_iterator it = st.perType.begin(); it != st.perType.end(); ++it)
		say("  %6u %s", static_cast<unsigned>(it->second), it->first.c_str());

	// spot check: a GameObject of the last stream loaded (the mod, if any) and where its first reference leads
	const std::vector<Sage::AssetStream *> &streams = m_db.streams();
	for (size_t si = streams.size(); si-- > 0;)
		for (size_t i = 0; i < streams[si]->getAssetCount(); ++i)
		{
			const Sage::Asset &a = streams[si]->getAsset(i);
			if (a.refCount && strncmp(a.name, "GameObject:", 11) == 0 && m_db.find(a.typeId, a.instanceId) == &a)
			{
				const Sage::Asset *t = a.resolved[0];
				say("example: %s (%s, %u bytes, from %s) -> %s", a.name, a.source, a.size, a.stream->getName().c_str(),
				    t ? t->name : "(not loaded)");
				return;
			}
		}
}
