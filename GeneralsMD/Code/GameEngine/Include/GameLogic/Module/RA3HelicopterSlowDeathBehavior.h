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
// RA3HelicopterSlowDeathBehavior.h -- Red Alert 3 1.12
// HelicopterSlowDeathBehavior (0x703E10) / SAGE 2.0 base module for
// HelicopterSlowDeath.xsd (decoupled from ZH HelicopterSlowDeathBehavior).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AudioEventRTS.h"
#include "GameLogic/Module/RA3SlowDeathBehavior.h"

class SageFXList;
class RA3ObjectCreationList;

//-------------------------------------------------------------------------------------------------
class RA3HelicopterSlowDeathBehaviorModuleData : public RA3SlowDeathBehaviorModuleData
{
public:
	Real m_spiralOrbitTurnRate = 0.0f;            ///< rad/frame
	Real m_spiralOrbitForwardSpeed = 0.0f;        ///< dist/frame
	Real m_spiralOrbitForwardSpeedDamping = 1.0f; ///< per-frame multiplier
	Real m_minSelfSpin = 0.0f;                    ///< rad/frame
	Real m_maxSelfSpin = 0.0f;                    ///< rad/frame
	Real m_selfSpinUpdateDelay = 0.0f;            ///< frames
	Real m_selfSpinUpdateAmount = 0.0f;           ///< rad/frame delta per update
	Real m_fallHowFast = 0.5f;                    ///< fraction of gravity (0..1)
	Real m_maxBraking = 99999.0f;                 ///< dist/frame^2
	AsciiString m_soundDeathLoop;
	Real m_minBladeFlyOffDelay = 0.0f;            ///< frames
	Real m_maxBladeFlyOffDelay = 0.0f;            ///< frames
	AsciiString m_bladeObjectName;
	AsciiString m_bladeBoneName;
	const SageFXList *m_fxBlade = nullptr;
	const RA3ObjectCreationList *m_oclBlade = nullptr;
	const SageFXList *m_fxHitGround = nullptr;
	const RA3ObjectCreationList *m_oclHitGround = nullptr;
	const SageFXList *m_fxFinalBlowUp = nullptr;
	const RA3ObjectCreationList *m_oclFinalBlowUp = nullptr;
	Real m_delayFromGroundToFinalDeath = 0.0f;    ///< frames
	AsciiString m_finalRubbleObject;
	const RA3ObjectCreationList *m_oclEjectPilot = nullptr;

	// CC3 1.9 HelicopterSlowDeath extension fields (+332/+336/+340/+396 in CC3 layout)
	AsciiString m_attachParticleName;
	AsciiString m_attachParticleBone;
	Coord3D m_attachParticleLoc = { 0.0f, 0.0f, 0.0f };
	Bool m_hasAttachParticleBone = FALSE;

	RA3HelicopterSlowDeathBehaviorModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3HelicopterSlowDeathBehavior : public RA3SlowDeathBehavior
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3HelicopterSlowDeathBehavior, "RA3HelicopterSlowDeathBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3HelicopterSlowDeathBehavior, RA3HelicopterSlowDeathBehaviorModuleData)

public:
	RA3HelicopterSlowDeathBehavior(Thing *thing, const ModuleData *moduleData);

	virtual UpdateSleepTime update() override;
	virtual void beginSlowDeath(const DamageInfo *damageInfo) override;
	virtual void onDelete() override;

protected:
	void stopDeathSound();

	Int m_orbitDirection = 1;
	Real m_forwardAngle = 0.0f;
	Real m_forwardSpeed = 0.0f;
	Real m_selfSpin = 0.0f;
	Bool m_selfSpinTowardsMax = FALSE;
	UnsignedInt m_lastSelfSpinUpdateFrame = 0;
	UnsignedInt m_bladeFlyOffFrame = 0;
	UnsignedInt m_hitGroundFrame = 0;
	Real m_verticalSpeed = 0.0f;
	AudioEventRTS m_deathSound;
};
