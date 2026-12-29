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

// SageAssetDatabase.cpp -- see SageAssetDatabase.h. Standard library only.

#include "Common/SageTextCase.h"
#include "Common/SageAssetDatabase.h"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <set>
#ifndef _WIN32
#include <dirent.h>
#include <strings.h>
#endif

namespace Sage
{

// ---------------------------------------------------------------------------
// RefPack
// ---------------------------------------------------------------------------
bool isRefPack(const uint8_t *d, size_t n)
{
	return n >= 5 && (d[0] & 0x3E) == 0x10 && d[1] == 0xFB;
}

bool refPackDecompress(const uint8_t *src, size_t n, std::vector<uint8_t> &out, std::string &error)
{
	if (!isRefPack(src, n))
	{
		error = "not RefPack data";
		return false;
	}
	const uint8_t flags = src[0];
	const size_t w = (flags & 0x80) ? 4 : 3;
	size_t i = 2;
	if (flags & 0x01) // compressed size present
		i += w;
	if (i + w > n)
	{
		error = "RefPack header truncated";
		return false;
	}
	size_t size = 0;
	for (size_t k = 0; k < w; ++k)
		size = (size << 8) | src[i + k];
	i += w;
	out.resize(size);
	uint8_t *dst = out.data();
	size_t o = 0;

	while (i < n)
	{
		const uint8_t b0 = src[i];
		size_t plain, length = 0, offset = 0;
		bool end = false;
		if (b0 < 0x80)
		{
			if (i + 2 > n) break;
			const uint8_t b1 = src[i + 1];
			i += 2;
			plain = b0 & 3;
			length = ((b0 & 0x1C) >> 2) + 3;
			offset = ((b0 & 0x60) << 3) + b1 + 1;
		}
		else if (b0 < 0xC0)
		{
			if (i + 3 > n) break;
			const uint8_t b1 = src[i + 1], b2 = src[i + 2];
			i += 3;
			plain = b1 >> 6;
			length = (b0 & 0x3F) + 4;
			offset = ((b1 & 0x3F) << 8) + b2 + 1;
		}
		else if (b0 < 0xE0)
		{
			if (i + 4 > n) break;
			const uint8_t b1 = src[i + 1], b2 = src[i + 2], b3 = src[i + 3];
			i += 4;
			plain = b0 & 3;
			length = ((b0 & 0x0C) << 6) + b3 + 5;
			offset = ((b0 & 0x10) << 12) + (b1 << 8) + b2 + 1;
		}
		else if (b0 < 0xFC)
		{
			i += 1;
			plain = ((b0 & 0x1F) << 2) + 4;
		}
		else
		{
			i += 1;
			plain = b0 & 3;
			end = true;
		}
		if (i + plain > n || o + plain + length > size)
		{
			error = "RefPack data damaged";
			return false;
		}
		memcpy(dst + o, src + i, plain);
		i += plain;
		o += plain;
		if (length)
		{
			if (offset > o)
			{
				error = "RefPack back-reference before start";
				return false;
			}
			const uint8_t *from = dst + o - offset;
			for (size_t k = 0; k < length; ++k) // may overlap: copy byte by byte
				dst[o + k] = from[k];
			o += length;
		}
		if (end)
			break;
	}
	if (o != size)
	{
		error = "RefPack: decompressed size does not match the header";
		return false;
	}
	return true;
}

// ---------------------------------------------------------------------------
// .skudef
// ---------------------------------------------------------------------------
bool readLocalFile(const std::string &path, std::vector<uint8_t> &out)
{
	FILE *f = fopen(path.c_str(), "rb");
	if (!f)
		return false;
	out.clear();
	uint8_t buf[65536];
	size_t got;
	while ((got = fread(buf, 1, sizeof(buf), f)) > 0)
		out.insert(out.end(), buf, buf + got);
	fclose(f);
	return true;
}

namespace
{
/// a stream whose .bin is bigger than this is read lazily (see AssetStream::loadLazy)
const uint64_t LAZY_BIN_BYTES = 256ull * 1024 * 1024;

std::string folderOf(const std::string &path)
{
	size_t p = path.find_last_of("\\/");
	return p == std::string::npos ? std::string() : path.substr(0, p + 1);
}

/// the folder a stream's references are relative to: the "data" folder (a map's own stream names
/// "static.manifest", "worldbuilder.manifest" and "maps\official\<map>\map.10.manifest"); the
/// stream's folder when it is not under one
std::string referenceRoot(const std::string &dir)
{
	std::string l = dir;
	for (char &c : l)
		c = (char)tolower((unsigned char)c);
	size_t at = std::string::npos;
	for (size_t p = l.find("data"); p != std::string::npos; p = l.find("data", p + 1))
		if ((p == 0 || l[p - 1] == '\\' || l[p - 1] == '/') && p + 4 < l.size() && (l[p + 4] == '\\' || l[p + 4] == '/'))
			at = p + 5;
	return at == std::string::npos ? dir : dir.substr(0, at);
}

bool isAbsolute(const std::string &p)
{
	return (p.size() > 1 && p[1] == ':') || (!p.empty() && (p[0] == '\\' || p[0] == '/'));
}

/// a path of a .skudef or config.txt line as this system takes it: Windows takes '\' and any case; elsewhere (the test
/// harness, tools/sage/stream_test) '\' becomes '/', and a file whose name differs only in case is found
/// ("CNC3EP1_english_1.2.skudef", "CNC4_Chinese_t.SkuDef")
std::string localPath(const std::string &path)
{
#ifdef _WIN32
	return path;
#else
	std::string p = path;
	for (char &c : p)
		if (c == '\\')
			c = '/';
	FILE *f = fopen(p.c_str(), "rb");
	if (f)
	{
		fclose(f);
		return p;
	}
	const size_t slash = p.find_last_of('/');
	const std::string dir = slash == std::string::npos ? std::string(".") : p.substr(0, slash);
	const std::string name = p.substr(slash == std::string::npos ? 0 : slash + 1);
	if (DIR *d = opendir(dir.c_str()))
	{
		while (dirent *e = readdir(d))
			if (strcasecmp(e->d_name, name.c_str()) == 0)
			{
				p = (slash == std::string::npos ? std::string() : dir + "/") + e->d_name;
				break;
			}
		closedir(d);
	}
	return p;
#endif
}

bool fileExists(const std::string &path)
{
	FILE *f = fopen(localPath(path).c_str(), "rb");
	if (f)
		fclose(f);
	return f != nullptr;
}

/// add-config lines of third-party patches some installations of Kane's Wrath carry (the community's 1.02+ and 1.03,
/// the n4u mod): not the game's own data, so they are left out (only the official patches are read)
bool thirdPartyConfig(const std::string &arg)
{
	for (const char *p : {"patch102+", "patch103", "n4u"})
	{
		const size_t n = strlen(p);
		if (arg.size() > n && (arg[n] == '\\' || arg[n] == '/'))
		{
			bool same = true;
			for (size_t i = 0; i < n && same; ++i)
				same = tolower(static_cast<unsigned char>(arg[i])) == p[i];
			if (same)
				return true;
		}
	}
	return false;
}

std::vector<std::pair<std::string, std::string>> readCommands(const std::string &path)
{
	std::vector<std::pair<std::string, std::string>> cmds;
	std::vector<uint8_t> data;
	if (!readLocalFile(localPath(path), data))
		return cmds;
	std::string text(data.begin(), data.end());
	size_t pos = 0;
	while (pos < text.size())
	{
		size_t eol = text.find_first_of("\r\n", pos);
		if (eol == std::string::npos)
			eol = text.size();
		std::string line = text.substr(pos, eol - pos);
		pos = eol + 1;
		while (!line.empty() && (line.back() == ' ' || line.back() == '\t'))
			line.pop_back();
		size_t start = line.find_first_not_of(" \t");
		if (start == std::string::npos || line[start] == ';')
			continue;
		line = line.substr(start);
		size_t sp = line.find_first_of(" \t");
		std::string cmd = line.substr(0, sp);
		std::string arg = sp == std::string::npos ? "" : line.substr(line.find_first_not_of(" \t", sp));
		cmds.push_back(std::make_pair(cmd, arg));
	}
	return cmds;
}

// follows add-config; false when a file of the chain is missing
bool expandInto(const std::string &path, const std::string &gameDir, const std::string &language,
                SkuDefResult &r, std::set<std::string> &seen, int depth)
{
	if (depth > 64 || !seen.insert(path).second)
	{
		r.messages.push_back("skudef: loop at " + path);
		return false;
	}
	if (!fileExists(path))
	{
		r.messages.push_back("skudef: missing " + path);
		return false;
	}
	const std::string dir = folderOf(path);
	bool ok = true;
	for (const auto &c : readCommands(path))
	{
		if (c.first == "add-big")
			r.archives.push_back(isAbsolute(c.second) ? c.second : dir + c.second);
		else if (c.first == "add-config" && thirdPartyConfig(c.second))
			r.messages.push_back("skudef: leaving out the third-party " + c.second + " (" + path + ")");
		else if (c.first == "add-config")
			ok = expandInto(isAbsolute(c.second) ? c.second : dir + c.second, gameDir, language, r, seen, depth + 1) && ok;
		else if (c.first == "mod-game")
		{
			std::string game = findGameSkuDef(gameDir, c.second, language);
			if (game.empty())
			{
				r.messages.push_back("skudef: no complete RA3 " + c.second + " installation in \"" + gameDir +
				                     "\" (use -ra3game <folder>)");
				ok = false;
			}
			else
			{
				r.gameSkuDef = game;
				r.game = gameOfSkuDef(game);
				ok = expandInto(game, gameDir, language, r, seen, depth + 1) && ok;
			}
		}
		else if (c.first != "set-exe" && c.first != "set-search-path" && c.first != "add-search-path")
			r.messages.push_back("skudef: ignoring \"" + c.first + " " + c.second + "\" in " + path);
	}
	return ok;
}

bool chainComplete(const std::string &path, int depth = 0)
{
	if (depth > 64 || !fileExists(path))
		return false;
	for (const auto &c : readCommands(path))
		if (c.first == "add-config" && !thirdPartyConfig(c.second) &&
		    !chainComplete(isAbsolute(c.second) ? c.second : folderOf(path) + c.second, depth + 1))
			return false;
	return true;
}
} // namespace

std::string findGameSkuDef(const std::string &gameDir, const std::string &version, const std::string &language)
{
	if (gameDir.empty())
		return std::string();
	std::string dir = gameDir;
	if (dir.back() != '\\' && dir.back() != '/')
		dir += '/';
	// the games' .skudef names: <prefix><language>_<version>.SkuDef; Tiberian Twilight's has no version
	struct Family
	{
		const char *prefix;
		bool versioned;
	};
	static const Family FAMILIES[] = {{"RA3_", true}, {"RA3EP1_", true}, {"CNC3_", true}, {"CNC3EP1_", true}, {"CNC4_", false}};
	// languages of the RA3 releases; an explicit one is tried alone
	static const char *const LANGS[] = {"english", "chinese_t", "chinese_s", "german", "french", "spanish",
	                                    "italian", "polish", "russian", "korean", "brazilian", "czech", "dutch",
	                                    "swedish", "norwegian", "japanese", "hungarian", "greek", "arabic"};
	std::vector<std::string> langs;
	if (!language.empty())
		langs.push_back(language);
	else
		langs.assign(std::begin(LANGS), std::end(LANGS));
	std::vector<std::string> versions;
	if (!version.empty())
		versions.push_back(version);
	else
		for (int v = 30; v >= 0; --v) // newest first
			versions.push_back("1." + std::to_string(v));
	// Red Alert 3 first; Uprising (a stand-alone game, RA3EP1_<language>_1.0.SkuDef) when there is none; then
	// Command & Conquer 3 (CNC3_), Kane's Wrath (CNC3EP1_), Tiberian Twilight (CNC4_<language>.SkuDef)
	for (const Family &f : FAMILIES)
		for (const std::string &v : versions)
		{
			if (!f.versioned && &v != &versions.front())
				break;
			for (const std::string &l : langs)
				for (int k = 0; k < 2; ++k)
				{
					std::string prefix = f.prefix;
					if (k)
						for (char &c : prefix)
							c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
					const std::string p = dir + prefix + l + (f.versioned ? "_" + v : std::string()) + ".SkuDef";
					if (chainComplete(p))
						return localPath(p);
				}
		}
	return std::string();
}

Game gameOfSkuDef(const std::string &skuDefPath)
{
	const size_t slash = skuDefPath.find_last_of("\\/");
	std::string file = skuDefPath.substr(slash == std::string::npos ? 0 : slash + 1);
	for (char &c : file)
		c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
	if (file.compare(0, 7, "ra3ep1_") == 0)
		return Game::Uprising;
	if (file.compare(0, 8, "cnc3ep1_") == 0)
		return Game::KanesWrath;
	if (file.compare(0, 5, "cnc3_") == 0)
		return Game::TiberiumWars;
	if (file.compare(0, 5, "cnc4_") == 0)
		return Game::TiberianTwilight;
	// (a renamed one: its executable's settings, "set-exe Data\ra3ep1_1.0.game", "RetailExe\1.9\cnc3game.dat",
	// "RetailExe\1.2\cnc3ep1.dat", "Data\CNC4.game")
	for (const auto &c : readCommands(skuDefPath))
		if (c.first == "set-exe")
		{
			std::string exe = c.second;
			for (char &ch : exe)
				ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
			if (exe.find("ra3ep1") != std::string::npos)
				return Game::Uprising;
			if (exe.find("cnc3ep1") != std::string::npos)
				return Game::KanesWrath;
			if (exe.find("cnc3game") != std::string::npos)
				return Game::TiberiumWars;
			if (exe.find("cnc4") != std::string::npos)
				return Game::TiberianTwilight;
		}
	return Game::RedAlert3;
}

SkuDefResult expandSkuDef(const std::string &skuDefPath, const std::string &gameDir, const std::string &language)
{
	SkuDefResult r;
	r.game = gameOfSkuDef(skuDefPath);   // (a mod's: its mod-game line's game, set while expanding)
	std::set<std::string> seen;
	r.ok = expandInto(skuDefPath, gameDir, language, r, seen, 0);
	// an archive named twice keeps its first (highest-priority) place
	std::set<std::string> names;
	std::vector<std::string> unique;
	for (const std::string &a : r.archives)
	{
		std::string key = a;
		for (char &ch : key)
			ch = (ch == '/') ? '\\' : static_cast<char>(tolower(static_cast<unsigned char>(ch)));
		if (names.insert(key).second)
			unique.push_back(a);
	}
	r.archives.swap(unique);
	return r;
}

// ---------------------------------------------------------------------------
// AssetDatabase
// ---------------------------------------------------------------------------
namespace
{
uint64_t key(uint32_t t, uint32_t i)
{
	return (static_cast<uint64_t>(t) << 32) | i;
}

/// the stream a file name is a version of: "static.12" -> "static"; Command & Conquer 3 and Kane's Wrath number
/// their patches "static_common_9", "worldbuilder_5" ("static_common", "worldbuilder": a patch that names its base
/// means that base, not the current version its .version file names)
std::string streamFamily(const std::string &fileName)
{
	std::string f = Sage::lowerCase(fileName.substr(0, fileName.find('.')));
	size_t d = f.size();
	while (d > 0 && f[d - 1] >= '0' && f[d - 1] <= '9')
		--d;
	if (d < f.size() && d > 1 && f[d - 1] == '_')
		f.erase(d - 1);
	return f;
}
} // namespace

AssetDatabase::~AssetDatabase()
{
	for (AssetStream *s : m_streams)
		delete s;
}

bool AssetDatabase::readStreamFile(const std::string &path, uint32_t checksum, bool isManifest, std::vector<uint8_t> &out)
{
	if (!m_files.read(path, out))
		return false;
	// An uncompressed manifest starts with 00 0x; uncompressed .bin/.relo/.imp start with the
	// stream checksum. Anything else with a RefPack header is compressed.
	bool plain = isManifest ? (out.size() >= 2 && out[0] == 0)
	                        : (out.size() >= 4 && memcmp(out.data(), &checksum, 4) == 0);
	if (!plain && isRefPack(out.data(), out.size()))
	{
		std::vector<uint8_t> dec;
		std::string err;
		if (!refPackDecompress(out.data(), out.size(), dec, err))
		{
			note(path + ": " + err);
			return false;
		}
		out.swap(dec);
	}
	return true;
}

AssetStream *AssetDatabase::loadStream(const std::string &requested)
{
	return loadStream(requested, true);
}

AssetStream *AssetDatabase::loadStream(const std::string &requested, bool followVersion)
{
	std::string manifestPath = requested;
	const std::string dir = folderOf(manifestPath);
	std::string base = manifestPath.substr(0, manifestPath.size() - strlen(".manifest"));
	const std::string fileName = base.substr(dir.size());

	// "static.manifest" + static.version ".12" -> static.12.manifest (not when an older patch of
	// static asks for the base static.manifest)
	if (followVersion && fileName.find('.') == std::string::npos)
	{
		std::vector<uint8_t> ver;
		if (m_files.read(base + ".version", ver))
		{
			std::string v(ver.begin(), ver.end());
			while (!v.empty() && (v.back() == '\r' || v.back() == '\n' || v.back() == ' ' || v.back() == 0))
				v.pop_back();
			if (!v.empty())
			{
				base += v;
				manifestPath = base + ".manifest";
			}
		}
	}

	const std::string name = Sage::lowerCase(manifestPath);
	for (AssetStream *s : m_streams)
		if (s->getName() == name)
			return s;
	if (!m_loading.insert(name).second)
	{
		note(manifestPath + ": streams depend on each other in a loop");
		return nullptr;
	}

	std::vector<uint8_t> manifest, bin, relo, imp;
	if (!readStreamFile(manifestPath, 0, true, manifest))
	{
		m_loading.erase(name);
		return nullptr;
	}
	if (manifest.size() < 8)
	{
		note(manifestPath + ": manifest too short");
		m_loading.erase(name);
		return nullptr;
	}
	ManifestLayout lay;
	manifestLayout(manifest, lay);
	const uint32_t checksum = lay.checksum;   // (version 7, Uprising: 4 bytes later)
	// a .bin too big to keep in memory (the world builder's art library, 1.2 GB) is read an instance
	// at a time when its assets are needed; that needs it uncompressed in the archive (it starts with
	// the checksum; version 7: after a 4-byte mark)
	const int64_t binSize = m_files.size(base + ".bin");
	bool lazy = false;
	if (binSize > static_cast<int64_t>(LAZY_BIN_BYTES) && lay.dataStart >= 4)
	{
		std::vector<uint8_t> head;
		lazy = m_files.readRange(base + ".bin", 0, lay.dataStart, head) && head.size() == lay.dataStart &&
		       memcmp(head.data() + lay.dataStart - 4, &checksum, 4) == 0;
	}
	if ((!lazy && !readStreamFile(base + ".bin", checksum, false, bin)) || !readStreamFile(base + ".relo", checksum, false, relo) ||
	    !readStreamFile(base + ".imp", checksum, false, imp))
	{
		note(manifestPath + ": .bin/.relo/.imp missing or damaged");
		m_loading.erase(name);
		return nullptr;
	}

	AssetStream *stream = new AssetStream;
	std::string error;
	if (!(lazy ? stream->loadLazy(name, manifest, base + ".bin", static_cast<uint64_t>(binSize), relo, imp, error)
	           : stream->load(name, manifest, bin, relo, imp, error)))
	{
		note(manifestPath + ": " + error);
		delete stream;
		m_loading.erase(name);
		return nullptr;
	}

	// streams this one builds on (older patch, global, audio...) come first
	for (const std::string &dep : stream->getReferencedManifests())
	{
		std::string depPath = referenceRoot(dir) + dep;
		// (R7.8 (4)) a map in the user data's folder (an absolute path: data\maps\<map> there) names the game's
		// streams as they are under the game's "data" folder (static, the world builder's library, the official map it
		// was made from): those not in the user data's folder are the game's, in its archives
		if (isAbsolute(depPath) && m_files.size(depPath) < 0)
			depPath = "data\\" + dep;
		// static.11 -> static.manifest means the base stream itself; mod -> static.manifest means
		// the current version of static (static.12)
		const std::string depFile = dep.substr(folderOf(dep).size());   // (a map names its older versions with their folder)
		const std::string depFamily = streamFamily(depFile);
		const std::string ownFamily = streamFamily(fileName);
		if (loadStream(depPath, depFamily != ownFamily) == nullptr)
		{
			bool known = false;
			for (const std::string &m : m_missing)
				known = known || Sage::lowerCase(m) == Sage::lowerCase(depPath);
			if (!known)
				m_missing.push_back(depPath);
		}
	}

	for (size_t i = 0; i < stream->getAssetCount(); ++i)
	{
		Asset &a = stream->getAsset(i);
		const uint64_t k = key(a.typeId, a.instanceId);
		if (a.size == 0 && a.relocationCount == 0 && a.importCount == 0)
		{
			// no data in this stream: take it from the newest older version with the same contents
			const Asset *from = nullptr;
			std::map<uint64_t, std::vector<const Asset *>>::const_iterator it = m_withData.find(k);
			if (it != m_withData.end())
				for (size_t v = it->second.size(); v-- > 0 && !from;)
					if (it->second[v]->instanceHash == a.instanceHash)
						from = it->second[v];
			if (from)
			{
				// (an entry of a lazy stream has no data yet: it is read when this asset is wanted)
				if (!from->data)
					a.lazySource = from;
				a.data = from->data;
				a.size = from->size;
				a.relocations = from->relocations;
				a.relocationCount = from->relocationCount;
				a.imports = from->imports;
				a.importCount = from->importCount;
				a.refs = from->refs;
				a.refCount = from->refCount;
				a.resolved = from->resolved;
				a.stream = from->stream;
				a.linked = true;
				++m_linked;
			}
			else
				++m_unlinked;
		}
		else
			m_withData[k].push_back(&a);
		m_newest[k] = &a;
	}
	m_streams.push_back(stream);
	m_loading.erase(name);
	return stream;
}

void AssetDatabase::resolveReferences()
{
	for (AssetStream *s : m_streams)
		for (size_t i = 0; i < s->getAssetCount(); ++i)
		{
			Asset &a = s->getAsset(i);
			if (a.linked) // shares the arrays of the version it was linked to
				continue;
			if (!a.data && s->isLazy()) // resolved when it is read (ensureData)
				continue;
			for (uint32_t r = 0; r < a.refCount; ++r)
			{
				a.resolved[r] = newest(a.refs[r].typeId, a.refs[r].instanceId);
				if (a.data && a.resolved[r] && !a.resolved[r]->data && a.resolved[r]->size)
					ensureData(a.resolved[r]);
			}
		}
}

const Asset *AssetDatabase::newest(uint32_t typeId, uint32_t instanceId) const
{
	std::map<uint64_t, const Asset *>::const_iterator it = m_newest.find(key(typeId, instanceId));
	return it == m_newest.end() ? nullptr : it->second;
}

const Asset *AssetDatabase::find(uint32_t typeId, uint32_t instanceId) const
{
	const Asset *a = newest(typeId, instanceId);
	if (a && !a->data && a->size)
		ensureData(a);
	return a;
}

bool AssetDatabase::ensureData(const Asset *a) const
{
	if (!a)
		return false;
	if (a->data)
		return true;
	if (!a->size)
		return false;
	Asset &w = const_cast<Asset &>(*a);
	if (w.lazySource)
	{
		if (!ensureData(w.lazySource))
			return false;
		w.data = w.lazySource->data;
		w.resolved = w.lazySource->resolved;
		return true;
	}
	if (!w.stream || !w.stream->isLazy())
		return false;
	std::string error;
	if (!w.stream->fetch(w, m_files, error))
	{
		if (m_fetchFailures++ < 20)
			const_cast<AssetDatabase *>(this)->note(error);
		return false;
	}
	// the assets it refers to (they are needed with it)
	for (uint32_t r = 0; r < w.refCount; ++r)
	{
		w.resolved[r] = newest(w.refs[r].typeId, w.refs[r].instanceId);
		if (w.resolved[r] && !w.resolved[r]->data && w.resolved[r]->size)
			ensureData(w.resolved[r]);
	}
	return true;
}

void AssetDatabase::fetchAfter(size_t count)
{
	for (size_t si = count; si < m_streams.size(); ++si)
	{
		AssetStream *s = m_streams[si];
		if (s->isLazy())
			continue;   // (the library itself: only what the others need)
		for (size_t i = 0; i < s->getAssetCount(); ++i)
		{
			const Asset &a = s->getAsset(i);
			if (!a.data && a.size)
				ensureData(&a);
			if (a.data)
				for (uint32_t r = 0; r < a.refCount; ++r)
					if (a.resolved[r] && !a.resolved[r]->data && a.resolved[r]->size)
						ensureData(a.resolved[r]);
		}
	}
}

const Asset *AssetDatabase::find(const char *typeName, const char *instanceName) const
{
	return find(hash(typeName), instanceHash(instanceName));
}

std::vector<const Asset *> AssetDatabase::all(uint32_t typeId) const
{
	std::vector<const Asset *> out;
	for (std::map<uint64_t, const Asset *>::const_iterator it = m_newest.lower_bound(key(typeId, 0));
	     it != m_newest.end() && static_cast<uint64_t>(it->first >> 32) == typeId; ++it)
	{
		if (it->second && !it->second->data && it->second->size)
			ensureData(it->second);
		out.push_back(it->second);
	}
	return out;
}

bool AssetDatabase::replacesOlder(const Asset &a) const
{
	std::map<uint64_t, std::vector<const Asset *>>::const_iterator it = m_withData.find(key(a.typeId, a.instanceId));
	if (it == m_withData.end())
		return false;
	for (const Asset *v : it->second)
		if (v != &a && v->stream != a.stream)
			return true;
	return false;
}

std::vector<const Asset *> AssetDatabase::replacedAfter(size_t count, uint32_t typeId) const
{
	// what the earlier streams have (the last of a name; a linked entry has the content hash of what it is linked to)
	std::map<uint32_t, uint32_t> before;
	for (size_t si = 0; si < count && si < m_streams.size(); ++si)
		for (size_t i = 0; i < m_streams[si]->getAssetCount(); ++i)
		{
			const Asset &a = m_streams[si]->getAsset(i);
			if (a.typeId == typeId)
				before[a.instanceId] = a.instanceHash;
		}
	std::vector<const Asset *> out;
	if (count >= m_streams.size())
		return out;
	for (const std::pair<const uint32_t, uint32_t> &b : before)
	{
		const Asset *now = newest(typeId, b.first);
		if (now && now->instanceHash != b.second)
			out.push_back(now);
	}
	return out;
}

std::string cdataPath(const Asset &a)
{
	std::string dir = a.stream ? a.stream->getName() : std::string("data\\static.manifest");
	const size_t dot = dir.rfind(".manifest");
	if (dot != std::string::npos)
		dir.erase(dot);
	char name[64];
	snprintf(name, sizeof(name), "\\cdata\\%08x.%08x.%08x.%08x.cdata", a.typeId, a.typeHash, a.instanceId, a.instanceHash);
	return dir + name;
}

bool onDemandTextureDDS(const Asset &a, FileSource &files, std::vector<uint8_t> &dds, std::string &error)
{
	const std::string path = cdataPath(a);
	std::vector<uint8_t> raw;
	if (!files.read(path, raw))
	{
		error = "missing " + path;
		return false;
	}
	if (isRefPack(raw.data(), raw.size()))
	{
		std::vector<uint8_t> plain;
		if (!refPackDecompress(raw.data(), raw.size(), plain, error))
			return false;
		raw.swap(plain);
	}
	const uint32_t ids[4] = {a.typeId, a.instanceId, a.typeHash, a.instanceHash};
	if (raw.size() < 40 + 128 || memcmp(raw.data(), ids, 16) != 0)
	{
		error = path + ": not the data of this asset";
		return false;
	}
	// the DDS file: right after the header (40 bytes in RA3 1.12); look a little further to be safe
	for (size_t at = 16; at + 128 <= raw.size() && at < 256; at += 4)
		if (memcmp(raw.data() + at, "DDS ", 4) == 0)
		{
			dds.assign(raw.begin() + at, raw.end());
			return true;
		}
	error = path + ": no DDS file in it";
	return false;
}

void AssetDatabase::unloadStreamsAfter(size_t count)
{
	if (count >= m_streams.size())
		return;
	for (size_t i = count; i < m_streams.size(); ++i)
		delete m_streams[i];
	m_streams.resize(count);
	// the indexes again, from the streams that stay (oldest first, as they were loaded)
	m_newest.clear();
	m_withData.clear();
	m_linked = m_unlinked = 0;
	for (AssetStream *s : m_streams)
		for (size_t i = 0; i < s->getAssetCount(); ++i)
		{
			const Asset &a = s->getAsset(i);
			const uint64_t k = key(a.typeId, a.instanceId);
			if (a.linked)
				++m_linked;
			else if (a.size == 0 && a.relocationCount == 0 && a.importCount == 0)
				++m_unlinked;
			else
				m_withData[k].push_back(&a);
			m_newest[k] = &a;
		}
	resolveReferences();
}

std::vector<std::string> AssetDatabase::unresolvedAfter(size_t count) const
{
	std::vector<std::string> out;
	for (size_t si = count; si < m_streams.size(); ++si)
		for (size_t i = 0; i < m_streams[si]->getAssetCount(); ++i)
		{
			const Asset &a = m_streams[si]->getAsset(i);
			if (newest(a.typeId, a.instanceId) != &a)
				continue;
			if (!a.data && (a.lazySource || m_streams[si]->isLazy()))
				continue;   // (not read from a lazy stream: not needed)
			for (uint32_t r = 0; r < a.refCount; ++r)
				if (a.resolved[r] == nullptr)
				{
					char buf[32];
					snprintf(buf, sizeof(buf), "%08x:%08x", a.refs[r].typeId, a.refs[r].instanceId);
					out.push_back(std::string(a.name) + " -> " + buf);
				}
		}
	return out;
}

AssetDatabase::Stats AssetDatabase::stats() const
{
	Stats st;
	st.streams = m_streams.size();
	st.assets = m_newest.size();
	st.linked = m_linked;
	st.unlinked = m_unlinked;
	for (const AssetStream *s : m_streams)
		st.dataBytes += s->getDataSize();
	for (std::map<uint64_t, const Asset *>::const_iterator it = m_newest.begin(); it != m_newest.end(); ++it)
	{
		const Asset &a = *it->second;
		const char *colon = strchr(a.name, ':');
		st.perType[colon ? std::string(a.name, colon - a.name) : std::string(a.name)]++;
		st.pointerSlots += a.relocationCount;
		if (!a.data && a.size)
			continue;   // (an asset of a lazy stream that was not read: its references are resolved when it is)
		for (uint32_t r = 0; r < a.refCount; ++r)
		{
			st.references++;
			st.unresolved += a.resolved[r] == nullptr;
		}
	}
	return st;
}

} // namespace Sage
