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

// FILE: RA3Eva.h
// Desc: Red Alert 3's announcer: its EvaEvents by name, what the local player sees and can build

#pragma once

#include <map>
#include <set>
#include "GameClient/Eva.h"

//--------------------------------------------------------------------------------- RA3EvaCheckInfo
class RA3EvaCheckInfo : public EvaCheckInfo
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3EvaCheckInfo, "RA3EvaCheckInfo")

public:
	AsciiString									m_ra3Name;
	UnsignedInt									m_framesToWait = 0;		///< TimeToWaitBeforePlaying: not before so long after it was asked for
	UnsignedInt									m_framesQuiet = 0;		///< QuietTime: nothing else plays for so long after it
	std::vector<AsciiString>		m_ra3Blocks;			///< OtherEvaEventToBlock: these, waiting, are dropped when it plays

	// the same in seconds, as the data has them
	Real												m_timeBetween = 0.0f;
	Real												m_expiration = 0.0f;
	Real												m_quiet = 0.0f;
	Real												m_wait = 0.0f;

	// how it stands (520880, 52F840)
	Real												m_untilAgain = 0.0f;	///< ms until it can be asked for again
	Real												m_waitsFor = -1.0f;		///< ms it still waits for its turn; under 0: it does not
	UnsignedInt									m_askedAs = 0;				///< the earlier the lower
	Bool												m_hasPlace = FALSE;
	Coord3D											m_place = { 0.0f, 0.0f, 0.0f };

	void rest() { m_waitsFor = -1.0f; m_untilAgain = (m_quiet > m_timeBetween ? m_quiet : m_timeBetween) * 1000.0f; }
	void forget() { m_waitsFor = -1.0f; m_untilAgain = 0.0f; }
	const EvaSideSounds *soundsOf(const AsciiString &side) const
	{
		for (size_t i = 0; i < m_evaSideSounds.size(); ++i)
			if (side.compareNoCase(m_evaSideSounds[i].m_side) == 0)
				return m_evaSideSounds[i].m_soundNames.empty() ? nullptr : &m_evaSideSounds[i];
		return nullptr;
	}
};
EMPTY_DTOR(RA3EvaCheckInfo)

//------------------------------------------------------------------------------------------ RA3Eva
class RA3Eva : public Eva
{
	public:
		RA3Eva();
		virtual ~RA3Eva() override;

		static RA3Eva *get();			///< TheEva; nullptr: Generals'

		virtual void reset() override;

		/// CustomSageEngine (Red Alert 3, R6.8 (2)): a Red Alert 3 announcement (EvaEvent) defined from its data; nullptr when there
		/// is one of that name already
		RA3EvaCheckInfo *newRA3Event(const AsciiString &name);
		/// ... the announcement Red Alert 3 makes for one of the engine's messages (MiscEvaEvents: LowPower...)
		void setRA3Event(EvaMessage message, const AsciiString &name) { if (message >= EVA_FIRST && message < EVA_COUNT) m_ra3ForMessage[message] = name; }
		/// ... asks for one, to the local player: it plays when it is its turn (the highest priority waiting, once
		/// nothing else is being said), unless it waited too long (ExpirationTime); not sooner than TimeBetweenEvents after it
		/// played. place: what it is about, when it is about something somewhere
		void playRA3(const AsciiString &name, const Coord3D *place = nullptr);
		Bool hasRA3Event(const AsciiString &name) const { return m_ra3Events.find(name) != m_ra3Events.end(); }
		RA3EvaCheckInfo *findRA3Event(const AsciiString &name) { std::map<AsciiString, RA3EvaCheckInfo *>::iterator it = m_ra3Events.find(name); return it != m_ra3Events.end() ? it->second : nullptr; }
		/// (R6.9 (1)) ... the announcement Red Alert 3 makes for its other events, by their MiscEvaEvents names
		/// ("EnemyDefeated", "LocalPlayerVictorious"...); and asks for it
		void setRA3Misc(const AsciiString &event, const AsciiString &name) { m_ra3Misc[event] = name; }
		void playRA3Misc(const char *event, const Coord3D *place = nullptr)
		{
			std::map<AsciiString, AsciiString>::const_iterator it = m_ra3Misc.find(AsciiString(event));
			if (it != m_ra3Misc.end())
				playRA3(it->second, place);
		}
		/// (R6.9 (3)) ... an object's own (its EvaEventArray, ThingTemplate::getRA3Eva) of a type, to the local player
		/// when he is `owner` (nullptr: whoever)
		void playRA3Of(const ThingTemplate *tt, const char *type, const Player *owner, const Coord3D *place = nullptr);
		/// CustomSageEngine (CSE_RA3_UPGRADE_UI_EVA_BAR_OLD: 0x007898A0 / 0x006F49F0 / 0x00799250, E1 + E2) an upgrade's start / hold / cancel EVA
		void playRA3Upgrade(const class RA3UpgradeTemplate *upgrade, const char *type, const Player *owner);
		/// ... by what the local player is to the object's owner: himself, an ally, an enemy (a type each; nullptr: none)
		void playRA3About(const Object *obj, const char *ownerType, const char *allyType, const char *enemyType);
		/// one of "EnemyDefeated", "LocalPlayerVictorious"... waits to be said, or something is being said
		Bool isTellingResult() const;
		/// one of the player's at this machine is hurt: ownerType's, or what its weapon has to say (weaponsOwn)
		void playRA3Hurt(const Object *obj, const char *ownerType, const AsciiString &weaponsOwn);
		void dropWaiting()		///< nothing of what waits is said
		{
			m_checks.clear();
			m_ra3Later.clear();
			for (std::map<AsciiString, RA3EvaCheckInfo *>::iterator e = m_ra3Events.begin(); e != m_ra3Events.end(); ++e)
				e->second->m_waitsFor = -1.0f;
		}
		/// (56DA00, E1) a line about who is out, who won or lost
		void playRA3End(const char *event);
		/// (5586B0, 580F30, 56D8D0: the victory conditions' +205) the last of those said or dropped, nothing more is said
		void quietAfterEnd() { m_ra3QuietAfterEnd = TRUE; }
		void comesInSight(const Drawable *draw);		///< 538540: what the fog or the shroud hid till now
		void markRA3Sighted(ObjectID id) { m_ra3Sighted.insert(id); }

