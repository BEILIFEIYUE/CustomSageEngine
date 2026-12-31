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

#pragma once

#include "Common/DisabledTypes.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/GameAudio.h"
#include "GameLogic/Module/UpdateModule.h"

class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3StructureUnpackUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_unpackTime;   ///< frames
	UnsignedInt m_unpackTimeR4 = ~0u;   ///< (S-A3) rules 4: the original's truncated frames (~0u: not given)
	Real m_offsetHeightAboveWater = 5.0f;	///< (its XSD's) of what stands on water
	AsciiString m_unpackCompleteSound;

	RA3StructureUnpackUpdateModuleData() : m_unpackTime(0) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3StructureUnpackUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StructureUnpackUpdate, "RA3StructureUnpackUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StructureUnpackUpdate, RA3StructureUnpackUpdateModuleData )

public:
	RA3StructureUnpackUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3StructureUnpackUpdate *of(const Object *obj);
	static const RA3StructureUnpackUpdateModuleData *dataOf(const ThingTemplate *t);
	virtual Bool isUnitUnpack() const { return FALSE; }
	/// it has just been put down (under construction): it unpacks (for its UnpackTime, or that many frames)
	/// CustomSageEngine (rules 4, E147 12-04, the RP11 package 12; 758F70 / 775270 leave the health, E1) whose unpack it is, for its health:
	/// RA3_FULLHP_SOVIET a BuildTime 0 building put down by its yard or crane (the user's test 12-04, E3; CSE_RA3_UNPACK_FULLHP_OLD),
	/// RA3_FULLHP_OTHER a BuildTime > 0 one put down, or what a ReplaceSelf becomes (CSE_RA3_UNPACK_FULLHP_ALL_OLD): its health
	/// as made (full) through the unpack, not from 1 up; RA3_FULLHP_NONE (or the switch =1) as before
	enum { RA3_FULLHP_NONE, RA3_FULLHP_SOVIET, RA3_FULLHP_OTHER };
	/// CustomSageEngine (rules 4, E218 12-08, 10'-c; R47B-8: the bunker's 7C6690 -> 7694F0 Object_create writes no health, E1; R48C-27: the wall
	/// pieces' 7CE3C0 -> 7AB840 none either, E1) RA3_FULLHP_ASSEMBLE the bunker an AssembleStructure ability puts up
	/// (CSE_RA3_ASSEMBLE_FULLHP_OLD), RA3_FULLHP_WALL a wall piece a yard puts down along a line (CSE_RA3_WALL_FULLHP_OLD): full too
	enum { RA3_FULLHP_ASSEMBLE = RA3_FULLHP_OTHER + 1, RA3_FULLHP_WALL };
	void begin(Object *builder, UnsignedInt frames = 0, Int ra3FullHealth = RA3_FULLHP_NONE);
	/// a building put down under construction is finished (as a dozer finishes one)
	static void complete(Object *obj, Object *builder);

	virtual UpdateSleepTime update() override;
	/// (it goes on unpacking at low power, as a dozer goes on building; S-A3c: rules 4, the original's types only)
	virtual DisabledMaskType getDisabledTypesToProcess() const override;
	virtual Bool worksWhileBusy() const override { return TRUE; }		///< (705F00 -> 4DABC0(6, 8, 1, 2), E2)
	/// (S-A3c; 741020 / 7410F0) a disable of that type has begun (on) / ended on obj (Object::setDisabledUntil, clearDisabled)
	static void ra3NoteDisabled( Object *obj, DisabledType type, Bool on );
	/// (rules 4, E134; 6F6E80, E1 + E2) how far it has unpacked, 0..1: (now - its begin, or the pause's frame - its begin while
	/// paused) / its frames; 0 not begun
	Real ra3Fraction() const;
	/// Retail RA3 1.12 client render unpack interpolation (0x006FD550 -> 0x006F6CB0 a3=0 & 0x008F3850 -> 0x006DD920 -> 0x007E2E90):
	/// read-only client query using sub-frame fraction alpha in [0, 1] without touching GameLogic state.
	Real ra3ClientSmoothFraction(Real subFrameAlpha) const;
	Real ra3ClientPercentPerFrame() const;
	Bool isActive() const { return m_active; }
	/// (E134; 746730 -> 6F70D0 / 7467A0 -> 6F7160, E1) the yard's pause (the money short, or the player's right click) and its
	/// end: the same fields as a disable's (S-A3c)
	void ra3YardPause();
	void ra3YardResume();
	Bool ra3YardPaused() const { return m_paused; }
	/// CustomSageEngine (Phase 1B-3, CSE_RA3_UNPACK_LOWPOWER_OLD: 6F6E80 / 6F6F20 / 83B0C0, E1 + E2) recompute active unpack duration and start frame by power rate
	void ra3RecomputeForPower();
	/// (E134) the health it would have now undamaged: all of it (758F70 / 775270 do not touch it, r35 B R35-07), or with one of the =1
	/// switches of begin's ra3FullHealth what it has grown to from 1; the cancel's health ratio against it (7ABA60's current / full)
	Real ra3UndamagedHealth() const;
	/// (7D8FA0, E1) what a ReplaceSelf with NewObjectUnpackTime > 0 puts down loses status 2 UNDER_CONSTRUCTION at once (a construction
	/// yard out of its MCV); ours keeps the engine's until it has unpacked, and says so here
	void ra3NoteStatusCleared() { m_ra3StatusCleared = TRUE; }
	/// (7C6690 -> 7694F0 -> 4D8420, E1 + E2) what an AssembleStructure ability puts up is made and unpacks, but none of 552920's rest is done for it:
	/// its player and his AI are not told (84A0B0, 838AB0), and its time is not reckoned anew by his power (727270 -> 7411C0).
	/// CSE_RA3_ASSEMBLE_TOLD_OLD=1: like one a yard puts down
	static Bool assembledUntold();
	/// obj is such a one
	static Bool wasAssembled(const Object *obj);
	/// whether the original's object would have UNDER_CONSTRUCTION now (the map scripts' counts, 83B280)
	static Bool ra3UnderConstruction(const Object *obj);

