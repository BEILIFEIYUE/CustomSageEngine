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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: Armor.h /////////////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, March 2002
// Desc:   Damage Multiplier Descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/NameKeyGenerator.h"
#include "Common/STLTypedefs.h"
#include "GameLogic/Damage.h"

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class ArmorStore;
class SageBinaryBinder;

//-------------------------------------------------------------------------------------------------
/**
	An Armor encapsulates the a particular type of actual modifier to damage taken, in order
	to simulate different materials, and to help make game balance easier to adjust.
*/
//-------------------------------------------------------------------------------------------------
class ArmorTemplate
{
	friend class ArmorStore;	// parses the RA3 scalars by offset
	friend class SageBinaryBinder;
public:

	ArmorTemplate();

	void clear();

	/**
		This is the real "meat" of the class: given a damage type and amount, adjust the damage
		and return the amount that should be dealt.
	*/
	Real adjustDamage(DamageType t, Real damage) const;

	/**
		Red Alert 3 armor: extra damage when hit from the side or from behind
		(SideDamageScalar, RearDamageScalar; 1 = none, which is every engine armor).
		Returns the factor for damage coming from attackerPos onto a victim at victimPos
		facing victimAngle.
	*/
	Real directionalScalar(const Coord3D& victimPos, Real victimAngle, const Coord3D& attackerPos) const;
	Bool hasDirectionalScalars() const { return m_sideScalar != 1.0f || m_rearScalar != 1.0f; }

	/** OpenCNC (rules 4, E95 11-30, the armor package: AR-4 / AR-2; r42 result B part 2 six-3 B; 6FA100, E1 + E2) an imported
		Red Alert 3 armor's own table (the importer's RA3ArmorDefault and RA3Armor lines: the compiled entries in their order,
		repeats kept, each its value as the data holds it and as the Armor lines have it). ra3Coefficient: the first entry of
		the type (firstMatch; else the last, as the Armor lines' later one overwrites), else the default; its value as the data
		holds it (raw; else the percentage's). adjustDamage uses it under rules 4 */
	Real ra3Coefficient(DamageType t, Bool firstMatch, Bool raw) const;
	static void parseRA3Armor( INI* ini, void *instance, void* /* store */, const void* /* userData */ );
	static void parseRA3ArmorDefault( INI* ini, void *instance, void* /* store */, const void* /* userData */ );

	static void parseArmorCoefficients( INI* ini, void *instance, void* /* store */, const void* userData );

protected:

private:
	Real						m_damageCoefficient[DAMAGE_NUM_TYPES];	///< modifiers to damage
	Real						m_damageScalar;			///< RA3 DamageScalar: applies to every damage type (1 = none)
	Real						m_sideScalar;			///< RA3 SideDamageScalar (1 = none)
	Real						m_rearScalar;			///< RA3 RearDamageScalar (1 = none)
	// OpenCNC (rules 4, E95 11-30, the armor package) Red Alert 3's own table (ra3Coefficient)
	struct RA3Entry { Int type; Real raw; Real pct; };
	std::vector<RA3Entry>	m_ra3Entries;		///< RA3Armor: the compiled order, repeats kept
	Real						m_ra3DefaultRaw;	///< RA3ArmorDefault: as the data holds it
	Real						m_ra3DefaultPct;	///< RA3ArmorDefault: as the "Armor = DEFAULT" line has it
	Bool						m_ra3Table;			///< an RA3ArmorDefault / RA3Armor line read
};

//-------------------------------------------------------------------------------------------------
class Armor
{
public:

	inline Armor(const ArmorTemplate* tmpl = nullptr) : m_template(tmpl)
	{
	}

	inline Real adjustDamage(DamageType t, Real damage) const
	{
		return m_template ? m_template->adjustDamage(t, damage) : damage;
	}

	inline void clear()
	{
		m_template = nullptr;
	}

	/// side/rear damage factor (1 when the armor has none)
	inline Real directionalScalar(const Coord3D& victimPos, Real victimAngle, const Coord3D& attackerPos) const
	{
		return (m_template && m_template->hasDirectionalScalars()) ? m_template->directionalScalar(victimPos, victimAngle, attackerPos) : 1.0f;
	}

private:
	const ArmorTemplate* m_template;		///< the kind of armor this is
};

//------------------------------------------------------------------------------------------------
/** Interface class for TheArmorStore, which is just a convenient place for us to
	* store each Armor we read from INI together in a list, with some access
	* methods for finding Armors */
//-------------------------------------------------------------------------------------------------
class ArmorStore : public SubsystemInterface
{
	friend class SageBinaryBinder;

public:

	ArmorStore();
	virtual ~ArmorStore() override;

	virtual void init() override { }
	virtual void reset() override { }
	virtual void update() override { }

	const ArmorTemplate* findArmorTemplate(NameKeyType namekey) const;
	/**
		Find the Armor with the given name. If no such Armor exists, return null.
	*/
	const ArmorTemplate* findArmorTemplate(const AsciiString& name) const;
	const ArmorTemplate* findArmorTemplate(const char* name) const;

	inline Armor makeArmor(const ArmorTemplate *tmpl) const
	{
		return Armor(tmpl);	// my, that was easy
	}

	static void parseArmorDefinition(INI* ini);

private:

	typedef std::hash_map< NameKeyType, ArmorTemplate, rts::hash<NameKeyType>, rts::equal_to<NameKeyType>/**/> ArmorTemplateMap;
	ArmorTemplateMap m_armorTemplates;

};

// EXTERNALS //////////////////////////////////////////////////////////////////////////////////////
extern ArmorStore *TheArmorStore;
