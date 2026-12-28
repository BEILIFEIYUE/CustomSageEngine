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
// RA3SpecialPowerTemplate.cpp -- Standalone 1:1 Red Alert 3 / Uprising
// SpecialPowerTemplate and RA3SpecialPowerStore (0x81D85EFA).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3PlayerTechManager.h"

#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "Common/SageXmlView.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

#include <cctype>
#include <cmath>
#include <cstring>

RA3SpecialPowerStore *TheRA3SpecialPowerStore = nullptr;

namespace
{

unsigned long long makeInstKey(Sage::Game game, UnsignedInt id)
{
	return ((unsigned long long)(unsigned)game << 32) | (unsigned long long)id;
}

std::string toLowerStr(const char *s)
{
	std::string out = s ? s : "";
	for (size_t i = 0; i < out.size(); ++i)
		out[i] = (char)std::tolower((unsigned char)out[i]);
	return out;
}

UnsignedInt resolveRefSlotId(const Sage::Asset &a, UnsignedInt slot, const char *type)
{
	if (!a.data || !slot || slot + 4 > a.size)
		return 0;
	const UnsignedInt v = a.u32(slot);
	if (v >= 1 && v <= a.refCount && a.refs && a.refs[v - 1].typeId == Sage::hash(type))
		return a.refs[v - 1].instanceId;
	return v;
}

Bool testBitInWords(const std::vector<uint32_t> &words, int bit)
{
	return bit >= 0 && (size_t)(bit / 32) < words.size() && ((words[bit / 32] >> (bit % 32)) & 1u) != 0;
}

void collectStatusNamesFromToken(const Sage::TokenObject &tok, const char *field, std::vector<AsciiString> &out)
{
	out.clear();
	const std::vector<uint32_t> words = tok.getFlags(field, Sage::ObjectStatusWords);
	if (words.empty())
		return;
	for (const Sage::EnumName *e = Sage::ObjectStatusNames; e && e->name; ++e)
	{
		if (testBitInWords(words, e->value))
			out.push_back(AsciiString(e->name));
	}
}

AsciiString readEvaRefName(const Sage::TokenObject &tok, const char *field, SageAssetManager *mgr)
{
	if (!tok.has(field) || !tok.asset())
		return AsciiString::TheEmptyString;
	if (const Sage::Asset *ev = tok.getRef(field))
		return AsciiString(ev->instanceName());
	const UnsignedInt id = resolveRefSlotId(*tok.asset(), tok.offset(field), "EvaEvent");
	if (id && mgr)
		if (const Sage::Asset *ev = mgr->find(Sage::hash("EvaEvent"), id))
			return AsciiString(ev->instanceName());
	return AsciiString::TheEmptyString;
}

void bindAudioRef(const Sage::TokenObject &tok, const char *field, AudioEventRTS &out, SageAssetManager *mgr)
{
	if (!tok.has(field) || !tok.asset())
		return;
	const Sage::Asset *a = tok.getRef(field);
	if (!a && mgr)
	{
		const UnsignedInt id = tok.asset()->u32(tok.offset(field));
		if (id >= 1 && id <= tok.asset()->refCount && tok.asset()->refs)
			a = mgr->find(tok.asset()->refs[id - 1].typeId, tok.asset()->refs[id - 1].instanceId);
	}
	if (!a)
		return;
	const char *evName = a->instanceName();
	if (evName && _stricmp(evName, "NoSound") != 0)
	{
		out.setEventName(AsciiString(evName));
		if (TheAudio)
			TheAudio->getInfoForAudioEvent(&out);
	}
}

UnsignedInt secondsToDurationFrames(Real seconds)
{
	if (seconds <= 0.0f)
		return 0u;
	const int ms = (int)roundf(seconds * 1000.0f);
	const UnsignedInt uMs = ms > 0 ? (UnsignedInt)ms : 0u;
	return (UnsignedInt)ceilf(ConvertDurationFromMsecsToFrames((Real)uMs));
}

Bool ra3ConditionsOld()
{
	return GGC_LOGIC_ENV("GGC_RA3_SPCOND_OLD") != nullptr;
}

} // namespace

