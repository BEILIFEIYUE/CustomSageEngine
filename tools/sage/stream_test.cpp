// Standalone check of the engine's RA3 loading code (SageAssetStream.cpp, SageAssetDatabase.cpp),
// without the engine. Build (any C++17 compiler):
//   g++ -std=c++17 -O2 -I Core/GameEngine/Include tools/sage/stream_test.cpp
//       Core/GameEngine/Source/Common/System/SageAssetStream.cpp
//       Core/GameEngine/Source/Common/System/SageAssetDatabase.cpp -o stream_test
// Run:
//   stream_test <file.manifest>                          one stream from loose files
//   stream_test --game <RA3 folder> [--lang english]     the game (newest patch)
//   stream_test --game <RA3 folder> --mod <file.skudef>  a mod on top of the game
// Environment: START=data\global.manifest loads another stream; UNRESOLVED=1 lists dangling references.
// On a case-sensitive file system the .skudef names must match their add-config lines.
// Archives are read the way the engine mounts them: the .skudef chain, first archive wins.
#include "Common/SageAssetDatabase.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

namespace
{
std::string norm(std::string s)
{
	for (char &c : s)
		c = (c == '/') ? '\\' : static_cast<char>(tolower(static_cast<unsigned char>(c)));
	return s;
}

// files of mounted BIG archives, plus loose files when no archive is given
class BigFiles : public Sage::FileSource
{
public:
	struct Entry
	{
		std::string archive;
		uint64_t offset, size;
	};
	bool mount(const std::string &path)
	{
		FILE *f = fopen(path.c_str(), "rb");
		if (!f)
			return false;
		uint8_t h[16];
		if (fread(h, 1, 16, f) != 16 || (memcmp(h, "BIG4", 4) && memcmp(h, "BIGF", 4)))
		{
			fclose(f);
			return false;
		}
		auto be = [](const uint8_t *p) { return (uint32_t(p[0]) << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; };
		uint32_t count = be(h + 8), end = be(h + 12);
		std::vector<uint8_t> t(end > 16 ? end - 16 : 0);
		if (fread(t.data(), 1, t.size(), f) != t.size())
		{
			fclose(f);
			return false;
		}
		fclose(f);
		size_t o = 0;
		for (uint32_t i = 0; i < count && o + 8 < t.size(); ++i)
		{
			Entry e{path, be(&t[o]), be(&t[o + 4])};
			std::string name(reinterpret_cast<const char *>(&t[o + 8]));
			o += 9 + name.size();
			m_files.insert(std::make_pair(norm(name), e)); // first archive wins
		}
		return true;
	}
	bool read(const std::string &path, std::vector<uint8_t> &out) override
	{
		auto it = m_files.find(norm(path));
		if (it == m_files.end())
			return m_loose && Sage::readLocalFile(path, out);
		FILE *f = fopen(it->second.archive.c_str(), "rb");
		if (!f)
			return false;
		out.resize(it->second.size);
		fseeko(f, static_cast<off_t>(it->second.offset), SEEK_SET);
		bool ok = fread(out.data(), 1, out.size(), f) == out.size();
		fclose(f);
		return ok;
	}
	bool m_loose = false;

private:
	std::map<std::string, Entry> m_files;
};
} // namespace

int main(int argc, char **argv)
{
	std::string game, lang, mod, manifest;
	for (int i = 1; i < argc; ++i)
	{
		std::string a = argv[i];
		if (a == "--game" && i + 1 < argc)
			game = argv[++i];
		else if (a == "--lang" && i + 1 < argc)
			lang = argv[++i];
		else if (a == "--mod" && i + 1 < argc)
			mod = argv[++i];
		else
			manifest = a;
	}
	BigFiles files;
	std::string start = manifest;
	if (manifest.empty())
	{
		std::string sku = mod.empty() ? Sage::findGameSkuDef(game, "", lang) : mod;
		if (sku.empty())
		{
			fprintf(stderr, "no RA3 .skudef found in %s\n", game.c_str());
			return 2;
		}
		Sage::SkuDefResult r = Sage::expandSkuDef(sku, game, lang);
		for (const std::string &m : r.messages)
			printf("%s\n", m.c_str());
		printf("%s: %zu archives%s\n", sku.c_str(), r.archives.size(), r.ok ? "" : " (chain incomplete)");
		for (std::string a : r.archives)
		{
			for (char &c : a)
				if (c == '\\')
					c = '/';
			if (!files.mount(a))
				printf("cannot mount %s\n", a.c_str());
		}
		start = mod.empty() ? "data\\static.manifest" : "data\\mod.manifest";
		if (getenv("START")) // e.g. START=data\global.manifest
			start = getenv("START");
	}
	else
		files.m_loose = true;

	Sage::AssetDatabase db(files);
	if (!db.loadStream(start))
	{
		for (const std::string &m : db.messages())
			printf("%s\n", m.c_str());
		fprintf(stderr, "FAILED to load %s\n", start.c_str());
		return 1;
	}
	if (manifest.empty() && mod.empty())
		db.loadStream("data\\global.manifest"), db.loadStream("data\\audio.manifest");
	db.resolveReferences();
	for (const std::string &m : db.messages())
		printf("%s\n", m.c_str());
	for (const std::string &m : db.missingStreams())
		printf("not found: %s\n", m.c_str());
	Sage::AssetDatabase::Stats st = db.stats();
	printf("streams:");
	for (const Sage::AssetStream *s : db.streams())
		printf(" %s(%zu)", s->getName().c_str(), s->getAssetCount());
	printf("\n%zu streams, %zu assets, %zu MB data, %zu linked, %zu without data, %zu pointer slots, "
	       "%zu references (%zu unresolved)\n",
	       st.streams, st.assets, st.dataBytes >> 20, st.linked, st.unlinked, st.pointerSlots, st.references,
	       st.unresolved);
	size_t bad = 0;
	for (const Sage::AssetStream *s : db.streams())
		for (size_t i = 0; i < s->getAssetCount(); ++i)
		{
			const Sage::Asset &a = s->getAsset(i);
			const char *c = strchr(a.name, ':');
			if (!c || Sage::hash(a.name, c - a.name) != a.typeId || Sage::instanceHash(c + 1) != a.instanceId)
				bad++;
		}
	printf("ids that do not match the hash of their name: %zu\n", bad);
	for (auto &t : st.perType)
		if (t.second >= 100)
			printf("%7zu  %s\n", t.second, t.first.c_str());
	for (const char *probe : {"GameObject:Nicky", "GameObject:SovietConstructionYard", "GameObject:AlliedAntiVehicleVehicleTech1"})
	{
		std::string p(probe);
		const Sage::Asset *a = db.find(p.substr(0, p.find(':')).c_str(), p.substr(p.find(':') + 1).c_str());
		if (a)
		{
			size_t un = 0;
			for (uint32_t r = 0; r < a->refCount; ++r)
				un += a->resolved[r] == nullptr;
			printf("%s: %u bytes from %s%s, %u references (%zu unresolved), source %s\n", a->name, a->size,
			       a->stream->getName().c_str(), a->linked ? " (linked)" : "", a->refCount, un, a->source);
		}
	}
	if (getenv("UNRESOLVED")) // list the references that point to assets that are not loaded
	{
		std::map<uint32_t, std::string> typeNames;
		for (const Sage::AssetStream *s : db.streams())
			for (size_t i = 0; i < s->getAssetCount(); ++i)
			{
				const Sage::Asset &a = s->getAsset(i);
				typeNames[a.typeId] = std::string(a.name, strchr(a.name, ':') - a.name);
			}
		for (const Sage::AssetStream *s : db.streams())
			for (size_t i = 0; i < s->getAssetCount(); ++i)
			{
				const Sage::Asset &a = s->getAsset(i);
				if (db.find(a.typeId, a.instanceId) != &a)
					continue;
				for (uint32_t r = 0; r < a.refCount; ++r)
					if (!a.resolved[r])
						printf("unresolved: %s -> %s:%08X\n", a.name,
						       typeNames.count(a.refs[r].typeId) ? typeNames[a.refs[r].typeId].c_str() : "?",
						       a.refs[r].instanceId);
			}
	}
	return bad ? 1 : 0;
}
