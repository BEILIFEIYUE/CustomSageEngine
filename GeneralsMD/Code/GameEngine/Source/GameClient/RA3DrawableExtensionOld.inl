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

// FILE: RA3DrawableExtensionOld.inl ///////////////////////////////////////////////////////////////
// Desc:   the bodies on their locomotors as they were: Command & Conquer 3's and Kane's Wrath's, and with
//         CSE_RA3_BODY_POSE_OLD=1 everybody's
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
Real RA3DrawableExtension::moverAccel(const RA3AIUpdateInterface *ai)
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	const Real curSpd = ai->getRA3Mover()->getLoco().speed * (ai->isRA3ReverseMove() ? -1.0f : 1.0f);
	if (m_prevMoverFrame != frame)
	{
		m_moverAccel = (m_prevMoverFrame == frame - 1) ? (curSpd - m_prevMoverSpeed) : 0.0f;
		m_prevMoverSpeed = curSpd;
		m_prevMoverFrame = frame;
	}
	return m_moverAccel;
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::addCorrections(const RA3Locomotor *locomotor, PhysicsXformInfo &info)
{
	DrawableLocoInfo *loco = locoInfoOf(m_drawable);
	if (locomotor->getRudderCorrectionDegree() != 0.0f)
		info.m_totalYaw += locomotor->getRudderCorrectionDegree() * sin(loco->m_yawModulator += locomotor->getRudderCorrectionRate());
	if (locomotor->getElevatorCorrectionDegree() != 0.0f)
		info.m_totalPitch += locomotor->getElevatorCorrectionDegree() * cos(loco->m_pitchModulator += locomotor->getElevatorCorrectionRate());
	if (locomotor->getRA3AeleronCorrectionDegree() != 0.0f)
		info.m_totalRoll += locomotor->getRA3AeleronCorrectionDegree() * sin(m_rollModulator += locomotor->getRA3AeleronCorrectionRate());
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::calcPhysicsXformHoverOrWingsOld( const RA3Locomotor *locomotor, PhysicsXformInfo& info )
{
	DrawableLocoInfo *&loco = locoInfoOf(m_drawable);
	if (loco == nullptr)
		loco = newInstance(DrawableLocoInfo);

	const Real ACCEL_PITCH_LIMIT = locomotor->getAccelPitchLimit();
	const Real DECEL_PITCH_LIMIT = locomotor->getDecelPitchLimit();
	const Real PITCH_STIFFNESS = locomotor->getPitchStiffness();
	const Real ROLL_STIFFNESS =  locomotor->getRollStiffness();
	const Real PITCH_DAMPING = locomotor->getPitchDamping();
	const Real ROLL_DAMPING = locomotor->getRollDamping();
	const Real Z_VEL_PITCH_COEFF = locomotor->getPitchByZVelCoef();
	const Real FORWARD_VEL_COEFF = locomotor->getForwardVelCoef();
	const Real LATERAL_VEL_COEFF = locomotor->getLateralVelCoef();
	const Real FORWARD_ACCEL_COEFF = locomotor->getForwardAccelCoef();
	const Real LATERAL_ACCEL_COEFF = locomotor->getLateralAccelCoef();
	const Real UNIFORM_AXIAL_DAMPING = locomotor->getUniformAxialDamping();

	// get object from logic
	Object *obj = m_drawable->getObject();
	if (obj == nullptr)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == nullptr)
		return;

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
		return;

	// CustomSageEngine (E181 12-06, the aircraft move package; CSE_RA3_AIR_BANK_OLD, read once, the client only; r47_result_C (continued) 4 (c),
	// E1: 532CA0 -> 51E800 for the appearances HOVER / HOVER_TANK / WINGS) a Red Alert 3 one: once a logic frame its roll goes toward
	// -cross(P1 - P0, P2 - P1) x LateralVelocityRollFactor of its last three positions (held to +-72 degrees: its path's bend, no slip
	// or acceleration in it) on the spring (RollStiffness, RollDamping) times UniformAxialDamping; the pitch 0 (51E800 only holds it
	// within AccelPitchLimit, nothing drives it), no yaw (no rudder or elevator read), no height. The Apollo's factor is the XSD's 0:
	// the original's does not roll. The sign: into the turn (E0). CSE_RA3_AIR_BANK_LOG=<object id>: its values each logic frame
	static const Bool s_ra3BankOld = getenv("CSE_RA3_AIR_BANK_OLD") != nullptr && getenv("CSE_RA3_AIR_BANK_OLD")[0] == '1';
	static const Int s_ra3BankLog = getenv("CSE_RA3_AIR_BANK_LOG") != nullptr ? atoi(getenv("CSE_RA3_AIR_BANK_LOG")) : 0;
	const Int ra3App = locomotor->getLocomotorTemplate()->getRA3Appearance();
	if (!s_ra3BankOld && (ra3App == 2 || ra3App == 3 || ra3App == 4))	// (RA3MoverPath.h: HOVER, HOVER_TANK, WINGS)
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (m_bankCount == 0 || m_bankFrame != frame)
		{
			if (m_bankCount > 0 && frame != m_bankFrame + 1)
				m_bankCount = 0;	// (not drawn a while: its positions anew)
			m_bankFrame = frame;
			m_bankPos[0] = m_bankPos[1];
			m_bankPos[1] = m_bankPos[2];
			m_bankPos[2] = *obj->getPosition();
			if (m_bankCount < 3)
				++m_bankCount;
			Real target = 0.0f;
			if (m_bankCount >= 3)
			{
				const Coord3D &p0 = m_bankPos[0], &p1 = m_bankPos[1], &p2 = m_bankPos[2];
				const Real cross = (p1.x - p0.x) * (p2.y - p1.y) - (p1.y - p0.y) * (p2.x - p1.x);
				target = -cross * locomotor->getLocomotorTemplate()->getRA3LateralRollFactor();
				const Real limit = 1.2566371f;	// (72 degrees)
				if (target > limit)
					target = limit;
				else if (target < -limit)
					target = -limit;
			}
			loco->m_rollRate += (target - loco->m_roll) * ROLL_STIFFNESS - loco->m_rollRate * ROLL_DAMPING;
			loco->m_roll += loco->m_rollRate * locomotor->getLocomotorTemplate()->getRA3UniformAxialDamping();
			if (RA3Locomotor::ra3LocoXsdOn(obj))
			{
				loco->m_yawModulator += locomotor->getRudderCorrectionRate();
				loco->m_pitchModulator += locomotor->getElevatorCorrectionRate();
				m_rollModulator += locomotor->getRA3AeleronCorrectionRate();
			}
			if (s_ra3BankLog != 0 && s_ra3BankLog == (Int)obj->getID())
				fprintf(stderr, "[ra3bank] f%u %u %s target %.4f roll %.4f rate %.4f (factor %.3f, K %.3f, D %.3f, U %.3f)\n", frame,
					(unsigned)obj->getID(), obj->getTemplate()->getName().str(), target, loco->m_roll, loco->m_rollRate,
					locomotor->getLocomotorTemplate()->getRA3LateralRollFactor(), ROLL_STIFFNESS, ROLL_DAMPING, locomotor->getLocomotorTemplate()->getRA3UniformAxialDamping());
		}
		info.m_totalRoll = loco->m_roll;
		info.m_totalPitch = 0.0f;
		info.m_totalYaw = 0.0f;
		if (RA3Locomotor::ra3LocoXsdOn(obj))
		{
			info.m_totalYaw += locomotor->getRudderCorrectionDegree() * sin(loco->m_yawModulator);
			info.m_totalPitch += locomotor->getElevatorCorrectionDegree() * cos(loco->m_pitchModulator);
			info.m_totalRoll += locomotor->getRA3AeleronCorrectionDegree() * sin(m_rollModulator);
		}
		info.m_totalZ = 0.0f;
		return;
	}

	// get our position and direction vector
