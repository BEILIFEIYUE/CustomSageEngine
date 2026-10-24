// Standalone check of the engine's RA3 loading code (SageAssetStream.cpp, SageAssetDatabase.cpp),
// without the engine. Build (any C++17 compiler):
//   g++ -std=c++17 -O2 -I Core/GameEngine/Include tools/sage/stream_test.cpp
//       Core/GameEngine/Source/Common/System/SageAssetStream.cpp
//       Core/GameEngine/Source/Common/System/SageAssetDatabase.cpp (and the other Sage*.cpp) -o stream_test
//   EALayer3 sounds (AUDIO, AUDIOALL) also need -DSTREAM_TEST_MP3 -I Dependencies/x64-deps/miniaudio -lpthread -ldl -lm
// Run:
//   stream_test <file.manifest>                          one stream from loose files
//   stream_test --game <RA3 folder> [--lang english]     the game (newest patch)
//   stream_test --game <RA3 folder> --mod <file.skudef>  a mod on top of the game
//   stream_test --big <archive.big> [--big ...]          archives as they are, no .skudef (START= names the stream to
//                                                        load first; e.g. Kane's Wrath's Core/1.0/Apt.big with APT=all)
// Environment: START=data\global.manifest loads another stream (ALSO=a,b: more after it); UNRESOLVED=1 lists dangling
// references;
// GAME=uprising (cc3, kw, cc4) reads loose files as Uprising's (Command & Conquer 3's, Kane's Wrath's, Tiberian
// Twilight's); with --game the .skudef says which game it is.
// XMLDUMP=<out.xml>: every "Xml"-group asset (all but the Tokenized types) read through the game's compiled layout
// (Common/SageXmlView.h) and written as XML, for tools/sage/xmlcheck.py check.
// On a case-sensitive file system the .skudef names must match their add-config lines.
// Archives are read the way the engine mounts them: the .skudef chain, first archive wins.
#include "Common/SageAssetDatabase.h"
#include "Common/SageW3D.h"
#include "Common/SageObjectImport.h"
#include "Common/SageAudio.h"
#include "Common/SageGameData.h"
#include "Common/SageApt.h"
#include "Common/SageEnums.h"
#include "Common/SageXmlView.h"
#include "Common/SageTokenized.h"
#include <chrono>
#include <set>
#include <strings.h>
#include <algorithm>

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <unordered_map>

#ifdef STREAM_TEST_MP3
// EALayer3 needs an MPEG decoder; the engine takes miniaudio's (Dependencies/Miles). Build with
// -DSTREAM_TEST_MP3 -I Dependencies/x64-deps/miniaudio -lpthread -ldl -lm
#define MA_NO_DEVICE_IO
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_FLAC
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
static bool decodeMp3(const uint8_t *data, size_t size, std::vector<int16_t> &pcm, unsigned &channels, unsigned &rate)
{
	ma_decoder_config cfg = ma_decoder_config_init(ma_format_s16, 0, 0);
	cfg.encodingFormat = ma_encoding_format_mp3;
	ma_decoder d;
	if (ma_decoder_init_memory(data, size, &cfg, &d) != MA_SUCCESS)
		return false;
	channels = d.outputChannels;
	rate = d.outputSampleRate;
	std::vector<int16_t> chunk(4096 * channels);
	for (;;)
	{
		ma_uint64 got = 0;
		ma_result r = ma_decoder_read_pcm_frames(&d, chunk.data(), 4096, &got);
		pcm.insert(pcm.end(), chunk.begin(), chunk.begin() + got * channels);
		if (r != MA_SUCCESS || got < 4096)
			break;
	}
	ma_decoder_uninit(&d);
	return !pcm.empty();
}
#endif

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
	int64_t size(const std::string &path) override
	{
		auto it = m_files.find(norm(path));
		return it == m_files.end() ? -1 : static_cast<int64_t>(it->second.size);
	}
	bool readRange(const std::string &path, uint64_t offset, uint32_t length, std::vector<uint8_t> &out) override
	{
		auto it = m_files.find(norm(path));
		if (it == m_files.end() || offset + length > it->second.size)
			return false;
		FILE *f = fopen(it->second.archive.c_str(), "rb");
		if (!f)
			return false;
		out.resize(length);
		fseeko(f, static_cast<off_t>(it->second.offset + offset), SEEK_SET);
		bool ok = fread(out.data(), 1, out.size(), f) == out.size();
		fclose(f);
		return ok;
	}
	bool m_loose = false;
	/// names of the files in the archives that start with a prefix (normalised: lower case, '\\')
	std::vector<std::string> list(const std::string &prefix) const
	{
		std::vector<std::string> out;
		const std::string p = norm(prefix);
		for (auto it = m_files.lower_bound(p); it != m_files.end() && it->first.compare(0, p.size(), p) == 0; ++it)
			out.push_back(it->first);
		return out;
	}

private:
	std::map<std::string, Entry> m_files;
};
} // namespace

