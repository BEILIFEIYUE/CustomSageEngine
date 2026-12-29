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

// RA3Invisibility.cpp -- Red Alert 3's InvisibilityManager (RA3Invisibility.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <cmath>
#include <cstdio>
#include <map>
#include <string>

#include "WWMath/DetMath.h"
#include "Common/GameAudio.h"
#include "Common/GameUtility.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/SageTokenized.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3CompositeStructureInfoModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Invisibility.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Pathfinder.h"

//-------------------------------------------------------------------------------------------------
void RA3InvisibilityTemplate::initCC3Defaults()
{
	m_requiresCanStealth = TRUE;
	m_hasCustomConditions = TRUE;
	m_forbidsWeaponStates = FALSE;
	m_forbiddenConditions.clear();
	static const ModelConditionFlagType DEFAULT_FORBIDDEN_MC[] =
	{
		MODELCONDITION_PREATTACK_A, MODELCONDITION_PREATTACK_B, MODELCONDITION_PREATTACK_C,
		MODELCONDITION_FIRING_A, MODELCONDITION_FIRING_B, MODELCONDITION_FIRING_C,
		MODELCONDITION_FIRING_OR_PREATTACK_A, MODELCONDITION_FIRING_OR_PREATTACK_B, MODELCONDITION_FIRING_OR_PREATTACK_C,
		MODELCONDITION_RELOADING_A, MODELCONDITION_RELOADING_B, MODELCONDITION_RELOADING_C,
		MODELCONDITION_USING_WEAPON_A, MODELCONDITION_USING_WEAPON_B, MODELCONDITION_USING_WEAPON_C,
	};
	for (ModelConditionFlagType f : DEFAULT_FORBIDDEN_MC)
		m_forbiddenConditions.set(f, 1);
	m_forbiddenConditionExceptions.clear();
	m_forbiddenWeaponSets.clear();
	m_forbiddenStatus.clear();
	for (const char *st : { "IS_FIRING_WEAPON", "IS_AIMING_WEAPON", "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING", "USING_ABILITY" })
	{
		const Int idx = RA3WeaponStatuses::statusIndex(st);
		if (idx >= 0)
			m_forbiddenStatus.push_back(idx);
	}
	m_hintDetectableStates.clear();
	const Int attacking = RA3WeaponStatuses::statusIndex("IS_ATTACKING");
	if (attacking >= 0)
		m_hintDetectableStates.push_back(attacking);
}