private:
	Bool m_active;
	ObjectID m_builder;
	UnsignedInt m_frames;	///< how long it unpacks this time (0: its UnpackTime)
	UnsignedInt m_startFrame;	///< (S-A3b) the frame begin() ran (rules 4: finished at it + the time; ~0u: not known, a version 1 save)
	Bool m_paused;	///< (S-A3c) paused by a disable (the original's +0x45)
	UnsignedInt m_pauseFrame;	///< (S-A3c) the frame the pause began (+0x40; 0: none)
	Real m_ra3RampHealth = 0.0f;	///< (E134) its health undamaged: 1 at the begin, the steps added
	Bool m_ra3FullHealth = FALSE;	///< (rules 4, E147 RP11 12) this unpack at its full health (begin's ra3FullHealth, its switch on)
	UnsignedInt m_ra3BaseFrames = 0;	///< (Phase 1B-3: 6F6F20) unscaled base unpack frames
	UnsignedInt m_ra3DueFrame = 0;	///< (6F7160) resumed: the frame it is finished in, whatever its frames are now; 0: as its frames say
	void ra3Resumed();	///< (6F7160) after a pause: its frames reckoned anew, its end not
	Bool m_ra3StatusCleared = FALSE;	///< ra3NoteStatusCleared, for this unpack
	AudioHandle m_sound = AHSV_NoSound;	///< (+52) its soundUnderConstruction
	void stopSound();
	UnsignedInt framesInAll() const;
	void hold();
	void goOn();

public:
	static UnsignedInt truncTime(UnsignedInt before, UnsignedInt r4);
	static Bool ownStepsOn();
};
