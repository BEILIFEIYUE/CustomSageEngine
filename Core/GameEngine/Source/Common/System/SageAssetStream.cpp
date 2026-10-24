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

// SageAssetStream.cpp -- parser for Red Alert 3 asset streams, see SageAssetStream.h.
// Uses only the standard library (no PreRTS.h) so it can be built outside the engine.

#include "Common/SageAssetStream.h"
#include "Common/SageAssetDatabase.h"

#include <cstdio>

namespace Sage
{

uint32_t hash(const char *s, size_t len)
{
	const uint8_t *b = reinterpret_cast<const uint8_t *>(s);
	if (len == 0)
		return 0;
	uint32_t h = static_cast<uint32_t>(len);
	size_t i = 0;
	for (size_t n = len >> 2; n > 0; --n, i += 4)
	{
		h += b[i] | (b[i + 1] << 8);
		h ^= ((static_cast<uint32_t>(b[i + 2] | (b[i + 3] << 8))) ^ (h << 5)) << 11;
		h += h >> 11;
	}
	switch (len & 3)
	{
	case 1:
		h += b[i];
		h ^= h << 10;
		h += h >> 1;
		break;
	case 2:
		h += b[i] | (b[i + 1] << 8);
		h ^= h << 11;
		h += h >> 17;
		break;
	case 3:
		h += b[i] | (b[i + 1] << 8);
		h ^= (h ^ (static_cast<uint32_t>(b[i + 2]) << 2)) << 16;
		h += h >> 11;
		break;
	}
	h ^= h << 3;
	h += h >> 5;
	h ^= h << 2;
	h += h >> 15;
	h ^= h << 10;
	return h;
}

uint32_t instanceHash(const char *s)
{
	std::string lower(s);
	for (char &c : lower)
		if (c >= 'A' && c <= 'Z')
			c = static_cast<char>(c - 'A' + 'a');
	return hash(lower.data(), lower.size());
}

namespace
{
uint32_t rd32(const std::vector<uint8_t> &v, size_t off)
{
	uint32_t x;
	memcpy(&x, v.data() + off, 4);
	return x;
}

// manifest header, 0x30 bytes (version 7, Uprising: 4 more in front, see ManifestLayout); asset entries of 48 bytes
// (versions 6 and 7) or 44 (version 5, Command & Conquer 3 and Kane's Wrath: the same without the last field, which
// nothing reads)
const size_t HEADER_SIZE = 0x30;

std::string format(const char *fmt, const char *a, uint32_t x = 0, uint32_t y = 0)
{
	char buf[512];
	snprintf(buf, sizeof(buf), fmt, a, x, y);
	return buf;
}

/// a reference slot holds a 1-based index into the asset's reference list (0: none); version 5 (Command & Conquer 3,
/// Kane's Wrath) a 0-based one, in the slots its .imp list names (the others are 0)
bool referenceInRange(uint32_t index, uint32_t refCount, uint16_t version)
{
	return version == 5 ? index < refCount : index <= refCount;
}

/// version 5: the 0-based index made 1-based, as the other versions store it, so every reader sees the same
void bumpReference(uint8_t *slot)
{
	uint32_t v;
	memcpy(&v, slot, 4);
	++v;
	memcpy(slot, &v, 4);
}
} // namespace

bool manifestLayout(const std::vector<uint8_t> &m, ManifestLayout &out)
{
	out = ManifestLayout();
	if (m.size() < HEADER_SIZE)
		return false;
	out.bigEndian = m[0] != 0;
	out.linked = m[1] != 0;
	out.version = static_cast<uint16_t>(m[2] | (m[3] << 8));
	if (out.version == 0 && m.size() >= HEADER_SIZE + 4 && (m[4] | (m[5] << 8)) == 7)
	{
		out.version = 7;
		out.prefix = 4;
	}
	out.header = HEADER_SIZE + out.prefix;
	out.entry = out.version == 5 ? 44 : 48;
	out.dataStart = out.version == 7 ? 8 : 4;
	out.checksum = rd32(m, 4 + out.prefix);
	return true;
}

bool AssetStream::load(const std::string &name, std::vector<uint8_t> &manifest, std::vector<uint8_t> &bin,
                       std::vector<uint8_t> &relo, std::vector<uint8_t> &imp, std::string &error)
{
	m_name = name;
	m_manifest.swap(manifest);
	m_bin.swap(bin);
	m_relo.swap(relo);
	m_imp.swap(imp);
	m_lazy = false;
	return parse(0, error);
}

bool AssetStream::loadLazy(const std::string &name, std::vector<uint8_t> &manifest, const std::string &binPath,
                           uint64_t binSize, std::vector<uint8_t> &relo, std::vector<uint8_t> &imp, std::string &error)
{
	m_name = name;
	m_manifest.swap(manifest);
	m_bin.clear();
	m_relo.swap(relo);
	m_imp.swap(imp);
	m_lazy = true;
	m_binPath = binPath;
	return parse(binSize, error);
}

bool AssetStream::fetch(const Asset &a, FileSource &files, std::string &error)
{
	if (a.data || a.size == 0)
		return true;
	if (!m_lazy || m_assets.empty() || &a < &m_assets.front() || &a > &m_assets.back())
	{
		error = std::string(a.name) + ": no data in its stream";
		return false;
	}
	const size_t index = static_cast<size_t>(&a - &m_assets.front());
	std::vector<uint8_t> &buf = m_fetched[index];
	if (!files.readRange(m_binPath, m_binOffset[index], a.size, buf) || buf.size() != a.size)
	{
		m_fetched.erase(index);
		error = std::string(a.name) + ": could not read its data from " + m_binPath;
		return false;
	}
	Asset &w = m_assets[index];
	w.data = buf.data();
	// the checks load() makes for instances read with the stream
	for (uint32_t r = 0; r < w.relocationCount; ++r)
	{
		const uint32_t slot = w.relocations[r];
		if (static_cast<uint64_t>(slot) + 4 > w.size || w.u32(slot) > w.size)
		{
			error = format("%s: pointer slot %u out of range", w.name, slot);
			w.data = nullptr;
			m_fetched.erase(index);
			return false;
		}
	}
	for (uint32_t r = 0; r < w.importCount; ++r)
	{
		const uint32_t slot = w.imports[r];
		if (static_cast<uint64_t>(slot) + 4 > w.size || !referenceInRange(w.u32(slot), w.refCount, m_version))
		{
			error = format("%s: reference slot %u out of range", w.name, slot);
			w.data = nullptr;
			m_fetched.erase(index);
			return false;
		}
		if (m_version == 5)
			bumpReference(buf.data() + slot);
	}
	m_fetchedBytes += w.size;
	return true;
}

bool AssetStream::parse(uint64_t lazyBinSize, std::string &error)
{
	m_assets.clear();
	m_resolved.clear();
	m_referencedManifests.clear();
	m_binOffset.clear();
	m_fetched.clear();
	m_fetchedBytes = 0;

	const std::vector<uint8_t> &m = m_manifest;
	ManifestLayout lay;
	if (!manifestLayout(m, lay))
	{
		error = "manifest too short";
		return false;
	}
	m_linked = lay.linked;
	m_version = lay.version;
	if (lay.bigEndian)
	{
		error = "big-endian (console) stream, not supported";
		return false;
	}
	if (lay.version != 7 && lay.version != 6 && lay.version != 5)
	{
		error = format("unsupported manifest version %s%u", "", lay.version);
		return false;
	}
	const size_t P = lay.prefix;
	const size_t HEADER = lay.header;
	const size_t ENTRY_SIZE = lay.entry;
	m_checksum = lay.checksum;
	m_allTypesHash = rd32(m, P + 8);
	const uint32_t count = rd32(m, P + 12);
	const uint32_t refBufSize = rd32(m, P + 32);
	const uint32_t refManBufSize = rd32(m, P + 36);
	const uint32_t nameBufSize = rd32(m, P + 40);
	const uint32_t srcBufSize = rd32(m, P + 44);

	const uint64_t refBuf = HEADER + static_cast<uint64_t>(count) * ENTRY_SIZE;
	const uint64_t refManBuf = refBuf + refBufSize;
	const uint64_t nameBuf = refManBuf + refManBufSize;
	const uint64_t srcBuf = nameBuf + nameBufSize;
	if (srcBuf + srcBufSize != m.size())
	{
		error = "manifest size does not match its header";
		return false;
	}
	// the string buffers must end with a NUL so names can be used as C strings
	if ((nameBufSize && m[nameBuf + nameBufSize - 1] != 0) || (srcBufSize && m[srcBuf + srcBufSize - 1] != 0) ||
	    (refManBufSize && m[refManBuf + refManBufSize - 1] != 0))
	{
		error = "manifest string table not terminated";
		return false;
	}

	// referenced manifests: 1-byte flag + NUL-terminated name, repeated
	for (uint64_t o = refManBuf; o < nameBuf;)
	{
		const char *s = reinterpret_cast<const char *>(&m[o + 1]);
		size_t len = strlen(s);
		if (len)
			m_referencedManifests.push_back(s);
		o += 2 + len;
	}

	struct Side
	{
		const std::vector<uint8_t> *data;
		const char *what;
	} sides[3] = {{&m_bin, ".bin"}, {&m_relo, ".relo"}, {&m_imp, ".imp"}};
	for (const Side &s : sides)
	{
		if (m_lazy && s.data == &m_bin)
			continue;   // (the caller checked the .bin's checksum)
		if (s.data->size() < lay.dataStart || rd32(*s.data, lay.dataStart - 4) != m_checksum)
		{
			error = format("%s file is not in sync with the manifest", s.what);
			return false;
		}
	}

	m_assets.resize(count);
	if (m_lazy)
		m_binOffset.resize(count);
	const uint64_t binSize = m_lazy ? lazyBinSize : m_bin.size();
	uint64_t binOff = lay.dataStart, reloOff = lay.dataStart, impOff = lay.dataStart;
	uint64_t totalRefs = 0;
	for (uint32_t i = 0; i < count; ++i)
	{
		const size_t e = HEADER + static_cast<size_t>(i) * ENTRY_SIZE;
		Asset &a = m_assets[i];
		a.typeId = rd32(m, e + 0);
		a.instanceId = rd32(m, e + 4);
		a.typeHash = rd32(m, e + 8);
		a.instanceHash = rd32(m, e + 12);
		const uint32_t refOff = rd32(m, e + 16);
		a.refCount = rd32(m, e + 20);
		const uint32_t nameOff = rd32(m, e + 24);
		const uint32_t srcOff = rd32(m, e + 28);
		a.size = rd32(m, e + 32);
		const uint32_t reloSize = rd32(m, e + 36);
		const uint32_t impSize = rd32(m, e + 40);
		a.stream = this;
		a.linked = false;
		a.lazySource = nullptr;

		if (nameOff >= nameBufSize || srcOff >= srcBufSize ||
		    static_cast<uint64_t>(refOff) + static_cast<uint64_t>(a.refCount) * 8 > refBufSize ||
		    (refOff & 3) || (reloSize & 3) || (impSize & 3))
		{
			error = format("asset %s%u: bad manifest entry", "", i);
			return false;
		}
		a.name = reinterpret_cast<const char *>(&m[nameBuf + nameOff]);
		a.source = reinterpret_cast<const char *>(&m[srcBuf + srcOff]);
		a.refs = reinterpret_cast<const AssetId *>(&m[refBuf + refOff]);
		totalRefs += a.refCount;

		if (binOff + a.size > binSize || reloOff + reloSize > m_relo.size() || impOff + impSize > m_imp.size())
		{
			error = format("%s: data runs past the end of the stream files", a.name);
			return false;
		}
		if (m_lazy)
			m_binOffset[i] = binOff;
		a.data = (a.size && !m_lazy) ? &m_bin[binOff] : nullptr;
		// relocation and import lists end with 0xFFFFFFFF
		a.relocations = reinterpret_cast<const uint32_t *>(&m_relo[reloOff]);
		a.relocationCount = reloSize ? reloSize / 4 - 1 : 0;
		a.imports = reinterpret_cast<const uint32_t *>(&m_imp[impOff]);
		a.importCount = impSize ? impSize / 4 - 1 : 0;
		if ((reloSize && rd32(m_relo, reloOff + reloSize - 4) != 0xFFFFFFFFu) ||
		    (impSize && rd32(m_imp, impOff + impSize - 4) != 0xFFFFFFFFu))
		{
			error = format("%s: relocation or import list not terminated", a.name);
			return false;
		}

		// every pointer slot must lie inside the instance and point inside it (a lazy stream checks
		// an instance when it reads it)
		for (uint32_t r = 0; r < (a.data ? a.relocationCount : 0); ++r)
		{
			const uint32_t slot = rd32(m_relo, reloOff + r * 4);
			if (static_cast<uint64_t>(slot) + 4 > a.size || a.u32(slot) > a.size)
			{
				error = format("%s: pointer slot %u out of range (target %u)", a.name, slot,
				               static_cast<uint64_t>(slot) + 4 > a.size ? 0 : a.u32(slot));
				return false;
			}
		}
		// every reference slot must hold an index into the reference list (version 5: 0-based, made
		// 1-based here like the other versions')
		for (uint32_t r = 0; r < (a.data ? a.importCount : 0); ++r)
		{
			const uint32_t slot = rd32(m_imp, impOff + r * 4);
			if (static_cast<uint64_t>(slot) + 4 > a.size || !referenceInRange(a.u32(slot), a.refCount, m_version))
			{
				error = format("%s: reference slot %u out of range (index %u)", a.name, slot,
				               static_cast<uint64_t>(slot) + 4 > a.size ? 0 : a.u32(slot));
				return false;
			}
			if (m_version == 5)
				bumpReference(&m_bin[binOff + slot]);
		}
		binOff += a.size;
		reloOff += reloSize;
		impOff += impSize;
	}
	if (binOff != binSize || reloOff != m_relo.size() || impOff != m_imp.size())
	{
		error = "stream files are longer than the manifest describes";
		return false;
	}

	m_resolved.assign(static_cast<size_t>(totalRefs), nullptr);
	size_t next = 0;
	for (Asset &a : m_assets)
	{
		a.resolved = a.refCount ? &m_resolved[next] : nullptr;
		next += a.refCount;
	}
	return true;
}

} // namespace Sage