namespace
{

enum Seen { SEEN_NOT, SEEN_BY_FRIEND, SEEN_BY_ENEMY };	// statuses: none, 99, 100 (CC3: 95, 96)

struct Reason
{
	const RA3InvisibilityTemplate *why = nullptr;		// +8
	UnsignedInt until = 0;	// +12: the last frame it counts; 0: for good
	Bool holds = FALSE;			// +16: it did when last looked at
};

struct Record
{
	std::vector<Reason> reasons;		// +0
	UnsignedInt visibleUntil = 0;		// +12: no reason holds before this frame
	UnsignedInt seenUntil = 0;			// +16: 99 / 100 go off at this frame
	Bool invisible = FALSE;					// (the object's +200 0x800)
	Int seen = SEEN_NOT;						// (the object's +140 8, 0x10)
	Int invisType = 0;							// 0 STEALTH, 1 CAMOUFLAGE
	Real opacityMin = 0.0f;					// CC3 4C7042 (RA3: 0..1 -> 0.5 + 0.5*sin)
	Real opacityMax = 1.0f;
	Bool attackWindowActive = FALSE;	// CC3 4E0291 (+24)
};

typedef std::map<ObjectID, Record> Records;	// by the objects' numbers, as the original's tree
Records s_records;
std::map<std::string, RA3InvisibilityTemplate> s_templates;
std::map<std::string, const RA3InvisibilityTemplate *> s_inlineTemplates;

void readStatuses(const Sage::TokenObject &root, const char *field, std::vector<Int> &out)
{
	const std::vector<uint32_t> words = root.getFlags(field, Sage::ObjectStatusWords);
	for (const Sage::EnumName *e = Sage::ObjectStatusNames; e->name; ++e)
		if (e->value >= 0 && (size_t)(e->value / 32) < words.size() && ((words[e->value / 32] >> (e->value % 32)) & 1u) != 0u)
		{
			const Int index = RA3WeaponStatuses::statusIndex(e->name);
			if (index >= 0)
				out.push_back(index);
		}
}

/// 4BB21B (E2): no forbidden condition active, or all exception bits active and no non-exempt forbidden bit active
Bool conditionsAllow(const ModelConditionFlags &mc, const ModelConditionFlags &forbidden, const ModelConditionFlags &exceptions)
{
	if (mc.testForNone(forbidden))
		return TRUE;
	if (!exceptions.any())
		return FALSE;
	ModelConditionFlags nonExempt = forbidden;
	nonExempt.clear(exceptions);
	return mc.testForNone(nonExempt) && mc.testForAll(exceptions);
}

Bool forbids(const RA3InvisibilityTemplate &t, const Object *obj, Bool ignoreMoving = FALSE)	// 4DC1E0, CC3 4DC0FF-4DC145
{
	for (Int index : t.m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(obj, index))
			return TRUE;
	if (t.m_forbiddenWeaponSets.any() && obj->getWeaponSetFlags().testForAny(t.m_forbiddenWeaponSets))
		return TRUE;
	if (t.m_hasCustomConditions)
	{
		const Drawable *draw = obj->getDrawable();
		if (draw != nullptr)
		{
			ModelConditionFlags forbidden = t.m_forbiddenConditions;
			if (ignoreMoving)
				forbidden.set(MODELCONDITION_MOVING, 0);
			if (!conditionsAllow(draw->getModelConditionFlags(), forbidden, t.m_forbiddenConditionExceptions))
				return TRUE;
		}
		return FALSE;
	}
	return t.m_forbidsWeaponStates && RA3ObjectExtension::weaponBusy(obj) > 0;
}

/// CC3 4D3B14 (E2): CAMOUFLAGE is broken when an AI unit is within vision / CamouflageDetectorOverride range
Bool camouflageRevealed(const Object *obj, const RA3InvisibilityTemplate &t, Bool &outByFriend)
{
	const Bool friendlyToo = (t.m_options & RA3InvisibilityTemplate::OPT_DETECTED_BY_FRIENDLIES) != 0;
	PartitionFilterAlive filterAlive;
	PartitionFilterSameMapStatus filterMap(obj);
	PartitionFilter *filters[] = { &filterAlive, &filterMap, nullptr };
	const Real scanRadius = t.m_camouflageDetectorOverride > 0.0f ? max(600.0f, t.m_camouflageDetectorOverride) : 600.0f;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(obj, scanRadius, FROM_CENTER_2D, filters);
	MemoryPoolObjectHolder hold(iter);
	const Coord3D &me = *obj->getPosition();
	const Player *owner = obj->getControllingPlayer();
	for (const Object *them = iter->first(); them != nullptr; them = iter->next())
	{
		if (them == obj || them->getAI() == nullptr)
			continue;
		const Player *seer = them->getControllingPlayer();
		const Relationship rel = (seer != nullptr && owner != nullptr) ? seer->getRelationship(RA3Player::givenTeam(owner)) : NEUTRAL;
		if (rel != ENEMIES && !(friendlyToo && rel == ALLIES))
			continue;
		const Real det = t.m_camouflageDetectorOverride > 0.0f ? t.m_camouflageDetectorOverride : them->getVisionRange();
		const Coord3D &p = *them->getPosition();
		const Real dx = me.x - p.x, dy = me.y - p.y, dz = me.z - p.z;
		if (dx * dx + dy * dy + dz * dz < det * det)
		{
			if (friendlyToo && rel == ALLIES)
				outByFriend = TRUE;
			return TRUE;
		}
	}
	return FALSE;
}

struct RiderTest
{
	const RA3InvisibilityTemplate *why;
	Bool forbidden;
	Bool ignoreMoving;
};

void testRider(Object *rider, void *data)
{
	RiderTest &test = *static_cast<RiderTest *>(data);
	if (test.forbidden)
		return;
	if (forbids(*test.why, rider, test.ignoreMoving))
		test.forbidden = TRUE;
	else if (ContainModuleInterface *contain = rider->getContain())
		contain->iterateContained(testRider, data, TRUE);
}

/// 4E33C0 (RA3 E1) / 4DC095 (CC3 E2): whether the reason holds now
Bool allowed(const Object *obj, const Record &r, const RA3InvisibilityTemplate &t, Bool &outByFriend)
{
	if (t.m_requiresCanStealth && !obj->testStatus(OBJECT_STATUS_CAN_STEALTH))
		return FALSE;
	if (obj->isEffectivelyDead() || r.seen != SEEN_NOT || TheGameLogic->getFrame() < r.visibleUntil || obj->isDisabledByType(DISABLED_EMP))
		return FALSE;
	const Drawable *draw = obj->getDrawable();
	if (draw != nullptr && draw->getModelConditionFlags().test(MODELCONDITION_BURNINGDEATH))
		return FALSE;
	Bool required = t.m_requiredStatus.empty();
	for (size_t i = 0; i < t.m_requiredStatus.size() && !required; ++i)
		required = RA3WeaponStatuses::isOn(obj, t.m_requiredStatus[i]);
	if (!required || forbids(t, obj) || obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNSTEALTHED))
		return FALSE;
	if (t.m_invisibilityType == 1 && camouflageRevealed(obj, t, outByFriend))
		return FALSE;
	const Bool containerMoving = draw != nullptr && draw->getModelConditionFlags().test(MODELCONDITION_MOVING) && RA3HordeContain::of(obj) == nullptr;
	RiderTest test = { &t, FALSE, containerMoving };
	if (ContainModuleInterface *contain = obj->getContain())
		contain->iterateContained(testRider, &test, TRUE);
	if (!test.forbidden)
	{
		if (const RA3HordeContain *horde = RA3HordeContain::of(obj))
		{
			for (Int i = 0; i < horde->getMemberCount() && !test.forbidden; ++i)
			{
				if (const Object *m = TheGameLogic->findObjectByID(horde->getMember(i)))
					if (!m->isEffectivelyDead() && forbids(t, m, FALSE))
						test.forbidden = TRUE;
			}
		}
		if (!test.forbidden)
		{
			if (const RA3CompositeStructureInfoModule *comp = RA3CompositeStructureInfoModule::of(obj))
			{
				for (ObjectID cid : comp->getChildren())
				{
					if (const Object *child = TheGameLogic->findObjectByID(cid))
						if (!child->isEffectivelyDead() && forbids(t, child, FALSE))
						{
							test.forbidden = TRUE;
							break;
						}
				}
			}
		}
	}
	return !test.forbidden;
}

