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
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Invisibility.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Pathfinder.h"

namespace
{

enum Seen { SEEN_NOT, SEEN_BY_FRIEND, SEEN_BY_ENEMY };	// statuses: none, 99, 100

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
};

typedef std::map<ObjectID, Record> Records;	// by the objects' numbers, as the original's tree
Records s_records;
std::map<std::string, RA3InvisibilityTemplate> s_templates;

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

Bool forbids(const RA3InvisibilityTemplate &t, const Object *obj)	// 4DC1E0
{
	for (Int index : t.m_forbiddenStatus)
		if (RA3WeaponStatuses::isOn(obj, index))
			return TRUE;
	return t.m_forbidsWeaponStates && RA3ObjectExtension::weaponBusy(obj) > 0;
}

struct RiderTest
{
	const RA3InvisibilityTemplate *why;
	Bool forbidden;
};

void testRider(Object *rider, void *data)
{
	RiderTest &test = *static_cast<RiderTest *>(data);
	if (test.forbidden)
		return;
	if (forbids(*test.why, rider))
		test.forbidden = TRUE;
	else if (ContainModuleInterface *contain = rider->getContain())
		contain->iterateContained(testRider, data, TRUE);
}

/// 4E33C0 (E1): whether the reason holds now
Bool allowed(const Object *obj, const Record &r, const RA3InvisibilityTemplate &t)
{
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
	RiderTest test = { &t, FALSE };
	if (ContainModuleInterface *contain = obj->getContain())
		contain->iterateContained(testRider, &test, TRUE);
	return !test.forbidden;
}

/// 4E68F0 (E1): the reasons over go (one that held, only once it has been found not to); the first that holds makes it invisible
Bool wanted(const Object *obj, Record &r)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	for (size_t i = 0; i < r.reasons.size();)	// (4DF590)
	{
		if (!r.reasons[i].holds && r.reasons[i].until != 0 && now > r.reasons[i].until)
			r.reasons.erase(r.reasons.begin() + i);
		else
			++i;
	}
	for (Reason &reason : r.reasons)
	{
		reason.holds = (reason.until == 0 || now <= reason.until) && allowed(obj, r, *reason.why);
		if (reason.holds)
			return TRUE;
	}
	return FALSE;
}

void playStealthSound(const Object *obj, const AudioEventRTS *sound)
{
	AudioEventRTS event = *sound;
	event.setObjectID(obj->getID());
	TheAudio->addAudioEvent(&event);
}

void setSeen(Object *obj, Record &r, Int seen)
{
	r.seen = seen;
	RA3WeaponStatuses::set(obj, "INVISIBLE_DETECTED", seen == SEEN_BY_ENEMY);
	RA3WeaponStatuses::set(obj, "INVISIBLE_DETECTED_BY_FRIEND", seen == SEEN_BY_FRIEND);
	obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_DETECTED), seen != SEEN_NOT);	// (the engine's)
}

/// 4DC260, 4D8AF0 (E1): at once. One that shows is marked as detected for the frames, whatever made it show. TRUE: it showed itself
Bool change(Object *obj, Record &r, Bool invisible, UnsignedInt frames, Bool byFriend)
{
	if (invisible == r.invisible)
		return FALSE;
	r.invisible = invisible;
	if (invisible)
	{
		obj->setModelConditionState(MODELCONDITION_INVISIBLE_STEALTH);
		obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_STEALTHED));	// (the engine's, for what reads it)
		return FALSE;
	}
	obj->clearModelConditionState(MODELCONDITION_INVISIBLE_STEALTH);
	if (!obj->testStatus(OBJECT_STATUS_DISGUISED))	// (a disguise keeps the engine's on)
		obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_STEALTHED));
	r.seenUntil = max(r.seenUntil, TheGameLogic->getFrame() + frames);
	if (obj->getDrawable() != nullptr && r.seen == SEEN_NOT)
		playStealthSound(obj, obj->getTemplate()->getSoundStealthOff());
	setSeen(obj, r, byFriend ? SEEN_BY_FRIEND : SEEN_BY_ENEMY);
	return TRUE;
}

/// 4D5F20, 6FDCD0, 6DE2B0 (E1): how the player at this machine sees it
void showLook(Object *obj, const Record &r)
{
	Drawable *draw = obj->getDrawable();
	const Player *viewer = rts::getObservedOrLocalPlayer();
	if (draw == nullptr || viewer == nullptr)
		return;
	const Team *team = obj->getTeam();
	const Bool ally = !viewer->isPlayerActive() || (team != nullptr && team->getRelationship(viewer->getDefaultTeam()) == ALLIES);
	StealthLookType look = STEALTHLOOK_NONE;
	if (r.invisible)
		look = ally ? STEALTHLOOK_VISIBLE_FRIENDLY : STEALTHLOOK_INVISIBLE;
	else if (r.seen == SEEN_BY_ENEMY)
		look = ally ? STEALTHLOOK_VISIBLE_FRIENDLY_DETECTED : STEALTHLOOK_VISIBLE_DETECTED;
	if (look == STEALTHLOOK_NONE ? obj->testStatus(OBJECT_STATUS_DISGUISED) : obj->isEffectivelyDead())	// (the disguise's own look)
		return;
	if (RA3DrawableExtension::stealthFadeOn())
	{
		RA3DrawableExtension::showStealth(draw, look);
		return;
	}
	const Bool changed = draw->getStealthLook() != look;
	draw->setStealthLook(look);
	// (532AC0: the opacity's wave is the frame's, the same for all)
	if (r.invisible)
	{
		const Real phase = fmodf((Real)TheGameLogic->getFrame() * SageUnitAISettings::get().opacityPhasePerFrame(), 2.0f * PI);
		draw->setEffectiveOpacity(0.5f + 0.5f * (Real)DetMath::sin(phase));
	}
	else if (changed)
		draw->setEffectiveOpacity(1.0f);
}

/// 4E6AF0 (E1). FALSE: nothing left to keep
Bool look(Object *obj, Record &r)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	Real delay = RA3GameObjectTemplate::of(obj->getTemplate()).getReinvisibilityDelay();
	if (delay < 0.0f)
		delay = 0.5f;	// (the field's default)
	const UnsignedInt frames = (UnsignedInt)(Int)((Real)LOGICFRAMES_PER_SECOND * delay);
	if (change(obj, r, wanted(obj, r), frames, FALSE))
		r.visibleUntil = max(r.visibleUntil, now + frames);
	if (r.seen != SEEN_NOT && now >= r.seenUntil)	// (4D8BC0)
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
Bool RA3InvisibilityManager::on()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_INVIS_MANAGER_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
const RA3InvisibilityTemplate *RA3InvisibilityManager::find(const AsciiString &name)
{
	if (name.isEmpty())
		return nullptr;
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
/// 4F9A00 (E1): any object can be; one that is not invisible may not become it for the frames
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
	if (change(obj, r, wanted(obj, r), frames, byFriend))
		return TRUE;
	r.seenUntil = max(r.seenUntil, until);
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
	return it != s_records.end() && it->second.invisible;
}

Bool RA3InvisibilityManager::isDetected(const Object *obj)
{
	if (obj == nullptr || s_records.empty())
		return FALSE;
	const Records::const_iterator it = s_records.find(obj->getID());
	return it != s_records.end() && it->second.seen != SEEN_NOT;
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
