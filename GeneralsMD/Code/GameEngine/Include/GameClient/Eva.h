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

// FILE: GameClient/Eva.h /////////////////////////////////////////////////////////////////////////
// Author: John K. McDonald, Jr.
// DO NOT DISTRIBUTE

#pragma once

#include "Common/SubsystemInterface.h"
#include "Common/AudioEventRTS.h"

#include <map>
#include <set>
#include <vector>

class Player;
class INI;
class Object;
class ThingTemplate;

//------------------------------------------------------------------------------------ Eva Messages
// Keep in sync with TheEvaMessageNames AND Eva::s_shouldPlayFuncs
enum EvaMessage CPP_11(: Int)
{
  EVA_Invalid = -1,

	EVA_LowPower,
	EVA_InsufficientFunds,
	EVA_SuperweaponDetected_Own_ParticleCannon,
	EVA_SuperweaponDetected_Own_Nuke,
	EVA_SuperweaponDetected_Own_ScudStorm,
  EVA_SuperweaponDetected_Ally_ParticleCannon,
  EVA_SuperweaponDetected_Ally_Nuke,
  EVA_SuperweaponDetected_Ally_ScudStorm,
  EVA_SuperweaponDetected_Enemy_ParticleCannon,
  EVA_SuperweaponDetected_Enemy_Nuke,
  EVA_SuperweaponDetected_Enemy_ScudStorm,
	EVA_SuperweaponLaunched_Own_ParticleCannon,
	EVA_SuperweaponLaunched_Own_Nuke,
	EVA_SuperweaponLaunched_Own_ScudStorm,
  EVA_SuperweaponLaunched_Ally_ParticleCannon,
  EVA_SuperweaponLaunched_Ally_Nuke,
  EVA_SuperweaponLaunched_Ally_ScudStorm,
  EVA_SuperweaponLaunched_Enemy_ParticleCannon,
  EVA_SuperweaponLaunched_Enemy_Nuke,
  EVA_SuperweaponLaunched_Enemy_ScudStorm,
  EVA_SuperweaponReady_Own_ParticleCannon,
  EVA_SuperweaponReady_Own_Nuke,
  EVA_SuperweaponReady_Own_ScudStorm,
  EVA_SuperweaponReady_Ally_ParticleCannon,
  EVA_SuperweaponReady_Ally_Nuke,
  EVA_SuperweaponReady_Ally_ScudStorm,
  EVA_SuperweaponReady_Enemy_ParticleCannon,
  EVA_SuperweaponReady_Enemy_Nuke,
  EVA_SuperweaponReady_Enemy_ScudStorm,
	EVA_BuldingLost,
	EVA_BaseUnderAttack,
	EVA_AllyUnderAttack,
	EVA_BeaconDetected,
  EVA_EnemyBlackLotusDetected,
  EVA_EnemyJarmenKellDetected,
  EVA_EnemyColonelBurtonDetected,
  EVA_OwnBlackLotusDetected,
  EVA_OwnJarmenKellDetected,
  EVA_OwnColonelBurtonDetected,
	EVA_UnitLost,
	EVA_GeneralLevelUp,
	EVA_VehicleStolen,
	EVA_BuildingStolen,
	EVA_CashStolen,
	EVA_UpgradeComplete,
	EVA_BuildingBeingStolen,
	EVA_BuildingSabotaged,
	EVA_SuperweaponLaunched_Own_GPS_Scrambler,
  EVA_SuperweaponLaunched_Ally_GPS_Scrambler,
  EVA_SuperweaponLaunched_Enemy_GPS_Scrambler,
	EVA_SuperweaponLaunched_Own_Sneak_Attack,
  EVA_SuperweaponLaunched_Ally_Sneak_Attack,
  EVA_SuperweaponLaunched_Enemy_Sneak_Attack,

	EVA_COUNT,
	EVA_FIRST = 0,
};

extern const char *const TheEvaMessageNames[];

//------------------------------------------------------------------------------------ EvaCheckInfo
struct EvaSideSounds
{
	AsciiString m_side;
	std::vector<AsciiString> m_soundNames;

	static const FieldParse s_evaSideSounds[];		///< the parse table for INI definition
	const FieldParse *getFieldParse() const { return s_evaSideSounds; }
};

//------------------------------------------------------------------------------------ EvaCheckInfo
class EvaCheckInfo : public MemoryPoolObject
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(EvaCheckInfo, "EvaCheckInfo")

