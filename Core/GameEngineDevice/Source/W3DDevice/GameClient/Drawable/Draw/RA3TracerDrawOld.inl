// RA3TracerDrawOld.inl: the tracers of Red Alert 3 before 8EFAA0, 8EFCF0, 5D3870, 5F1D30 and 5D2FA0 were read (CSE_RA3_TRACER_EMITTER_OLD=1, and
// Command & Conquer 3, Kane's Wrath). Included by RA3TracerDraw.cpp

bool resolveTracerTarget(const Object *obj, const Weapon *w, Coord3D &to, float &targetSweepRadius)
{
	targetSweepRadius = 8.0f;
	if (!obj || obj->isEffectivelyDead() || obj->isDestroyed())
		return false;
	if (obj->isDisabled() && !obj->isDisabledByType(DISABLED_HELD))
		return false;
	if (w && !RA3Weapon::orNone(w).ra3TargetLost())
	{
		const ObjectID aimedID = RA3Weapon::orNone(w).ra3AimedTargetID();
		if (aimedID != INVALID_ID && TheGameLogic)
		{
			if (const Object *victim = TheGameLogic->findObjectByID(aimedID))
			{
				if (!victim->isEffectivelyDead() && !victim->isDestroyed())
				{
					victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), to);
					targetSweepRadius = std::max(4.0f, victim->getGeometryInfo().getMajorRadius() * 0.5f);
					return true;
				}
			}
		}
	}
	const AIUpdateInterface *ai = obj->getAI();
	if (const Object *victim = ai ? ai->getCurrentVictim() : nullptr)
	{
		if (!victim->isEffectivelyDead() && !victim->isDestroyed())
		{
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), to);
			targetSweepRadius = std::max(4.0f, victim->getGeometryInfo().getMajorRadius() * 0.5f);
			return true;
		}
	}
	if (ai)
	{
		ObjectID syncID = INVALID_ID;
		Coord3D syncPos = {0.0f, 0.0f, 0.0f};
		const Int kind = RA3AIUpdateInterface::fromAI(ai)->ra3SyncTarget(syncID, syncPos);
		if (kind == 1 && syncID != INVALID_ID && TheGameLogic)
		{
			if (const Object *victim = TheGameLogic->findObjectByID(syncID))
			{
				if (!victim->isEffectivelyDead() && !victim->isDestroyed())
				{
					victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), to);
					targetSweepRadius = std::max(4.0f, victim->getGeometryInfo().getMajorRadius() * 0.5f);
					return true;
				}
			}
		}
		else if (kind == 2)
		{
			to = syncPos;
			return true;
		}
		if (const Coord3D *p = ai->getCurrentVictimPos())
		{
			to = *p;
			return true;
		}
	}
	if (w && (RA3Weapon::orNone(w).ra3MachineStateNow() == 2 || obj->testStatus(OBJECT_STATUS_IS_ATTACKING)))
	{
		Coord3D pt = {0.0f, 0.0f, 0.0f};
		if (RA3Weapon::orNone(w).ra3AimedTargetPoint(pt))
		{
			to = pt;
			return true;
		}
	}
	return false;
}

