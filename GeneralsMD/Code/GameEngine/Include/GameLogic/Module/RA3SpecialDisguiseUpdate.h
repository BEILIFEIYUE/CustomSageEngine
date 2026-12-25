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
// RA3SpecialDisguiseUpdate.h -- Standalone 1:1 RA3 SpecialDisguiseUpdate module
// (retail ctor 0x0076B440, sizeof=216, hash=0xA5FAC7DF), owning both special-power
// / prop disguise triggering and the object's disguise state without injecting
// a synthetic ZH StealthUpdate.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/DisabledTypes.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

class SageFXList;
class Player;
class RA3SpecialPowerTemplate;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3SpecialDisguiseUpdateModuleData : public UpdateModuleData
{
public:
	const RA3SpecialPowerTemplate *m_specialPowerTemplate = nullptr;
	UnsignedInt m_unpackTime = 0;           ///< frames
	AsciiString m_propDisguise;
	Real m_propScanRadius = 0.0f;
	std::vector<std::pair<Int, AsciiString>> m_terrainDisguise;
	UnsignedInt m_autoDelay = 30;           ///< frames
	std::vector<AsciiString> m_preventStatus;
	const SageFXList *m_disguiseFX = nullptr;
	const SageFXList *m_disguiseRevealFX = nullptr;
	Real m_friendlyOpacityMin = 0.5f;
	UnsignedInt m_disguiseTransitionFrames = LOGICFRAMES_PER_SECOND / 2;
	UnsignedInt m_disguiseRevealTransitionFrames = LOGICFRAMES_PER_SECOND / 2;
	Bool m_disguiseInstant = TRUE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
Bool ra3DisguiseByMachine( const Object *obj );

class RA3SpecialDisguiseUpdate : public UpdateModule,
                                 public RA3SpecialPowerUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SpecialDisguiseUpdate, "RA3SpecialDisguiseUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SpecialDisguiseUpdate, RA3SpecialDisguiseUpdateModuleData )

public:
	RA3SpecialDisguiseUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	// RA3SpecialPowerUpdateInterface
	virtual Bool initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual Bool isSpecialAbility() const override { return TRUE; }
	virtual Bool isSpecialPower() const override { return TRUE; }
	virtual Bool isActive() const override { return m_target != INVALID_ID; }
	virtual Bool isPowerCurrentlyInUse() const override { return m_target != INVALID_ID; }
	Bool ra3IsForPower( const RA3SpecialPowerTemplate *sp ) const { return sp != nullptr && getRA3SpecialDisguiseUpdateModuleData()->m_specialPowerTemplate == sp; }

	virtual UpdateSleepTime update() override;

	typedef Int (*TerrainClassQuery)(Real x, Real y);
	static void setTerrainClassQuery(TerrainClassQuery q);

	static RA3SpecialDisguiseUpdate *of( Object *obj );
	static const RA3SpecialDisguiseUpdate *of( const Object *obj );

	// Disguise state API
	Bool isDisguised() const { return m_disguiseAsTemplate != nullptr; }
	Bool isDisguisedAsProp() const { return isDisguised() && m_asProp; }	///< (7CA0D0 without a target)
	Int getDisguisedPlayerIndex() const { return m_disguiseAsPlayerIndex; }
	const ThingTemplate *getDisguisedTemplate() const { return m_disguiseAsTemplate; }
	Real getFriendlyOpacity() const { return getRA3SpecialDisguiseUpdateModuleData()->m_friendlyOpacityMin; }

	void disguiseAsObject( const Object *target );
	void disguiseAsTemplate( const ThingTemplate *tmpl, Int playerIndex );
	void markAsDetected( UnsignedInt numFrames = 0 );

	// FSM & event hooks
	Bool ra3PropUsable() const;
	Bool ra3PropDisguised() const { return isDisguised(); }
	void ra3DisguiseAsProp() { disguiseAsProp(); }
	void ra3Undisguise();
	static void ra3NoteDisabled( Object *obj, DisabledType type );

private:
	Bool prevented() const;
	Bool preventedOld() const;
	void disguiseNowOld();
	void disguiseAsObjectOld( const Object *target );
	void disguiseAsTemplateOld( const ThingTemplate *tmpl, Int playerIndex );
	UpdateSleepTime updateOld();
	void undisguiseNow();		///< (753BB0)
	void wear( const ThingTemplate *look, Int playerIndex, Bool asProp );
	void clearStealthed();
	Bool seesThrough( const Player *viewer ) const;
	Bool busy() const;
	const ThingTemplate *propToLookLike() const;
	const ThingTemplate *propToLookLikeOld() const;
	void disguiseAsProp();
	Bool disguiseInstantOn() const;
	void disguiseNow();
	void changeVisualDisguise();
	void changeVisualDisguiseOld();
	void putOn( Bool loaded );
	void takeOff();
	static Bool showsOneDraw();
	void hideOtherDraws();
	void tellScript();
	void lookLike( const ThingTemplate *tmpl, Color color );
	StealthLookType calcStealthedStatusForPlayer( const Object *obj, const Player *player ) const;

	ObjectID m_target = INVALID_ID;
	UnsignedInt m_triggerFrame = 0;
	UnsignedInt m_stillSince = 0;

	const ThingTemplate *m_disguiseAsTemplate = nullptr;
	Bool m_asProp = FALSE;
	Int m_disguiseAsPlayerIndex = -1;
	Bool m_disguised = FALSE;
	Bool m_disguiseActive = FALSE;
	Bool m_transitioningToDisguise = FALSE;
	UnsignedInt m_disguiseTransitionFramesLeft = 0;
	Bool m_disguiseHalfpointReached = FALSE;
	Bool m_xferRestoreDisguise = FALSE;
	UnsignedInt m_detectionExpiresFrame = 0;
	Real m_pulsePhase = 0.0f;
	Real m_pulsePhaseRate = 0.2f;
};