public:
	EvaMessage									m_message;
	UnsignedInt									m_framesBetweenChecks;
	UnsignedInt									m_framesToExpire;
	UnsignedInt									m_priority;	// higher priority is more important, and will be played in preference to lower preference
	std::vector<EvaSideSounds>	m_evaSideSounds;

	// OpenCNC (Red Alert 3, R6.8 (2)): a Red Alert 3 announcement (its EvaEvent), known by name (m_message: EVA_Invalid)
	AsciiString									m_ra3Name;
	UnsignedInt									m_framesToWait;		///< TimeToWaitBeforePlaying: not before so long after it was asked for
	UnsignedInt									m_framesQuiet;		///< QuietTime: nothing else plays for so long after it
	std::vector<AsciiString>		m_ra3Blocks;			///< OtherEvaEventToBlock: these, waiting, are dropped when it plays

	EvaCheckInfo();

	static const FieldParse s_evaEventInfo[];		///< the parse table for INI definition
	const FieldParse *getFieldParse() const { return s_evaEventInfo; }
};
EMPTY_DTOR(EvaCheckInfo)

//---------------------------------------------------------------------------------------- EvaCheck
struct EvaCheck
{
	enum { TRIGGEREDON_NOT = (UnsignedInt)-1 };
	enum { NEXT_CHECK_NOW = 0 };

	const EvaCheckInfo *m_evaInfo;
	UnsignedInt m_triggeredOnFrame;
	UnsignedInt m_timeForNextCheck;
	Bool m_alreadyPlayed;

		EvaCheck();
};

//-------------------------------------------------------------------------------- ShouldPlayStruct
typedef Bool (*ShouldPlayFunc)( Player *localPlayer );

//--------------------------------------------------------------------------------------------- Eva
class Eva : public SubsystemInterface
{
	private:
		static const ShouldPlayFunc s_shouldPlayFuncs[];

		typedef std::vector<EvaCheckInfo *> EvaCheckInfoPtrVec;
		typedef EvaCheckInfoPtrVec::iterator EvaCheckInfoPtrVecIt;
		EvaCheckInfoPtrVec m_allCheckInfos;

		typedef std::vector<EvaCheck> EvaCheckVec;
		typedef EvaCheckVec::iterator EvaCheckVecIt;

		// This list contains things that either want to play,
		// or have played and are waiting till they are allowed to check again to play.
		EvaCheckVec m_checks;

		// This is the one speech we're allowed to be playing. If its playing, it always has priority
		AudioEventRTS m_evaSpeech;

		Player *m_localPlayer;

		// Variables for condition checks go here.
		Int m_previousBuildingCount;
		Int m_previousUnitCount;
		mutable EvaMessage m_messageBeingTested;	// Used by the generic hooks so they can figure out which flag to test.
		Bool m_shouldPlay[EVA_COUNT];	// These aren't all used, but some of them are.

		// OpenCNC (Red Alert 3, R6.8 (2)): Red Alert 3's announcements by name, the one Red Alert 3 has for each of the
		// engine's messages (in Red Alert 3 mode only these play), and when something may play again after a quiet one
		std::map<AsciiString, EvaCheckInfo *> m_ra3Events;
		AsciiString m_ra3ForMessage[EVA_COUNT];
		std::map<AsciiString, AsciiString> m_ra3Misc;
		UnsignedInt m_quietUntil;
		// OpenCNC (Red Alert 3, R6.10 (3)): what the local player has been told he sees and can build: the enemy objects he
		// has seen, the enemy stealth units he sees detected now, what he could build at the last look (and the
		// templates with an availableForProduction announcement), and when that look was and for whom
		std::set<ObjectID> m_ra3Sighted;
		std::set<ObjectID> m_ra3Detected;
		std::set<const ThingTemplate *> m_ra3Available;
		std::set<AsciiString> m_ra3AvailablePowers;
		std::vector<const ThingTemplate *> m_ra3AvailableEva;
		Bool m_ra3AvailableEvaKnown;
		UnsignedInt m_ra3LastLook;
		const Player *m_ra3LookedFor;
		Coord3D m_ra3FirstDamagePos;
		UnsignedInt m_ra3FirstDamageFrame;
		Bool m_ra3HasFirstDamage;

		Bool m_enabled;

	public:
		Eva();
		virtual ~Eva() override;

	public:		// From SubsystemInterface
		virtual void init() override;
		virtual void reset() override;
		virtual void update() override;

		static EvaMessage nameToMessage(const AsciiString& name);
		static AsciiString messageToName(EvaMessage message);

		EvaCheckInfo *newEvaCheckInfo(AsciiString name);
		const EvaCheckInfo *getEvaCheckInfo(AsciiString name);

