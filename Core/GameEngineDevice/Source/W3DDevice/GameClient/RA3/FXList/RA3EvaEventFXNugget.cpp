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

#include "GameClient/RA3FXList/RA3EvaEventFXNugget.h"

#include "Common/GameUtility.h"
#include "Common/Player.h"
#include "Common/Team.h"
#include "GameClient/RA3Eva.h"
#include "GameLogic/Object.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleBaseModule.h"
#include "Common/SageGame.h"
#include "GameLogic/RA3Pathfinder.h"

void RA3EvaEventFXNugget::initFromAsset(const Sage::Asset &a, uint32_t offset, const Sage::TokenObject *tok)
{
	initBaseFromAsset(a, offset, tok);
	if (const Sage::Asset *ev = RA3FXBinary::referenced(a, offset + 44, "EvaEvent"))
		m_evaOwner.set(ev->instanceName());
	if (const Sage::Asset *ev = RA3FXBinary::referenced(a, offset + 48, "EvaEvent"))
		m_evaAlly.set(ev->instanceName());
	if (const Sage::Asset *ev = RA3FXBinary::referenced(a, offset + 52, "EvaEvent"))
		m_evaEnemy.set(ev->instanceName());
}

/// GGC_RA3_FX_EVA_OLD=1 (and Command & Conquer 3, Kane's Wrath): without an object the owner's is said, and none with its place
static bool fxEvaOn()
{
	static const bool old = getenv("GGC_RA3_FX_EVA_OLD") && getenv("GGC_RA3_FX_EVA_OLD")[0] == '1';
	return !old && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

void RA3EvaEventFXNugget::doFX(const RA3FXPlayContext &ctx) const
{
	if (!TheEva)
		return;
	// (536310, E1) of an object only, with its place
	const bool original = fxEvaOn();
	if (original && !ctx.primary)
		return;
	const AsciiString *selected = &m_evaOwner;
	if (ctx.primary && ctx.primary->getControllingPlayer())
	{
		if (const Player *obs = rts::getObservedOrLocalPlayer())
		{
			if (obs == ctx.primary->getControllingPlayer())
				selected = &m_evaOwner;
			else if (ctx.primary->getTeam() && obs->getRelationship(ctx.primary->getTeam()) == ALLIES)
				selected = &m_evaAlly;
			else
				selected = &m_evaEnemy;
		}
	}
	if (selected && selected->isNotEmpty())
		RA3Eva::get()->playRA3(*selected, original ? ctx.primary->getPosition() : nullptr);
}
