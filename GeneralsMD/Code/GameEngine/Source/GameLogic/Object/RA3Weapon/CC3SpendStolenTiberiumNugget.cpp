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

// CC3SpendStolenTiberiumNugget.cpp -- Command & Conquer 3 1.9 SpendStolenTiberiumNugget (0x60409A).

#include "PreRTS.h"

#include "Common/LogicSwitch.h"
#include "Common/SageObjectImport.h"
#include "GameLogic/Module/CC3TiberiumThiefSpecialAbilityUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Weapon/CC3SpendStolenTiberiumNugget.h"

//-------------------------------------------------------------------------------------------------
void CC3SpendStolenTiberiumNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_amountToSpend = spec.amount > 0.0f ? (UnsignedInt)spec.amount : 0;
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x60409A: when weapon fires, if shooter has TiberiumThiefSpecialAbilityUpdate with
// m_stolenAmount >= m_amountToSpend, spend m_amountToSpend.
void CC3SpendStolenTiberiumNugget::onWeaponFired(const RA3WeaponTemplate * /*weapon*/, const Object *source,
	Object * /*victim*/, const Coord3D * /*targetPos*/, const WeaponBonus & /*bonus*/) const
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_TIBERIUM_THIEF_OLD");
	if (old != nullptr && old[0] == '1')
		return;
	if (source == nullptr || m_amountToSpend == 0)
		return;

	CC3TiberiumThiefSpecialAbilityUpdate *thief = CC3TiberiumThiefSpecialAbilityUpdate::of(source);
	if (thief != nullptr && thief->getStolenAmount() >= m_amountToSpend)
		thief->spendStolenTiberium(m_amountToSpend);
}