	protected:
		virtual void playMessage(EvaMessage messageToTest, UnsignedInt currentFrame) override;
		virtual void processPlayingMessages(UnsignedInt currentFrame) override;
		void sayNext();
		void said(RA3EvaCheckInfo *event);
		void beginToWait(RA3EvaCheckInfo *event, const Coord3D *place);
		void processPlayingMessagesOld(UnsignedInt currentFrame);
		void playRA3Old(const AsciiString &name);
		/// (updateLooksOld) CustomSageEngine (Red Alert 3, R6.10 (3)): twice a second, the objects' announcements for what the local player sees and
		/// can build: an enemy object seen for the first time (enemyObjectSighted), an enemy stealth unit he now sees
		/// detected (detectedEnemy), something he can build now that he could not at the last look
		/// (availableForProduction). Nothing about what he sees and can build at the first look.
		void updateLooksOld(UnsignedInt currentFrame);
		virtual void updateLooks(UnsignedInt currentFrame) override;
		void watchBuildList(UnsignedInt frame);		///< 6C9880
		void watchPowers();		///< 71CF70

		// CustomSageEngine (Red Alert 3, R6.8 (2)): Red Alert 3's announcements by name, the one Red Alert 3 has for each of the
		// engine's messages (in Red Alert 3 mode only these play), and when something may play again after a quiet one
		std::map<AsciiString, RA3EvaCheckInfo *> m_ra3Events;
		AsciiString m_ra3ForMessage[EVA_COUNT];
		std::map<AsciiString, AsciiString> m_ra3Misc;
		UnsignedInt m_quietUntil;
		struct Later
		{
			RA3EvaCheckInfo *event;
			Bool hasPlace;
			Coord3D place;
		};
		std::multimap<UnsignedInt, Later> m_ra3Later;		///< asked for, with a TimeToWaitBeforePlaying: by the frame it is over
		std::set<AsciiString> m_ra3EndLines;						///< (the victory conditions' +208) the lines about the end asked for
		Bool m_ra3QuietAfterEnd = FALSE;
		Bool endLineWaits() const;
		UnsignedInt m_ra3Asked = 0;											///< how many were asked for
		UnsignedInt m_ra3ClockFrame = 0;								///< the frame the clocks stand at
		// CustomSageEngine (Red Alert 3, R6.10 (3)): what the local player has been told he sees and can build: the enemy objects he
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
		const Player *m_ra3PowersFor = nullptr;		///< whose m_ra3AvailablePowers are
		UnsignedInt m_ra3BuildListNext = 0;		///< the frame watchBuildList looks again
		Int m_ra3BuildListSkip = 0;			///< how many more times it only takes note
		Bool m_ra3BuildListAnew = TRUE;		///< a game begins
		Coord3D m_ra3FirstDamagePos;
		UnsignedInt m_ra3FirstDamageFrame;
		Bool m_ra3HasFirstDamage;
		std::map<ObjectID, UnsignedInt> m_ra3HurtUntil;		///< till when one hurt (or one of its kind near it) is no news
};

/// CustomSageEngine (Red Alert 3, R6.8 (2)): the scenarios' "expect eva" -- an announcement asked for (played FALSE: it waits for
/// its turn now; or there is no such announcement) and played
extern void (*TheRA3EvaObserver)(const AsciiString &name, Bool played);