//-------------------------------------------------------------------------------------------------
RA3SpecialPowerTemplate::RA3SpecialPowerTemplate()
	: m_nameKey(NAMEKEY_INVALID),
	  m_id(0),
	  m_instanceId(0),
	  m_game(Sage::Game::RedAlert3),
	  m_targetType(RA3_SPTARGET_NONE),
	  m_numTargets(1),
	  m_flags(0),
	  m_reloadSeconds(-1.0f),
	  m_viewObjectDurationFrames(0),
	  m_viewObjectRange(0.0f),
	  m_radiusCursorRadius(0.0f),
	  m_maxCastRange(1000000.0f),
	  m_minCastRange(0.0f),
	  m_forbiddenObjectRange(0.0f),
	  m_restrictionType(0),
	  m_money(0),
	  m_reachableTargetsRadius(0.0f),
	  m_waypointModeTerminal(TRUE),
	  m_requiredPlayerTechId(0),
	  m_requiredPlayerTech(nullptr)
{
	memset(m_voiceHashes, 0, sizeof(m_voiceHashes));
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerTemplate::initFromAsset(const Sage::Asset &asset, Sage::Game game, const char *engineKeyName)
{
	if (!asset.data)
		return FALSE;

	Sage::ScopedGame sg(game);
	const Sage::TokenObject t = Sage::TokenObject::root(asset);
	if (!t.isStructure())
		return FALSE;

	SageAssetManager *mgr = SageAssetManager::forGame(game);

	m_game = game;
	m_instanceId = asset.instanceId;
	m_rawName = asset.instanceName();
	if (engineKeyName && *engineKeyName)
		m_name = engineKeyName;
	else
		m_name = (Sage::definitionPrefix() + asset.instanceName()).c_str();
	m_nameKey = TheNameKeyGenerator ? TheNameKeyGenerator->nameToKey(m_name) : NAMEKEY_INVALID;

	// Untruncated strings (fixes previous firstTokenAscii truncation bug)
	m_displayName = t.getString("DisplayName").c_str();
	m_description = t.getString("Description").c_str();

	m_targetType = t.getInt("TargetType", RA3_SPTARGET_NONE);
	// (Command & Conquer 3's SpecialPowerTemplateTargetType has no LOCATION_AND_ANGLE: LOCATION, OBJECT, OBJECT_OR_LOCATION,
	// NONE; its code tests the same values: 61A452 0 or 2, 5E78BF 1 or 2, 5D55B1 3)
	if (Sage::structuredGame(Sage::currentGame()) && t.has("TargetType"))
	{
		static const Int TARGETS[] = { RA3_SPTARGET_LOCATION, RA3_SPTARGET_OBJECT, RA3_SPTARGET_OBJECT_OR_LOCATION, RA3_SPTARGET_NONE };
		m_targetType = m_targetType >= 0 && m_targetType < 4 ? TARGETS[m_targetType] : (Int)RA3_SPTARGET_NONE;
	}
	m_numTargets = t.getInt("NumTargets", 1);

	// Native 32-bit Flags mask (+28)
	const std::vector<uint32_t> flagWords = t.getFlags("Flags", 1);
	m_flags = flagWords.empty() ? 0u : flagWords[0];
	// (Command & Conquer 3's list has IS_TAINTABLE at 8: its 9..18 are our 8..17, and no NOT_IN_NANOSWARM; its code asks by its own
	// numbers: 61A452 10 for the fog, 5D5272 9 for cliffs, 5D5509 12 for the target's statuses). GGC_CC3_SPFLAGS_OLD=1: as they are
	const char *flagsOld = GGC_LOGIC_ENV("GGC_CC3_SPFLAGS_OLD");
	const Bool ownFlags = Sage::tiberiumGame() && !(flagsOld != nullptr && flagsOld[0] == '1');
	// (Kane's Wrath: Command & Conquer 3's to 23, 677EE2 asks for 10, 19 and 20 alike; then USE_CASTER_RANGE, CAN_PATH_TO,
	// RECHARGE_ALL_OBJECT_POWERS_ON_USE, SCALE_AOI_RADIUS, SPECIAL_TRAVEL_POWER, which Red Alert 3 has not, and
	// USE_CHAINED_COMMAND_MONEY at 29, our 24)
	m_kwRechargeAllObjectPowersOnUse = (ownFlags && Sage::currentGame() == Sage::Game::KanesWrath && (m_flags & (1u << 26)) != 0);
	if (ownFlags && Sage::currentGame() == Sage::Game::KanesWrath)
		m_flags = (m_flags & 0xFFFFFFu) | ((m_flags >> 5) & (1u << 24));
	if (ownFlags)
		m_flags = (m_flags & 0xFFu) | ((m_flags >> 1) & 0x3FF00u) | (m_flags & ~0x7FFFFu);

	m_reloadSeconds = t.getFloat("ReloadTime", 0.0f);
	bindAudioRef(t, "InitiateSound", m_initiateSound, mgr);
	bindAudioRef(t, "InitiateAtLocationSound", m_initiateAtLocationSound, mgr);

	m_viewObjectDurationFrames = secondsToDurationFrames(t.getFloat("ViewObjectDuration", 0.0f));
	m_viewObjectRange = t.getFloat("ViewObjectRange", 0.0f);
	m_radiusCursorRadius = t.getFloat("RadiusCursorRadius", 0.0f);

	collectStatusNamesFromToken(t, "PreventConditions", m_preventConditions);
	collectStatusNamesFromToken(t, "RequiredConditions", m_requiredConditions);

	m_disallowedTargetModelStates.clear();
	const std::vector<uint32_t> badMc = t.getFlags("DisallowedTargetModelStates", Sage::ModelConditionWords);
	if (!badMc.empty())
	{
		for (const Sage::EnumName *e = Sage::ModelConditionNames; e && e->name; ++e)
		{
			if (!testBitInWords(badMc, e->value))
				continue;
			// (STRUCTURE_UNPACKING, 12, is a state of its own: 758F70. No data has it here)
			if (ModelConditionFlags::getSingleBitFromName(e->name) >= 0)
				m_disallowedTargetModelStates.push_back(AsciiString(e->name));
		}
	}

	// (6EC6D0 asks its flag TARGET_NEEDS_OBJECT_STATUS, 795680 does not)
	collectStatusNamesFromToken(t, "RequiredTargetObjectStatus", m_requiredTargetStatus);
	collectStatusNamesFromToken(t, "DisallowedTargetObjectStatus", m_disallowedTargetStatus);

	m_maxCastRange = t.getFloat("MaxCastRange", 1000000.0f);
	m_minCastRange = t.getFloat("MinCastRange", 0.0f);
	m_forbiddenObjectRange = t.getFloat("ForbiddenObjectRange", 0.0f);

	m_evaSuccess = readEvaRefName(t, "EvaEventToPlayOnSuccess", mgr);
	m_evaSelectingTarget = readEvaRefName(t, "EvaEventToPlayWhenSelectingTarget", mgr);
	m_evaInitiateOwner = readEvaRefName(t, "EvaEventToPlayOnInitiateOwner", mgr);
	m_evaInitiateAlly = readEvaRefName(t, "EvaEventToPlayOnInitiateAlly", mgr);
	m_evaInitiateEnemy = readEvaRefName(t, "EvaEventToPlayOnInitiateEnemy", mgr);

	static const char *const kVoiceFields[8] = {
		"NameOfVoiceNameToUseAsInitiateIntendToDoVoice",
		"NameOfVoiceNameToUseAsInitiateIntendToDoAfterMoveVoice",
		"NameOfVoiceNameToUseAsInitiateIntendToDoWhileUnderAttackVoice",
		"NameOfVoiceNameToUseAsInitiateIntendToDoAfterMoveWhileUnderAttackVoice",
		"NameOfVoiceNameToUseAsEnterStateInitiateIntendToDoVoice",
		"NameOfVoiceNameToUseAsEnterStateInitiateIntendToDoAfterMoveVoice",
		"NameOfVoiceNameToUseAsEnterStateInitiateIntendToDoWhileUnderAttackVoice",
		"NameOfVoiceNameToUseAsEnterStateInitiateIntendToDoAfterMoveWhileUnderAttackVoice"
	};
	for (int i = 0; i < 8; ++i)
		m_voiceHashes[i] = t.getU32(kVoiceFields[i], 0u);

	m_restrictionType = t.getInt("RestrictionType", 0);
	m_money = t.getInt("Money", 0);
	m_timerImage.clear();
	if (const Sage::Asset *img = t.getRef("TimerImage"))
		m_timerImage = img->instanceName();
	m_reachableTargetsRadius = t.getFloat("ReachableTargetsCircleDisplayRadius", 0.0f);

	// Independent RequiredPlayerTech & ForbiddenPlayerTech[] (fixes 0x0070A610 bug when RequiredPlayerTech == 0!)
	m_requiredPlayerTechId = t.has("RequiredPlayerTech") ? resolveRefSlotId(asset, t.offset("RequiredPlayerTech"), "PlayerTech") : 0;
	m_requiredPlayerTech = nullptr;
	m_forbiddenPlayerTechIds.clear();
	m_forbiddenPlayerTechs.clear();
	for (uint32_t off : t.valueList("ForbiddenPlayerTech"))
	{
		const UnsignedInt fid = resolveRefSlotId(asset, off, "PlayerTech");
		if (fid != 0)
			m_forbiddenPlayerTechIds.push_back(fid);
	}

	// Inline value ObjectFilter & ForbiddenObjectFilter (eliminates heap leak and string round-trip)
	// (its flag NEEDS_OBJECT_FILTER is asked where the filter is, getRA3ObjectFilter: the Chronosphere's and the rift's powers have the one without the other)
	m_objectFilter.clear();
	{
		const Sage::TokenObject ofTok = t.object("ObjectFilter");
		if (ofTok.valid())
			m_objectFilter.initFromTokenObject(ofTok, game);
	}

	m_forbiddenObjectFilter.clear();
	if (noForbiddenObjects())
	{
		const Sage::TokenObject fofTok = t.object("ForbiddenObjectFilter");
		if (fofTok.valid())
			m_forbiddenObjectFilter.initFromTokenObject(fofTok, game);
	}

	// Unified GameDependency (+536 / EP1 +568)
	const Sage::TokenObject dep = t.object("GameDependency");
	if (dep.valid())
	{
		m_dependency.initFromTokenObject(dep, game, [mgr](const char *type, uint32_t id) -> const Sage::Asset * {
			return mgr ? mgr->find(Sage::hash(type), id) : nullptr;
		});
	}
	else
	{
		m_dependency.clear();
	}

	m_waypointModeTerminal = t.getBool("WaypointModeTerminal", true) ? TRUE : FALSE;

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3SpecialPowerTemplate::getReloadFrames() const
{
	if (m_reloadSeconds <= 0.0f)
		return 0u;
	return secondsToDurationFrames(m_reloadSeconds);
}

//-------------------------------------------------------------------------------------------------
/// (Flags bit 12: 720300, 70A580, 6EBBF0 ask it) one clock for all the objects of a player's
Bool RA3SpecialPowerTemplate::ra3SharedSync() const
{
	if (!hasFlag(RA3_SPFLAG_SHARED_SYNC) || !TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_SP_SHAREDSYNC_OLD");
	return !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerTemplate::playerTechAllows(const Player *player) const
{
	// Retail IDA 0x0070A610: check RequiredPlayerTech first, then ALWAYS check ForbiddenPlayerTech[]
	if (!m_requiredPlayerTech && m_forbiddenPlayerTechs.empty())
		return TRUE;
	const RA3PlayerTechManager *ptm = player ? RA3Player::techManagerOf(player) : nullptr;
	if (!ptm)
		return m_requiredPlayerTech == nullptr;
	if (m_requiredPlayerTech && !ptm->hasTech(m_requiredPlayerTech))
		return FALSE;
	for (size_t i = 0; i < m_forbiddenPlayerTechs.size(); ++i)
	{
		if (ptm->hasTech(m_forbiddenPlayerTechs[i]))
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (70A610) its GameDependency (+536)
Bool RA3SpecialPowerTemplate::ra3DepAllows(const Object *user) const
{
	if (user == nullptr || m_dependency.isEmpty())
		return TRUE;

	if (!RA3GameDependency::ra3DepFullOn())
	{
		// Pre-rules-4 fallback: only RequiredObject check when RequiredPlayerTech is set
		if (!m_requiredPlayerTech || m_dependency.getRequiredObjects().empty())
			return TRUE;
		const Player *player = user->getControllingPlayer();
		return m_dependency.evaluateForPlayer(player);
	}

	return m_dependency.evaluate(user) == RA3GameDependency::DEP_OK;
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerTemplate::ra3ScrambleAbilityOld()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_SCRAMBLE_ABILITY_OLD") && GGC_LOGIC_ENV("GGC_RA3_SCRAMBLE_ABILITY_OLD")[0] == '1';
	return old;
}

//-------------------------------------------------------------------------------------------------
/// (6FB480) status 6 NO_SPECIAL_ABILITY; status 215 SCRAMBLED, unless its flag 28 says it cannot be
Bool RA3SpecialPowerTemplate::ra3ScrambleBlocks(const Object *user) const
{
	if (user == nullptr || !TheGlobalData  || !TheGlobalData->m_ra3Only  ||
	    !RA3Pathfinder::ra3Rules4Game()  || ra3ScrambleAbilityOld())
		return FALSE;
	if (RA3WeaponStatuses::isOn(user, "NO_SPECIAL_ABILITY"))
		return TRUE;
	return RA3WeaponStatuses::isOn(user, "SCRAMBLED") && !ra3CannotBeScrambled();
}

//-------------------------------------------------------------------------------------------------
/// (83FA00) none of the PreventConditions (+56), one of the RequiredConditions (+84) if there are any
Bool RA3SpecialPowerTemplate::ra3UserAllows(const Object *user) const
{
	if (ra3ScrambleBlocks(user))
		return FALSE;
	if (user == nullptr || !TheGlobalData  || !TheGlobalData->m_ra3Only  || ra3ConditionsOld())
		return TRUE;
	for (size_t i = 0; i < m_preventConditions.size(); ++i)
		if (RA3WeaponStatuses::isOn(user, m_preventConditions[i].str()))
			return FALSE;
	if (m_requiredConditions.empty())
		return TRUE;
	for (size_t i = 0; i < m_requiredConditions.size(); ++i)
		if (RA3WeaponStatuses::isOn(user, m_requiredConditions[i].str()))
			return TRUE;
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/// (6EC6D0, with flag 11) all of the RequiredTargetObjectStatus (+172, 6DEE80), none of the DisallowedTargetObjectStatus (+200)
Bool RA3SpecialPowerTemplate::ra3TargetAllows(const Object *target) const
{
	return !targetNeedsObjectStatus() || ra3StatusesAllow(target);
}

/// (6DEE80, and 795680 with C20728) the same without the flag
Bool RA3SpecialPowerTemplate::ra3StatusesAllow(const Object *target) const
{
	if (target == nullptr || !TheGlobalData  || !TheGlobalData->m_ra3Only  || ra3ConditionsOld())
		return TRUE;
	for (size_t i = 0; i < m_requiredTargetStatus.size(); ++i)
		if (!RA3WeaponStatuses::isOn(target, m_requiredTargetStatus[i].str()))
			return FALSE;
	for (size_t i = 0; i < m_disallowedTargetStatus.size(); ++i)
		if (RA3WeaponStatuses::isOn(target, m_disallowedTargetStatus[i].str()))
			return FALSE;
	return TRUE;
}

/// (795680, E1) its filter (+312), its statuses (+172, +200), its model states (+112), none of its flags. GGC_RA3_AFFECTS_FILTER_OLD=1: a filter without the
/// flag NEEDS_OBJECT_FILTER and statuses without TARGET_NEEDS_OBJECT_STATUS were left out: the Chronosphere and the rift took everything in their circle
Bool RA3SpecialPowerTemplate::ra3Affects(const Object *target, const Object *user) const
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AFFECTS_FILTER_OLD");
	const Bool whatever = !(old != nullptr && old[0] == '1');
	if (!(whatever ? ra3StatusesAllow(target) : ra3TargetAllows(target)) ||
		((whatever || needsObjectFilter()) && m_objectFilter.isSet() && !m_objectFilter.matches(target, user)))
		return FALSE;
	if (const Drawable *look = target->getDrawable())
		for (const AsciiString &state : m_disallowedTargetModelStates)
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(state.str());
			if (bit >= 0 && look->getModelConditionFlags().test((ModelConditionFlagType)bit))
				return FALSE;
		}
	return TRUE;
}

//=================================================================================================
// RA3SpecialPowerStore
//=================================================================================================

RA3SpecialPowerStore::RA3SpecialPowerStore()
{
}

//-------------------------------------------------------------------------------------------------
RA3SpecialPowerStore::~RA3SpecialPowerStore()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerStore::clear()
{
	for (size_t i = 0; i < m_all.size(); ++i)
		delete m_all[i];
	m_all.clear();
	m_byLowerName.clear();
	m_byGameAndAssetId.clear();
}

//-------------------------------------------------------------------------------------------------
RA3SpecialPowerTemplate *RA3SpecialPowerStore::createOrGet(const char *engineName, Sage::Game game)
{
	if (!engineName || !*engineName)
		return nullptr;

	const std::string low = toLowerStr(engineName);
	auto it = m_byLowerName.find(low);
	if (it != m_byLowerName.end())
		return it->second;

	RA3SpecialPowerTemplate *sp = new RA3SpecialPowerTemplate();
	sp->m_id = (UnsignedInt)(m_all.size() + 1);
	sp->m_name = engineName;
	sp->m_rawName = Sage::stripDefinitionPrefix(engineName);
	sp->m_game = game;
	sp->m_nameKey = TheNameKeyGenerator ? TheNameKeyGenerator->nameToKey(sp->m_name) : NAMEKEY_INVALID;

	m_all.push_back(sp);
	m_byLowerName[low] = sp;
	const std::string rawLow = toLowerStr(sp->m_rawName.str());
	if (m_byLowerName.find(rawLow) == m_byLowerName.end())
		m_byLowerName[rawLow] = sp;
	return sp;
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerStore::loadFromAssetManager(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	const Sage::Game game = mgr->game();
	Sage::ScopedGame sg(game);
	const std::string prefix = Sage::definitionPrefix();

	for (const Sage::Asset *listed : mgr->database().all(Sage::hash("SpecialPowerTemplate")))
	{
		if (!listed)
			continue;
		const Sage::Asset *a = mgr->find(listed->typeId, listed->instanceId);
		if (!a || !a->data)
			continue;

		const std::string engName = prefix + a->instanceName();
		RA3SpecialPowerTemplate *sp = createOrGet(engName.c_str(), game);
		if (!sp)
			continue;
		if (!sp->initFromAsset(*a, game, engName.c_str()))
			continue;

		m_byGameAndAssetId[makeInstKey(game, a->instanceId)] = sp;
		const std::string rawLow = toLowerStr(a->instanceName());
		if (m_byLowerName.find(rawLow) == m_byLowerName.end() || mgr != TheRauAssetManager)
			m_byLowerName[rawLow] = sp;
	}

	resolveTechReferences();
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerStore::resolveTechReferences()
{
	if (!TheRA3PlayerTechStore)
		return;
	for (size_t i = 0; i < m_all.size(); ++i)
	{
		RA3SpecialPowerTemplate *sp = m_all[i];
		sp->m_requiredPlayerTech = sp->m_requiredPlayerTechId
			? TheRA3PlayerTechStore->findPlayerTechById(sp->m_requiredPlayerTechId, sp->m_game)
			: nullptr;
		sp->m_forbiddenPlayerTechs.clear();
		for (size_t k = 0; k < sp->m_forbiddenPlayerTechIds.size(); ++k)
		{
			if (const RA3PlayerTech *ft = TheRA3PlayerTechStore->findPlayerTechById(sp->m_forbiddenPlayerTechIds[k], sp->m_game))
				sp->m_forbiddenPlayerTechs.push_back(ft);
		}
	}
}

//-------------------------------------------------------------------------------------------------
const RA3SpecialPowerTemplate *RA3SpecialPowerStore::findSpecialPowerTemplateByID(UnsignedInt id) const
{
	if (id == 0 || id > m_all.size())
		return nullptr;
	return m_all[id - 1];
}

//-------------------------------------------------------------------------------------------------
const RA3SpecialPowerTemplate *RA3SpecialPowerStore::findSpecialPowerTemplateByAssetId(UnsignedInt instanceId, Sage::Game game) const
{
	if (!instanceId)
		return nullptr;
	auto it = m_byGameAndAssetId.find(makeInstKey(game, instanceId));
	if (it != m_byGameAndAssetId.end())
		return it->second;
	const Sage::Game alt = (game == Sage::dualGame()) ? Sage::Game::RedAlert3 : Sage::dualGame();
	it = m_byGameAndAssetId.find(makeInstKey(alt, instanceId));
	return it != m_byGameAndAssetId.end() ? it->second : nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3SpecialPowerTemplate *RA3SpecialPowerStore::findSpecialPowerTemplate(const char *name, Sage::Game preferredGame) const
{
	if (!name || !*name)
		return nullptr;
	if (Sage::isDualEngineName(name))
		preferredGame = Sage::dualGame();

	const std::string low = toLowerStr(name);
	auto it = m_byLowerName.find(low);
	if (it != m_byLowerName.end())
	{
		if (it->second->getGame() == preferredGame || !Sage::isDualRauMode())
			return it->second;
	}

	const std::string stripped = Sage::stripAnyDefinitionPrefix(name);
	if (Sage::sage2PathsOn())
	{
		auto itPref = m_byLowerName.find(toLowerStr((std::string(Sage::nameTag(preferredGame)) + "_" + stripped).c_str()));
		if (itPref != m_byLowerName.end())
			return itPref->second;
	}
	if (Sage::isDualMode() && preferredGame == Sage::dualGame())
	{
		auto itRau = m_byLowerName.find(toLowerStr((std::string(Sage::dualTag()) + "_" + stripped).c_str()));
		if (itRau != m_byLowerName.end())
			return itRau->second;
	}
	auto itRa3 = m_byLowerName.find(toLowerStr(("RA3_" + stripped).c_str()));
	if (itRa3 != m_byLowerName.end())
		return itRa3->second;

	return findSpecialPowerTemplateByAssetId(Sage::instanceHash(stripped.c_str()), preferredGame);
}

//-------------------------------------------------------------------------------------------------
Bool RA3SpecialPowerStore::canUseSpecialPower(Object *obj, const RA3SpecialPowerTemplate *specialPowerTemplate) const
{
	// (a part of 70A610 and of 83FA00: neither the clock, the money, the flag, the bridge nor the disabling is asked; ra3CanUse has those)
	if (!obj || !specialPowerTemplate)
		return FALSE;
	const RA3SpecialPowerModule *module = RA3ObjectExtension::specialPowerModule(obj, specialPowerTemplate);
	if (module == nullptr)
		return FALSE;

	const Player *player = obj->getControllingPlayer();
	if (!specialPowerTemplate->playerTechAllows(player))
		return FALSE;
	if (!module->ignoresRequirements() && !specialPowerTemplate->ra3DepAllows(obj))
		return FALSE;
	if (!specialPowerTemplate->ra3UserAllows(obj))
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3SpecialPowerStore::parseRA3SpecialPowerTemplateINI(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	const char *token = ini->getNextToken();
	const RA3SpecialPowerTemplate *tmpl = TheRA3SpecialPowerStore ? TheRA3SpecialPowerStore->findSpecialPowerTemplate(token) : nullptr;
	if (!tmpl && TheRA3SpecialPowerStore && token && *token)
		tmpl = TheRA3SpecialPowerStore->createOrGet(token);
	*static_cast<const RA3SpecialPowerTemplate **>(store) = tmpl;
}
