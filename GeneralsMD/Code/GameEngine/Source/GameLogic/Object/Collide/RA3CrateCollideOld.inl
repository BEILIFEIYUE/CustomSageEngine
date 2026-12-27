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

// RA3CrateCollideOld.inl -- what a crate did before 1.12's was read: Command & Conquer 3's, and Red Alert 3's
// with GGC_RA3_CRATE_PICKUP_OLD=1 (who may have it) or GGC_RA3_CRATE_EFFECT_OLD=1 (what it does).
// Included by RA3CrateCollide.cpp.

#pragma once

//-------------------------------------------------------------------------------------------------
void RA3CrateCollide::onCollideOld(Object *other, const Coord3D *, const Coord3D *)
{
	const RA3CrateCollideModuleData *modData = getRA3CrateCollideModuleData();
	if (isValidToExecute(other))
	{
		if (executeCrateBehavior(other))
		{
			if (modData->m_executeFX != nullptr)
				SageFXList::doFXObj(modData->m_executeFX, other);

			if (!modData->m_executeAudioEvent.isEmpty() &&
			    modData->m_executeAudioEvent.compareNoCase("nosound") != 0 &&
			    TheAudio != nullptr)
			{
				AudioEventRTS ev(modData->m_executeAudioEvent, getObject()->getID());
				ev.setPosition(getObject()->getPosition());
				TheAudio->addAudioEvent(&ev);
			}

			if (modData->m_killOnPickup)
				TheGameLogic->destroyObject(getObject());
		}

		if (TheAnim2DCollection &&
		    !modData->m_executionAnimationTemplate.isEmpty() &&
		    TheGameLogic->getDrawIconUI())
		{
			Anim2DTemplate *animTemplate = TheAnim2DCollection->findTemplate(modData->m_executionAnimationTemplate);
			TheInGameUI->addWorldAnimation(
				animTemplate,
				getObject()->getPosition(),
				WORLD_ANIM_FADE_ON_EXPIRE,
				modData->m_executeAnimationDisplayTimeInSeconds,
				modData->m_executeAnimationZRisePerSecond);
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3CrateCollide::isValidToExecuteOld(const Object *other) const
{
	if (other == nullptr)
		return FALSE;
	if (other->isNeutralControlled())
		return FALSE;

	const RA3CrateCollideModuleData *md = getRA3CrateCollideModuleData();
	const Bool validBuildingAttempt = md->m_isBuildingPickup && other->isKindOf(KINDOF_STRUCTURE);

	if (other->getAIUpdateInterface() == nullptr && !validBuildingAttempt)
		return FALSE;
	if (!other->isKindOfMulti(md->m_kindof, md->m_kindofnot))
		return FALSE;
	if (other->isEffectivelyDead())
		return FALSE;
	if (getObject()->isAboveTerrain() && !validBuildingAttempt)
		return FALSE;

#if !RETAIL_COMPATIBLE_CRC
	if (getObject()->isDestroyed() && !md->m_allowMultiPickup)
		return FALSE;
#endif

	if (md->m_isForbidOwnerPlayer && (getObject()->getControllingPlayer() == other->getControllingPlayer()))
		return FALSE;
	if (md->m_isHumanOnlyPickup && other->getControllingPlayer() && (other->getControllingPlayer()->getPlayerType() != PLAYER_HUMAN))
		return FALSE;
	if ((md->m_pickupScience != nullptr) && other->getControllingPlayer() && !RA3Player::of(other->getControllingPlayer())->hasRA3Tech(md->m_pickupScience))
		return FALSE;
	if (other->isKindOf(KINDOF_PARACHUTE))
		return FALSE;

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool RA3CrateCollide::executeCrateBehaviorOld(Object *other)
{
	const RA3CrateCollideModuleData *d = getRA3CrateCollideModuleData();
	if (d->m_killOnPickup)
	{
		// Retail CrateCollide: adopt collector's team before dying so CreateObjectDie (e.g. OCL_ShroudCrateRevealer)
		// spawns on the collector's team, while BombCrate's FireWeaponWhenDead explodes at the crate's position.
		if (other != nullptr && other->getTeam() != nullptr)
			getObject()->setTeam(other->getTeam());
		getObject()->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
		return FALSE;
	}
	return TRUE;
}
