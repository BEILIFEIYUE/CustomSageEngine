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

#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/UpdateModule.h"

#include <utility>
#include <vector>

class Player;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3WallPieceModuleData : public UpdateModuleData
{
public:
	std::vector<AsciiString> m_connects;
	Int m_maxSegments;
	AsciiString m_segmentCondition;
	AsciiString m_segmentStatus;
	Bool m_startAsSegment;

	RA3WallPieceModuleData() : m_maxSegments(5), m_startAsSegment(FALSE) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3WallPiece : public UpdateModule, public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3WallPiece, "RA3WallPiece" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3WallPiece, RA3WallPieceModuleData )

public:
	RA3WallPiece( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3WallPiece *of(const Object *obj);
	static const RA3WallPieceModuleData *dataOf(const ThingTemplate *t);
	/// CustomSageEngine (Allied Playtest-17 #4, CSE_RA3_WALL_BUILDER_CONNECT_OLD: 0x793400 / 0x71DAF0 / 0x6E6900 / 0x77DAF0 / 0x764990 / 0x77DA30, E1 + E2)
	static Bool wallBuilderConnectOn();
	/// how far apart the pieces of a line are (the piece's diameter)
	static Real spacingOf(const ThingTemplate *t);
	/// the player's pieces round a place look again whether they are segments or posts
	static void refreshAround(Player *player, const Coord3D &pos, Real radius);
	/// (0x77DA30, E1 + E2) grid cells (i, j) of intermediate wall segments that would auto-connect if `what` were placed at `pos`
	static void previewAutoConnectCells(const ThingTemplate *what, const Coord3D &pos, Player *player,
	                                    std::vector<std::pair<Int, Int> > &outCells);
	/// (0x793400 -> 0x77DAF0, E1 + E2) auto-connect newly placed wall hub `hub` to aligned hubs within MaxNumSegments * 2 * MajorRadius
	static void autoConnectPlacedHub(Object *hub, Object *yard);

	Bool isSegment() const { return m_segment; }
	/// (0x746730 / 0x7467A0 / 0x7A3130, E1 + E2) propagate yard unpack pause, resume, and cancel+refund to spawned intermediate wall segments
	void pauseSpawnedSegments();
	void resumeSpawnedSegments();
	void cancelSpawnedSegments();
	/// a segment between two others in a line, else a post
	void refresh();
	/// just put down: next frame (once the partition knows it) it and its neighbours look again
	void wake();

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;
	virtual DieModuleInterface* getDie() override { return this; }
	/// (its neighbours become posts)
	virtual void onDie( const DamageInfo *damageInfo ) override;

private:
	Bool connectsTo(const Object *other) const;
	void setSegment(Bool segment);

	Bool m_segment;
	ObjectID m_neighbors[4];
	std::vector<ObjectID> m_spawnedSegments;
};