struct WantedInfo
{
	Int invisType = -1;
	Bool byFriend = FALSE;
	const SageFXList *enteringFX = nullptr;
	const SageFXList *leavingFX = nullptr;
};

/// 4E68F0 (RA3 E1) / 4E0113 (CC3 E2): the reasons over go; the first STEALTH reason (or CAMOUFLAGE if none) makes it invisible
WantedInfo evalWanted(const Object *obj, Record &r)
{
	WantedInfo info;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (size_t i = 0; i < r.reasons.size();)	// (4DF590 / 4BB345)
	{
		if (!r.reasons[i].holds && r.reasons[i].until != 0 && now > r.reasons[i].until)
			r.reasons.erase(r.reasons.begin() + i);
		else
			++i;
	}
	for (size_t i = 0; i < r.reasons.size();)
	{
		Reason &reason = r.reasons[i];
		const Bool wasHolding = reason.holds;
		Bool byFriend = FALSE;
		reason.holds = (reason.until == 0 || now <= reason.until) && allowed(obj, r, *reason.why, byFriend);
		if (reason.holds)
		{
			if (reason.why->m_invisibilityType == 0)
			{
				if (!wasHolding && info.enteringFX == nullptr)
					info.enteringFX = reason.why->m_enteringStealthFX;
				info.invisType = 0;
				return info;
			}
			info.invisType = 1;
			++i;
			continue;
		}
		if (wasHolding)
		{
			if (info.leavingFX == nullptr)
				info.leavingFX = reason.why->m_leavingStealthFX;
			if (byFriend)
				info.byFriend = TRUE;
			if ((reason.why->m_options & RA3InvisibilityTemplate::OPT_DISCONTINUE_WHEN_REVEALED) != 0)
			{
				r.reasons.erase(r.reasons.begin() + i);
				continue;
			}
		}
		++i;
	}
	return info;
}