void spawnStreak(TracerRuntime &r, const Drawable *draw, const Object *obj, const Weapon *w = nullptr, bool onShotFrame = false)
{
	const TracerLook &L = r.look;
	const WeaponSlotType slot = (WeaponSlotType)(r.slotNow >= 0 ? r.slotNow : L.engineSlot);
	const Coord3D from = weaponOrigin(draw, slot, std::string());
	if (logBeams())
	{
		static int told = 0;
		if (told++ < 200)
			fprintf(stderr, "[ra3beams] frame %u: a tracer of %s from %.1f %.1f %.1f (barrel %d)\n", TheGameLogic ? TheGameLogic->getFrame() : 0u,
			        draw->getTemplate()->getName().str(), from.x, from.y, from.z, RA3DrawableExtension::lastFiredBarrel(draw, slot));
	}
	Coord3D to;
	bool hasTarget = false;
	float targetSweepRadius = 8.0f;
	const bool strictLoss = tracerTargetLossOn();
	if (strictLoss)
	{
		hasTarget = resolveTracerTarget(obj, w, to, targetSweepRadius);
		if (hasTarget)
		{
			r.lastTargetPos = to;
			r.hasLastTarget = true;
		}
		else if (onShotFrame && r.hasLastTarget)
		{
			to = r.lastTargetPos;
			hasTarget = true;
		}
		else
		{
			// 0x8EFAA0 / 0x8EFCF0: never blind-fire tracers along hull root X-axis to 1e9f when target is lost
			return;
		}
	}
	else
	{
		const AIUpdateInterface *ai = obj->getAI();
		if (const Object *victim = ai ? ai->getCurrentVictim() : nullptr)
		{
			victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), to);
			targetSweepRadius = std::max(4.0f, victim->getGeometryInfo().getMajorRadius() * 0.5f);
			hasTarget = true;
		}
		else if (const Coord3D *p = ai ? ai->getCurrentVictimPos() : nullptr)
		{
			to = *p;
			hasTarget = true;
		}
	}
	if (hasTarget && L.hasSweepSpeed && L.sweepSpeed != 0.0f)
	{
		const float tdx = to.x - from.x, tdy = to.y - from.y;
		const float tlen2D = sqrtf(tdx * tdx + tdy * tdy);
		if (tlen2D > 1e-3f)
		{
			const float phase = (r.lastTick / 1000.0f) * L.sweepSpeed * 3.14159265f + (float)(uint32_t)draw->getID();
			const float lat = sinf(phase) * targetSweepRadius;
			to.x += (-tdy / tlen2D) * lat;
			to.y += (tdx / tlen2D) * lat;
		}
	}
	float dir[3];
	float distance = 1e9f;
	if (hasTarget)
	{
		dir[0] = to.x - from.x;
		dir[1] = to.y - from.y;
		dir[2] = to.z - from.z;
		distance = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
	}
	else
	{
		const Matrix3D *t = draw->getTransformMatrix();
		dir[0] = (*t)[0][0];
		dir[1] = (*t)[1][0];
		dir[2] = (*t)[2][0];
	}
	float len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
	if (len < 1e-4f)
		return;
	for (float &c : dir)
		c /= len;
	// within SpreadAngle degrees of the line to the target
	if (L.spread > 0)
	{
		const float t = tanf(L.spread * 3.14159265f / 180.0f);
		for (float &c : dir)
			c += (r.rand01() * 2 - 1) * t;
		len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
		for (float &c : dir)
			c /= len;
	}
	Streak s;
	s.pos[0] = from.x;
	s.pos[1] = from.y;
	s.pos[2] = from.z;
	memcpy(s.dir, dir, sizeof(dir));
	s.speed = L.minSpeed + (L.maxSpeed - L.minSpeed) * r.rand01();
	s.length = L.minLength + (L.maxLength - L.minLength) * r.rand01();
	s.age = 0;
	s.life = L.life > 1 ? L.life : 1;
	s.travel = 0;
	s.maxTravel = distance;
	// CSE_RA3_TRACER_TEST=1: tracers stay where they stop, for pictures of them
	static const bool keep = getenv("CSE_RA3_TRACER_TEST") && getenv("CSE_RA3_TRACER_TEST")[0] == '1';
	if (keep)
		s.life = 1e9f;
	if (r.streaks.size() < 256)
	{
		r.streaks.push_back(s);
		if (L.emitFX)
		{
			RA3Particles::HouseColorScope house(obj ? (int)((unsigned)obj->getIndicatorColor() & 0xFFFFFFu) : -1);
			RA3Particles::playFXList(L.emitFX, xformAt(from));
		}
	}
}

