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

// RA3VictoryConditionsOld.inl -- (RA3VictoryConditions.cpp) the victory rules from before Red Alert 3's own: Command & Conquer 3's and Kane's
// Wrath's still, and Red Alert 3's with CSE_RA3_VICTORY_RULES_OLD=1. To go when their own are read.

//-------------------------------------------------------------------------------------------------
void RA3VictoryConditions::announceOld( Player *player, Bool won )
{
	if (!TheEva)
		return;
	Player *local = rts::getObservedOrLocalPlayer();
	if (!local || !player)
		return;
	if (won)
	{
		if (local == player || local->getRelationship(player->getDefaultTeam()) == ALLIES)
			RA3Eva::get()->playRA3Misc("LocalPlayerVictorious");
		return;
	}
	RA3Commander::notePlayerDefeated(player);
	if (local == player)
		RA3Eva::get()->playRA3Misc("LocalPlayerDefeated");
	else if (local->isPlayerObserver())
		RA3Eva::get()->playRA3Misc("ObservedPlayerDefeated");
	else if (local->getRelationship(player->getDefaultTeam()) == ALLIES)
		RA3Eva::get()->playRA3Misc("AllyDefeated");
	else
		RA3Eva::get()->playRA3Misc("EnemyDefeated");
}

//-------------------------------------------------------------------------------------------------
Bool RA3VictoryConditions::multipleAlliancesExistOld()
{
	Player* alive = nullptr;

	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		Player* player = m_players[i];

		if (player && !hasSinglePlayerBeenDefeated(player))
		{
			if (alive)
			{
				// check to verify they are on the same team
				if (!areAllies(alive, player))
				{
					return true;
				}
			}
			else
			{
				alive = player; // save this pointer to check against
			}
		}
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
Bool RA3VictoryConditions::multipleAlliancesAtAllOld()
{
	const Player* first = nullptr;
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		const Player* player = m_players[i];
		if (!player)
			continue;
		if (!first)
			first = player;
		else if (!areAllies(first, player))
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
void RA3VictoryConditions::updateOld()
{
	// a game begun with one alliance only has nobody to beat: no victory for being the last alliance left
	if (!m_alliancesCounted)
	{
		m_alliancesCounted = true;
		m_oneAllianceAtStart = !multipleAlliancesAtAllOld();
		if (m_oneAllianceAtStart)
			DEBUG_LOG(("VictoryConditions: one alliance at the start: no victory by elimination"));
	}

	// Check for a single winning alliance
	if (!m_singleAllianceRemaining && !m_oneAllianceAtStart)
	{
		if (!multipleAlliancesExistOld())
		{
			m_singleAllianceRemaining = true; // don't check again
			m_endFrame = TheGameLogic->getFrame();

			Player* victoriousPlayer = findFirstUndefeatedPlayerOld();

			if (victoriousPlayer)
			{
				markAllianceVictoriousOld(victoriousPlayer);
				announceOld(victoriousPlayer, TRUE);
			}
		}
	}

	// check for player eliminations
	for (Int i=0; i<MAX_PLAYER_COUNT; ++i)
	{
		Player *p = m_players[i];
		if (p && !m_isDefeated[i] && hasSinglePlayerBeenDefeated(p))
		{
			m_isDefeated[i] = true;
			if (TheGameLogic->getFrame() > 1)
			{
				ThePartitionManager->revealMapForPlayerPermanently( p->getPlayerIndex() );
				TheGameClient->updateFakeDrawables();

				// (R7.8) only the announcement
				announceOld(p, FALSE);
			}

			if (TheGameInfo)
			{
				const Int slotIndex = ThePlayerList->getSlotIndex(p->getPlayerIndex());
				GameSlot *slot = slotIndex >= 0 ? TheGameInfo->getSlot(slotIndex) : nullptr;

				if (slot && slot->isAI())
				{
					DEBUG_LOG(("Marking AI player %s as defeated", TheNameKeyGenerator->keyToName(p->getPlayerNameKey()).str()));
					slot->setLastFrameInGame(TheGameLogic->getFrame());
				}
			}

			// destroy any remaining units (infantry if its a short game, for example)
			p->killPlayer();
			PopulateInGameDiplomacyPopup();
		}
	}

	// Check if the local player has been eliminated
	if (!m_localPlayerDefeated && !m_isObserver)
	{
		Player *localPlayer = m_players[m_localSlotNum];
		if (hasSinglePlayerBeenDefeated(localPlayer))
		{
			if (!m_singleAllianceRemaining)
			{
				//MessageBoxOk(TheGameText->fetch("GUI:Defeat"), TheGameText->fetch("GUI:LocalDefeat"), nullptr);
			}
			m_localPlayerDefeated = true;	// don't check again
			TheRadar->forceOn(localPlayer->getPlayerIndex(), TRUE);
			SetInGameChatType( INGAME_CHAT_EVERYONE ); // can't chat to allies after death.  Only to other observers.
		}
	}
}

//-------------------------------------------------------------------------------------------------
Player* RA3VictoryConditions::findFirstUndefeatedPlayerOld()
{
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		Player* player = m_players[i];
		if (player && !hasSinglePlayerBeenDefeated(player))
			return player;
	}

	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3VictoryConditions::markAllianceVictoriousOld(Player* victoriousPlayer)
{
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		Player* player = m_players[i];
		if (player == victoriousPlayer || (player && areAllies(player, victoriousPlayer)))
			m_isVictorious[i] = true;
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3VictoryConditions::hasAchievedVictoryOld(Player *player)
{
	if (!player)
		return false;

	if (!m_singleAllianceRemaining)
		return false;

	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		if (player == m_players[i])
		{
			if (m_isVictorious[i])
				return true;

			break;
		}
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
Bool RA3VictoryConditions::hasBeenDefeatedOld(Player *player)
{
	if (!player)
		return false;

	if (!m_singleAllianceRemaining)
		return false;

	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		if (player == m_players[i])
		{
			if (m_isDefeated[i])
				return true;

			break;
		}
	}

	return false;
}