void playStealthSound(const Object *obj, const AudioEventRTS *sound)
{
	AudioEventRTS event = *sound;
	event.setObjectID(obj->getID());
	TheAudio->addAudioEvent(&event);
}

void setSeenOnOne(Object *obj, Int seen)
{
	RA3WeaponStatuses::set(obj, "INVISIBLE_DETECTED", seen == SEEN_BY_ENEMY);
	RA3WeaponStatuses::set(obj, "INVISIBLE_DETECTED_BY_FRIEND", seen == SEEN_BY_FRIEND);
	obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_DETECTED), seen != SEEN_NOT);	// (the engine's)
}

void setSeen(Object *obj, Record &r, Int seen)
{
	r.seen = seen;
	setSeenOnOne(obj, seen);
	if (const RA3HordeContain *horde = RA3HordeContain::of(obj))
	{
		for (Int i = 0; i < horde->getMemberCount(); ++i)
			if (Object *m = TheGameLogic->findObjectByID(horde->getMember(i)))
				if (!m->isEffectivelyDead())
					setSeenOnOne(m, seen);
	}
}

void applyInvisFlagsOnOne(Object *obj, Bool invisible, Int invisType)
{
	const ModelConditionFlagType mcFlag = invisType == 1 ? MODELCONDITION_INVISIBLE_CAMOUFLAGE : MODELCONDITION_INVISIBLE_STEALTH;
	if (invisible)
	{
		obj->clearModelConditionState(invisType == 1 ? MODELCONDITION_INVISIBLE_STEALTH : MODELCONDITION_INVISIBLE_CAMOUFLAGE);
		obj->setModelConditionState(mcFlag);
		obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_STEALTHED));
	}
	else
	{
		obj->clearModelConditionState(MODELCONDITION_INVISIBLE_STEALTH);
		obj->clearModelConditionState(MODELCONDITION_INVISIBLE_CAMOUFLAGE);
		if (!obj->testStatus(OBJECT_STATUS_DISGUISED))
			obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_STEALTHED));
	}
}

void syncMemberSquadInvisibility(const Object *member)
{
	if (!RA3InvisibilityManager::cc3On())
		return;
	Object *squad = RA3HordeMemberUpdate::squadOf(member);
	if (squad == nullptr || s_records.find(squad->getID()) != s_records.end())
		return;
	const RA3HordeContain *horde = RA3HordeContain::of(squad);
	if (horde == nullptr || horde->getMemberCount() == 0)
		return;
	Bool allInvisible = TRUE;
	Bool anyAlive = FALSE;
	for (Int i = 0; i < horde->getMemberCount(); ++i)
	{
		const Object *m = TheGameLogic->findObjectByID(horde->getMember(i));
		if (m == nullptr || m->isEffectivelyDead())
			continue;
		anyAlive = TRUE;
		if (!RA3InvisibilityManager::isInvisible(m))
		{
			allInvisible = FALSE;
			break;
		}
	}
	applyInvisFlagsOnOne(squad, anyAlive && allInvisible, 0);
}

/// 4DC260, 4D8AF0 (RA3 E1) / 4BB392 (CC3 E2): at once. One that shows is marked as detected for the frames. TRUE: it showed itself
Bool change(Object *obj, Record &r, const WantedInfo &w, UnsignedInt frames, Bool byFriend)
{
	const Bool invisible = w.invisType >= 0;
	if (invisible == r.invisible && (!invisible || w.invisType == r.invisType))
		return FALSE;
	const Bool wasInvisible = r.invisible;
	const Int prevType = r.invisType;
	r.invisible = invisible;
	if (invisible)
		r.invisType = w.invisType;

	applyInvisFlagsOnOne(obj, invisible, r.invisType);
	if (const RA3HordeContain *horde = RA3HordeContain::of(obj))
	{
		for (Int i = 0; i < horde->getMemberCount(); ++i)
			if (Object *m = TheGameLogic->findObjectByID(horde->getMember(i)))
				if (!m->isEffectivelyDead())
					applyInvisFlagsOnOne(m, invisible, r.invisType);
	}
	syncMemberSquadInvisibility(obj);

	if (invisible)
	{
		if (!wasInvisible && r.invisType == 0 && w.enteringFX != nullptr && obj->getDrawable() != nullptr)
			SageFXList::doFXObj(w.enteringFX, obj);
		return FALSE;
	}
	if (prevType == 0 && w.leavingFX != nullptr && obj->getDrawable() != nullptr)
		SageFXList::doFXObj(w.leavingFX, obj);
	r.seenUntil = max(r.seenUntil, TheGameLogic->getFrame() + frames);
	if (obj->getDrawable() != nullptr && r.seen == SEEN_NOT)
		playStealthSound(obj, obj->getTemplate()->getSoundStealthOff());
	setSeen(obj, r, (byFriend || w.byFriend) ? SEEN_BY_FRIEND : SEEN_BY_ENEMY);
	return TRUE;
}

