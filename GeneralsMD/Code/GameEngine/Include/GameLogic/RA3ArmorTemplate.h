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
// RA3ArmorTemplate.h -- Standalone 1:1 Red Alert 3 / Uprising ArmorTemplate
// & Store (AssetTypeArmorTemplate.xsd: ArmorTemplate 0x2856515F, retail
// 0x006FA100), completely decoupled from Zero Hour Armor.h and Damage.h.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/SubsystemInterface.h"
#include "GameLogic/Damage.h"
#include "GameLogic/RA3ArmorTemplateSet.h"

#include <map>
#include <vector>

class INI;
class ThingTemplate;
namespace Sage { struct Asset; }

/// Canonical Red Alert 3 / Uprising DamageType enum (0..38, including Uprising NEUTRON = 38)
enum RA3DamageType CPP_11(: Int)
{
	RA3_DAMAGE_FORCE = 0,
	RA3_DAMAGE_CRUSH = 1,
	RA3_DAMAGE_SLASH = 2,
	RA3_DAMAGE_PIERCE = 3,
	RA3_DAMAGE_FLAME = 4,
	RA3_DAMAGE_HEALING = 5,
	RA3_DAMAGE_UNRESISTABLE = 6,
	RA3_DAMAGE_WATER = 7,
	RA3_DAMAGE_PENALTY = 8,
	RA3_DAMAGE_FALLING = 9,
	RA3_DAMAGE_BLAST = 10,
	RA3_DAMAGE_REFLECTED = 11,
	RA3_DAMAGE_PASSENGER = 12,
	RA3_DAMAGE_MAGIC = 13,
	RA3_DAMAGE_UNDEFINED = 14,
	RA3_DAMAGE_LOGICAL_FIRE = 15,
	RA3_DAMAGE_POISON = 16,
	RA3_DAMAGE_LASER = 17,
	RA3_DAMAGE_PLASMA = 18,
	RA3_DAMAGE_FIRE = 19,
	RA3_DAMAGE_ROCKET = 20,
	RA3_DAMAGE_GUN = 21,
	RA3_DAMAGE_CANNON = 22,
	RA3_DAMAGE_GRENADE = 23,
	RA3_DAMAGE_SNIPER = 24,
	RA3_DAMAGE_MINE = 25,
	RA3_DAMAGE_TIBERIUM = 26,
	RA3_DAMAGE_STORM_SHIELD = 27,
	RA3_DAMAGE_MELEE = 28,
	RA3_DAMAGE_AUTO_CANNON = 29,
	RA3_DAMAGE_IMPACT = 30,
	RA3_DAMAGE_EXPLOSIVE = 31,
	RA3_DAMAGE_CONCUSSIVE = 32,
	RA3_DAMAGE_FLAK = 33,
	RA3_DAMAGE_PRISM = 34,
	RA3_DAMAGE_TESLA = 35,
	RA3_DAMAGE_KI = 36,
	RA3_DAMAGE_RADIATION = 37,
	RA3_DAMAGE_NEUTRON = 38,

	RA3_DAMAGE_NUM_TYPES = 39
};

/// Scoped hit context carrying RA3-native DamageFXType and native RA3DamageType (e.g. NEUTRON = 38)
/// across Object::attemptDamage without polluting Zero Hour DamageInfoInput.
class RA3DamageHitScope
{
public:
	explicit RA3DamageHitScope(Int damageFXType, Int nativeRA3DamageType = -1)
		: m_damageFXType(damageFXType),
		  m_nativeRA3DamageType(nativeRA3DamageType),
		  m_prev(s_current)
	{
		s_current = this;
	}

	~RA3DamageHitScope()
	{
		s_current = m_prev;
	}

	/// (75B330's +12, +36) the shot that does it, and the point it is shown at; without a point its hurt effect is the victim's own
	void showAt(ObjectID shot, const Coord3D *point)
	{
		m_shot = shot;
		m_hasPoint = point != nullptr;
		if (point != nullptr)
			m_point = *point;
	}
	static ObjectID currentShot() { return s_current ? s_current->m_shot : INVALID_ID; }
	static const Coord3D *currentPoint() { return s_current && s_current->m_hasPoint ? &s_current->m_point : nullptr; }

	static Int currentDamageFXType() { return s_current ? s_current->m_damageFXType : -1; }
	static Int currentRA3DamageType() { return s_current ? s_current->m_nativeRA3DamageType : -1; }

private:
	Int m_damageFXType;
	Int m_nativeRA3DamageType;
	ObjectID m_shot = INVALID_ID;
	Bool m_hasPoint = FALSE;
	Coord3D m_point = { 0.0f, 0.0f, 0.0f };
	const RA3DamageHitScope *m_prev;
	static const RA3DamageHitScope *s_current;
};

