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

// WeaponEffect.cpp -- see WeaponEffect.h: the standard effect, the filters, what is kept of both.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/INI.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponEffect.h"

/// WeaponAimScope: the weapon, its shooter and what it was fired at
static const WeaponTemplate *s_aimWeapon = nullptr;
static ObjectID s_aimSource = INVALID_ID;
static ObjectID s_aimed = INVALID_ID;

WeaponAimScope::WeaponAimScope(const WeaponTemplate *weapon, ObjectID source, ObjectID aimed) :
	m_prevWeapon(s_aimWeapon), m_prevSource(s_aimSource), m_prevAimed(s_aimed)
{
	s_aimWeapon = weapon;
	s_aimSource = source;
	s_aimed = aimed;
}

WeaponAimScope::~WeaponAimScope()
{
	s_aimWeapon = m_prevWeapon;
	s_aimSource = m_prevSource;
	s_aimed = m_prevAimed;
}

ObjectID WeaponAimScope::aimedFor(const WeaponTemplate *weapon, ObjectID source)
{
	return weapon != nullptr && weapon == s_aimWeapon && source == s_aimSource ? s_aimed : INVALID_ID;
}

namespace
{

std::vector<WeaponEffect *> &allEffects()
{
	static std::vector<WeaponEffect *> s_all;
	return s_all;
}

std::vector<WeaponObjectFilter *> &allFilters()
{
	static std::vector<WeaponObjectFilter *> s_all;
	return s_all;
}

// --- Standard: the engine weapon's own fields --------------------------------------------------
class StandardEffect : public WeaponEffect
{
public:
	virtual void apply(const WeaponHit &hit) const override
	{
		hit.weapon->dealStandardDamage(hit.sourceID, hit.victimID, hit.pos, *hit.bonus, hit.isProjectileDetonation);
	}
	virtual const char *getTypeName() const override { return "Standard"; }
};

} // namespace

void WeaponEffect::keep(WeaponEffect *effect)
{
	allEffects().push_back(effect);
}

const WeaponEffect *WeaponEffect::standard()
{
	static StandardEffect s_standard;
	return &s_standard;
}

const WeaponObjectFilter *WeaponEffect::parseFilter(INI *ini)
{
	WeaponObjectFilter *f = new WeaponObjectFilter;
	allFilters().push_back(f);
	f->parse(ini);
	return f;
}

const WeaponObjectFilter *WeaponEffect::createFilterFromSageString(const char *text)
{
	WeaponObjectFilter *f = new WeaponObjectFilter;
	allFilters().push_back(f);
	if (text && *text)
		f->parseString(text);
	return f;
}

void WeaponEffect::deleteAll()
{
	for (WeaponEffect *e : allEffects())
		delete e;
	allEffects().clear();
	for (WeaponObjectFilter *f : allFilters())
		delete f;
	allFilters().clear();
}
