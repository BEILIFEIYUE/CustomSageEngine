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

// FILE: RA3EvaOld.inl ////////////////////////////////////////////////////////////////////////////
// Desc:   the announcements' queue as it was: Command & Conquer 3's and Kane's Wrath's, and with
//         GGC_RA3_EVA_QUEUE_OLD=1 everybody's
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
void RA3Eva::processPlayingMessagesOld(UnsignedInt currentFrame)
{
	// First pass, remove all the objects that can check after this frame.
	EvaCheckVecIt it;
	const char *evaFixOld = GGC_LOGIC_ENV("GGC_RA3_EVA_BUILD_COMPLETE_OPTIONS_OLD");
	const Bool ra3EvaFix = RA3Pathfinder::ra3Rules4Game() &&
		!(evaFixOld != nullptr && evaFixOld[0] == '1');
	for (it = m_checks.begin(); it != m_checks.end(); /* empty */) {
		// These are requests that will be available next frame because they've played.
		if (it->m_timeForNextCheck <= currentFrame + 1 && it->m_alreadyPlayed) {
			it = m_checks.erase(it);
			continue;
		}

		// These are requests that never got a chance to play and have since expired.
		// (IDA 0x00539760: play-before-expire so ExpirationTime=0 events queued on GameLogic frame F survive Eva::update on F+1)
		const UnsignedInt expireAt = it->m_triggeredOnFrame + it->m_evaInfo->m_framesToExpire;
		const Bool expired = ra3EvaFix ? (expireAt < currentFrame) : (expireAt <= currentFrame);
		if (expired && !it->m_alreadyPlayed) {
			it = m_checks.erase(it);
			continue;
		}

		++it;
	}

	// It's possible, although unlikely, that we removed everything in the list.
	if (m_checks.begin() == m_checks.end()) {
		return;
	}

	// If we're currently playing some audio, we're done.
	if (m_evaSpeech.isCurrentlyPlaying()) {
		return;
	}

	// OpenCNC (Red Alert 3): nor while a line of the map scripts' is
	if (RA3Scripts::speaking()) {
		return;
	}

	// OpenCNC (Red Alert 3, R6.8 (2)): nor while it is quiet after one (QuietTime)
	if (m_quietUntil > currentFrame) {
		return;
	}

	// Okay. No one is currently playing anything, so lets find an event and trigger it.
	EvaCheckVecIt storedIt = m_checks.end();

	UnsignedInt highestPriority = 0;
	for (it = m_checks.begin(); it != m_checks.end(); ++it) {
		// (OpenCNC: not before its time, TimeToWaitBeforePlaying)
		if (it->m_evaInfo->m_priority > highestPriority && !it->m_alreadyPlayed && it->m_triggeredOnFrame <= currentFrame) {
			storedIt = it;
			highestPriority = it->m_evaInfo->m_priority;
		}
	}

	// There wasn't anything waiting to play.
	if (storedIt == m_checks.end()) {
		return;
	}

	// We've got a winner!
	AsciiString side = rts::getObservedOrLocalPlayer()->getSide();
	Int numSides = storedIt->m_evaInfo->m_evaSideSounds.size();

  // clear it. If we can't find the side we want, don't play anything
  m_evaSpeech.setEventName(AsciiString::TheEmptyString);

	for (Int i = 0; i < numSides; ++i) {
		if (side.compareNoCase(storedIt->m_evaInfo->m_evaSideSounds[i].m_side) == 0) {
			// Its this one.
			if (!storedIt->m_evaInfo->m_evaSideSounds[i].m_soundNames.empty()) {
				Int soundToPlay = GameClientRandomValue(0, storedIt->m_evaInfo->m_evaSideSounds[i].m_soundNames.size() - 1);
				m_evaSpeech.setEventName(storedIt->m_evaInfo->m_evaSideSounds[i].m_soundNames[soundToPlay]);
			}
      break;
		}
	}
	if (ra3EvaFix && m_evaSpeech.getEventName().isEmpty() && _strnicmp(side.str(), "RAU", 3) == 0) {
		const AsciiString baseSide(side.str() + 3);
		for (Int i = 0; i < numSides; ++i) {
			if (baseSide.compareNoCase(storedIt->m_evaInfo->m_evaSideSounds[i].m_side) == 0) {
				if (!storedIt->m_evaInfo->m_evaSideSounds[i].m_soundNames.empty()) {
					Int soundToPlay = GameClientRandomValue(0, storedIt->m_evaInfo->m_evaSideSounds[i].m_soundNames.size() - 1);
					m_evaSpeech.setEventName(storedIt->m_evaInfo->m_evaSideSounds[i].m_soundNames[soundToPlay]);
				}
				break;
			}
		}
	}

	// Update the entry
	storedIt->m_alreadyPlayed = true;
	storedIt->m_timeForNextCheck = currentFrame + storedIt->m_evaInfo->m_framesBetweenChecks;

	// Now that we correctly filter messages, we need to set the player index for who should hear the
	// sound to the local player.
	m_evaSpeech.setPlayerIndex(m_localPlayer->getPlayerIndex());

	m_evaSpeech.setPlayingHandle(TheAudio->addAudioEvent(&m_evaSpeech));

	// OpenCNC (Red Alert 3, R6.8 (2)): quiet for a while after it; the ones it blocks are no longer waiting
	const RA3EvaCheckInfo *played = static_cast<const RA3EvaCheckInfo *>(storedIt->m_evaInfo);	// (all of m_checks are playRA3's)
	const AsciiString playedName = played->m_ra3Name;
	if (TheRA3EvaObserver)
		TheRA3EvaObserver(playedName, TRUE);
	if (playedName.isNotEmpty())
		RA3AudioSettings4::notifyEvaEventPlayed(playedName.str(), nullptr);
	if (played->m_framesQuiet > 0)
		m_quietUntil = currentFrame + played->m_framesQuiet;
	if (!played->m_ra3Blocks.empty()) {
		for (it = m_checks.begin(); it != m_checks.end(); /* empty */) {
			Bool blocked = FALSE;
			if (!it->m_alreadyPlayed)
				for (size_t b = 0; b < played->m_ra3Blocks.size(); ++b)
					if (played->m_ra3Blocks[b] == static_cast<const RA3EvaCheckInfo *>(it->m_evaInfo)->m_ra3Name)
						blocked = TRUE;
			if (blocked)
				it = m_checks.erase(it);
			else
				++it;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3Eva::playRA3Old(const AsciiString &name)
{
	if (!m_enabled || name.isEmpty() || !TheGameLogic)
		return;
	std::map<AsciiString, RA3EvaCheckInfo *>::const_iterator found = m_ra3Events.find(name);
	if (found == m_ra3Events.end())
	{
		if (TheRA3EvaObserver)
			TheRA3EvaObserver(name, FALSE);
		return;
	}
	// waiting already, or played and not to be again yet
	for (EvaCheckVecIt it = m_checks.begin(); it != m_checks.end(); ++it)
		if (it->m_evaInfo == found->second)
			return;
	if (TheRA3EvaObserver)
		TheRA3EvaObserver(name, FALSE);
	const UnsignedInt frame = TheGameLogic->getFrame();
	EvaCheck check;
	check.m_evaInfo = found->second;
	check.m_triggeredOnFrame = frame + found->second->m_framesToWait;
	check.m_timeForNextCheck = check.m_triggeredOnFrame + found->second->m_framesBetweenChecks;
	check.m_alreadyPlayed = FALSE;
	m_checks.push_back(check);
}