class RA3ArmorTemplate
{
public:
	struct Entry
	{
		Int damageType; ///< RA3DamageType (0..38)
		Real raw;       ///< compiled binary float (e.g. 20 * 0.01f = 0.199999988f)
		Real pct;       ///< INI quantized percent float
	};

	RA3ArmorTemplate();

	void clear();
	void initFromAsset(const Sage::Asset &asset, Sage::Game game = Sage::currentGame());

	static Int mapEngineDamageToRA3(DamageType t);
	static Int mapDamageNameToRA3(const char *name);

	/// Retail 0x006FA100: dynamic vector lookup (first-match in rules 4)
	Real coefficientForRA3Type(Int ra3DamageType, Bool firstMatch, Bool raw) const;
	Real adjustRA3Damage(Int ra3DamageType, Real damage) const;
	Real adjustDamage(DamageType engineType, Real damage) const;

	Real directionalScalar(const Coord3D &victimPos, Real victimAngle, const Coord3D &attackerPos) const;
	Bool hasDirectionalScalars() const { return m_sideDamageScalar != 1.0f || m_rearDamageScalar != 1.0f; }

	Real getDamageScalar() const { return m_damageScalar; }
	Real getSideDamageScalar() const { return m_sideDamageScalar; }
	Real getRearDamageScalar() const { return m_rearDamageScalar; }
	Real getFlankedPenalty() const { return m_flankedPenalty; }

	static void parseINIEntry(INI *ini, void *instance, void *store, const void *userData);
	static void parseINIRawEntry(INI *ini, void *instance, void *store, const void *userData);
	static void parseINIRawDefault(INI *ini, void *instance, void *store, const void *userData);

private:
	friend class RA3ArmorTemplateStore;
	Real m_defaultRaw;
	Real m_defaultPct;
	Real m_damageScalar;
	Real m_sideDamageScalar;
	Real m_rearDamageScalar;
	Real m_flankedPenalty;
	enum { WHOLE, SIDE, REAR };
	Real m_rawScalars[3] = { 1.0f, 1.0f, 1.0f };	///< DamageScalar, SideDamageScalar, RearDamageScalar as the data has them
	std::vector<Entry> m_entries;
	static Bool rawOn();
	static Bool sidesOn();
};

class RA3Armor
{
public:
	inline RA3Armor(const RA3ArmorTemplate *tmpl = nullptr) : m_template(tmpl) {}

	inline void clear() { m_template = nullptr; }
	inline const RA3ArmorTemplate *getTemplate() const { return m_template; }

	inline Real adjustDamage(DamageType t, Real damage) const
	{
		return m_template ? m_template->adjustDamage(t, damage) : damage;
	}

	inline Real directionalScalar(const Coord3D &victimPos, Real victimAngle, const Coord3D &attackerPos) const
	{
		return (m_template && m_template->hasDirectionalScalars())
			? m_template->directionalScalar(victimPos, victimAngle, attackerPos)
			: 1.0f;
	}

private:
	const RA3ArmorTemplate *m_template;
};

class RA3ArmorTemplateStore : public SubsystemInterface
{
public:
	RA3ArmorTemplateStore();
	virtual ~RA3ArmorTemplateStore() override;

	virtual void init() override;
	virtual void reset() override;
	virtual void update() override {}

	RA3ArmorTemplate &createOrReplace(NameKeyType key);
	RA3ArmorTemplate &createOrReplace(const char *name);

	const RA3ArmorTemplate *findArmorTemplate(NameKeyType key) const;
	const RA3ArmorTemplate *findArmorTemplate(const AsciiString &name) const;
	const RA3ArmorTemplate *findArmorTemplate(const char *name) const;

	inline RA3Armor makeArmor(const RA3ArmorTemplate *tmpl) const { return RA3Armor(tmpl); }

	/// Per-template RA3ArmorTemplateSet table (decoupled from ThingTemplate::m_armorTemplateSets)
	void clearTemplateArmorSets(NameKeyType templateKey);
	void addTemplateArmorSet(NameKeyType templateKey, const RA3ArmorTemplateSet &set);
	const RA3ArmorTemplateSet *findArmorTemplateSet(const ThingTemplate *tmpl, const RA3ArmorSetFlags &flags) const;

	static void parseArmorDefinitionINI(INI *ini);

private:
	struct TemplateArmorTable
	{
		RA3ArmorTemplateSetVector sets;
	};

	std::map<NameKeyType, RA3ArmorTemplate> m_templates;
	std::map<NameKeyType, TemplateArmorTable> m_objectArmorSets;
	RA3ArmorTemplateSet m_emptyArmorSet;
};

extern RA3ArmorTemplateStore *TheRA3ArmorTemplateStore;