//const Coord3D *pos = m_drawable->getPosition();
	const Coord3D* dir = m_drawable->getUnitDirectionVector2D();
	const Coord3D* accel = physics->getAcceleration();
	const Coord3D* vel = physics->getVelocity();

	loco->m_pitchRate += ((-PITCH_STIFFNESS * loco->m_pitch) + (-PITCH_DAMPING * loco->m_pitchRate));		// spring/damper
	loco->m_rollRate += ((-ROLL_STIFFNESS * loco->m_roll) + (-ROLL_DAMPING * loco->m_rollRate));		// spring/damper

	loco->m_pitch += loco->m_pitchRate * UNIFORM_AXIAL_DAMPING;
	loco->m_roll += loco->m_rollRate   * UNIFORM_AXIAL_DAMPING;

	// process chassis acceleration dynamics - damp back towards zero

	loco->m_accelerationPitchRate += ((-PITCH_STIFFNESS * (loco->m_accelerationPitch)) + (-PITCH_DAMPING * loco->m_accelerationPitchRate));		// spring/damper
	loco->m_accelerationPitch += loco->m_accelerationPitchRate;

	loco->m_accelerationRollRate += ((-ROLL_STIFFNESS * loco->m_accelerationRoll) + (-ROLL_DAMPING * loco->m_accelerationRollRate));		// spring/damper
	loco->m_accelerationRoll += loco->m_accelerationRollRate;

	// compute total pitch and roll of tank
	info.m_totalPitch = loco->m_pitch + loco->m_accelerationPitch;
	info.m_totalRoll = loco->m_roll + loco->m_accelerationRoll;

	if (physics->isMotive())
  {
		if (Z_VEL_PITCH_COEFF != 0.0f)
		{
			const Real TINY_DZ = 0.001f;
			if (fabs(vel->z) > TINY_DZ)
			{
				Real pitch = atan2(vel->z, sqrt(sqr(vel->x)+sqr(vel->y)));
				loco->m_pitch -= Z_VEL_PITCH_COEFF * pitch;
			}
		}

		// cause the chassis to pitch & roll in reaction to current speed
		Real forwardVel = dir->x * vel->x + dir->y * vel->y;
		loco->m_pitch += -(FORWARD_VEL_COEFF * forwardVel);

		Real lateralVel = -dir->y * vel->x + dir->x * vel->y;
		loco->m_roll += -(LATERAL_VEL_COEFF * lateralVel);

		// cause the chassis to pitch & roll in reaction to acceleration/deceleration
		Real forwardAccel = dir->x * accel->x + dir->y * accel->y;
		loco->m_accelerationPitchRate += -(FORWARD_ACCEL_COEFF * forwardAccel);

		Real lateralAccel = -dir->y * accel->x + dir->x * accel->y;
		loco->m_accelerationRollRate += -(LATERAL_ACCEL_COEFF * lateralAccel);
	}

	// limit acceleration pitch and roll

	if (loco->m_accelerationPitch > DECEL_PITCH_LIMIT)
		loco->m_accelerationPitch = DECEL_PITCH_LIMIT;
	else if (loco->m_accelerationPitch < -ACCEL_PITCH_LIMIT)
		loco->m_accelerationPitch = -ACCEL_PITCH_LIMIT;

	if (loco->m_accelerationRoll > DECEL_PITCH_LIMIT)
		loco->m_accelerationRoll = DECEL_PITCH_LIMIT;
	else if (loco->m_accelerationRoll < -ACCEL_PITCH_LIMIT)
		loco->m_accelerationRoll = -ACCEL_PITCH_LIMIT;



	const Real RUDDER_CORRECTION_DEGREE   = locomotor->getRudderCorrectionDegree();
	const Real RUDDER_CORRECTION_RATE     = locomotor->getRudderCorrectionRate();
	const Real ELEVATOR_CORRECTION_DEGREE = locomotor->getElevatorCorrectionDegree();
	const Real ELEVATOR_CORRECTION_RATE   = locomotor->getElevatorCorrectionRate();
	const Real AELERON_CORRECTION_DEGREE  = locomotor->getRA3AeleronCorrectionDegree();
	const Real AELERON_CORRECTION_RATE    = locomotor->getRA3AeleronCorrectionRate();

  info.m_totalYaw = RUDDER_CORRECTION_DEGREE * sin( loco->m_yawModulator += RUDDER_CORRECTION_RATE );
  info.m_totalPitch += ELEVATOR_CORRECTION_DEGREE * cos( loco->m_pitchModulator += ELEVATOR_CORRECTION_RATE );
	if (AELERON_CORRECTION_DEGREE != 0.0f && RA3Locomotor::ra3LocoXsdOn(obj))
		info.m_totalRoll += AELERON_CORRECTION_DEGREE * sin( m_rollModulator += AELERON_CORRECTION_RATE );


	info.m_totalZ = 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (E194 12-07, the playtest package: PT7-1 / PT6-B1; 525AA0 from 526BD0, E1 cl30 (r48_result_C 4-1) + E2 data;
	claude_docs/pkg_playtest_1207.md 1) the ground under a Red Alert 3 body whose locomotor has UseTerrainSmoothing, as the original's:
	four corners (pos +- L/2 dir +- W/2 perp), each over the water at the water's surface (85A780; ours isUnderwater), else at its
	layer's height, held to z + (L+W)/2; any corner more than (L+W)/2 off the body's z: FALSE (the centre's normal, the caller's own);
	else the corners' normal n: pitch = asin(n.dir), roll = asin(n.perp). On the sea all four corners are on the surface: level (the
	Riptide ACV rocked on the sea floor's slope before). STAND-IN: L / W = the geometry's major / minor radius x 2 (the original's
	obj+0x134 / +0x138, E0); 6FDD90's term 0 (E0); a SEA_LEVEL locomotor's corner on land not lowered by loco+0x54 + loco+0x44 (E0);
	n = the cross of the diagonals (the original sums the corners' pairwise crosses: the same direction for four points in a plane) */
// CustomSageEngine (E243 12-13, V1 WHEELS_SEA_CORNER: R50-45 Q4) landLower: a corner on land lowered by it (ra3SeaCornerLower; 0: as before)
static Bool ra3TerrainSmoothPose( const Object *obj, const Coord3D *pos, const Coord3D *dir, Real &pitch, Real &roll, Real h[4], Bool water[4],
		Real landLower )
{
	const Real L = obj->getGeometryInfo().getMajorRadius() * 2.0f;
	const Real W = obj->getGeometryInfo().getMinorRadius() * 2.0f;
	const Real limit = (L + W) * 0.5f;
	if (limit <= 0.0f)
		return FALSE;
	// the corners in turn round the body: front left, front right, rear right, rear left (perp = (-dir.y, dir.x): left)
	static const Real SL[4] = { 1.0f, 1.0f, -1.0f, -1.0f };
	static const Real SW[4] = { 1.0f, -1.0f, -1.0f, 1.0f };
	Coord3D c[4];
	Bool fallBack = FALSE;
	for (Int k = 0; k < 4; ++k)
	{
		c[k].x = pos->x + SL[k] * 0.5f * L * dir->x - SW[k] * 0.5f * W * dir->y;
		c[k].y = pos->y + SL[k] * 0.5f * L * dir->y + SW[k] * 0.5f * W * dir->x;
		Real waterZ = 0.0f;
		water[k] = TheTerrainLogic->isUnderwater( c[k].x, c[k].y, &waterZ );
		Real z = water[k] ? waterZ : TheTerrainLogic->getLayerHeight( c[k].x, c[k].y, obj->getLayer() );
		if (!water[k])
			z -= landLower;	// CustomSageEngine (E243 12-13, V1 WHEELS_SEA_CORNER) 525AA0: a SEA_LEVEL locomotor's corner on land
		if (z > pos->z + limit)
			z = pos->z + limit;
		if (fabs(z - pos->z) > limit)
			fallBack = TRUE;
		c[k].z = h[k] = z;
	}
	if (fallBack)
		return FALSE;
	const Coord3D d1 = { c[2].x - c[0].x, c[2].y - c[0].y, c[2].z - c[0].z };
	const Coord3D d2 = { c[3].x - c[1].x, c[3].y - c[1].y, c[3].z - c[1].z };
	Coord3D n;
	n.x = d1.y * d2.z - d1.z * d2.y;
	n.y = d1.z * d2.x - d1.x * d2.z;
	n.z = d1.x * d2.y - d1.y * d2.x;
	if (n.z < 0.0f)
	{
		n.x = -n.x;
		n.y = -n.y;
		n.z = -n.z;
	}
	const Real len = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z);
	if (len <= 0.0f)
		return FALSE;
	Real sp = (n.x * dir->x + n.y * dir->y) / len;
	Real sr = (n.y * dir->x - n.x * dir->y) / len;
	sp = sp > 1.0f ? 1.0f : (sp < -1.0f ? -1.0f : sp);
	sr = sr > 1.0f ? 1.0f : (sr < -1.0f ? -1.0f : sr);
	pitch = asinf(sp);
	roll = asinf(sr);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (E243 12-13, the third cycle's group 2 no. 16 V1 WHEELS_SEA_CORNER: R50-45 Q4, r50_result_D; 715180-7151B4 E2, 525AA0 E1) how
	much 525AA0 lowers a corner on land (not over the water): a SEA_LEVEL locomotor's (Red Alert 3's BehaviorZ 1) preferred height now
	(+0x44) plus +0x54 (0: no other writer, E1): the Tsunami's water locomotor (PreferredHeight -4) ground + 4; the others 0. Rules 4 in the
	Red Alert 3 mode (WATER_WHEELS' new way); CSE_RA3_WHEELS_SEA_CORNER_OLD=1 (read once): 0, as before. The client's pose (0 CRC) */
//-------------------------------------------------------------------------------------------------
static Real ra3SeaCornerLower( const RA3Locomotor *locomotor )
{
	static const Bool s_old = getenv("CSE_RA3_WHEELS_SEA_CORNER_OLD") != nullptr && getenv("CSE_RA3_WHEELS_SEA_CORNER_OLD")[0] == '1';
	const Int SEA_LEVEL = 1;	// (Locomotor.cpp TheRA3LocoZNames: NO_MOTIVE_FORCE 0, SEA_LEVEL 1)
	if (s_old || locomotor == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return 0.0f;
	return locomotor->getLocomotorTemplate()->getRA3BehaviorZ() == SEA_LEVEL ? locomotor->getPreferredHeight() : 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (E243 12-13, the third cycle's group 2 no. 16 V1 WHEELS_OVERLAP: R50-45 Q6, r50_result_D; 526BD0 E1 cl30: 525AA0 at its start
	whatever it overlaps, no other branch) the treads take the four corners while they ride on what they crush too. Rules 4 in the Red
	Alert 3 mode (ra3TerrainSmoothGround asks the rest); CSE_RA3_WHEELS_OVERLAP_OLD=1 (read once): not while it overlaps, as before. The
	client's pose (0 CRC) */
//-------------------------------------------------------------------------------------------------
static Bool ra3SmoothOverlapOn()
{
	static const Bool s_old = getenv("CSE_RA3_WHEELS_OVERLAP_OLD") != nullptr && getenv("CSE_RA3_WHEELS_OVERLAP_OLD")[0] == '1';
	return !s_old && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game();
}

//-------------------------------------------------------------------------------------------------
static Bool ra3DrawSmoothDecalR3On()
{
	const char *v = getenv("CSE_RA3_DRAW_SMOOTH_DECAL_R3_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

Real RA3DrawableExtension::centerSmoothAngleForTest( Real dot )
{
	if (ra3DrawSmoothDecalR3On())
	{
		const Real clamped = dot > 1.0f ? 1.0f : (dot < -1.0f ? -1.0f : dot);
		return asinf( clamped );
	}
	return dot * (PI / 2.0f);
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (E194 12-07, PT7-1; Route 3 R3-3 0x525AA0 LABEL_17) the wheels' and the treads' ground pitch / roll (526BD0 =
	FOUR_WHEELS / TREADS): a Red Alert 3 locomotor with UseTerrainSmoothing under rules 4 takes ra3TerrainSmoothPose's 4-corner
	pose when valid, and on !UseTerrainSmoothing or corner height fallback takes 0x525AA0 LABEL_17's asinf(n . dir) / asinf(n . perp)
	from the centre layer normal (CSE_RA3_DRAW_SMOOTH_DECAL_R3_OLD=1: Zero Hour's dot * pi/2, as before). Client only (0 CRC). */
static void ra3TerrainSmoothGround( const Object *obj, const RA3Locomotor *locomotor, const Coord3D *pos, const Coord3D *dir,
	Real &groundPitch, Real &groundRoll, Real bodyPitch, Real bodyRoll, const char *kind )
{
	static const Bool s_old = getenv("CSE_RA3_WATER_WHEELS_OLD") != nullptr && getenv("CSE_RA3_WATER_WHEELS_OLD")[0] == '1';
	static const char *s_log = getenv("CSE_RA3_WHEELS_LOG");
	const Bool smoothing = locomotor->getLocomotorTemplate()->getRA3UseTerrainSmoothing();
	const Bool rules4On = !s_old && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game();
	const Bool on = smoothing && rules4On;
	const Bool centerAsinOn = rules4On && ra3DrawSmoothDecalR3On();
	Bool logIt = FALSE;
	if (s_log != nullptr)	// (a comma-separated list of template names)
	{
		const AsciiString &name = obj->getTemplate()->getName();
		for (const char *p = s_log; !logIt && *p; )
		{
			const char *e = strchr(p, ',');
			const size_t n = e ? (size_t)(e - p) : strlen(p);
			logIt = n == (size_t)name.getLength() && strncmp(p, name.str(), n) == 0;
			p = e ? e + 1 : p + n;
		}
	}
	if (!on && !centerAsinOn && !logIt)
		return;
	Real pitch = groundPitch, roll = groundRoll, h[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	Bool water[4] = { FALSE, FALSE, FALSE, FALSE };
	const Bool corners = smoothing && ra3TerrainSmoothPose( obj, pos, dir, pitch, roll, h, water, ra3SeaCornerLower( locomotor ) );	// (E243, Q4)
	if (logIt)
		fprintf(stderr, "[wheels] f%u %u %s %s smoothing %d on %d xyz %.2f %.2f %.2f centre %.4f %.4f corners %d %.4f %.4f body %.4f %.4f h %.2f%s %.2f%s %.2f%s %.2f%s\n",
			TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(), kind, (int)smoothing, (int)on,
			pos->x, pos->y, pos->z, groundPitch, groundRoll, (int)corners, pitch, roll, bodyPitch, bodyRoll,
			h[0], water[0] ? "w" : "", h[1], water[1] ? "w" : "", h[2], water[2] ? "w" : "", h[3], water[3] ? "w" : "");
	if (on && corners)
	{
		groundPitch = pitch;
		groundRoll = roll;
	}
	else if (centerAsinOn)
	{
		// IDA 0x525AA0 LABEL_17: centre layer normal -> pitch = asin(nx*dir.x + ny*dir.y), roll = asin(ny*dir.x - nx*dir.y)
		Coord3D n = { 0.0f, 0.0f, 1.0f };
		TheTerrainLogic->getLayerHeight( pos->x, pos->y, obj->getLayer(), &n );
		Real sp = n.x * dir->x + n.y * dir->y;
		Real sr = n.y * dir->x - n.x * dir->y;
		sp = sp > 1.0f ? 1.0f : (sp < -1.0f ? -1.0f : sp);
		sr = sr > 1.0f ? 1.0f : (sr < -1.0f ? -1.0f : sr);
		groundPitch = asinf( sp );
		groundRoll = asinf( sr );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::calcPhysicsXformTreadsOld( const RA3Locomotor *locomotor, PhysicsXformInfo& info )
{
	DrawableLocoInfo *&loco = locoInfoOf(m_drawable);
	if (loco == nullptr)
		loco = newInstance(DrawableLocoInfo);

	const Real OVERLAP_SHRINK_FACTOR = 0.8f;
	const Real FLATTENED_OBJECT_HEIGHT = 0.5f;
	const Real LEAVE_OVERLAP_PITCH_KICK = PI/128;
	const Real OVERLAP_ROUGH_VIBRATION_FACTOR = 5.0f;
	const Real MAX_ROUGH_VIBRATION = 0.5f;
	const Real ACCEL_PITCH_LIMIT = locomotor->getAccelPitchLimit();
	const Real DECEL_PITCH_LIMIT = locomotor->getDecelPitchLimit();
	const Real PITCH_STIFFNESS = locomotor->getPitchStiffness();
	const Real ROLL_STIFFNESS =  locomotor->getRollStiffness();
	const Real PITCH_DAMPING = locomotor->getPitchDamping();
	const Real ROLL_DAMPING = locomotor->getRollDamping();
	const Real FORWARD_ACCEL_COEFF = locomotor->getForwardAccelCoef();
	const Real LATERAL_ACCEL_COEFF = locomotor->getLateralAccelCoef();
	const Real UNIFORM_AXIAL_DAMPING = locomotor->getUniformAxialDamping();

	// get object from logic
	Object *obj = m_drawable->getObject();
	if (obj == nullptr)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == nullptr)
		return ;

	const Bool xsdOn = RA3Locomotor::ra3LocoXsdOn(obj);

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
		return;

	// get our position and direction vector
	const Coord3D *pos = m_drawable->getPosition();
	const Coord3D *dir = m_drawable->getUnitDirectionVector2D();
	const Coord3D *accel = physics->getAcceleration();
	const Coord3D *vel = physics->getVelocity();

	// compute perpendicular (2d)
	Coord3D perp;
	perp.x = -dir->y;
	perp.y = dir->x;
	perp.z = 0.0f;

	// find pitch and roll of terrain under chassis
	Coord3D normal;
/*	Real hheight = */ TheTerrainLogic->getLayerHeight( pos->x, pos->y, obj->getLayer(), &normal );

	// override surface normal if we are overlapping another object - crushing it
	Real overlapZ = 0.0f;

	// get object we are currently overlapping, if any
	Object* overlapped = TheGameLogic->findObjectByID(physics->getCurrentOverlap());
	if (overlapped && overlapped->isKindOf(KINDOF_SHRUBBERY)) {
		overlapped = nullptr; // We just smash through shrubbery.  jba.
	}

	if (overlapped)
	{
		const Coord3D *overPos = overlapped->getPosition();
		Real dx = overPos->x - pos->x;
		Real dy = overPos->y - pos->y;
		Real centerDistSqr = sqr(dx) + sqr(dy);

		// compute maximum distance between objects, if their edges just touched
		Real ourSize = m_drawable->getDrawableGeometryInfo().getBoundingCircleRadius();
		Real otherSize = overlapped->getGeometryInfo().getBoundingCircleRadius();
		Real maxCenterDist = otherSize + ourSize;

		// shrink the overlap distance a bit to avoid floating
		maxCenterDist *= OVERLAP_SHRINK_FACTOR;
		if (centerDistSqr < sqr(maxCenterDist))
		{
			Real centerDist = sqrtf(centerDistSqr);
			Real amount = 1.0f - centerDist/maxCenterDist;
			if (amount < 0.0f)
				amount = 0.0f;
			else if (amount > 1.0f)
				amount = 1.0f;

			// rough vibrations proportional to speed when we drive over something
			Real rough = (vel->x*vel->x + vel->y*vel->y) * OVERLAP_ROUGH_VIBRATION_FACTOR;
			if (rough > MAX_ROUGH_VIBRATION)
				rough = MAX_ROUGH_VIBRATION;

			Real height = overlapped->getGeometryInfo().getMaxHeightAbovePosition();

			// do not "go up" flattened crushed things
			Bool flat = false;
			if (overlapped->isKindOf(KINDOF_LOW_OVERLAPPABLE) ||
					overlapped->isKindOf(KINDOF_INFANTRY) ||
					(overlapped->getBodyModule()->getFrontCrushed() && overlapped->getBodyModule()->getBackCrushed()))
			{
				flat = true;
				height = FLATTENED_OBJECT_HEIGHT;
			}

			if (amount < FLATTENED_OBJECT_HEIGHT && flat == false)
			{
				overlapZ = height * 2.0f * amount;

				// compute vector along "surface"
				// not proportional to actual geometry to avoid overlay steep inclines, etc
				Coord3D v;
				v.x = dx/centerDist;
				v.y = dy/centerDist;
				v.z = 0.2f;		// 0.25

				Coord3D up;
				up.x = GameClientRandomValueReal( -rough, rough );
				up.y = GameClientRandomValueReal( -rough, rough );
				up.z = 1.0f;
				up.normalize();

				Coord3D prp;
				prp.crossProduct( v, up, prp );
				normal.crossProduct( prp, v, normal );

				// compute unit normal
				normal.normalize();
			}
			else
			{
				// sitting on top of object
				overlapZ = height;

				normal.x = GameClientRandomValueReal( -rough, rough );
				normal.y = GameClientRandomValueReal( -rough, rough );
				normal.z = 1.0f;
				normal.normalize();
			}
		}
	}
	else	// no overlap this frame
	{
		// if we had an overlap last frame, and we're now in the air, give a
		// kick to the pitch for effect
		if (physics->getPreviousOverlap() != INVALID_ID && loco->m_overlapZ > 0.0f)
			loco->m_pitchRate += LEAVE_OVERLAP_PITCH_KICK;
	}



	Real dot = normal.x * dir->x + normal.y * dir->y;
	Real groundPitch = dot * (PI/2.0f);

	dot = normal.x * perp.x + normal.y * perp.y;
	Real groundRoll = dot * (PI/2.0f);
	// CustomSageEngine (E194 12-07, the playtest package: PT7-1) UseTerrainSmoothing (526BD0 takes the treads too): the four corners, not while
	// it rides on what it crushes (Zero Hour's normal above). CSE_RA3_WATER_WHEELS_OLD=1: as before
	// CustomSageEngine (E243 12-13, V1 WHEELS_OVERLAP: R50-45 Q6, 526BD0 E1) while it overlaps too (CSE_RA3_WHEELS_OVERLAP_OLD=1: not, as before)
	if (overlapped == nullptr || ra3SmoothOverlapOn())
		ra3TerrainSmoothGround( obj, locomotor, pos, dir, groundPitch, groundRoll, loco->m_pitch, loco->m_roll, "treads" );

	// process chassis suspension dynamics - damp back towards groundPitch

	// the ground can only push back if we're touching it
	if (overlapped || loco->m_overlapZ <= 0.0f)
	{
		loco->m_pitchRate += ((-PITCH_STIFFNESS * (loco->m_pitch - groundPitch)) + (-PITCH_DAMPING * loco->m_pitchRate));		// spring/damper
		if (loco->m_pitchRate > 0.0f)
			loco->m_pitchRate *= 0.5f;

		loco->m_rollRate += ((-ROLL_STIFFNESS * (loco->m_roll - groundRoll)) + (-ROLL_DAMPING * loco->m_rollRate));		// spring/damper
	}

	loco->m_pitch += loco->m_pitchRate * UNIFORM_AXIAL_DAMPING;
	loco->m_roll += loco->m_rollRate   * UNIFORM_AXIAL_DAMPING;

	// process chassis recoil dynamics - damp back towards zero

	loco->m_accelerationPitchRate += ((-PITCH_STIFFNESS * (loco->m_accelerationPitch)) + (-PITCH_DAMPING * loco->m_accelerationPitchRate));		// spring/damper
	loco->m_accelerationPitch += loco->m_accelerationPitchRate;

	loco->m_accelerationRollRate += ((-ROLL_STIFFNESS * loco->m_accelerationRoll) + (-ROLL_DAMPING * loco->m_accelerationRollRate));		// spring/damper
	loco->m_accelerationRoll += loco->m_accelerationRollRate;

	// compute total pitch and roll of tank
	info.m_totalPitch = loco->m_pitch + loco->m_accelerationPitch;
	info.m_totalRoll = loco->m_roll + loco->m_accelerationRoll;

	if (physics->isMotive())
	{
		// cause the chassis to pitch & roll in reaction to acceleration/deceleration
		Real forwardAccel = dir->x * accel->x + dir->y * accel->y;
		const RA3AIUpdateInterface *ownAi = RA3AIUpdateInterface::fromAI(ai);
		if (xsdOn && RA3Mover::handles(obj, locomotor) && ownAi != nullptr && ownAi->getRA3Mover() != nullptr)
		{
			forwardAccel = moverAccel(ownAi);
		}
		if (forwardAccel < 0.0f && xsdOn && locomotor->getRA3DontNegateDecelPitch())
			forwardAccel = -forwardAccel;
		loco->m_accelerationPitchRate += -(FORWARD_ACCEL_COEFF * forwardAccel);

		Real lateralAccel = -dir->y * accel->x + dir->x * accel->y;
		loco->m_accelerationRollRate += -(LATERAL_ACCEL_COEFF * lateralAccel);
	}
	if (xsdOn)
		addCorrections(locomotor, info);

	// limit recoil pitch and roll

	if (loco->m_accelerationPitch > DECEL_PITCH_LIMIT)
		loco->m_accelerationPitch = DECEL_PITCH_LIMIT;
	else if (loco->m_accelerationPitch < -ACCEL_PITCH_LIMIT)
		loco->m_accelerationPitch = -ACCEL_PITCH_LIMIT;

	if (loco->m_accelerationRoll > DECEL_PITCH_LIMIT)
		loco->m_accelerationRoll = DECEL_PITCH_LIMIT;
	else if (loco->m_accelerationRoll < -ACCEL_PITCH_LIMIT)
		loco->m_accelerationRoll = -ACCEL_PITCH_LIMIT;

	// adjust z
	if (overlapZ > loco->m_overlapZ)
	{
		loco->m_overlapZ = overlapZ;
		/// @todo Z needs to accelerate/decelerate, not be directly set (MSB)
		// loco->m_overlapZ += 0.4f;
		loco->m_overlapZVel = 0.0f;
	}

	Real ztmp = loco->m_overlapZ/2.0f;

	// do fake Z physics
	if (loco->m_overlapZ > 0.0f)
	{
		loco->m_overlapZVel -= 0.2f;
		loco->m_overlapZ += loco->m_overlapZVel;
	}

	if (loco->m_overlapZ <= 0.0f)
	{
		loco->m_overlapZ = 0.0f;
		loco->m_overlapZVel = 0.0f;
	}
	info.m_totalZ = ztmp;
}

//-------------------------------------------------------------------------------------------------
void RA3DrawableExtension::calcPhysicsXformWheelsOld( const RA3Locomotor *locomotor, PhysicsXformInfo& info )
{
	DrawableLocoInfo *&loco = locoInfoOf(m_drawable);
	if (loco == nullptr)
		loco = newInstance(DrawableLocoInfo);

	const Real ACCEL_PITCH_LIMIT = locomotor->getAccelPitchLimit();
	const Real DECEL_PITCH_LIMIT = locomotor->getDecelPitchLimit();
	const Real BOUNCE_ANGLE_KICK = locomotor->getBounceKick();
	const Real PITCH_STIFFNESS = locomotor->getPitchStiffness();
	const Real ROLL_STIFFNESS =  locomotor->getRollStiffness();
	const Real PITCH_DAMPING = locomotor->getPitchDamping();
	const Real ROLL_DAMPING = locomotor->getRollDamping();
	const Real FORWARD_ACCEL_COEFF = locomotor->getForwardAccelCoef();
	const Real LATERAL_ACCEL_COEFF = locomotor->getLateralAccelCoef();
	const Real UNIFORM_AXIAL_DAMPING = locomotor->getUniformAxialDamping();

	const Real MAX_SUSPENSION_EXTENSION = locomotor->getMaxWheelExtension(); //-2.3f;
//	const Real MAX_SUSPENSION_COMPRESSION = locomotor->getMaxWheelCompression(); //1.4f;
	const Real WHEEL_ANGLE = locomotor->getWheelTurnAngle(); //PI/8;

	const Bool DO_WHEELS = locomotor->hasSuspension();

	// get object from logic
	Object *obj = m_drawable->getObject();
	if (obj == nullptr)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai == nullptr)
		return ;

	const Bool xsdOn = RA3Locomotor::ra3LocoXsdOn(obj);

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
		return ;

	// get our position and direction vector
	const Coord3D *pos = m_drawable->getPosition();
	const Coord3D *dir = m_drawable->getUnitDirectionVector2D();
	const Coord3D *accel = physics->getAcceleration();

	// compute perpendicular (2d)
	Coord3D perp;
	perp.x = -dir->y;
	perp.y = dir->x;
	perp.z = 0.0f;

	// find pitch and roll of terrain under chassis
	Coord3D normal;
	Real hheight = TheTerrainLogic->getLayerHeight( pos->x, pos->y, obj->getLayer(), &normal );

	Real dot = normal.x * dir->x + normal.y * dir->y;
	Real groundPitch = dot * (PI/2.0f);

	dot = normal.x * perp.x + normal.y * perp.y;
	Real groundRoll = dot * (PI/2.0f);
	// CustomSageEngine (E194 12-07, the playtest package: PT7-1) UseTerrainSmoothing: the four corners, the water's surface under a corner over
	// the water (ra3TerrainSmoothGround; hheight, the suspension's and airborne's, as before). CSE_RA3_WATER_WHEELS_OLD=1: as before
	ra3TerrainSmoothGround( obj, locomotor, pos, dir, groundPitch, groundRoll, loco->m_pitch, loco->m_roll, "wheels" );

	Bool airborne = obj->isSignificantlyAboveTerrain();

	if (airborne)
	{
		if (DO_WHEELS)
		{
			// Wheels extend when airborne.
			loco->m_wheelInfo.m_framesAirborne = 0;
			loco->m_wheelInfo.m_framesAirborneCounter++;
			if (pos->z - hheight > -MAX_SUSPENSION_EXTENSION)
			{
				loco->m_wheelInfo.m_rearLeftHeightOffset += (MAX_SUSPENSION_EXTENSION - loco->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
				loco->m_wheelInfo.m_rearRightHeightOffset += (MAX_SUSPENSION_EXTENSION - loco->m_wheelInfo.m_rearRightHeightOffset)/2.0f;
			}
			else
			{
				loco->m_wheelInfo.m_rearLeftHeightOffset += (0 - loco->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
				loco->m_wheelInfo.m_rearRightHeightOffset += (0 - loco->m_wheelInfo.m_rearRightHeightOffset)/2.0f;
			}
		}
		// Calculate suspension info.
		Real length = obj->getGeometryInfo().getMajorRadius();
		Real width = obj->getGeometryInfo().getMinorRadius();
		Real pitchHeight = length*Sin(loco->m_pitch + loco->m_accelerationPitch - groundPitch);
		Real rollHeight = width*Sin(loco->m_roll + loco->m_accelerationRoll - groundRoll);
		info.m_totalZ = fabs(pitchHeight)/4 + fabs(rollHeight)/4;
		return; // maintain the same orientation while we fly through the air.
	}

	// Bouncy.
	const RA3AIUpdateInterface *ownAi = RA3AIUpdateInterface::fromAI(ai);
	const Bool useMover = xsdOn && RA3Mover::handles(obj, locomotor) && ownAi != nullptr && ownAi->getRA3Mover() != nullptr;
	Real curSpeed = useMover ? ownAi->getRA3Mover()->getLoco().speed : physics->getVelocityMagnitude();
#if 1
	Real maxSpeed = ai->getCurLocomotorSpeed();
	// (CustomSageEngine, rules 4, E92 11-30, AM-5) not with a top speed of 0 (an attribute modifier's SPEED 0: curSpeed / 0)
	if (!airborne && curSpeed > maxSpeed/10 && !(maxSpeed <= 0.0f && SageAttributeModifierPool::zeroOn()))
	{
		Real factor = curSpeed/maxSpeed;
		if (xsdOn)
			factor *= locomotor->getRA3BounceKickTerrainMult(pos);
		if (fabs(loco->m_pitchRate)<factor*BOUNCE_ANGLE_KICK/4 && fabs(loco->m_rollRate)<factor*BOUNCE_ANGLE_KICK/8)
		{
			// do the bouncy.
			switch (GameClientRandomValue(0,3))
			{
			case 0:
				loco->m_pitchRate -= BOUNCE_ANGLE_KICK*factor;
				loco->m_rollRate -= BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 1:
				loco->m_pitchRate += BOUNCE_ANGLE_KICK*factor;
				loco->m_rollRate -= BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 2:
				loco->m_pitchRate -= BOUNCE_ANGLE_KICK*factor;
				loco->m_rollRate += BOUNCE_ANGLE_KICK*factor/2;
				break;
			case 3:
				loco->m_pitchRate += BOUNCE_ANGLE_KICK*factor;
				loco->m_rollRate += BOUNCE_ANGLE_KICK*factor/2;
				break;
			}
		}
	}

#endif

	// process chassis suspension dynamics - damp back towards groundPitch

	// the ground can only push back if we're touching it
	if (!airborne)
	{
		loco->m_pitchRate += ((-PITCH_STIFFNESS * (loco->m_pitch - groundPitch)) + (-PITCH_DAMPING * loco->m_pitchRate));		// spring/damper
		if (loco->m_pitchRate > 0.0f)
			loco->m_pitchRate *= 0.5f;

		loco->m_rollRate += ((-ROLL_STIFFNESS * (loco->m_roll - groundRoll)) + (-ROLL_DAMPING * loco->m_rollRate));		// spring/damper
	}

	loco->m_pitch += loco->m_pitchRate * UNIFORM_AXIAL_DAMPING;
	loco->m_roll += loco->m_rollRate   * UNIFORM_AXIAL_DAMPING;

	// process chassis acceleration dynamics - damp back towards zero

	loco->m_accelerationPitchRate += ((-PITCH_STIFFNESS * (loco->m_accelerationPitch)) + (-PITCH_DAMPING * loco->m_accelerationPitchRate));		// spring/damper
	loco->m_accelerationPitch += loco->m_accelerationPitchRate;

	loco->m_accelerationRollRate += ((-ROLL_STIFFNESS * loco->m_accelerationRoll) + (-ROLL_DAMPING * loco->m_accelerationRollRate));		// spring/damper
	loco->m_accelerationRoll += loco->m_accelerationRollRate;

	// compute total pitch and roll of tank
	info.m_totalPitch = loco->m_pitch + loco->m_accelerationPitch;
	info.m_totalRoll = loco->m_roll + loco->m_accelerationRoll;

	if (physics->isMotive())
	{
		// cause the chassis to pitch & roll in reaction to acceleration/deceleration
		Real forwardAccel = dir->x * accel->x + dir->y * accel->y;
		if (useMover)
		{
			forwardAccel = moverAccel(ownAi);
		}
		if (forwardAccel < 0.0f && xsdOn && locomotor->getRA3DontNegateDecelPitch())
			forwardAccel = -forwardAccel;
		loco->m_accelerationPitchRate += -(FORWARD_ACCEL_COEFF * forwardAccel);

		Real lateralAccel = -dir->y * accel->x + dir->x * accel->y;
		loco->m_accelerationRollRate += -(LATERAL_ACCEL_COEFF * lateralAccel);
	}
	if (xsdOn)
		addCorrections(locomotor, info);

	// limit acceleration pitch and roll

	if (loco->m_accelerationPitch > DECEL_PITCH_LIMIT)
		loco->m_accelerationPitch = DECEL_PITCH_LIMIT;
	else if (loco->m_accelerationPitch < -ACCEL_PITCH_LIMIT)
		loco->m_accelerationPitch = -ACCEL_PITCH_LIMIT;

	if (loco->m_accelerationRoll > DECEL_PITCH_LIMIT)
		loco->m_accelerationRoll = DECEL_PITCH_LIMIT;
	else if (loco->m_accelerationRoll < -ACCEL_PITCH_LIMIT)
		loco->m_accelerationRoll = -ACCEL_PITCH_LIMIT;

	info.m_totalZ = 0;

	// Calculate suspension info.
	Real length = obj->getGeometryInfo().getMajorRadius();
	Real width = obj->getGeometryInfo().getMinorRadius();
	Real pitchHeight = length*Sin(info.m_totalPitch-groundPitch);
	Real rollHeight = width*Sin(info.m_totalRoll-groundRoll);
	if (DO_WHEELS)
	{
		// calculate each wheel position
		loco->m_wheelInfo.m_framesAirborne = loco->m_wheelInfo.m_framesAirborneCounter;
		loco->m_wheelInfo.m_framesAirborneCounter = 0;
		TWheelInfo newInfo = loco->m_wheelInfo;
		PhysicsTurningType rotation = physics->getTurning();
		if (rotation == TURN_NEGATIVE) {
			newInfo.m_wheelAngle = -WHEEL_ANGLE;
		} else if (rotation == TURN_POSITIVE) {
			newInfo.m_wheelAngle = WHEEL_ANGLE;
		}	else {
			newInfo.m_wheelAngle = 0;
		}
		if (physics->getForwardSpeed2D() < 0.0f || (useMover && ownAi->isRA3ReverseMove())) {
			// if we're moving backwards, the wheels rotate in the opposite direction.
			newInfo.m_wheelAngle = -newInfo.m_wheelAngle;
		}

		//
		///@todo Steven/John ... please review this and make sure it makes sense (CBD)
		// we're going to add the angle to the current wheel rotation ... but we're going to
		// divide that number to add small angles.  This allows for "smoother" wheel turning
		// transitions ... and when the AI has things move in a straight line, since it's
		// constantly telling the object to go left, go straight, go right, go straight,
		// etc, this smaller angle we'll be adding covers the constant wheel shifting
		// left and right when moving in a relatively straight line
		//
		#define WHEEL_SMOOTHNESS 10.0f  // higher numbers add smaller angles, make it more "smooth"
		loco->m_wheelInfo.m_wheelAngle += (newInfo.m_wheelAngle - loco->m_wheelInfo.m_wheelAngle)/WHEEL_SMOOTHNESS;

		const Real SPRING_FACTOR = 0.9f;
		if (pitchHeight<0) {
			// Front raising up
			newInfo.m_frontLeftHeightOffset = SPRING_FACTOR*(pitchHeight/3+pitchHeight/2);
			newInfo.m_frontRightHeightOffset = SPRING_FACTOR*(pitchHeight/3+pitchHeight/2);
			newInfo.m_rearLeftHeightOffset = -pitchHeight/2 + pitchHeight/4;
			newInfo.m_rearRightHeightOffset = -pitchHeight/2 + pitchHeight/4;
		}	else {
			// Back rasing up.
			newInfo.m_frontLeftHeightOffset = (-pitchHeight/4+pitchHeight/2);
			newInfo.m_frontRightHeightOffset = (-pitchHeight/4+pitchHeight/2);
			newInfo.m_rearLeftHeightOffset = SPRING_FACTOR*(-pitchHeight/2 + -pitchHeight/3);
			newInfo.m_rearRightHeightOffset = SPRING_FACTOR*(-pitchHeight/2 + -pitchHeight/3);
		}
		if (rollHeight>0) {
			// Right raising up
			newInfo.m_frontRightHeightOffset += -SPRING_FACTOR*(rollHeight/3+rollHeight/2);
			newInfo.m_rearRightHeightOffset += -SPRING_FACTOR*(rollHeight/3+rollHeight/2);
			newInfo.m_rearLeftHeightOffset += rollHeight/2 - rollHeight/4;
			newInfo.m_frontLeftHeightOffset += rollHeight/2 - rollHeight/4;
		}	else {
			// Left rasing up.
			newInfo.m_frontRightHeightOffset += -rollHeight/2 + rollHeight/4;
			newInfo.m_rearRightHeightOffset += -rollHeight/2 + rollHeight/4;
			newInfo.m_rearLeftHeightOffset += SPRING_FACTOR*(rollHeight/3+rollHeight/2);
			newInfo.m_frontLeftHeightOffset += SPRING_FACTOR*(rollHeight/3+rollHeight/2);
		}
		if (newInfo.m_frontLeftHeightOffset < loco->m_wheelInfo.m_frontLeftHeightOffset) {
			// If it's going down, dampen the movement a bit
			loco->m_wheelInfo.m_frontLeftHeightOffset += (newInfo.m_frontLeftHeightOffset - loco->m_wheelInfo.m_frontLeftHeightOffset)/2.0f;
		}	else {
			loco->m_wheelInfo.m_frontLeftHeightOffset = newInfo.m_frontLeftHeightOffset;
		}
		if (newInfo.m_frontRightHeightOffset < loco->m_wheelInfo.m_frontRightHeightOffset) {
			// If it's going down, dampen the movement a bit
			loco->m_wheelInfo.m_frontRightHeightOffset += (newInfo.m_frontRightHeightOffset - loco->m_wheelInfo.m_frontRightHeightOffset)/2.0f;
		}	else {
			loco->m_wheelInfo.m_frontRightHeightOffset = newInfo.m_frontRightHeightOffset;
		}
		if (newInfo.m_rearLeftHeightOffset < loco->m_wheelInfo.m_rearLeftHeightOffset) {
			// If it's going down, dampen the movement a bit
			loco->m_wheelInfo.m_rearLeftHeightOffset += (newInfo.m_rearLeftHeightOffset - loco->m_wheelInfo.m_rearLeftHeightOffset)/2.0f;
		}	else {
			loco->m_wheelInfo.m_rearLeftHeightOffset = newInfo.m_rearLeftHeightOffset;
		}
		if (newInfo.m_rearRightHeightOffset < loco->m_wheelInfo.m_rearRightHeightOffset) {
			// If it's going down, dampen the movement a bit
			loco->m_wheelInfo.m_rearRightHeightOffset += (newInfo.m_rearRightHeightOffset - loco->m_wheelInfo.m_rearRightHeightOffset)/2.0f;
		}	else {
			loco->m_wheelInfo.m_rearRightHeightOffset = newInfo.m_rearRightHeightOffset;
		}
		//loco->m_wheelInfo = newInfo;
		if (loco->m_wheelInfo.m_frontLeftHeightOffset<MAX_SUSPENSION_EXTENSION) {
			loco->m_wheelInfo.m_frontLeftHeightOffset=MAX_SUSPENSION_EXTENSION;
		}
		if (loco->m_wheelInfo.m_frontRightHeightOffset<MAX_SUSPENSION_EXTENSION) {
			loco->m_wheelInfo.m_frontRightHeightOffset=MAX_SUSPENSION_EXTENSION;
		}
		if (loco->m_wheelInfo.m_rearLeftHeightOffset<MAX_SUSPENSION_EXTENSION) {
			loco->m_wheelInfo.m_rearLeftHeightOffset=MAX_SUSPENSION_EXTENSION;
		}
		if (loco->m_wheelInfo.m_rearRightHeightOffset<MAX_SUSPENSION_EXTENSION) {
			loco->m_wheelInfo.m_rearRightHeightOffset=MAX_SUSPENSION_EXTENSION;
		}
/*
		if (loco->m_wheelInfo.m_frontLeftHeightOffset>MAX_SUSPENSION_COMPRESSION) {
			loco->m_wheelInfo.m_frontLeftHeightOffset=MAX_SUSPENSION_COMPRESSION;
		}
		if (loco->m_wheelInfo.m_frontRightHeightOffset>MAX_SUSPENSION_COMPRESSION) {
			loco->m_wheelInfo.m_frontRightHeightOffset=MAX_SUSPENSION_COMPRESSION;
		}
		if (loco->m_wheelInfo.m_rearLeftHeightOffset>MAX_SUSPENSION_COMPRESSION) {
			loco->m_wheelInfo.m_rearLeftHeightOffset=MAX_SUSPENSION_COMPRESSION;
		}
		if (loco->m_wheelInfo.m_rearRightHeightOffset>MAX_SUSPENSION_COMPRESSION) {
			loco->m_wheelInfo.m_rearRightHeightOffset=MAX_SUSPENSION_COMPRESSION;
		}
		*/
	}
	// If we are > 22 degrees, need to raise height;
	Real divisor = 4;
	Real pitch = fabs(info.m_totalPitch-groundPitch);

	if (pitch>PI/8) {
		divisor = ((4*PI/8) + (1*(pitch-PI/8)))/pitch;
	}
	info.m_totalZ += fabs(pitchHeight)/divisor;
	info.m_totalZ += fabs(rollHeight)/divisor;
}