Real waveOpacity(const Record &r)
{
	const Real lo = min(r.opacityMin, r.opacityMax);
	const Real hi = max(r.opacityMin, r.opacityMax);
	const Real phase = fmodf((Real)TheGameLogic->getFrame() * SageUnitAISettings::get().opacityPhasePerFrame(), 2.0f * PI);
	return 0.5f * (lo + hi) + 0.5f * (hi - lo) * (Real)DetMath::sin(phase);
}

void showLookOnOne(Object *obj, const Record &r, StealthLookType look)
{
	Drawable *draw = obj->getDrawable();
	if (draw == nullptr)
		return;
	if (look == STEALTHLOOK_NONE ? obj->testStatus(OBJECT_STATUS_DISGUISED) : obj->isEffectivelyDead())
		return;
	if (RA3DrawableExtension::stealthFadeOn())
	{
		RA3DrawableExtension::showStealth(draw, look);
		return;
	}
	const Bool changed = draw->getStealthLook() != look;
	draw->setStealthLook(look);
	if (r.invisible)
		draw->setEffectiveOpacity(waveOpacity(r));
	else if (changed)
		draw->setEffectiveOpacity(1.0f);
}

/// 4D5F20, 6FDCD0, 6DE2B0 (RA3 E1) / 4C7042 (CC3 E2): how the player at this machine sees it
void showLook(Object *obj, const Record &r)
{
	const Player *viewer = rts::getObservedOrLocalPlayer();
	if (viewer == nullptr)
		return;
	const Team *team = obj->getTeam();
	const Bool ally = !viewer->isPlayerActive() || (team != nullptr && team->getRelationship(viewer->getDefaultTeam()) == ALLIES);
	StealthLookType look = STEALTHLOOK_NONE;
	if (r.invisible)
		look = ally ? STEALTHLOOK_VISIBLE_FRIENDLY : STEALTHLOOK_INVISIBLE;
	else if (r.seen == SEEN_BY_ENEMY)
		look = ally ? STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED : STEALTHLOOK_VISIBLE_DETECTED;
	showLookOnOne(obj, r, look);
	if (const RA3HordeContain *horde = RA3HordeContain::of(obj))
	{
		for (Int i = 0; i < horde->getMemberCount(); ++i)
			if (Object *m = TheGameLogic->findObjectByID(horde->getMember(i)))
				if (!m->isEffectivelyDead())
					showLookOnOne(m, r, look);
	}
}

