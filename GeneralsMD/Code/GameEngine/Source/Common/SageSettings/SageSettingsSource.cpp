// SageSettingsSource.cpp -- see SageSettingsSource.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageSettings/SageSettingsSource.h"

#include "Common/LogicSwitch.h"
#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageObjectImport.h"
#include "Common/SageSettings/SageAIDataSettings.h"
#include "Common/SageSettings/SageAudioSettings.h"
#include "Common/SageSettings/SageBuildSystemSettings.h"
#include "Common/SageSettings/SageCameraSettings.h"
#include "Common/SageSettings/SageMultiplayerColor.h"
#include "Common/SageSettings/SageMultiplayerSettings.h"
#include "Common/SageSettings/SagePathfindSettings.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "GameLogic/RA3ObjectFilter.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace
{

bool bitOn(const std::vector<uint32_t> &words, int bit)
{
	return bit >= 0 && (size_t)(bit / 32) < words.size() && ((words[bit / 32] >> (bit % 32)) & 1u) != 0u;
}

const Sage::Asset *findSettings(Sage::AssetDatabase &db, const char *type, const char *name, Bool anyName)
{
	if (const Sage::Asset *a = db.find(type, name))
		if (db.ensureData(a))
			return a;
	if (anyName)
		for (const Sage::Asset *listed : db.all(Sage::hash(type)))
			if (const Sage::Asset *a = db.find(listed->typeId, listed->instanceId))
				if (db.ensureData(a))
					return a;
	return nullptr;
}

} // namespace

SageSettingsSource::SageSettingsSource(SageAssetManager *mgr, const char *type, const char *name, Bool anyName) :
	m_mgr(mgr), m_type(type)
{
	if (mgr != nullptr)
		if (const Sage::Asset *a = findSettings(mgr->database(), type, name, anyName))
			m_root = Sage::TokenObject::root(*a);
}

Bool SageSettingsSource::testValue(const char *field, Real &out) const
{
	const char *test = CSE_LOGIC_ENV("CSE_RA3_SETTING_TEST");
	if (test == nullptr || *test == 0)
		return FALSE;
	const std::string key = std::string(",") + m_type + "." + field + "=";
	const std::string all = std::string(",") + test;
	const size_t at = all.find(key);
	if (at == std::string::npos)
		return FALSE;
	out = (Real)atof(all.c_str() + at + key.size());
	fprintf(stderr, "[settings] test: %s.%s = %g\n", m_type, field, out);
	return TRUE;
}

Real SageSettingsSource::real(const char *field, Real def) const
{
	Real v = def;
	return testValue(field, v) ? v : m_root.getFloat(field, def);
}

Int SageSettingsSource::integer(const char *field, Int def) const
{
	Real v = 0.0f;
	return testValue(field, v) ? (Int)v : m_root.has(field) ? (Int)m_root.getU32(field, (uint32_t)def) : def;
}

Bool SageSettingsSource::boolean(const char *field, Bool def) const
{
	Real v = 0.0f;
	return testValue(field, v) ? v != 0.0f : m_root.getBool(field, def != FALSE) ? TRUE : FALSE;
}

void SageSettingsSource::filter(const char *field, RA3ObjectFilter &out) const
{
	if (m_mgr != nullptr)
		readFilter(m_mgr->database(), m_root.object(field), out);
	else
		out.clear();
}

void SageSettingsSource::readFilter(Sage::AssetDatabase &db, const Sage::TokenObject &f, RA3ObjectFilter &out)
{
	out.clear();
	if (!f.valid())
		return;
	static const char *const RULES[] = { "UNPARSED", "ALL", "ANY", "NONE" };
	const int rule = f.has("Rule") ? f.getInt("Rule", 3) : 3;
	std::string s = RULES[rule >= 0 && rule < 4 ? rule : 3];
	for (const char *sign : { "+", "-" })
	{
		const std::vector<uint32_t> kinds = f.getFlags(sign[0] == '+' ? "Include" : "Exclude", Sage::KindOfWords);
		for (const Sage::EnumName *e = Sage::KindOfNames; e->name; ++e)
			if (bitOn(kinds, e->value))
				s += std::string(" ") + sign + e->name;
	}
	static const char *const RELATIONS[] = { "ALLIES", "ENEMIES", "NEUTRAL", "SAME_PLAYER" };
	const std::vector<uint32_t> rel = f.getFlags("Relationship", 1);
	for (int k = 0; k < 4; ++k)
		if (bitOn(rel, k))
			s += std::string(" ") + RELATIONS[k];
	for (const char *sign : { "+", "-" })
	{
		const std::vector<uint32_t> st = f.getFlags(sign[0] == '+' ? "StatusBitFlags" : "StatusBitFlagsExclude", Sage::ObjectStatusWords);
		for (const Sage::EnumName *e = Sage::ObjectStatusNames; e->name; ++e)
			if (bitOn(st, e->value))
				s += std::string(" ") + sign + "STATUS:" + e->name;
	}
	for (const char *sign : { "+", "-" })
		for (uint32_t id : f.ids(sign[0] == '+' ? "IncludeThing" : "ExcludeThing"))
			if (const Sage::Asset *go = db.find(Sage::hash("GameObject"), id))
				s += std::string(" ") + sign + "THING:" + Sage::objectName(go->instanceName());
	out.parseString(s.c_str());
	out.setRA3KindsAlways();
}

void SageSettings::loadAll(SageAssetManager *mgr)
{
	if (mgr == nullptr)
		return;
	Sage::ScopedGame game(mgr->game());
	SageUnitAISettings::get().load(mgr);
	SageUnitAISettings::get().applyToEngine();
	SageBuildSystemSettings::get().load(mgr);
	SagePathfindSettings::get().load(mgr);
	SagePathfindSettings::get().applyToEngine();
	SageAIDataSettings::get().load(mgr);
	SageCameraSettings::get().load(mgr);
	SageCameraSettings::get().applyToEngine();
	SageAudioSettings::get().load(mgr);
	SageMultiplayerColor::loadToEngine(mgr);
	SageMultiplayerSettings::get().load(mgr);
	SageMultiplayerSettings::get().applyToEngine();
}
