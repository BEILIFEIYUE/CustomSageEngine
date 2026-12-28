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
// RA3SuppressionUpdate.h -- 1:1 Red Alert 3 / SAGE 2.0 SuppressionUpdate
// (RA3 1.12 0x004D99C0 / 0x007112B0; CC3 1.9 0x4CCC59 / 0x670C33 / 0x5EB6C9 /
// 0x5DC737 / 0x5DC6D2).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/ObjectStatusTypes.h"
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

class RA3Suppression;

//-------------------------------------------------------------------------------------------------
class RA3SuppressionUpdateModuleData : public UpdateModuleData
{
public:
	Real m_suppressability = 0.0f;
	UnsignedInt m_updateDelay = 30;
	UnsignedInt m_suppressionDuration = 90;
	AsciiString m_suppressedModifier;
	AsciiString m_forceMoveModifier;
	ObjectStatusMaskType m_ignoreStatus;
	std::vector<AsciiString> m_ignoreStatusNames;
	UnsignedInt m_ra3UpdateDelayR4 = 15;
	UnsignedInt m_ra3SuppressionDurationR4 = 45;
	AsciiString m_ra3SuppressedModifier;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SuppressionUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3SuppressionUpdate, "RA3SuppressionUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3SuppressionUpdate, RA3SuppressionUpdateModuleData)

public:
	RA3SuppressionUpdate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static RA3SuppressionUpdate *of(const Object *obj);

	void suppress(Real amount, UnsignedInt frames);
	Bool isSuppressed() const;
	Bool ignores() const;

	virtual UpdateSleepTime update() override;

private:
	friend class RA3Suppression;

	struct Given
	{
		Real amount;
		UnsignedInt until;
	};
	std::vector<Given> m_given;
	UnsignedInt m_suppressedUntil;
	Bool m_suppressedOn;
	Bool m_forceMoveOn;
	Bool m_looking;

	void setModifier(const AsciiString &name, Bool &on, Bool want);
};

//-------------------------------------------------------------------------------------------------
/** Retail TheSuppressionManager (RA3 1.12 [0x00CD8D10] 0x004D99C0 / 0x007112B0;
 *  CC3 1.9 [0x00BE5368] 0x004CCC59 / 0x005EB6C9) operating on RA3SuppressionUpdate / CC3SuppressionUpdate. */
class RA3Suppression
{
public:
	static Bool on();
	static void addEntry(const Object *firer, const Coord3D &at, Real radius, Real amount, Real seconds);
	static void created(const Object *obj);
	static void update();
	static Bool byModule();										///< SUPPRESS_LOOK: each unit is looked at in its module's own update
	static UpdateSleepTime look(RA3SuppressionUpdate *module);	///< 7112B0 / 5EB6C9
	static void reset();
	static Bool isSuppressed(const Object *obj);
	static void xferAll(Xfer *xfer);			///< CHUNK_SuppressionSystem and each module's own (6F75C0 / 5C8882)
};
