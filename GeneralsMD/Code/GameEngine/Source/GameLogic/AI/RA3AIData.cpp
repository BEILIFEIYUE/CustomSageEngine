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

// RA3AIData.cpp -- OpenCNC (R8.1): Red Alert 3's skirmish AI data. See RA3AIData.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/RA3AIData.h"

#include "Common/GlobalData.h"
#include "Common/SageAssetManager.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>

#include "RA3AILayout.inl"

namespace RA3AI
{

const char *const ROOT_TYPES[] = {
	"AIPersonalityDefinition", "AIStrategicStateDefinition", "AIBuildStateDefinition", "AIBudgetStateDefinition",
	"AIStrategicStateName", "AIMicroManagerData", "AITargetingHeuristic", "SkirmishOpeningMove", "ArmyDefinition",
	"AIData",
};
const int ROOT_TYPE_COUNT = sizeof(ROOT_TYPES) / sizeof(ROOT_TYPES[0]);

const Sage::XmlLayout &layout()
{
	return RA3AILayout::s_layout;
}

namespace
{

const Sage::Asset *newest(const Sage::Asset *listed)
{
	if (!TheSageAssetManager || !listed)
		return nullptr;
	Sage::AssetDatabase &db = TheSageAssetManager->database();
	const Sage::Asset *a = db.find(listed->typeId, listed->instanceId);
	if (a && !db.ensureData(a))
		return nullptr;
	return a;
}

} // namespace

Sage::XmlView find(const char *type, UnsignedInt instanceId)
{
	if (!TheSageAssetManager)
		return Sage::XmlView();
	return Sage::XmlView::of(newest(TheSageAssetManager->find(Sage::hash(type), instanceId)), layout());
}

Sage::XmlView find(const char *type, const char *name)
{
	return find(type, Sage::instanceHash(name));
}

std::vector<Sage::XmlView> all(const char *type)
{
	std::vector<Sage::XmlView> out;
	if (!TheSageAssetManager)
		return out;
	for (const Sage::Asset *listed : TheSageAssetManager->database().all(Sage::hash(type)))
	{
		Sage::XmlView v = Sage::XmlView::of(newest(listed), layout());
		if (v.valid())
			out.push_back(v);
	}
	std::sort(out.begin(), out.end(), [](const Sage::XmlView &a, const Sage::XmlView &b) {
		return _stricmp(a.asset()->instanceName(), b.asset()->instanceName()) < 0;
	});
	// (the same asset listed twice: once)
	out.erase(std::unique(out.begin(), out.end(), [](const Sage::XmlView &a, const Sage::XmlView &b) {
		return a.asset() == b.asset();
	}), out.end());
	return out;
}

Int dump(const char *path)
{
	if (!TheSageAssetManager)
		return -1;
	// names for the ids (instance ids: of any asset loaded)
	std::unordered_map<UnsignedInt, const char *> names;
	for (const Sage::AssetStream *s : TheSageAssetManager->database().streams())
		for (size_t i = 0; i < s->getAssetCount(); ++i)
		{
			const Sage::Asset &a = s->getAsset(i);
			names.emplace(a.instanceId, a.instanceName());
		}
	const Sage::XmlView::Names nameOf = [&names](uint32_t id) -> const char * {
		auto it = names.find(id);
		return it == names.end() ? nullptr : it->second;
	};

	std::string out = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<RA3AIDump>\n";
	std::vector<std::string> warnings;
	Int count = 0;
	std::string counts;
	for (Int t = 0; t < ROOT_TYPE_COUNT; ++t)
	{
		const std::vector<Sage::XmlView> list = all(ROOT_TYPES[t]);
		for (const Sage::XmlView &v : list)
		{
			std::vector<std::string> w;
			v.dump(out, nameOf, &w);
			for (const std::string &s : w)
				warnings.push_back(std::string(v.asset()->name) + ": " + s);
			++count;
		}
		char buf[96];
		snprintf(buf, sizeof(buf), "%s%s %d", counts.empty() ? "" : ", ", ROOT_TYPES[t], static_cast<int>(list.size()));
		counts += buf;
	}
	out += "</RA3AIDump>\n";
	FILE *f = fopen(path, "wb");
	if (!f)
	{
		fprintf(stderr, "[ra3ai] dump: cannot write %s\n", path);
		return -1;
	}
	fwrite(out.data(), 1, out.size(), f);
	fclose(f);
	std::sort(warnings.begin(), warnings.end());
	warnings.erase(std::unique(warnings.begin(), warnings.end()), warnings.end());
	for (const std::string &w : warnings)
		fprintf(stderr, "[ra3ai] warning: %s\n", w.c_str());
	fprintf(stderr, "[ra3ai] dump: %d assets (%s), %d warnings -> %s\n", static_cast<int>(count), counts.c_str(),
	        static_cast<int>(warnings.size()), path);
	return count;
}

Bool runDump()
{
	if (!TheGlobalData || TheGlobalData->m_ra3AIDump.isEmpty())
		return FALSE;
	dump(TheGlobalData->m_ra3AIDump.str());
	return TRUE;
}

} // namespace RA3AI