/// a frame of them; false: nothing of this one drawn
bool stepOld(TracerRuntime &r, const RA3ModelDrawModuleData *data, const Drawable *draw, const Object *obj, UnsignedInt now, DWORD tick)
{
	// (2026-10-28) its weapon where the object's weapon set has it now (a weapon set for an upgrade: the IFV's spy
	// pistol, RA3 slot 4, is in no slot of the default set); else the default set's slot
	// CustomSageEngine (Empire Playtest-2 E6, JapanAntiAirShip.xml:696-698 TracerModelDraw WeaponSlotType="SECONDARY_WEAPON"):
	// never fall back to baked r.look.engineSlot when engineSlotNow returns -1 for an inactive weapon ordering (e.g. Sea-Wing in water).
	r.slotNow = TheGlobalData->m_ra3Only ? RA3ModelDraw::engineSlotNow(data, obj, r.look.slotId, r.look.ordering) : -1;
	const char *seawingTracerOld = CSE_LOGIC_ENV("CSE_RA3_SEAWING_TRACER_SLOT_OLD");
	const bool strictRa3Slot = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		data->m_gameObject.isNotEmpty() && !(seawingTracerOld != nullptr && seawingTracerOld[0] == '1');
	const Int slot = r.slotNow >= 0 ? r.slotNow : (strictRa3Slot ? -1 : r.look.engineSlot);
	const bool strictLoss = tracerTargetLossOn();
	const bool canEmit = statusNow(r.look.rule, r.look.valid, obj) && slot >= 0;
	if (!canEmit && !strictLoss)
		return false;
	const float frames = r.lastTick ? std::min(0.25f, (tick - r.lastTick) / 1000.0f) * CLIENT_FPS : 0.0f;
	r.lastTick = tick;
	// a streak for each shot, and more while the weapon keeps firing
	if (!canEmit)
	{
		r.pending = 0;
		r.hasLastTarget = false;
	}
	else if (const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)slot))
	{
		const UnsignedInt shot = w->getLastShotFrame();
		Coord3D liveTo;
		float liveSweep = 8.0f;
		const bool hasLiveTarget = !strictLoss || resolveTracerTarget(obj, w, liveTo, liveSweep);
		if (strictLoss && hasLiveTarget)
		{
			r.lastTargetPos = liveTo;
			r.hasLastTarget = true;
		}
		if (shot != r.lastShot && shot != 0 && now - shot < 5)
			spawnStreak(r, draw, obj, w, true);
		r.lastShot = shot;
		const char *hammerMgOld = CSE_LOGIC_ENV("CSE_RA3_HAMMER_MG_HITFX_OLD");
		const bool gateReload = !(hammerMgOld != nullptr && hammerMgOld[0] == '1') &&
			TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game();
		const bool stillFiring = !strictLoss ||
			(hasLiveTarget && !RA3Weapon::orNone(w).ra3TargetLost() && !(gateReload && RA3Weapon::orNone(w).ra3MachineStateNow() == 5) &&
			 (RA3Weapon::orNone(w).ra3MachineStateNow() == 2 || obj->testStatus(OBJECT_STATUS_IS_FIRING_WEAPON) || obj->testStatus(OBJECT_STATUS_IS_ATTACKING)));
		if (shot != 0 && now - shot <= 9 && stillFiring)
		{
			r.pending += frames * (r.look.minRate + (r.look.maxRate - r.look.minRate) * r.rand01());
			for (; r.pending >= 1; r.pending -= 1)
				spawnStreak(r, draw, obj, w, false);
		}
		else
		{
			r.pending = 0;
			if (strictLoss && !hasLiveTarget)
				r.hasLastTarget = false;
		}
	}
	// flight
	size_t keep = 0;
	for (size_t i = 0; i < r.streaks.size(); ++i)
	{
		Streak &s = r.streaks[i];
		const float step = std::min(s.speed * frames, std::max(0.0f, s.maxTravel - s.travel));
		for (int k = 0; k < 3; ++k)
			s.pos[k] += s.dir[k] * step;
		s.travel += step;
		s.age += frames;
		if (!s.hitPlayed && s.travel >= s.maxTravel && s.maxTravel < 1e8f)
		{
			s.hitPlayed = true;
			if (r.look.hitFX)
			{
				Coord3D hitPos = {s.pos[0], s.pos[1], s.pos[2]};
				RA3Particles::HouseColorScope house(obj ? (int)((unsigned)obj->getIndicatorColor() & 0xFFFFFFu) : -1);
				RA3Particles::playFXList(r.look.hitFX, xformAt(hitPos));
			}
		}
		if (s.age < s.life && (s.travel < s.maxTravel || s.life > 1e8f))
			r.streaks[keep++] = s;
	}
	r.streaks.resize(keep);
	return true;
}
