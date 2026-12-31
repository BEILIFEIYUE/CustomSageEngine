// Standalone check of Sage::XmlView with the skirmish AI's layout (R8.1), without the engine: the AI assets of the
// "global" stream (loose files: <dir>/data/global[.N].manifest, .bin, .relo, .imp) written as the engine's
// -ra3aidump writes them, for tools/ra3/aicheck.py check.
// Build (any C++17 compiler):
//   g++ -std=c++17 -O2 -I EngineCore/GameEngine/Include -I . tools/ra3/aiview_test.cpp
//       EngineCore/GameEngine/Source/Common/System/SageAssetStream.cpp EngineCore/GameEngine/Source/Common/System/SageAssetDatabase.cpp
//       EngineCore/GameEngine/Source/Common/System/SageXmlView.cpp -o aiview_test
// Run:
//   aiview_test <dir> <out.xml> [global.N]     (default: the newest global.N.manifest there)
#include "Common/SageAssetDatabase.h"
#include "Common/SageXmlView.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <strings.h>
#include <unordered_map>
#include <vector>

#include "EngineCore/GameEngine/Source/GameLogic/AI/RA3AILayout.inl"

namespace
{
class LooseFiles : public Sage::FileSource
{
public:
	explicit LooseFiles(const std::string &root) : m_root(root) {}
	std::string path(std::string p) const
	{
		for (char &c : p)
			if (c == '\\')
				c = '/';
		return m_root + "/" + p;
	}
	bool read(const std::string &p, std::vector<uint8_t> &out) override { return Sage::readLocalFile(path(p), out); }
	int64_t size(const std::string &p) override
	{
		FILE *f = fopen(path(p).c_str(), "rb");
		if (!f)
			return -1;
		fseek(f, 0, SEEK_END);
		const long s = ftell(f);
		fclose(f);
		return s;
	}

private:
	std::string m_root;
};

const char *const ROOTS[] = {"AIPersonalityDefinition", "AIStrategicStateDefinition", "AIBuildStateDefinition",
                             "AIBudgetStateDefinition", "AIStrategicStateName", "AIMicroManagerData",
                             "AITargetingHeuristic", "SkirmishOpeningMove", "ArmyDefinition", "AIData"};
} // namespace

int main(int argc, char **argv)
{
	if (argc < 3)
	{
		fprintf(stderr, "usage: aiview_test <dir> <out.xml> [manifest name]\n");
		return 2;
	}
	LooseFiles files(argv[1]);
	std::string start = argc > 3 ? argv[3] : "";
	if (start.empty())
		for (int v = 30; v > 0 && start.empty(); --v)
			if (files.size("data\\global." + std::to_string(v) + ".manifest") > 0)
				start = "global." + std::to_string(v);
	if (start.empty())
		start = "global";
	Sage::AssetDatabase db(files);
	if (!db.loadStream("data\\" + start + ".manifest"))
	{
		for (const std::string &m : db.messages())
			fprintf(stderr, "%s\n", m.c_str());
		return 1;
	}
	db.resolveReferences();
	std::unordered_map<uint32_t, const char *> names;
	for (const Sage::AssetStream *s : db.streams())
		for (size_t i = 0; i < s->getAssetCount(); ++i)
			names.emplace(s->getAsset(i).instanceId, s->getAsset(i).instanceName());
	const Sage::XmlView::Names nameOf = [&names](uint32_t id) -> const char * {
		auto it = names.find(id);
		return it == names.end() ? nullptr : it->second;
	};
	std::string out = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<RA3AIDump>\n";
	int count = 0, warnings = 0;
	for (const char *type : ROOTS)
	{
		std::vector<Sage::XmlView> list;
		for (const Sage::Asset *listed : db.all(Sage::hash(type)))
		{
			const Sage::Asset *a = db.find(listed->typeId, listed->instanceId);
			Sage::XmlView v = Sage::XmlView::of(a, RA3AILayout::s_layout);
			if (v.valid())
				list.push_back(v);
		}
		std::sort(list.begin(), list.end(), [](const Sage::XmlView &a, const Sage::XmlView &b) {
			return strcasecmp(a.asset()->instanceName(), b.asset()->instanceName()) < 0;
		});
		list.erase(std::unique(list.begin(), list.end(), [](const Sage::XmlView &a, const Sage::XmlView &b) {
			return a.asset() == b.asset();
		}), list.end());
		for (const Sage::XmlView &v : list)
		{
			std::vector<std::string> w;
			v.dump(out, nameOf, &w);
			for (const std::string &s : w)
				fprintf(stderr, "warning: %s: %s\n", v.asset()->name, s.c_str());
			warnings += static_cast<int>(w.size());
			++count;
		}
		printf("%s %zu\n", type, list.size());
	}
	out += "</RA3AIDump>\n";
	FILE *f = fopen(argv[2], "wb");
	if (!f)
		return 1;
	fwrite(out.data(), 1, out.size(), f);
	fclose(f);
	printf("%d assets from %s, %d warnings -> %s\n", count, start.c_str(), warnings, argv[2]);
	return 0;
}
