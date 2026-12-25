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

// RA3ObjectExtensionOld.inl -- the announcer of one that is hurt before 1.12's 538C50 was read: Command & Conquer 3's, and Red Alert 3's
// with GGC_RA3_HURT_SAYS_OLD=1. Included by RA3ObjectExtension.cpp.

#pragma once

void RA3ObjectExtension::sayHurtOld(const DamageInfo *damageInfo)
{
	// (Red Alert 3, R6.9 (3)): what the announcer says about it (its EvaEventArray): attacked -- by fire, by a
	// stealth unit not detected (ambushed), by something its owner does not see, or else (its owner); its owner's ally
	if (TheGlobalData->m_ra3Only && TheEva && damageInfo->out.m_actualDamageDealt > 0.0f &&
			damageInfo->in.m_damageType != DAMAGE_PENALTY && damageInfo->in.m_damageType != DAMAGE_HEALING &&
			m_object->getControllingPlayer() && !BitIsSet(damageInfo->in.m_sourcePlayerMask, m_object->getControllingPlayer()->getPlayerMask()) &&
			!m_object->isKindOf( KINDOF_NO_ATTACK_WARNING ))
	if (const Object *source = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID))
	if (source->getRelationship(m_object) == ENEMIES)
	{
		// (by an enemy: not a kill or a scenario's health)
		Player *owner = m_object->getControllingPlayer();
		const char *ownerType = "damagedOwner";
		if (damageInfo->in.m_damageType == DAMAGE_FLAME && RA3GameObjectTemplate::of(m_object->getTemplate()).hasEva("damagedByFireOwner"))
			ownerType = "damagedByFireOwner";
		// (R6.10 (3)) by a stealth unit not detected: ambushed. (R11.5 (6)) Or one that is hidden but for its firing
		// (CAN_STEALTH, firing now): its stealth goes off while it fires (STEALTH_NOT_WHILE_ATTACKING) -- at 15 frames a
		// second its shot lands after that, on the frame the stealth goes
		else if ((source->testStatus(OBJECT_STATUS_STEALTHED) ||
		          (source->testStatus(OBJECT_STATUS_CAN_STEALTH) && source->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON))) &&
		         !source->testStatus(OBJECT_STATUS_DETECTED) && RA3GameObjectTemplate::of(m_object->getTemplate()).hasEva("ambushed"))
			ownerType = "ambushed";
		else if (source->getShroudedStatus(owner->getPlayerIndex()) >= OBJECTSHROUD_FOGGED &&
		         RA3GameObjectTemplate::of(m_object->getTemplate()).hasEva("damagedFromShroudedSourceOwner"))
			ownerType = "damagedFromShroudedSourceOwner";
		// (R11.5 (6), a test aid) GGC_RA3_EVALOG=1: what each hurt says, and why
		static const Bool evaLog = getenv("GGC_RA3_EVALOG") != nullptr;
		if (evaLog)
			fprintf(stderr, "[ra3eva] frame %u %u hurt by %u (stealthed %d can %d firing %d detected %d): %s\n",
				TheGameLogic->getFrame(), (unsigned)m_object->getID(), (unsigned)source->getID(),
				(int)source->testStatus(OBJECT_STATUS_STEALTHED), (int)source->testStatus(OBJECT_STATUS_CAN_STEALTH),
				(int)source->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON), (int)source->testStatus(OBJECT_STATUS_DETECTED), ownerType);
		RA3Eva::get()->playRA3About(m_object, ownerType, "damagedAlly", nullptr);
	}
}