		void setShouldPlay(EvaMessage messageToPlay);

		Bool isEvaEnabled() const { return m_enabled; }
		Bool isSpeaking() const { return m_evaSpeech.isCurrentlyPlaying(); }
		void setEvaEnabled(Bool enabled);

		/// OpenCNC (Red Alert 3, R6.8 (2)): a Red Alert 3 announcement (EvaEvent) defined from its data; nullptr when there
		/// is one of that name already
		EvaCheckInfo *newRA3Event(const AsciiString &name);
		/// ... the announcement Red Alert 3 makes for one of the engine's messages (MiscEvaEvents: LowPower...)
		void setRA3Event(EvaMessage message, const AsciiString &name) { if (message >= EVA_FIRST && message < EVA_COUNT) m_ra3ForMessage[message] = name; }
		/// ... asks for one, to the local player: it plays when it is its turn (the highest priority waiting, once
		/// nothing else is being said), unless it waited too long (ExpirationTime); asked for again while it waits or
		/// sooner than TimeBetweenEvents after it played, it is not asked for twice
		void playRA3(const AsciiString &name);
		Bool hasRA3Event(const AsciiString &name) const { return m_ra3Events.find(name) != m_ra3Events.end(); }
		EvaCheckInfo *findRA3Event(const AsciiString &name) { std::map<AsciiString, EvaCheckInfo *>::iterator it = m_ra3Events.find(name); return it != m_ra3Events.end() ? it->second : nullptr; }
		/// (R6.9 (1)) ... the announcement Red Alert 3 makes for its other events, by their MiscEvaEvents names
		/// ("EnemyDefeated", "LocalPlayerVictorious"...); and asks for it
		void setRA3Misc(const AsciiString &event, const AsciiString &name) { m_ra3Misc[event] = name; }
		void playRA3Misc(const char *event)
		{
			std::map<AsciiString, AsciiString>::const_iterator it = m_ra3Misc.find(AsciiString(event));
			if (it != m_ra3Misc.end())
				playRA3(it->second);
		}
		/// (R6.9 (3)) ... an object's own (its EvaEventArray, ThingTemplate::getRA3Eva) of a type, to the local player
		/// when he is `owner` (nullptr: whoever)
		void playRA3Of(const ThingTemplate *tt, const char *type, const Player *owner);
		/// OpenCNC (GGC_RA3_UPGRADE_UI_EVA_BAR_OLD: 0x007898A0 / 0x006F49F0 / 0x00799250, E1 + E2) an upgrade's start / hold / cancel EVA
		void playRA3Upgrade(const class RA3UpgradeTemplate *upgrade, const char *type, const Player *owner);
		/// ... by what the local player is to the object's owner: himself, an ally, an enemy (a type each; nullptr: none)
		void playRA3About(const Object *obj, const char *ownerType, const char *allyType, const char *enemyType);
		void markRA3Sighted(ObjectID id) { m_ra3Sighted.insert(id); }

    // Parse EvaMessage enum name in INI
    static void parseEvaMessageFromIni( INI * ini, void *instance, void *store, const void* userData );

	protected: 	// Note: These are all protected. They should *NEVER* be made public. They are for internal use only
		Bool isTimeForCheck(EvaMessage messageToTest, UnsignedInt currentFrame) const;
		Bool messageShouldPlay(EvaMessage messageToTest, UnsignedInt currentFrame) const;

		// As soon as you want the logic of these to be public, make a logical representation and have these call that instead.
		static Bool shouldPlayLowPower( Player *localPlayer );
		static Bool shouldPlayGenericHandler( Player * );

		void playMessage(EvaMessage messageToTest, UnsignedInt currentFrame);
		void processPlayingMessages(UnsignedInt currentFrame);
		/// OpenCNC (Red Alert 3, R6.10 (3)): twice a second, the objects' announcements for what the local player sees and
		/// can build: an enemy object seen for the first time (enemyObjectSighted), an enemy stealth unit he now sees
		/// detected (detectedEnemy), something he can build now that he could not at the last look
		/// (availableForProduction). Nothing about what he sees and can build at the first look.
		void updateRA3Looks(UnsignedInt currentFrame);


};

extern Eva *TheEva;

/// OpenCNC (Red Alert 3, R6.8 (2)): the scenarios' "expect eva" -- an announcement asked for (played FALSE: it waits for
/// its turn now; or there is no such announcement) and played
extern void (*TheRA3EvaObserver)(const AsciiString &name, Bool played);