int main(int argc, char **argv)
{
	std::string game, lang, mod, manifest;
	std::vector<std::string> bigs;
	for (int i = 1; i < argc; ++i)
	{
		std::string a = argv[i];
		if (a == "--game" && i + 1 < argc)
			game = argv[++i];
		else if (a == "--big" && i + 1 < argc)
			bigs.push_back(argv[++i]);
		else if (a == "--lang" && i + 1 < argc)
			lang = argv[++i];
		else if (a == "--mod" && i + 1 < argc)
			mod = argv[++i];
		else
			manifest = a;
	}
	BigFiles files;
	std::string start = manifest;
	if (!bigs.empty())
	{
		for (const std::string &b : bigs)
			if (!files.mount(b))
				printf("cannot mount %s\n", b.c_str());
		if (!getenv("START"))
		{
			fprintf(stderr, "--big needs START=<the stream to load first>\n");
			return 2;
		}
		start = getenv("START");
	}
	else if (manifest.empty())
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
		Sage::selectGame(r.game);
		printf("data of %s\n", Sage::gameName(r.game));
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
	{
		files.m_loose = true;
		if (const char *g = getenv("GAME"))
		{
			if (strcasecmp(g, "uprising") == 0)
				Sage::selectGame(Sage::Game::Uprising);
			else if (strcasecmp(g, "cc3") == 0)
				Sage::selectGame(Sage::Game::TiberiumWars);
			else if (strcasecmp(g, "kw") == 0)
				Sage::selectGame(Sage::Game::KanesWrath);
			else if (strcasecmp(g, "cc4") == 0)
				Sage::selectGame(Sage::Game::TiberianTwilight);
			printf("data of %s\n", Sage::gameName(Sage::currentGame()));
		}
	}

	Sage::AssetDatabase db(files);
	if (!db.loadStream(start))
	{
		for (const std::string &m : db.messages())
			printf("%s\n", m.c_str());
		fprintf(stderr, "FAILED to load %s\n", start.c_str());
		return 1;
	}
	if (manifest.empty() && mod.empty())
		db.loadStream("data\\global.manifest"), db.loadStream("data\\audio.manifest"), db.loadStream("data\\locale.manifest");
	if (const char *also = getenv("ALSO"))   // ALSO=<manifest>[,<manifest>...]: more streams on top (e.g. static_l, worldbuilder)
	{
		std::string list(also);
		for (size_t s = 0; s < list.size();)
		{
			size_t e = list.find(',', s);
			if (e == std::string::npos)
				e = list.size();
			if (e > s && !db.loadStream(list.substr(s, e - s)))
				printf("cannot load %s\n", list.substr(s, e - s).c_str());
			s = e + 1;
		}
	}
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
	// (ALLTYPES=1: every type, not only those with 100 assets or more)
	for (auto &t : st.perType)
		if (t.second >= 100 || getenv("ALLTYPES"))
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
	// art: every W3DMesh / W3DContainer / W3DHierarchy must read back; MODEL=W3DContainer:NAME prints one model
	{
		size_t meshes = 0, meshFail = 0, containers = 0, contFail = 0, hier = 0, hierFail = 0, tex = 0, texFail = 0;
		std::map<std::string, int> shaders, decls;
		std::string err;
		for (const Sage::AssetStream *s : db.streams())
			for (size_t i = 0; i < s->getAssetCount(); ++i)
			{
				const Sage::Asset &a = s->getAsset(i);
				if (db.find(a.typeId, a.instanceId) != &a || a.size == 0)
					continue;
				if (!strncmp(a.name, "W3DMesh:", 8))
				{
					Sage::W3DMeshData m;
					++meshes;
					if (!Sage::readMesh(a, m, err))
					{
						if (meshFail++ < 5)
							printf("mesh: %s\n", err.c_str());
						continue;
					}
					shaders[m.shaderName]++;
					decls[m.declaration]++;
				}
				else if (!strncmp(a.name, "W3DContainer:", 13))
				{
					Sage::W3DContainerData c;
					++containers;
					if (!Sage::readContainer(a, c, err) && contFail++ < 5)
						printf("container: %s\n", err.c_str());
				}
				else if (!strncmp(a.name, "W3DHierarchy:", 13))
				{
					std::vector<Sage::W3DPivot> p;
					++hier;
					if (!Sage::readHierarchy(a, p, err) && hierFail++ < 5)
						printf("hierarchy: %s\n", err.c_str());
				}
				else if (!strncmp(a.name, "Texture:", 8))
				{
					const uint8_t *d;
					uint32_t n;
					++tex;
					if (!Sage::textureDDS(a, d, n) && texFail++ < 5)
						printf("texture without DDS: %s\n", a.name);
				}
			}
		printf("art: %zu meshes (%zu failed), %zu containers (%zu failed), %zu hierarchies (%zu failed), "
		       "%zu textures (%zu failed)\n", meshes, meshFail, containers, contFail, hier, hierFail, tex, texFail);
		for (auto &kv : shaders)
			printf("  shader %-32s %d\n", kv.first.c_str(), kv.second);
		if (getenv("DECLS"))
			for (auto &kv : decls)
				printf("  decl %-60s %d\n", kv.first.c_str(), kv.second);
	}
	{   // every W3DAnimation must decompress; ANIM=W3DAnimation:NAME prints frames 0, 10, 37 of each channel
		size_t anims = 0, animFail = 0;
		std::string err;
		const char *one = getenv("ANIM");
		for (const Sage::AssetStream *s : db.streams())
			for (size_t i = 0; i < s->getAssetCount(); ++i)
			{
				const Sage::Asset &a = s->getAsset(i);
				if (db.find(a.typeId, a.instanceId) != &a || a.size == 0 || strncmp(a.name, "W3DAnimation:", 13))
					continue;
				Sage::W3DAnimationData an;
				++anims;
				if (!Sage::readAnimation(a, an, err))
				{
					if (animFail++ < 5)
						printf("animation: %s\n", err.c_str());
					continue;
				}
				if (one && !strcmp(one, a.name))
				{
					printf("%s: %u frames at %u/s, hierarchy %s, %zu channels\n", a.name, an.frameCount, an.frameRate,
					       an.hierarchy ? an.hierarchy->name : "-", an.channels.size());
					for (const Sage::W3DAnimChannel &c : an.channels)
						for (unsigned f : {0u, 10u, 37u})
							if (f < an.frameCount)
							{
								printf("  pivot %u type %d frame %u:", c.pivot, (int)c.type, f);
								for (unsigned j = 0; j < c.vectorLen; ++j)
									printf(" %.4f", c.values[f * c.vectorLen + j]);
								printf("\n");
							}
				}
			}
		printf("animations: %zu (%zu failed)\n", anims, animFail);
	}
	if (const char *list = getenv("LIST"))   // LIST=Type[:prefix]: names and sources of the assets of a type (LISTMAX=n: at most n, 200)
	{
		const unsigned most = getenv("LISTMAX") ? (unsigned)atoi(getenv("LISTMAX")) : 200u;
		std::string type = list, prefix;
		const size_t colon = type.find(':');
		if (colon != std::string::npos)
		{
			prefix = type.substr(colon + 1);
			type = type.substr(0, colon);
		}
		unsigned n = 0;
		for (const Sage::Asset *a : db.all(Sage::hash(type.c_str())))
		{
			const char *name = strchr(a->name, ':') ? strchr(a->name, ':') + 1 : a->name;
			if (!prefix.empty() && strncasecmp(name, prefix.c_str(), prefix.size()) != 0)
				continue;
			printf("%s  %u bytes  %s\n", a->name, a->size, a->source ? a->source : "");
			if (++n >= most)
				break;
		}
	}
#ifdef STREAM_TEST_MP3
	Sage::setMpegDecoder(&decodeMp3);
#endif
	if (const char *names = getenv("AUDIO"))   // AUDIO=AudioFile[,AudioFile...]: decoded into <name>.wav
	{
		std::string all = names;
		size_t p = 0;
		while (p <= all.size())
		{
			size_t e = all.find(',', p);
			if (e == std::string::npos)
				e = all.size();
			const std::string name = all.substr(p, e - p);
			p = e + 1;
			const Sage::Asset *a = db.find("AudioFile", name.c_str());
			if (!a)
			{
				printf("AudioFile:%s not found\n", name.c_str());
				continue;
			}
			Sage::DecodedAudio out;
			std::string error;
			if (!Sage::decodeAudioFile(*a, files, out, error))
			{
				printf("%s: %s (%s)\n", name.c_str(), error.c_str(), Sage::audioDataPath(*a).c_str());
				continue;
			}
			std::vector<uint8_t> wav;
			Sage::makeWav(out, wav);
			FILE *f = fopen((name + ".wav").c_str(), "wb");
			if (f)
			{
				fwrite(wav.data(), 1, wav.size(), f);
				fclose(f);
			}
			printf("%s: %s, %u ch, %u Hz, %zu samples -> %s.wav\n", name.c_str(), out.codec, out.channels, out.sampleRate,
			       out.pcm.size() / out.channels, name.c_str());
		}
	}
	if (getenv("AUDIOALL"))   // AUDIOALL=1: every AudioFile decoded; counts by codec, the failures
	{
		std::map<std::string, std::pair<unsigned, unsigned>> byCodec;   // ok, failed
		std::map<std::string, unsigned> errors;
		double seconds = 0;
		unsigned shown = 0;
		const auto t0 = std::chrono::steady_clock::now();
		for (const Sage::Asset *a : db.all(Sage::hash("AudioFile")))
		{
			Sage::DecodedAudio out;
			std::string error;
			const bool ok = Sage::decodeAudioFile(*a, files, out, error);
			std::pair<unsigned, unsigned> &c = byCodec[out.codec[0] ? out.codec : "?"];
			(ok ? c.first : c.second)++;
			if (ok)
				seconds += double(out.pcm.size() / out.channels) / out.sampleRate;
			else
			{
				++errors[error];
				if (shown++ < 20)
					printf("  %s: %s\n", a->name, error.c_str());
			}
		}
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		for (auto &c : byCodec)
			printf("%-10s %6u decoded, %u failed\n", c.first.c_str(), c.second.first, c.second.second);
		for (auto &e : errors)
			printf("  %5u x %s\n", e.second, e.first.c_str());
		printf("%.0f s of sound decoded in %.0f ms\n", seconds, ms);
	}
	if (const char *ev = getenv("AUDIOEVENT"))   // AUDIOEVENT=Name: the engine definition of an AudioEvent / Multisound
	{
		const Sage::Asset *a = db.find("AudioEvent", ev);
		if (!a)
			a = db.find("Multisound", ev);
		printf("%s", a ? Sage::audioEventIni(*a).c_str() : "not found\n");
	}
	if (getenv("AUDIODUMP"))   // AUDIODUMP=1: every audio event's engine definition (comparing two builds)
		for (const char *type : {"AudioEvent", "Multisound", "AmbientStream"})
			for (const Sage::Asset *a : db.all(Sage::hash(type)))
				printf("== %s\n%s", a->name, Sage::audioEventIni(*db.find(a->typeId, a->instanceId)).c_str());
	if (getenv("AUDIOEVENTS"))   // AUDIOEVENTS=1: how many audio events have a definition
	{
		unsigned ok = 0, empty = 0;
		for (const char *type : {"AudioEvent", "Multisound"})
			for (const Sage::Asset *a : db.all(Sage::hash(type)))
				(Sage::audioEventIni(*a).empty() ? empty : ok)++;
		printf("audio events: %u written, %u without sounds\n", ok, empty);
	}
	if (getenv("GAMEDATA"))   // GAMEDATA=1: the factions, colours, multiplayer settings, protocols, ranks, AIData, mouse,
	{                         // camera and unit AI settings as the engine gets them (Red Alert 3 mode)
		Sage::GameDataIni gd;
		std::string ptIni, gdIni;
		const bool iniFactions = Sage::currentGame() == Sage::Game::TiberiumWars || Sage::currentGame() == Sage::Game::KanesWrath;
		if (iniFactions)
		{
			// (Command & Conquer 3, Kane's Wrath: the factions are in an INI file, RefPack-compressed; 1.1.5: the camera in
			// gamedata.ini's GameData block)
			if (!Sage::readGameIni(files, "data\\ini\\playertemplate.ini", ptIni))
				printf("note: no data\\ini\\playertemplate.ini\n");
			std::string text;
			if (Sage::readGameIni(files, "data\\ini\\default\\gamedata.ini", text))
				gdIni = text + "\n";
			if (Sage::readGameIni(files, "data\\ini\\gamedata.ini", text))
				gdIni += text;
		}
		Sage::writeGameDataIni(db, [&](const char *type, uint32_t id) { return db.find(Sage::hash(type), id); }, gd,
		                       iniFactions ? &ptIni : nullptr, iniFactions ? &gdIni : nullptr);
		printf("%s%s%s%s%s%s", gd.multiplayer.c_str(), gd.sciences.c_str(), gd.ranks.c_str(), gd.playerTemplates.c_str(),
		       gd.aiData.c_str(), gd.mouse.c_str());
		const Sage::GameDataIni::Camera &c = gd.camera;
		printf("camera %d: %g %g %g %g %g %g, shake %g %g %g %g %g %g, %g %g\n", c.valid, c.minHeight, c.maxHeight, c.pitch, c.yaw,
		       c.scrollAmountCutoff, c.adjustSpeed, c.shake[0], c.shake[1], c.shake[2], c.shake[3], c.shake[4], c.shake[5],
		       c.maxShakeIntensity, c.maxShakeRange);
		const Sage::GameDataIni::UnitAI &u = gd.unitAI;
		printf("unit AI %d: %g %g %g %g\n", u.valid, u.minLowEnergyProductionSpeed, u.maxLowEnergyProductionSpeed,
		       u.lowEnergyPenaltyModifier, u.sellPercentage);
		for (const std::string &b : gd.startingBuildings)
			printf("starting building: %s\n", b.c_str());
		for (const std::string &b : gd.spellBooks)
			printf("spell book: %s\n", b.c_str());
		for (const std::string &n : gd.notes)
			printf("note: %s\n", n.c_str());
	}
	if (getenv("EVA"))   // EVA=1 (1.1.5): the announcements as the engine gets them (EvaEvent assets; Command & Conquer 3's and
	{                    // Kane's Wrath's data\ini\eva.ini), whether each sound is in the data
		std::vector<std::string> notes;
		std::vector<Sage::EvaEventData> events =
			Sage::readEvaEvents(db, [&](const char *type, uint32_t id) { return db.find(Sage::hash(type), id); }, &notes);
		const bool iniGame = Sage::currentGame() == Sage::Game::TiberiumWars || Sage::currentGame() == Sage::Game::KanesWrath;
		if (iniGame && events.empty())
		{
			std::string defaults, text;
			Sage::readGameIni(files, "data\\ini\\default\\eva.ini", defaults);
			if (!Sage::readGameIni(files, "data\\ini\\eva.ini", text))
				printf("note: no data\\ini\\eva.ini\n");
			events = Sage::readEvaIni(defaults, text, &notes);
		}
		unsigned sides = 0, missing = 0;
		for (const Sage::EvaEventData &e : events)
		{
			printf("eva %s%s: priority %d, between %g s, expires %g s, quiet %g s, wait %g s,", e.name.c_str(),
			       e.predefined ? " (predefined)" : "", e.priority, e.timeBetween, e.expiration, e.quiet, e.wait);
			for (const auto &ss : e.sideSounds)
			{
				const bool known = db.find("AudioEvent", ss.second.c_str()) || db.find("Multisound", ss.second.c_str());
				printf(" %s=%s%s", ss.first.c_str(), ss.second.c_str(), known ? "" : "(missing)");
				++sides;
				missing += !known;
			}
			for (const std::string &b : e.blocks)
				printf(" blocks %s", b.c_str());
			printf("\n");
		}
		for (const std::string &n : notes)
			printf("note: %s\n", n.c_str());
		printf("eva: %u announcements, %u sounds by side, %u not in the data\n", (unsigned)events.size(), sides, missing);
	}
	if (const char *dc = getenv("DRAWCHECK"))   // DRAWCHECK=all|<side>[,<side>...] (multi-game 2.x): what the models of every
	{                                            // object with a build cost need (tools/sage/drawcheck.py offline)
		// one line per object: "drawcheck <name> <side> unit|structure draws <n>", then per draw module "  draw <k>: default
		// <container|NONE|NO STATE>", "  mesh <name> <effect>[/<technique>] [missing texture <constant> ...]", "  anim
		// <name> <ok|MISSING|BAD: ...|SKELETON: ...>"; a mesh that cannot be read: "  mesh <name> BAD: <error>"
		std::set<std::string> want;
		for (std::string rest = dc; !rest.empty();)
		{
			const size_t comma = rest.find(',');
			std::string w = rest.substr(0, comma);
			for (char &ch : w)
				ch = (char)toupper((unsigned char)ch);
			want.insert(w);
			rest = comma == std::string::npos ? std::string() : rest.substr(comma + 1);
		}
		const bool all = want.count("ALL") != 0;
		std::string err;
		std::map<const Sage::Asset *, std::vector<uint32_t>> pivots;   // a hierarchy's pivot names (hashes)
		auto pivotNames = [&](const Sage::Asset *h) -> const std::vector<uint32_t> &
		{
			auto it = pivots.find(h);
			if (it != pivots.end())
				return it->second;
			std::vector<Sage::W3DPivot> pv;
			std::string e;
			std::vector<uint32_t> names;
			if (h && Sage::readHierarchy(*h, pv, e))
				for (const Sage::W3DPivot &p : pv)
					names.push_back(p.name);
			return pivots[h] = names;
		};
		auto pivotCount = [&](const Sage::Asset *h) { return pivotNames(h).size(); };
		auto defaultState = [](const Sage::TokenObject &st)
		{
			if (st.isStructure())
			{
				std::string c = st.getString("ConditionsYes");
				for (char &ch : c)
					ch = (char)toupper((unsigned char)ch);
				const size_t a = c.find_first_not_of(" \t"), b = c.find_last_not_of(" \t");
				c = a == std::string::npos ? std::string() : c.substr(a, b - a + 1);
				return c.empty() || c == "NONE";
			}
			for (uint32_t w : st.getFlags("ConditionsYes", Sage::ModelConditionWords))
				if (w)
					return false;
			return true;
		};
		auto refOf = [&](const Sage::TokenObject &o, const char *field, const char *type) -> const Sage::Asset *
		{
			if (const Sage::Asset *a = o.getRef(field))
				return a;
			const uint32_t h = o.getU32(field);
			return h ? db.find(Sage::hash(type), h) : nullptr;
		};
		unsigned objects = 0, noModel = 0;
		for (const Sage::Asset *listed : db.all(Sage::hash("GameObject")))
		{
			const Sage::Asset *go = db.find(listed->typeId, listed->instanceId);
			if (!go || go != listed || !go->data)
				continue;
			const Sage::ObjectSummary sum =
				Sage::objectSummary(*go, [&](const char *type, uint32_t id) { return db.find(Sage::hash(type), id); });
			std::string side = sum.side;
			for (char &ch : side)
				ch = (char)toupper((unsigned char)ch);
			// (Tiberian Twilight's units cost command points; Red Alert 3's powers' bombers have some too, not built)
			const bool built = sum.cost > 0 || (sum.commandPoints > 0 && Sage::currentGame() == Sage::Game::TiberianTwilight);
			if (!built || (!all && !want.count(side)))
				continue;
			++objects;
			const Sage::TokenObject root = Sage::TokenObject::root(*go);
			const std::vector<Sage::TokenObject> draws = root.list("Draws");
			printf("drawcheck %s %s %s draws %zu\n", go->instanceName(), sum.side.empty() ? "-" : sum.side.c_str(),
			       sum.structure ? "structure" : "unit", draws.size());
			bool anyModel = false;
			for (size_t k = 0; k < draws.size(); ++k)
			{
				const Sage::TokenObject &d = draws[k];
				const Sage::Asset *container = nullptr;
				bool haveDefault = false;
				std::set<const Sage::Asset *> skeletons;   // the hierarchies of all its states' models
				for (const Sage::TokenObject &st : d.list("ModelConditionState"))
				{
					Sage::TokenObject model = st.object("Model");
					if (!model.valid() && st.isStructure())
					{
						const std::vector<Sage::TokenObject> l = st.list("Model");
						if (!l.empty())
							model = l[0];
					}
					const Sage::Asset *sc = model.valid() ? refOf(model, "Name", "W3DContainer") : nullptr;
					Sage::W3DContainerData scd;
					if (sc && Sage::readContainer(*sc, scd, err) && scd.hierarchy)
						skeletons.insert(scd.hierarchy);
					if (haveDefault || !defaultState(st))
						continue;
					container = sc;
					haveDefault = true;
				}
				printf("  draw %zu: default %s\n", k, container ? container->name : haveDefault ? "NONE" : "NO STATE");
				if (!container)
					continue;
				Sage::W3DContainerData c;
				if (strncmp(container->name, "W3DMesh:", 8) == 0)
				{
					// a model that is a single mesh (as RA3Render::loadModel draws it)
					Sage::W3DSubObject so;
					so.id = container->instanceName();
					so.object = container;
					c.subObjects.push_back(so);
				}
				else if (!Sage::readContainer(*container, c, err))
				{
					printf("  container BAD: %s\n", err.c_str());
					continue;
				}
				anyModel = true;
				const size_t modelPivots = pivotCount(c.hierarchy);
				for (const Sage::W3DSubObject &so : c.subObjects)
				{
					if (!so.object)
					{
						printf("  mesh %s MISSING\n", so.id.c_str());
						continue;
					}
					if (strncmp(so.object->name, "W3DMesh:", 8) != 0)
						continue;
					Sage::W3DMeshData m;
					if (!Sage::readMesh(*so.object, m, err))
					{
						printf("  mesh %s BAD: %s\n", so.object->name, err.c_str());
						continue;
					}
					printf("  mesh %s %s/%s", so.object->name, m.shaderName.c_str(), m.techniqueName.c_str());
					for (const Sage::ShaderConstant &sc : m.constants)
						if (sc.kind == Sage::ShaderConstant::TEXTURE && !sc.texture)
							printf(" missing texture %s", sc.name.c_str());
					printf("\n");
				}
				std::set<const Sage::Asset *> seen;
				for (const Sage::TokenObject &st : d.list("AnimationState"))
					for (const Sage::TokenObject &an : st.list("Animation"))
					{
						const Sage::Asset *aa = refOf(an, "AnimationName", "W3DAnimation");
						if (!aa)
						{
							const uint32_t h = an.getId("AnimationName");
							if (h)
								printf("  anim #%08X MISSING\n", h);
							continue;
						}
						if (!seen.insert(aa).second)
							continue;
						Sage::W3DAnimationData ad;
						if (!Sage::readAnimation(*aa, ad, err))
						{
							printf("  anim %s BAD: %s\n", aa->name, err.c_str());
							continue;
						}
						unsigned top = 0;
						for (const Sage::W3DAnimChannel &ch : ad.channels)
							top = std::max(top, ch.pivot);
						// (another skeleton than the default model's: as RA3Render::canPlay, played when the model has every pivot
						// it moves, the root left out, by name)
						if (ad.hierarchy && c.hierarchy && ad.hierarchy != c.hierarchy)
						{
							const std::vector<uint32_t> &an = pivotNames(ad.hierarchy), &mn = pivotNames(c.hierarchy);
							std::set<unsigned> used;
							for (const Sage::W3DAnimChannel &ch : ad.channels)
								if (ch.pivot > 0)
									used.insert(ch.pivot);
							unsigned named = 0;
							for (unsigned u : used)
								named += u < an.size() && std::find(mn.begin() + 1, mn.end(), an[u]) != mn.end();
							if (named == used.size())
								printf("  anim %s ok by name: %s (%zu pivots) on %s (%zu)\n", aa->name, ad.hierarchy->name,
								       pivotCount(ad.hierarchy), c.hierarchy->name, modelPivots);
							else
								printf("  anim %s SKELETON: %s (%zu pivots, %u used) on %s (%zu), %u of %zu animated pivots by name%s\n",
								       aa->name, ad.hierarchy->name, pivotCount(ad.hierarchy), top + 1, c.hierarchy->name, modelPivots,
								       named, used.size(), skeletons.count(ad.hierarchy) ? " (another state's model)" : "");
						}
						else
							printf("  anim %s ok\n", aa->name);
					}
			}
			noModel += !anyModel;
		}
		printf("drawcheck: %u objects with a build cost, %u without a model\n", objects, noModel);
	}
	if (getenv("ONDEMAND"))   // ONDEMAND=1: every OnDemandTexture's DDS file; ONDEMAND=<name> also writes <name>.dds
	{
		unsigned ok = 0, failed = 0;
		std::map<std::string, unsigned> formats;
		for (const Sage::Asset *a : db.all(Sage::hash("OnDemandTexture")))
		{
			std::vector<uint8_t> dds;
			std::string error;
			if (!Sage::onDemandTextureDDS(*a, files, dds, error))
			{
				printf("  %s: %s\n", a->name, error.c_str());
				++failed;
				continue;
			}
			auto u32 = [&](size_t off) { uint32_t v; memcpy(&v, dds.data() + off, 4); return v; };
			char fmt[64];
			const uint32_t pf = u32(80), fourcc = u32(84);
			snprintf(fmt, sizeof(fmt), "%ux%u %s", u32(16), u32(12),
			         (pf & 4) ? std::string(reinterpret_cast<const char *>(&fourcc), 4).c_str() : (u32(88) == 32 ? "BGRA8" : "?"));
			++formats[fmt];
			++ok;
			if (strcasecmp(getenv("ONDEMAND"), a->instanceName()) == 0)
			{
				FILE *f = fopen((std::string(a->instanceName()) + ".dds").c_str(), "wb");
				if (f)
				{
					fwrite(dds.data(), 1, dds.size(), f);
					fclose(f);
				}
			}
		}
		for (auto &f : formats)
			printf("  %4u x %s\n", f.second, f.first.c_str());
		printf("OnDemandTexture: %u read, %u failed\n", ok, failed);
	}
	if (const char *maps = getenv("MAPS"))   // MAPS=<folder prefix>, e.g. data\maps\official: every map's own stream
	{
		std::set<std::string> folders;
		for (const std::string &f : files.list(maps))
		{
			const size_t slash = f.rfind('\\');
			const std::string leaf = f.substr(slash + 1);
			if (leaf == "map.manifest" || leaf == "map.version")
				folders.insert(f.substr(0, slash));
		}
		const size_t base = db.streamCount();
		unsigned loaded = 0, clean = 0, none = 0;
		// (0.6) SHADERS=1: the effects the maps' own meshes use (how many meshes, in how many maps)
		std::map<std::string, std::pair<unsigned, unsigned>> mapShaders;
		for (const std::string &folder : folders)
		{
			const size_t messages = db.messages().size();
			const auto t0 = std::chrono::steady_clock::now();
			if (!db.loadStream(folder + "\\map.manifest"))
			{
				printf("%-60s no stream\n", folder.c_str());
				for (size_t i = messages; i < db.messages().size(); ++i)
					printf("    %s\n", db.messages()[i].c_str());
				++none;
				continue;
			}
			db.resolveReferences();
			const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
			size_t assets = 0;
			std::string names;
			for (size_t i = base; i < db.streams().size(); ++i)
			{
				assets += db.streams()[i]->getAssetCount();
				names += " " + db.streams()[i]->getName().substr(db.streams()[i]->getName().rfind('\\') + 1);
			}
			const std::vector<std::string> un = db.unresolvedAfter(base);
			printf("%-60s %5zu assets, %3zu unresolved, %4.0f ms:%s\n", folder.c_str(), assets, un.size(), ms, names.c_str());
			for (size_t i = 0; i < un.size() && i < 5; ++i)
				printf("    %s\n", un[i].c_str());
			++loaded;
			clean += un.empty();
			if (getenv("SHADERS"))
			{
				std::set<std::string> here;
				for (size_t i = base; i < db.streams().size(); ++i)
					for (size_t k = 0; k < db.streams()[i]->getAssetCount(); ++k)
					{
						const Sage::Asset &a = db.streams()[i]->getAsset(k);
						if (a.typeId != Sage::hash("W3DMesh"))
							continue;
						Sage::W3DMeshData m;
						std::string err;
						if (!Sage::readMesh(*db.find(a.typeId, a.instanceId), m, err))
							continue;
						std::string fx = m.shaderName;
						for (char &c : fx)
							c = (char)tolower((unsigned char)c);
						++mapShaders[fx].first;
						here.insert(fx);
					}
				for (const std::string &fx : here)
					++mapShaders[fx].second;
			}
			db.unloadStreamsAfter(base);
		}
		printf("maps: %u with a stream (%u without unresolved references), %u without\n", loaded, clean, none);
		for (const auto &fx : mapShaders)
			printf("  map effect %-32s %6u meshes in %3u maps\n", fx.first.c_str(), fx.second.first, fx.second.second);
		Sage::AssetDatabase::Stats after = db.stats();
		printf("after unloading: %zu streams, %zu assets, %zu unresolved\n", after.streams, after.assets, after.unresolved);
	}
	if (getenv("IMPORTALL"))   // IMPORTALL=1: every GameObject through SageObjectImport, grouped by source folder
	{
		// the group: the first folder of the source path ("DATA:Allied/Units/x.xml" -> Allied)
		auto groupOf = [](const Sage::Asset &a) {
			std::string s = a.source ? a.source : "";
			const size_t colon = s.find(':');
			if (colon != std::string::npos)
				s = s.substr(colon + 1);
			while (!s.empty() && (s[0] == '/' || s[0] == '\\'))
				s.erase(0, 1);
			const size_t slash = s.find_first_of("/\\");
			return slash == std::string::npos ? std::string("(top)") : s.substr(0, slash);
		};
		// what was left out, without the weapon / object it was found in
		auto normal = [](std::string s) {
			if (s.compare(0, 7, "Weapon ") == 0 && s.find("(needs") != std::string::npos)
				return std::string("Weapon that needs an ability's status");
			if (s.compare(0, 7, "KindOf ") == 0)
				return s;
			const size_t c = s.rfind(": ");
			if (c != std::string::npos)
				s = s.substr(c + 2);
			return s;
		};
		struct Group { unsigned total = 0, imported = 0; std::map<std::string, unsigned> skipped, notes; };
		std::map<std::string, Group> groups;
		Group all;
		Sage::ImportOptions opt;
		opt.find = [&](const char *type, uint32_t id) { return db.find(Sage::hash(type), id); };
		opt.all = [&](const char *type)
		{
			std::vector<const Sage::Asset *> out;
			for (const Sage::Asset *x : db.all(Sage::hash(type)))
				out.push_back(db.find(x->typeId, x->instanceId));
			return out;
		};
		const char *only = getenv("IMPORTGROUPS");   // e.g. Allied,Soviet,Japan,Neutral
		for (const Sage::Asset *a : db.all(Sage::hash("GameObject")))
		{
			const std::string g = groupOf(*a);
			if (only && ("," + std::string(only) + ",").find("," + g + ",") == std::string::npos)
				continue;
			std::set<std::string> done;
			Sage::ImportResult r;
			Sage::importGameObject(*a, opt, done, r);
			// IMPORTWHO=<text>: the objects that left out something with that text in it (which objects have a module)
			if (const char *who = getenv("IMPORTWHO"))
				for (const std::string &s : r.skipped)
					if (s.find(who) != std::string::npos)
						printf("  who: %s: %s\n", a->instanceName(), s.c_str());
			for (Group *gr : {&groups[g], &all})
			{
				++gr->total;
				if (r.ok)
					++gr->imported;
				std::set<std::string> once;   // count each kind once per object
				for (const std::string &s : r.skipped)
					once.insert(normal(s));
				for (const std::string &s : once)
					++gr->skipped[s];
				for (const std::string &s : r.notes)
					if (!r.ok)
						++gr->notes[normal(s)];
			}
		}
		auto print = [](const char *name, const Group &gr, unsigned top) {
			printf("== %s: %u objects, %u imported\n", name, gr.total, gr.imported);
			std::vector<std::pair<unsigned, std::string>> v;
			for (const auto &kv : gr.skipped)
				v.push_back({kv.second, kv.first});
			std::sort(v.rbegin(), v.rend());
			for (size_t i = 0; i < v.size() && i < top; ++i)
				printf("  %5u  %s\n", v[i].first, v[i].second.c_str());
			for (const auto &kv : gr.notes)
				printf("  not imported %5u  %s\n", kv.second, kv.first.c_str());
		};
		for (const auto &kv : groups)
			print(kv.first.c_str(), kv.second, 12);
		print("ALL", all, 400);
	}
	if (const char *imp = getenv("IMPORT"))   // IMPORT=GameObjectName: the engine definitions SageObjectImport writes
	{
		const Sage::Asset *a = db.find("GameObject", imp);
		if (!a)
			printf("GameObject:%s not found\n", imp);
		else
		{
			Sage::ImportOptions opt;
			opt.find = [&](const char *type, uint32_t id) { return db.find(Sage::hash(type), id); };
			opt.all = [&](const char *type)
			{
				std::vector<const Sage::Asset *> out;
				for (const Sage::Asset *x : db.all(Sage::hash(type)))
					out.push_back(db.find(x->typeId, x->instanceId));
				return out;
			};
			std::set<std::string> done;
			Sage::ImportResult r;
			Sage::importGameObject(*a, opt, done, r);
			printf("%s%s%s%s%s%s%s%s%s", r.upgradeIni.c_str(), r.fxListIni.c_str(), r.objectIni.c_str(), r.weaponIni.c_str(), r.projectileIni.c_str(),
			       r.createdIni.c_str(), r.oclIni.c_str(), r.armorIni.c_str(), r.locomotorIni.c_str());
			for (const std::string &s : r.skipped)
				printf("skipped: %s\n", s.c_str());
			for (const std::string &s : r.notes)
				printf("note: %s\n", s.c_str());
		}
	}
	if (getenv("IMPORTDUMP"))   // IMPORTDUMP=1: every GameObject's engine definitions in full, in asset order (comparing two builds)
	{
		Sage::ImportOptions opt;
		opt.find = [&](const char *type, uint32_t id) { return db.find(Sage::hash(type), id); };
		if (getenv("IMPORTSCIENCE"))   // (IMPORTSCIENCE=1: as if the engine had every science: the protocols' powers)
			opt.knowsScience = [](const char *) { return true; };
		opt.all = [&](const char *type)
		{
			std::vector<const Sage::Asset *> out;
			for (const Sage::Asset *x : db.all(Sage::hash(type)))
				out.push_back(db.find(x->typeId, x->instanceId));
			return out;
		};
		for (const Sage::Asset *a : db.all(Sage::hash("GameObject")))
		{
			std::set<std::string> done;
			Sage::ImportResult r;
			Sage::importGameObject(*a, opt, done, r);
			printf("==== %s %s\n", a->instanceName(), r.ok ? "ok" : "not imported");
			printf("%s%s%s%s%s%s%s%s%s%s%s", r.upgradeIni.c_str(), r.fxListIni.c_str(), r.objectIni.c_str(), r.weaponIni.c_str(),
			       r.projectileIni.c_str(), r.createdIni.c_str(), r.oclIni.c_str(), r.armorIni.c_str(), r.locomotorIni.c_str(),
			       r.specialPowerIni.c_str(), r.commandIni.c_str());
			for (const std::string &s : r.skipped)
				printf("skipped: %s\n", s.c_str());
			for (const std::string &s : r.notes)
				printf("note: %s\n", s.c_str());
		}
	}
	if (const char *xmlOut = getenv("XMLDUMP"))   // XMLDUMP=<out.xml>: every asset of the game's structure layout as XML
	{
		const Sage::XmlLayout *layout = Sage::structLayout();
		if (!layout)
		{
			fprintf(stderr, "XMLDUMP: %s has no structure layout\n", Sage::gameName(Sage::currentGame()));
			return 1;
		}
		std::unordered_map<uint32_t, const char *> names;
		std::set<uint32_t> types;
		for (const Sage::AssetStream *s : db.streams())
			for (size_t i = 0; i < s->getAssetCount(); ++i)
			{
				const Sage::Asset &a = s->getAsset(i);
				names.emplace(a.instanceId, a.instanceName());
				types.insert(a.typeId);
			}
		const Sage::XmlView::Names nameOf = [&names](uint32_t id) -> const char * {
			auto it = names.find(id);
			return it == names.end() ? nullptr : it->second;
		};
		std::string out = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<XmlDump>\n";
		size_t count = 0, noData = 0, warnings = 0, otherTypes = 0;
		for (uint32_t t : types)
		{
			if (!layout->typeByHash(t))
			{
				++otherTypes;
				continue;
			}
			for (const Sage::Asset *listed : db.all(t))
			{
				const Sage::Asset *a = db.find(listed->typeId, listed->instanceId);
				Sage::XmlView v = Sage::XmlView::of(a, *layout);
				if (!v.valid())
				{
					++noData;
					continue;
				}
				std::vector<std::string> w;
				v.dump(out, nameOf, &w);
				for (const std::string &s : w)
					fprintf(stderr, "warning: %s: %s\n", a->name, s.c_str());
				warnings += w.size();
				++count;
			}
		}
		out += "</XmlDump>\n";
		FILE *f = fopen(xmlOut, "wb");
		if (!f)
			return 1;
		fwrite(out.data(), 1, out.size(), f);
		fclose(f);
		printf("XMLDUMP: %zu assets (%zu without data), %zu warnings, %zu types not in the layout -> %s\n", count, noData,
		       warnings, otherTypes, xmlOut);
	}
	if (getenv("FACTSDUMP"))   // FACTSDUMP=1: unitFacts / armorFacts / attributeModifierFacts and the veterancy levels of all
	{                          // (comparing two builds)
		Sage::ImportOptions opt;
		opt.find = [&](const char *type, uint32_t id) { return db.find(Sage::hash(type), id); };
		opt.all = [&](const char *type)
		{
			std::vector<const Sage::Asset *> out;
			for (const Sage::Asset *x : db.all(Sage::hash(type)))
				out.push_back(db.find(x->typeId, x->instanceId));
			return out;
		};
		std::vector<const Sage::Asset *> armors;
		for (const Sage::Asset *a : db.all(Sage::hash("GameObject")))
			printf("unit %s\n", Sage::unitFacts(*db.find(a->typeId, a->instanceId), opt, armors).c_str());
		for (const Sage::Asset *a : armors)
			printf("armor %s\n", Sage::armorFacts(*a).c_str());
		for (const Sage::Asset *a : db.all(Sage::hash("AttributeModifier")))
			printf("modifier %s\n", Sage::attributeModifierFacts(*db.find(a->typeId, a->instanceId)).c_str());
		for (const Sage::Asset *a : db.all(Sage::hash("ExperienceLevelTemplate")))
		{
			Sage::ExperienceLevelData e;
			if (!Sage::readExperienceLevel(*db.find(a->typeId, a->instanceId), e))
			{
				printf("level %s: not read\n", a->instanceName());
				continue;
			}
			printf("level %s: rank %d, required %d, award %d, upgrades", a->instanceName(), e.rank, e.requiredExperience, e.experienceAward);
			for (uint32_t u : e.upgrades)
				printf(" %08X", u);
			printf(", targets");
			for (uint32_t u : e.targets)
				printf(" %08X", u);
			printf(", modifiers");
			for (uint32_t u : e.modifiers)
				printf(" %08X", u);
			printf("\n");
		}
	}
	if (const char *dump = getenv("DUMPASSET"))   // DUMPASSET=Type:Name[,Type:Name...] -> <Type>_<Name>.asset (decode_raw.py)
	{
		std::string list(dump);
		for (size_t s = 0; s <= list.size();)
		{
			size_t e = list.find(',', s);
			if (e == std::string::npos)
				e = list.size();
			std::string one = list.substr(s, e - s);
			s = e + 1;
			if (one.empty())
				continue;
			const Sage::Asset *a = db.find(one.substr(0, one.find(':')).c_str(), one.substr(one.find(':') + 1).c_str());
			if (!a || a->size == 0)
			{
				printf("%s: not found\n", one.c_str());
				continue;
			}
			// text header: name, then "refs N" lines "typeId instanceId", "relo N" offsets, then "data SIZE\n" + raw bytes
			std::string file = one;
			for (char &c : file)
				if (c == ':' || c == '/' || c == '\\')
					c = '_';
			FILE *f = fopen((file + ".asset").c_str(), "wb");
			fprintf(f, "%s\nrefs %u\n", a->name, a->refCount);
			for (uint32_t k = 0; k < a->refCount; ++k)
				fprintf(f, "%u %u\n", a->refs[k].typeId, a->refs[k].instanceId);
			fprintf(f, "relo %u\n", a->relocationCount);
			for (uint32_t k = 0; k < a->relocationCount; ++k)
				fprintf(f, "%u\n", a->relocations[k]);
			fprintf(f, "data %u\n", a->size);
			fwrite(a->data, 1, a->size, f);
			fclose(f);
			printf("%s: %u bytes -> %s.asset\n", a->name, a->size, file.c_str());
		}
	}
	if (const char *dump = getenv("DUMPMESH"))   // DUMPMESH=W3DMesh:NAME writes its positions to mesh.txt
	{
		std::string mm(dump);
		const Sage::Asset *a = db.find(mm.substr(0, mm.find(':')).c_str(), mm.substr(mm.find(':') + 1).c_str());
		Sage::W3DMeshData m;
		std::string err;
		if (a && Sage::readMesh(*a, m, err))
		{
			FILE *f = fopen("mesh.txt", "w");
			const Sage::VertexElement *bi = m.element('i');
			for (unsigned v = 0; v < m.vertexCount; ++v)
			{
				float p[3];
				memcpy(p, m.vertices + v * m.stride, 12);
				fprintf(f, "%f %f %f %d\n", p[0], p[1], p[2], bi ? (int)m.palette[m.vertices[v * m.stride + bi->offset]] : -1);
			}
			fclose(f);
		}
	}
	if (getenv("MESHCHECK"))   // MESHCHECK=1 (0.6): every W3DMesh through readMesh; the failures, the vertex element kinds
	{
		std::map<std::string, unsigned> kinds, failures, effects;
		unsigned ok = 0, failed = 0;
		for (const Sage::Asset *a : db.all(Sage::hash("W3DMesh")))
		{
			Sage::W3DMeshData m;
			std::string err;
			if (!Sage::readMesh(*db.find(a->typeId, a->instanceId), m, err))
			{
				++failed;
				if (failures.size() < 20)
					++failures[err];
				continue;
			}
			++ok;
			std::string fx = m.shaderName;
			for (char &c : fx)
				c = (char)tolower((unsigned char)c);
			++effects[fx];
			std::string d;
			for (const Sage::VertexElement &e : m.elements)
			{
				static const char *const K[] = {"f32", "u8n", "u8", "bgra"};
				d = std::string(1, e.usage) + std::to_string(e.count) + K[e.kind];
				++kinds[d];
			}
		}
		printf("MESHCHECK: %u meshes read, %u not\n", ok, failed);
		for (const auto &f : failures)
			printf("  not read: %s\n", f.first.c_str());
		for (const auto &k : kinds)
			printf("  element %s: %u\n", k.first.c_str(), k.second);
		for (const auto &k : effects)
			printf("  effect %s: %u\n", k.first.c_str(), k.second);
	}
	if (const char *model = getenv("MODEL"))
	{
		std::string mm(model);
		const Sage::Asset *a = db.find(mm.substr(0, mm.find(':')).c_str(), mm.substr(mm.find(':') + 1).c_str());
		Sage::W3DContainerData c;
		std::string err;
		if (!a || !Sage::readContainer(*a, c, err))
			printf("%s: %s\n", model, a ? err.c_str() : "not found");
		else
		{
			std::vector<Sage::W3DPivot> piv;
			if (c.hierarchy)
				Sage::readHierarchy(*c.hierarchy, piv, err);
			printf("%s: hierarchy %s (%zu pivots), %zu sub-objects\n", model, c.hierarchy ? c.hierarchy->name : "-",
			       piv.size(), c.subObjects.size());
			for (size_t k = 0; k < piv.size(); ++k)
				printf("  pivot %2zu parent %3d t %8.3f %8.3f %8.3f q %6.3f %6.3f %6.3f %6.3f fix %.2f %.2f %.2f %.2f / %.2f %.2f %.2f %.2f\n",
				       k, piv[k].parent, piv[k].translation[0], piv[k].translation[1], piv[k].translation[2],
				       piv[k].rotation[0], piv[k].rotation[1], piv[k].rotation[2], piv[k].rotation[3], piv[k].fixup[0],
				       piv[k].fixup[1], piv[k].fixup[2], piv[k].fixup[3], piv[k].fixup[12], piv[k].fixup[13],
				       piv[k].fixup[14], piv[k].fixup[15]);
			for (const Sage::W3DSubObject &s : c.subObjects)
			{
				printf("  sub %-28s bone %3u -> %s\n", s.id.c_str(), s.bone, s.object ? s.object->name : "(missing)");
				Sage::W3DMeshData m;
				if (s.object && !strncmp(s.object->name, "W3DMesh:", 8) && Sage::readMesh(*s.object, m, err))
				{
					printf("      %u vertices x %u bytes, %zu triangles, palette %zu, shader %s/%s#%u, decl %s\n",
					       m.vertexCount, m.stride, m.indices.size() / 3, m.palette.size(), m.shaderName.c_str(),
					       m.techniqueName.c_str(), m.techniqueIndex, m.declaration.c_str());
					if (!m.palette.empty())
						printf("      palette: %u %u %u ...\n", m.palette[0], m.palette.size() > 1 ? m.palette[1] : 0,
						       m.palette.size() > 2 ? m.palette[2] : 0);
					float p[3];
					memcpy(p, m.vertices, 12);
					printf("      first vertex %.3f %.3f %.3f  bounds %.1f %.1f %.1f .. %.1f %.1f %.1f\n", p[0], p[1], p[2],
					       m.boundsMin[0], m.boundsMin[1], m.boundsMin[2], m.boundsMax[0], m.boundsMax[1], m.boundsMax[2]);
					for (const Sage::ShaderConstant &k : m.constants)
					{
						if (k.kind == Sage::ShaderConstant::TEXTURE)
							printf("      %s = %s\n", k.name.c_str(), k.texture ? k.texture->name : "(missing)");
						else if (k.kind == Sage::ShaderConstant::FLOAT)
							printf("      %s = %g %g %g %g (%u)\n", k.name.c_str(), k.values[0], k.values[1], k.values[2],
							       k.values[3], k.count);
						else
							printf("      %s = %d\n", k.name.c_str(), k.kind == Sage::ShaderConstant::BOOL ? (int)k.boolValue : k.intValue);
					}
				}
			}
		}
	}
	// APT=<screen>[,<screen>...]: screens of the interface (Common/SageApt.h) as text; APT=all: every screen, a summary.
	// APTOUT=<folder>: also each screen's dump and files there (.apt .const .dat, and .ru: its geometry, each after a
	// line "== <n>"), for tools/sage/apt.py check. APTDIR=<folder>: screens of loose files too (EA's build output, as
	// Command & Conquer 3's come, Library::addFolder); APT=all is then every screen found there
	if (const char *screens = getenv("APT"))
	{
		const char *outDir = getenv("APTOUT");
		Sage::Apt::Screen::keepSources = outDir != nullptr;
		Sage::AssetDatabase uiDb(files);	// (a database of their own, as the game's interface will have)
		Sage::Apt::Library lib(uiDb);
		std::vector<std::string> names;
		const bool all = strcmp(screens, "all") == 0;
		const char *aptDir = getenv("APTDIR");
		if (aptDir)
			printf("apt: %zu screens of loose files under %s\n", lib.addFolder(aptDir), aptDir);
		if (all && aptDir)
			names = lib.folderScreens();
		else if (all)
		{
			for (const std::string &f : files.list("data\\aptui\\"))
			{
				const std::string n = f.substr(strlen("data\\aptui\\"));
				if (n.size() > 9 && n.compare(n.size() - 9, 9, ".manifest") == 0 && n.find('.') == n.size() - 9)
					names.push_back(n.substr(0, n.size() - 9));
			}
		}
		else
		{
			std::string list(screens);
			for (size_t s0 = 0; s0 <= list.size();)
			{
				size_t e = list.find(',', s0);
				if (e == std::string::npos)
					e = list.size();
				if (e > s0)
					names.push_back(list.substr(s0, e - s0));
				s0 = e + 1;
			}
		}
		size_t failed = 0, imports = 0, unresolved = 0, shapes = 0, noGeometry = 0, textured = 0, noAtlas = 0;
		std::map<std::string, size_t> kinds;
		std::vector<std::string> noAtlasExamples;
		for (const std::string &name : names)
		{
			const Sage::Apt::Screen *sc = lib.screen(name);
			if (!sc)
			{
				printf("FAILED %s: %s\n", name.c_str(), lib.lastError().c_str());
				++failed;
				continue;
			}
			const std::vector<std::string> dump = sc->dump();
			if (!all)
				for (const std::string &l : dump)
					printf("%s\n", l.c_str());
			if (outDir)
			{
				const std::string base = std::string(outDir) + "/" + name;
				auto write = [](const std::string &path, const void *data, size_t size) {
					FILE *f = fopen(path.c_str(), "wb");
					if (f)
					{
						fwrite(data, 1, size, f);
						fclose(f);
					}
				};
				std::string text;
				for (const std::string &l : dump)
					text += l + "\n";
				write(base + ".dump.txt", text.data(), text.size());
				write(base + ".apt", sc->movie.apt.data(), sc->movie.apt.size());
				write(base + ".const", sc->constFile.data(), sc->constFile.size());
				write(base + ".dat", sc->datText.data(), sc->datText.size());
				std::string ru;
				for (const auto &g : sc->geometryText)
					ru += "== " + std::to_string(g.first) + "\n" + g.second + "\n";
				write(base + ".ru", ru.data(), ru.size());
			}
			// what the screen uses: imports, geometry, the atlases of the textured parts
			const Sage::Apt::Movie &mv = sc->movie;
			for (const Sage::Apt::Import &imp : mv.imports)
			{
				++imports;
				const Sage::Apt::Screen *other = nullptr;
				uint32_t c = 0;
				if (!lib.resolve(*sc, imp.character, other, c))
					++unresolved;
			}
			for (size_t id = 1; id < mv.characters.size(); ++id)
			{
				static const char *const kindNames[] = {"empty", "shape", "edittext", "font", "button", "sprite", "sound",
				                                        "image", "morph", "movie", "statictext", "none", "video"};
				const Sage::Apt::Character &ch = mv.characters[id];
				kinds[ch.type < 13 ? kindNames[ch.type] : "other"]++;
				if (ch.type != Sage::Apt::CHARACTER_SHAPE)
					continue;
				++shapes;
				auto g = sc->geometry.find(ch.geometry);
				if (g == sc->geometry.end())
				{
					++noGeometry;
					continue;
				}
				for (const Sage::Apt::GeometryPart &part : g->second.parts)
				{
					if (part.kind != Sage::Apt::GeometryPart::TEXTURE)
						continue;
					++textured;
					// the image: here, or imported from another screen; its atlas there
					const Sage::Apt::Screen *owner = sc;
					uint32_t image = part.image;
					if (image < mv.characters.size() && mv.characters[image].type == Sage::Apt::CHARACTER_EMPTY)
						lib.resolve(*sc, part.image, owner, image);
					auto at = owner->atlasOf.find(image);
					if (at == owner->atlasOf.end() || owner->atlases.find(at->second) == owner->atlases.end())
					{
						++noAtlas;
						if (noAtlasExamples.size() < 12)
							noAtlasExamples.push_back(name + ":" + std::to_string(id) + "->" + std::to_string(part.image));
					}
				}
			}
		}
		printf("apt: %zu screens, %zu failed; imports %zu (%zu not found); shapes %zu (%zu without geometry); "
		       "textured parts %zu (%zu without an atlas)\n", names.size(), failed, imports, unresolved, shapes,
		       noGeometry, textured, noAtlas);
		printf("apt characters:");
		for (const auto &k : kinds)
			printf(" %s %zu", k.first.c_str(), k.second);
		printf("\n");
		for (const std::string &e : noAtlasExamples)
			printf("  without an atlas: %s\n", e.c_str());
	}
	return bad ? 1 : 0;
}
