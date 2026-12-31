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
// RA3RedAlertManager.h -- Standalone 1:1 Red Alert 3 / Uprising per-player
// RedAlert & Threat runtime manager (retail Player + 4728, sizeof=32B/36B,
// vtable RA3 0x00C5B6BC / EP1 0x00C6D824, activate 0x008557A0, xfer 0x008397A0).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameCommon.h"
#include "Common/Snapshot.h"
#include <vector>

class Object;
class DamageInfo;
class Player;
class RA3RedAlertTemplate;
class Xfer;

class RA3RedAlertManager : public Snapshot
{
public:
	explicit RA3RedAlertManager(Player *owner);
	virtual ~RA3RedAlertManager();

	void init(const RA3RedAlertTemplate *tmpl);
	void update();				///< every frame
	void updateOneSecond();		///< before CSE_RA3_REDALERT_STEPS_OLD
	void onStructureCreated(Object *structure);
	void onObjectCreated(Object *obj);
	Bool keepsBuildings() const;
	static void died(const Object *victim, const DamageInfo *damageInfo);

	const RA3RedAlertTemplate *getTemplate() const { return m_template; }

	Real getThreat() const { return m_threat; }
	void setThreat(Real threat);
	void addThreat(Real amount);
	Int getThreatLevel() const;
	Real getTechPointMultiplier() const;
	void onUnitKilled(Player *loser, Real victimBuildCost);

	Real getThreatModifier(Int attribute) const;

	void activateRedAlert();
	/// Uprising's (0x854F10), a Commander's Challenge only: his units gain all their levels, the money comes a chunk a frame;
	/// once it is all there the alert is over and the threat gone (0x85C520)
	void startDeposit(UnsignedInt amount);
	void updateDeposit();
	Bool isRedAlertActive() const { return m_redAlertStartFrame != 0; }
	UnsignedInt getRedAlertStartFrame() const { return m_redAlertStartFrame; }
	Real getRedAlertModifier(Int attribute) const;
	Real getProductionCostScale() const;

	Bool isStructureBuildingDisabled() const;
	Bool isNonRepairabilityDisabled() const;
	Bool isShowAllActive() const;
	UnsignedInt getMaxDepositChunkSize() const;

	// Snapshot
	virtual void crc(Xfer *xfer) override;
	virtual void xfer(Xfer *xfer) override;
	virtual void loadPostProcess() override {}

private:
	std::vector<Object *> hisStructures() const;
	static void wearAway(Object *obj, Real damage);
	void chargeFaster();
	static Bool effectsOn();
	std::vector<Object *> hisObjects() const;
	void showLevel();
	void showAlert();
	Int threatLevelOld() const;
	void setThreatOld(Real threat);
	void updateOneSecondOld();
	void activateRedAlertOld();

	Player *m_owner;
	const RA3RedAlertTemplate *m_template;
	Real m_threat;
	UnsignedInt m_redAlertStartFrame;
	UnsignedInt m_lastDecayFrame = 0;
	Int m_level = 0;
	Bool m_damageRaised = FALSE;
	Int m_shownLevel = NONE_SHOWN;	///< whose area effect his objects have
	Bool m_alertShown = FALSE;			///< RedAlertEffect was put on them
	enum { NONE_SHOWN = -1 };
	UnsignedInt m_deposit = 0;		///< startDeposit: what is still to come (not saved: a challenge cannot be, 0xA90E60)
};
