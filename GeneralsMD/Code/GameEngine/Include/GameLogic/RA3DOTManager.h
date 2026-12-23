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
// RA3DOTManager.h -- Standalone 1:1 Red Alert 3 / Uprising Damage-Over-Time
// manager (retail DOTManager, decoupled from RA3AttributeModifierPool).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameType.h"
#include "Common/SubsystemInterface.h"

#include <map>
#include <vector>

class Object;
class Xfer;

class RA3DOTManager : public SubsystemInterface
{
public:
	struct Entry
	{
		Real damage = 0.0f;
		UnsignedInt interval = 1;
		UnsignedInt next = 0;
		UnsignedInt until = 0;
		ObjectID source = INVALID_ID;
		Int damageType = 0;
		Int deathType = 0;
		Bool removeIfHealed = FALSE;
		Real health = 0.0f;
	};

	RA3DOTManager();
	virtual ~RA3DOTManager() override;

	virtual void init() override;
	virtual void reset() override;
	virtual void update() override;

	void addDOT(Object *victim, Real damage, UnsignedInt interval, UnsignedInt frames,
		ObjectID sourceID, Int damageType, Int deathType, Bool removeIfHealed);
	Bool hasDOT(const Object *victim) const;
	void clearForObject(ObjectID victimID);
	void tickObject(Object *victim, UnsignedInt now);

	void xferObjectDOTs(Xfer *xfer, ObjectID victimID);

	static void addDamageOverTime(Object *victim, Real damage, UnsignedInt interval, UnsignedInt frames,
		ObjectID sourceID, Int damageType, Int deathType, Bool removeIfHealed);
	static Bool hasDamageOverTime(const Object *victim);

private:
	std::map<ObjectID, std::vector<Entry> > m_entriesByObject;
};

extern RA3DOTManager *TheRA3DOTManager;
