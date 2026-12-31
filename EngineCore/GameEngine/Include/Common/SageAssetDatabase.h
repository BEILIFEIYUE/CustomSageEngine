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
// SageAssetDatabase.h -- everything above a single stream: the .skudef chain,
// RefPack-compressed streams, patch versions and linked assets.
//
// How the original Red Alert 3 data is put together:
//
//  * RA3_<language>_1.12.SkuDef lists the archives of patch 1.12 and then
//    "add-config RA3_<language>_1.11.SkuDef", down to 1.0, which lists the
//    base archives. Archives listed earlier take priority. A mod's .skudef
//    starts with "mod-game 1.12": the mod sits on top of that game version.
//  * The large streams (static, global, audio) are RefPack-compressed, file by
//    file (.manifest, .bin, .relo, .imp each on its own).
//  * data\static.version contains ".12": the stream to load is
//    data\static.12.manifest. That patch stream depends on static.11.manifest,
//    and so on down to the base static.manifest.
//  * A patch stream lists every asset, but only carries the data of the ones
//    that changed in that patch. The other entries have no data; their data is
//    the one of an older version with the same instance hash ("linked" assets).
//    The low/medium-quality streams (static_l, mod_l, ...) work the same way.
//
// Like SageAssetStream.h this uses only the standard library; the engine plugs
// in its file system through FileSource (see SageAssetManager).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/SageAssetStream.h"
#include "Common/SageGame.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace Sage
{

/// RefPack ("10 FB" header) -- EA's LZ77 variant, also used by Generals.
bool isRefPack(const uint8_t *data, size_t size);
bool refPackDecompress(const uint8_t *src, size_t size, std::vector<uint8_t> &out, std::string &error);

/// where stream files are read from (archives mounted by the engine, or a test harness)
class FileSource
{
public:
	virtual ~FileSource() {}
	virtual bool read(const std::string &path, std::vector<uint8_t> &out) = 0;
	/// size of a file, or -1 when it does not exist (or the source cannot tell)
	virtual int64_t size(const std::string &path) { (void)path; return -1; }
	/// part of a file
	virtual bool readRange(const std::string &path, uint64_t offset, uint32_t length, std::vector<uint8_t> &out)
	{
		(void)path; (void)offset; (void)length; (void)out;
		return false;
	}
};

/// reads a file from disk
bool readLocalFile(const std::string &path, std::vector<uint8_t> &out);

/// Some assets keep their bulk data in a file of its own next to the stream ("cdata"):
/// data\<stream>\cdata\<typeId>.<typeHash>.<instanceId>.<instanceHash>.cdata (hexadecimal),
/// where <stream> is the stream that holds the asset's data (audio, static, locale, audio.5...).
std::string cdataPath(const Asset &a);
/// the DDS file of an OnDemandTexture asset (interface images): its cdata file starts with the
/// asset's four ids and sizes (40 bytes), then the DDS file follows
bool onDemandTextureDDS(const Asset &a, FileSource &files, std::vector<uint8_t> &dds, std::string &error);

/// Expands a .skudef into the list of archives to mount, highest priority first.
/// add-big paths are relative to the folder of the .skudef that names them;
/// add-config is followed recursively; "mod-game <version>" pulls in the game's
/// own .skudef for that version from gameDir (language as in RA3_<language>_<version>.SkuDef;
/// empty = the first language whose chain is complete).
struct SkuDefResult
{
	std::vector<std::string> archives;
	std::vector<std::string> messages;
	std::string gameSkuDef;   ///< the game .skudef used for mod-game, if any
	Game game = Game::RedAlert3;   ///< the game the data is for (gameOfSkuDef of the game's .skudef)
	bool ok = false;
};
SkuDefResult expandSkuDef(const std::string &skuDefPath, const std::string &gameDir, const std::string &language);

/// the newest RA3_<language>_<version>.SkuDef in gameDir with a complete chain ("" if none); Uprising's
/// (RA3EP1_<language>_<version>.SkuDef) when there is no Red Alert 3 one, then Command & Conquer 3's (CNC3_),
/// Kane's Wrath's (CNC3EP1_) and Tiberian Twilight's (CNC4_<language>.SkuDef, no version). Add-config lines of
/// third-party patches (Kane's Wrath's community Patch102+ / Patch103, n4u) are left out of the chain.
std::string findGameSkuDef(const std::string &gameDir, const std::string &version, const std::string &language);

/// the game a game .skudef is for, by its name (RA3EP1_, CNC3_, CNC3EP1_, CNC4_) or its set-exe line
/// (ra3ep1_*.game, cnc3game.dat, cnc3ep1.dat, CNC4.game); else Red Alert 3
Game gameOfSkuDef(const std::string &skuDefPath);

class AssetDatabase
{
public:
	explicit AssetDatabase(FileSource &files) : m_files(files) {}
	~AssetDatabase();

	/// Loads a stream by its .manifest path, following .version files, loading the
	/// streams it depends on first and linking data-less entries to older versions.
	/// Returns nullptr when the stream does not exist or is damaged (see messages()).
	AssetStream *loadStream(const std::string &manifestPath);

	/// resolves every asset reference against the newest version of each asset
	void resolveReferences();

	/// how many streams are loaded: a point to return to (a map's streams go on top of the game's)
	size_t streamCount() const { return m_streams.size(); }
	/// drops the streams loaded after the first `count`, so older versions of their assets are the
	/// newest again, and resolves the references anew
	void unloadStreamsAfter(size_t count);
	/// references of the assets in the streams loaded after the first `count` that lead nowhere
	/// ("Type:Name -> type hash:instance hash")
	std::vector<std::string> unresolvedAfter(size_t count) const;

	/// the newest version of an asset; an asset of a lazy stream (or linked to one) has its data read
	/// here, with the assets it refers to
	const Asset *find(uint32_t typeId, uint32_t instanceId) const;
	const Asset *find(const char *typeName, const char *instanceName) const;
	/// reads the data of an asset of a lazy stream and of the assets it refers to; true when the asset
	/// has its data afterwards
	bool ensureData(const Asset *a) const;
	/// the assets of the streams loaded after the first `count` get their data (a map's own streams
	/// take the art they share with other maps from the world builder's library)
	void fetchAfter(size_t count);
	/// every asset of a type (the newest version of each), in instance-id order
	std::vector<const Asset *> all(uint32_t typeId) const;
	/// (R11.1 (4)) whether a stream loaded before the asset's has a version of it with data (it replaces that one)
	bool replacesOlder(const Asset &a) const;
	/// the assets of a type in the streams loaded after the first `count` (a map's) that are found instead of a different one
	/// (another content hash) of the same name in the streams before, in instance-id order
	std::vector<const Asset *> replacedAfter(size_t count, uint32_t typeId) const;

	struct Stats
	{
		size_t streams = 0;
		size_t assets = 0;          ///< distinct assets (newest version of each)
		size_t dataBytes = 0;       ///< decompressed instance data of all streams
		size_t linked = 0;          ///< entries whose data came from an older stream
		size_t unlinked = 0;        ///< entries without data and without a matching older version
		size_t pointerSlots = 0;
		size_t references = 0;
		size_t unresolved = 0;
		std::map<std::string, size_t> perType;
	};
	Stats stats() const;

	const std::vector<std::string> &messages() const { return m_messages; }
	const std::vector<AssetStream *> &streams() const { return m_streams; }
	const std::vector<std::string> &missingStreams() const { return m_missing; }

private:
	AssetStream *loadStream(const std::string &manifestPath, bool followVersion);
	/// the newest version of an asset, as it is (no data is read)
	const Asset *newest(uint32_t typeId, uint32_t instanceId) const;
	bool readStreamFile(const std::string &path, uint32_t checksum, bool isManifest, std::vector<uint8_t> &out);
	void note(const std::string &s) { m_messages.push_back(s); }

	FileSource &m_files;
	std::vector<AssetStream *> m_streams;
	std::map<uint64_t, const Asset *> m_newest;              ///< newest entry per (type, instance)
	std::map<uint64_t, std::vector<const Asset *>> m_withData; ///< every version that carries data, oldest first
	std::vector<std::string> m_messages;
	std::vector<std::string> m_missing;
	std::set<std::string> m_loading;   ///< streams being loaded (guards against dependency loops)
	size_t m_linked = 0;
	size_t m_unlinked = 0;
	mutable size_t m_fetchFailures = 0;
};

} // namespace Sage
