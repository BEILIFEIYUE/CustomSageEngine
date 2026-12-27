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
// SageAssetStream.h -- compiled asset streams of Red Alert 3 (SAGE engine).
//
// A stream is four files with the same base name:
//   .manifest  asset table (version 6; 5: Command & Conquer 3, Kane's Wrath; 7: Uprising): ids,
//              names, references to other assets
//   .bin       instance data of every asset, concatenated
//   .relo      per asset: offsets of pointer slots inside its instance
//   .imp       per asset: offsets of asset-reference slots inside its instance
// Each of .bin/.relo/.imp starts with the stream checksum from the manifest (version 7: after a
// 4-byte mark, 00 00 BB BA / BE BA / B1 BA).
// The format is documented in tools/sage/README.md.
//
// Pointer slots are 32-bit offsets relative to the start of the instance.
// The original game patches them into absolute pointers; that cannot be done
// in place in a 64-bit build, so the slots are left as offsets and resolved on
// access (Asset::pointer). Reference slots hold a 1-based index into the
// asset's reference list (Asset::reference); version 5 streams store it
// 0-based and are made 1-based when they are loaded.
//
// This file depends only on the C++ standard library, so the parser can be
// tested outside the engine (tools/sage/stream_test.cpp).
// ---------------------------------------------------------------------------

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace Sage
{

/// SAGE string hash (EA's variant of SuperFastHash). Type and field names are
/// hashed as written; instance names are hashed lower-cased (instanceHash).
uint32_t hash(const char *s, size_t len);
inline uint32_t hash(const char *s) { return hash(s, strlen(s)); }
uint32_t instanceHash(const char *s);

/// a hash written as a name, wherever the name itself is not known. These three are the only spellings: a name is looked up letter by letter
inline std::string hashName(uint32_t h)
{
	char b[16];
	snprintf(b, sizeof(b), "#%08X", h);
	return b;
}
/// the key of a NamedEntry of a unit's AudioArrayVoice among its named sounds (UnitSpecificSounds)
inline std::string namedSoundKey(uint32_t h) { return "Named" + hashName(h).substr(1); }
/// a module by its id
inline std::string moduleIdName(uint32_t h)
{
	char b[16];
	snprintf(b, sizeof(b), "%08x", h);
	return b;
}

struct AssetId
{
	uint32_t typeId;
	uint32_t instanceId;
};

class AssetStream;

struct Asset
{
	uint32_t typeId;          ///< hash of the type name, e.g. "GameObject"
	uint32_t instanceId;      ///< hash of the lower-cased instance name
	uint32_t typeHash;        ///< hash of the type's layout; must match the reader's
	uint32_t instanceHash;    ///< hash of the instance contents
	const char *name;         ///< "Type:Name"
	const char *source;       ///< source file the asset was compiled from
	const uint8_t *data;      ///< instance data
	uint32_t size;
	const uint32_t *relocations;  ///< pointer slot offsets
	uint32_t relocationCount;
	const uint32_t *imports;      ///< reference slot offsets
	uint32_t importCount;
	const AssetId *refs;          ///< assets this one refers to
	uint32_t refCount;
	const Asset **resolved;       ///< refs resolved by the manager (nullptr = not loaded)
	AssetStream *stream;          ///< stream that holds the data (an older one when linked)
	bool linked;                  ///< listed without data; data, refs and lists come from an older version
	const Asset *lazySource;      ///< linked to an entry of a lazy stream whose data is not read yet

	/// value of the 32-bit slot at offset
	uint32_t u32(uint32_t offset) const
	{
		uint32_t v;
		memcpy(&v, data + offset, 4);
		return v;
	}
	/// follow the pointer slot at offset; nullptr when the slot is empty (or outside the data)
	const void *pointer(uint32_t slotOffset) const
	{
		if (!data || (uint64_t)slotOffset + 4 > size)
			return nullptr;
		uint32_t v = u32(slotOffset);
		return v && v <= size ? data + v : nullptr;
	}
	/// follow the reference slot at offset; nullptr when empty or not loaded (or outside the data)
	const Asset *reference(uint32_t slotOffset) const
	{
		if (!data || (uint64_t)slotOffset + 4 > size || !resolved)
			return nullptr;
		uint32_t v = u32(slotOffset);
		return (v >= 1 && v <= refCount) ? resolved[v - 1] : nullptr;
	}
	/// whether the slot at offset is one of the instance's pointer slots (its relocations, in no order)
	bool isPointerSlot(uint32_t offset) const
	{
		for (uint32_t i = 0; i < relocationCount; ++i)
			if (relocations[i] == offset)
				return true;
		return false;
	}
	/// the part of the name after "Type:"
	const char *instanceName() const
	{
		const char *c = strchr(name, ':');
		return c ? c + 1 : name;
	}
};

class FileSource;

/// where the parts of a manifest are: version 5 and 6 have a 0x30-byte header, version 7 (Uprising)
/// starts with 4 more bytes (00 00 00 00 07 00 00 01: the endianness and linked bytes, 0, then the
/// version) and the rest is the same as version 6; its .bin/.relo/.imp have a 4-byte mark before the
/// checksum
struct ManifestLayout
{
	uint16_t version = 0;
	bool bigEndian = false;
	bool linked = false;
	size_t prefix = 0;       ///< bytes before the version 6 header fields (version 7: 4)
	size_t header = 0;       ///< header size
	size_t entry = 0;        ///< size of an asset entry (version 5: 44, else 48)
	size_t dataStart = 0;    ///< where the first instance starts in .bin/.relo/.imp (after the checksum)
	uint32_t checksum = 0;
};
/// false when the buffer is too short for a manifest header (any version number is reported)
bool manifestLayout(const std::vector<uint8_t> &manifest, ManifestLayout &out);

class AssetStream
{
public:
	/// Parses and validates a stream. The buffers are taken over by the stream.
	/// Returns false and sets error when the files are damaged or inconsistent.
	bool load(const std::string &name, std::vector<uint8_t> &manifest, std::vector<uint8_t> &bin,
	          std::vector<uint8_t> &relo, std::vector<uint8_t> &imp, std::string &error);
	/// The same for a stream whose .bin is too big to read whole (the world builder's art library,
	/// 1.2 GB): the instances are read one at a time when they are needed (fetch). binPath is the
	/// .bin file, binSize its size.
	bool loadLazy(const std::string &name, std::vector<uint8_t> &manifest, const std::string &binPath, uint64_t binSize,
	              std::vector<uint8_t> &relo, std::vector<uint8_t> &imp, std::string &error);
	bool isLazy() const { return m_lazy; }
	/// a lazy stream: reads the instance data of one of its assets (no-op when it has it already)
	bool fetch(const Asset &a, FileSource &files, std::string &error);
	/// assets of a lazy stream read so far
	size_t fetchedCount() const { return m_fetched.size(); }

	const std::string &getName() const { return m_name; }
	uint32_t getChecksum() const { return m_checksum; }
	uint32_t getAllTypesHash() const { return m_allTypesHash; }
	bool isLinked() const { return m_linked; }
	/// the manifest's version (5: Command & Conquer 3, Kane's Wrath; 6: Red Alert 3; 7: Uprising, Tiberian Twilight)
	uint16_t getVersion() const { return m_version; }
	size_t getAssetCount() const { return m_assets.size(); }
	Asset &getAsset(size_t i) { return m_assets[i]; }
	const Asset &getAsset(size_t i) const { return m_assets[i]; }
	/// manifests this one depends on, e.g. "static.manifest"
	const std::vector<std::string> &getReferencedManifests() const { return m_referencedManifests; }
	size_t getDataSize() const { return m_bin.size() + m_fetchedBytes; }

private:
	bool parse(uint64_t lazyBinSize, std::string &error);

	std::string m_name;
	std::vector<uint8_t> m_manifest, m_bin, m_relo, m_imp;
	bool m_lazy = false;
	std::string m_binPath;
	std::vector<uint64_t> m_binOffset;                     ///< lazy: where each instance is in the .bin
	std::map<size_t, std::vector<uint8_t>> m_fetched;      ///< lazy: the instances read so far
	size_t m_fetchedBytes = 0;
	std::vector<Asset> m_assets;
	std::vector<const Asset *> m_resolved;
	std::vector<std::string> m_referencedManifests;
	uint32_t m_checksum = 0;
	uint32_t m_allTypesHash = 0;
	bool m_linked = false;
	uint16_t m_version = 0;
};

} // namespace Sage
