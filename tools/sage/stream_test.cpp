// Standalone check of the engine's RA3 stream parser (Core/GameEngine/.../SageAssetStream.cpp)
// against stream files on disk:
//   g++ -std=c++17 -I Core/GameEngine/Include tools/sage/stream_test.cpp
//       Core/GameEngine/Source/Common/System/SageAssetStream.cpp -o stream_test
//   ./stream_test <folder>/mod.manifest
// Prints the asset count per type, how many references resolve inside the stream, and the
// hashes of a few known names. Exit code 0 when the stream parses.
#include "Common/SageAssetStream.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>

static bool readFile(const std::string &path, std::vector<uint8_t> &out)
{
	std::ifstream f(path, std::ios::binary);
	if (!f)
		return false;
	out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
	return true;
}

int main(int argc, char **argv)
{
	if (argc < 2)
	{
		fprintf(stderr, "usage: stream_test <file.manifest>\n");
		return 2;
	}
	std::string base(argv[1]);
	base = base.substr(0, base.size() - strlen(".manifest"));
	std::vector<uint8_t> m, b, r, i;
	if (!readFile(base + ".manifest", m) || !readFile(base + ".bin", b) || !readFile(base + ".relo", r) ||
	    !readFile(base + ".imp", i))
	{
		fprintf(stderr, "cannot read %s.*\n", base.c_str());
		return 2;
	}
	Sage::AssetStream s;
	std::string err;
	if (!s.load(base, m, b, r, i, err))
	{
		fprintf(stderr, "FAILED: %s\n", err.c_str());
		return 1;
	}
	std::map<uint64_t, const Sage::Asset *> byId;
	std::map<std::string, int> types;
	size_t relocs = 0, imports = 0, refs = 0, resolved = 0, badId = 0;
	for (size_t k = 0; k < s.getAssetCount(); ++k)
	{
		const Sage::Asset &a = s.getAsset(k);
		byId[(uint64_t(a.typeId) << 32) | a.instanceId] = &a;
		std::string n(a.name);
		std::string t = n.substr(0, n.find(':'));
		types[t]++;
		if (Sage::hash(t.c_str()) != a.typeId || Sage::instanceHash(a.instanceName()) != a.instanceId)
			badId++;
		relocs += a.relocationCount;
		imports += a.importCount;
	}
	for (size_t k = 0; k < s.getAssetCount(); ++k)
	{
		Sage::Asset &a = s.getAsset(k);
		for (uint32_t j = 0; j < a.refCount; ++j)
		{
			auto it = byId.find((uint64_t(a.refs[j].typeId) << 32) | a.refs[j].instanceId);
			a.resolved[j] = it == byId.end() ? nullptr : it->second;
			refs++;
			resolved += a.resolved[j] != nullptr;
		}
	}
	printf("%s: checksum %08X, %zu assets, %zu bytes, linked %d, depends on:", s.getName().c_str(), s.getChecksum(),
	       s.getAssetCount(), s.getDataSize(), s.isLinked());
	for (const std::string &d : s.getReferencedManifests())
		printf(" %s", d.c_str());
	printf("\n");
	for (auto &t : types)
		printf("%6d  %s\n", t.second, t.first.c_str());
	printf("pointer slots %zu, reference slots %zu, references %zu (%zu inside this stream)\n", relocs, imports, refs,
	       resolved);
	printf("ids that do not match the hash of their name: %zu\n", badId);
	// follow one reference slot to show Asset::reference works
	for (size_t k = 0; k < s.getAssetCount(); ++k)
	{
		const Sage::Asset &a = s.getAsset(k);
		if (a.importCount)
		{
			const Sage::Asset *t = a.reference(a.imports[0]);
			printf("example: %s -> %s\n", a.name, t ? t->name : "(outside this stream)");
			break;
		}
	}
	return badId ? 1 : 0;
}