/// 4E6AF0 (RA3 E1) / 4E0291 (CC3 E2). FALSE: nothing left to keep
Bool look(Object *obj, Record &r)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (RA3InvisibilityManager::cc3On())
	{
		if (now >= r.visibleUntil && r.attackWindowActive)
			r.attackWindowActive = FALSE;
	}

	WantedInfo w;
	Bool attackWindowTriggered = FALSE;
	if (RA3InvisibilityManager::cc3On() && !r.reasons.empty())
	{
		const Real windowSec = r.reasons.front().why->m_noStealthForAttackWindow;
		if (windowSec > 0.0f && !r.attackWindowActive && obj->testStatus(OBJECT_STATUS_IS_ATTACKING))
		{
			const AIUpdateInterface *ai = obj->getAI();
			const Object *victim = ai != nullptr ? ai->getCurrentVictim() : nullptr;
			const Real speed = ai != nullptr ? ai->getCurLocomotorSpeed() : 0.0f;
			if (victim != nullptr && speed > 0.0f)
			{
				const Real dx = obj->getPosition()->x - victim->getPosition()->x;
				const Real dy = obj->getPosition()->y - victim->getPosition()->y;
				const Real dist = sqrtf(dx * dx + dy * dy);
				const Int halfTicks = (Int)ceilf((Real)LOGICFRAMES_PER_SECOND * (windowSec * 0.5f));
				if (dist / speed <= (Real)(halfTicks > 0 ? halfTicks : 0))
				{
					const Int fullTicks = (Int)ceilf((Real)LOGICFRAMES_PER_SECOND * windowSec);
					r.visibleUntil = max(r.visibleUntil, now + (UnsignedInt)(fullTicks > 0 ? fullTicks : 0));
					r.attackWindowActive = TRUE;
					attackWindowTriggered = TRUE;
					for (Reason &reason : r.reasons)
					{
						if (reason.holds && w.leavingFX == nullptr)
							w.leavingFX = reason.why->m_leavingStealthFX;
						reason.holds = FALSE;
					}
				}
			}
		}
	}
	if (!attackWindowTriggered)
		w = evalWanted(obj, r);

	if (RA3InvisibilityManager::cc3On() && r.reasons.empty())
	{
		RA3WeaponStatuses::set(obj, "CAN_STEALTH_FROM_PRODUCER", FALSE);
		if (const RA3HordeContain *horde = RA3HordeContain::of(obj))
		{
			for (Int i = 0; i < horde->getMemberCount(); ++i)
				if (Object *m = TheGameLogic->findObjectByID(horde->getMember(i)))
					RA3WeaponStatuses::set(m, "CAN_STEALTH_FROM_PRODUCER", FALSE);
		}
	}

	Real delay = RA3GameObjectTemplate::of(obj->getTemplate()).getReinvisibilityDelay();
	if (delay < 0.0f)
		delay = RA3InvisibilityManager::cc3On() ? 4.0f : 0.5f;
	const UnsignedInt frames = RA3InvisibilityManager::cc3On()
		? (UnsignedInt)max(0, (Int)ceilf((Real)LOGICFRAMES_PER_SECOND * delay))
		: (UnsignedInt)(Int)((Real)LOGICFRAMES_PER_SECOND * delay);
	if (change(obj, r, w, frames, FALSE))
		r.visibleUntil = max(r.visibleUntil, now + frames);
	if (r.seen != SEEN_NOT && now >= r.seenUntil)	// (4D8BC0 / 4B57B1)
	{
		if (obj->getDrawable() != nullptr && obj->isLocallyControlled())
			playStealthSound(obj, obj->getTemplate()->getSoundStealthOn());
		setSeen(obj, r, SEEN_NOT);
	}
	showLook(obj, r);
	return !r.reasons.empty() || now < r.visibleUntil || now < r.seenUntil;
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool RA3InvisibilityManager::cc3On()
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_INVISIBILITY_OLD");
	return Sage::tiberiumGame() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool RA3InvisibilityManager::on()
{
	if (cc3On())
		return TRUE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_INVIS_MANAGER_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3InvisibilityManager::registerInlineTemplate(const RA3InvisibilityTemplate *tmpl)
{
	if (tmpl != nullptr && !tmpl->m_name.isEmpty())
		s_inlineTemplates[tmpl->m_name.str()] = tmpl;
}

//-------------------------------------------------------------------------------------------------
const RA3InvisibilityTemplate *RA3InvisibilityManager::find(const AsciiString &name)
{
	if (name.isEmpty())
		return nullptr;
	const std::map<std::string, const RA3InvisibilityTemplate *>::const_iterator inl = s_inlineTemplates.find(name.str());
	if (inl != s_inlineTemplates.end())
		return inl->second;
	const std::map<std::string, RA3InvisibilityTemplate>::const_iterator had = s_templates.find(name.str());
	if (had != s_templates.end())
		return &had->second;
	SageAssetManager *mgr = SageAssetManager::active();
	const Sage::Asset *asset = mgr != nullptr ? mgr->find("InvisibilityTemplate", name.str()) : nullptr;
	if (asset == nullptr || !mgr->database().ensureData(asset))
	{
		static Bool told = FALSE;
		if (!told)
			fprintf(stderr, "[ra3invis] no InvisibilityTemplate %s\n", name.str());
		told = TRUE;
		return nullptr;
	}
	const Sage::TokenObject root = Sage::TokenObject::root(*asset);
	RA3InvisibilityTemplate &t = s_templates[name.str()];
	t.m_name = name;
	if (root.has("ForbiddenStatus"))
		readStatuses(root, "ForbiddenStatus", t.m_forbiddenStatus);
	else
		for (const char *status : { "IS_FIRING_WEAPON", "IS_AIMING_WEAPON", "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING", "USING_ABILITY" })
			t.m_forbiddenStatus.push_back(RA3WeaponStatuses::statusIndex(status));
	readStatuses(root, "RequiredStatus", t.m_requiredStatus);
	if (root.has("ForbiddenConditions"))
	{
		// the weapon states are kept as one (weaponBusy): any of the 15 stands for them
		const std::vector<uint32_t> words = root.getFlags("ForbiddenConditions", Sage::ModelConditionWords);
		t.m_forbidsWeaponStates = FALSE;
		for (const Sage::EnumName *e = Sage::ModelConditionNames; e->name; ++e)
			if (strcmp(e->name, "USING_WEAPON_A") == 0 && (size_t)(e->value / 32) < words.size())
				t.m_forbidsWeaponStates = ((words[e->value / 32] >> (e->value % 32)) & 1u) != 0u;
	}
	return &t;
}

//-------------------------------------------------------------------------------------------------
/// 4F98B0 (E1 + E2, 4F9947-4F99EF): one it has only gets its new end; a new one is looked at at once
void RA3InvisibilityManager::add(Object *obj, const RA3InvisibilityTemplate *why, UnsignedInt frames)
{
	if (obj == nullptr || why == nullptr || !on())
		return;
	Record &r = s_records[obj->getID()];
	const UnsignedInt until = frames != 0 ? TheGameLogic->getFrame() + frames : 0;
	for (Reason &reason : r.reasons)
		if (reason.why == why)
		{
			reason.until = until;
			return;
		}
	Reason reason;
	reason.why = why;
	reason.until = until;
	r.reasons.push_back(reason);
	look(obj, r);
}

//-------------------------------------------------------------------------------------------------
/// CC3 1.9 4EFA34, 4EFB44 (E2): stores opacityMin/opacityMax on the record and evaluates immediately on first grant
void RA3InvisibilityManager::addCC3(Object *obj, const RA3InvisibilityTemplate *why, UnsignedInt frames, Real opacityMin, Real opacityMax)
{
	if (obj == nullptr || why == nullptr || !cc3On())
		return;
	Record &r = s_records[obj->getID()];
	r.opacityMin = opacityMin;
	r.opacityMax = opacityMax;
	const UnsignedInt until = frames != 0 ? TheGameLogic->getFrame() + frames : 0;
	for (Reason &reason : r.reasons)
		if (reason.why == why)
		{
			reason.until = until;
			return;
		}
	Reason reason;
	reason.why = why;
	reason.until = until;
	r.reasons.push_back(reason);
	look(obj, r);
}

//-------------------------------------------------------------------------------------------------
/// 4F9A00 (RA3 E1) / 4EFC3C (CC3 E2): any object can be; one that is not invisible may not become it for the frames
Bool RA3InvisibilityManager::detect(Object *obj, const Object *by, UnsignedInt frames)
{
	if (obj == nullptr || !on())
		return FALSE;
	Record &r = s_records[obj->getID()];
	const UnsignedInt until = TheGameLogic->getFrame() + frames;
	const Player *seer = by != nullptr ? by->getControllingPlayer() : nullptr;
	const Player *owner = obj->getControllingPlayer();
	const Bool byFriend = seer != nullptr && owner != nullptr && seer->getRelationship(RA3Player::givenTeam(owner)) == ALLIES;
	r.visibleUntil = max(r.visibleUntil, until);
	const WantedInfo w = evalWanted(obj, r);
	if (change(obj, r, w, frames, byFriend))
		return TRUE;
	r.seenUntil = max(r.seenUntil, until);
	// (4F9BBE-4F9BD0, E1) Red Alert 3: one that shows already gets the time only, not the statuses 99 / 100 (4D8AF0 sets them, called from 4DC260 as it
	// comes out). Command & Conquer 3 (4EFC3C): the statuses too
	if (cc3On())
		setSeen(obj, r, byFriend ? SEEN_BY_FRIEND : SEEN_BY_ENEMY);
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void RA3InvisibilityManager::update()
{
	for (Records::iterator it = s_records.begin(); it != s_records.end();)
	{
		Object *obj = TheGameLogic->findObjectByID(it->first);
		if (obj == nullptr || obj->isDestroyed() || !look(obj, it->second))
			it = s_records.erase(it);
		else
			++it;
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3InvisibilityManager::isInvisible(const Object *obj)
{
	if (obj == nullptr || s_records.empty())
		return FALSE;
	const Records::const_iterator it = s_records.find(obj->getID());
	if (it != s_records.end() && it->second.invisible)
		return TRUE;
	if (cc3On())
	{
		if (const Object *squad = RA3HordeMemberUpdate::squadOf(obj))
		{
			const Records::const_iterator sit = s_records.find(squad->getID());
			if (sit != s_records.end() && sit->second.invisible)
				return TRUE;
		}
	}
	return FALSE;
}

Bool RA3InvisibilityManager::isDetected(const Object *obj)
{
	if (obj == nullptr || s_records.empty())
		return FALSE;
	const Records::const_iterator it = s_records.find(obj->getID());
	if (it != s_records.end() && it->second.seen != SEEN_NOT)
		return TRUE;
	if (cc3On())
	{
		if (const Object *squad = RA3HordeMemberUpdate::squadOf(obj))
		{
			const Records::const_iterator sit = s_records.find(squad->getID());
			if (sit != s_records.end() && sit->second.seen != SEEN_NOT)
				return TRUE;
		}
	}
	return FALSE;
}

Bool RA3InvisibilityManager::getCC3FriendlyOpacity(const Object *obj, Real &opacity)
{
	if (obj == nullptr || !cc3On() || s_records.empty())
		return FALSE;
	Records::const_iterator it = s_records.find(obj->getID());
	if (it == s_records.end())
	{
		const Object *squad = RA3HordeMemberUpdate::squadOf(obj);
		if (squad != nullptr)
			it = s_records.find(squad->getID());
	}
	if (it == s_records.end() || !it->second.invisible)
		return FALSE;
	opacity = waveOpacity(it->second);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// (the statuses 99, 100, the engine's STEALTHED and DETECTED and the model condition are the object's own, saved with it)
void RA3InvisibilityManager::xfer(Xfer *xfer, const Object *obj)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	Records::iterator it = s_records.find(obj->getID());
	Bool has = it != s_records.end();
	xfer->xferBool(&has);
	if (loading && it != s_records.end())
		s_records.erase(it);
	if (!has)
		return;
	Record &r = s_records[obj->getID()];
	xfer->xferUnsignedInt(&r.visibleUntil);
	xfer->xferUnsignedInt(&r.seenUntil);
	xfer->xferBool(&r.invisible);
	xfer->xferInt(&r.seen);
	if (cc3On())
	{
		xfer->xferInt(&r.invisType);
		xfer->xferReal(&r.opacityMin);
		xfer->xferReal(&r.opacityMax);
		xfer->xferBool(&r.attackWindowActive);
	}
	UnsignedShort count = (UnsignedShort)r.reasons.size();
	xfer->xferUnsignedShort(&count);
	for (UnsignedShort i = 0; i < count; ++i)
	{
		Reason reason = loading ? Reason() : r.reasons[i];
		AsciiString name = loading ? AsciiString::TheEmptyString : reason.why->m_name;
		xfer->xferAsciiString(&name);
		xfer->xferUnsignedInt(&reason.until);
		xfer->xferBool(&reason.holds);
		if (loading && (reason.why = find(name)) != nullptr)
			r.reasons.push_back(reason);
	}
}

void RA3InvisibilityManager::reset()
{
	s_records.clear();
	s_templates.clear();	// (a map's stream may have its own)
}
