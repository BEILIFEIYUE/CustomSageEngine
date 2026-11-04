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

// ---------------------------------------------------------------------------
// RA3BridgeBuilderBehavior.h -- OpenCNC (Red Alert 3, bridges; the bridge design, claude_docs/bridge_design_draft.md):
// Red Alert 3's BridgeBuilder, on a bridge's shell (the object a map's first bridge point names: HV_Bridge_01,
// Bridge1...). At the map's start the shell builds the bridge's parts along the line to the second point (the
// original's 616AF0, 7923D0, 792110, 6E1370) and keeps their ObjectIDs by part number (RA3BridgeView.h).
// Commits 2-3: built at the map's start (buildAll), with a layer in the old (grid) pathfinder (registerLayer).
//
//   Behavior = RA3BridgeBuilderBehavior ModuleTag_RA3BridgeBuilder
//     EndCap = HV_Bridge_01_End
//     EndCap2 = HV_Bridge_01_End2                    (optional: else EndCap turned 180 degrees)
//     EndCapLen = 75
//     CenterPiece = HV_Bridge_01_Center
//     CenterPieceLen = 100
//     CenterPieceB = HV_Bridge_01_Center2            (optional: every odd centre piece)
//     CenterPieceBLen = 100
//     Width = 180
//     GateHouse = HV_Bridge_01_GateHouse
//     GateHouse2 = ...                               (optional: else GateHouse turned 180 degrees; no official bridge has it)
//     DamageNeighborSegementsAtHealthPercent = 0.6667  (a fraction, as the importer reads the Percentage; the original's
//                                                       spelling; nothing reads it yet: B8, round 19)
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/RA3BridgeView.h"

#include <vector>

class Team;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3BridgeBuilderBehaviorModuleData : public BehaviorModuleData
{
public:
	AsciiString m_endCap;			///< part 2 (and 3 turned round, without EndCap2)
	AsciiString m_endCap2;			///< part 3
	Real m_endCapLen = 0;			///< E
	AsciiString m_centerPiece;		///< the even centre pieces (all of them without CenterPieceB)
	Real m_centerPieceLen = 0;		///< LA
	AsciiString m_centerPieceB;		///< the odd centre pieces
	Real m_centerPieceBLen = 0;		///< LB
	Real m_width = 0;				///< the deck's width
	AsciiString m_gateHouse;		///< part 0 (and 1 turned round, without GateHouse2)
	AsciiString m_gateHouse2;		///< part 1
	Real m_damageNeighborsAt = 0.6666666f;	///< DamageNeighborSegementsAtHealthPercent, a fraction (not used yet)

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3BridgeBuilderBehavior : public BehaviorModule, public RA3BridgeView
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3BridgeBuilderBehavior, "RA3BridgeBuilderBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3BridgeBuilderBehavior, RA3BridgeBuilderBehaviorModuleData )

public:
	RA3BridgeBuilderBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's bridge builder (nullptr: it is not a Red Alert 3 bridge's shell)
	static RA3BridgeBuilderBehavior *of(const Object *obj);
	/// a template's BridgeBuilder data (nullptr: it has none)
	static const RA3BridgeBuilderBehaviorModuleData *dataOf(const ThingTemplate *tmpl);

	/// (commit 2) are Red Alert 3's bridges built in this game: the rules' "bridge" (FEATURE_RA3_BRIDGES) and Red Alert
	/// 3's rule set
	static Bool buildsBridges();
	/// (commit 2) GGC_RA3_BRIDGE_AFTER=1: the bridges are built after the ordinary map objects (by default before them, as
	/// Generals' bridges; which the original does is not known: test9's ObjectIDs will tell)
	static Bool buildsAfterMapObjects();
	/// (commit 2) GameLogic::startNewGame, not when loading a save (the original's 6234A0 neither): every bridge of the map
	/// (616AF0), its shell then its parts (7923D0, 792110, 6E1370). afterMapObjects: put them on the pathfinding map too
	/// (its newMap has classified the objects there were then)
	static void buildAll(Bool afterMapObjects);

	// RA3BridgeView (the scenario tool's "report bridges")
	virtual Int getPartCount() const override { return (Int)m_parts.size(); }
	virtual ObjectID getPartID(Int index) const override;
	virtual ObjectID getBurntID(Int index) const override { return index >= 0 && index < 4 ? m_burnt[index] : INVALID_ID; }
	virtual Int getCountA() const override { return m_countA; }
	virtual Int getCountB() const override { return m_countB; }
	virtual Real getDeckZ() const override { return m_deckZ; }
	virtual Int getLayer() const override { return m_layer; }
	virtual void getQuad(Coord3D corners[4]) const override;
	virtual Int getGapCount() const override { return 0; }
	virtual void getGap(Int index, Real *from, Real *to) const override;
	virtual Coord3D getEnd() const override { return m_end; }

private:
	void buildParts(const Coord3D &end, Team *team, Bool afterMapObjects);	///< (commit 2) 74B7B0, 7923D0, 792110
	void layOut();									///< (commit 2) direction, counts, deck, length
	Real pieceLength(Int k) const;					///< (commit 2) centre piece k's length
	Real partOffset(Int index) const;				///< (commit 2) 6E1370: where part index goes along the bridge
	const AsciiString &partTemplateName(Int index, Bool *turned) const;	///< (commit 2) 792110
	void registerLayer();							///< (commit 3) its layer in the old pathfinder
	static void registerAllAfterLoad();				///< (commit 3) every bridge's layer again after a load

	Coord3D m_end;					///< the second map point (after 74B7B0); z: its ground + its map z
	std::vector<ObjectID> m_parts;	///< by part number (RA3BridgeView.h); INVALID_ID: gone (761A30 saves them)
	ObjectID m_burnt[4];			///< the IDs taken and left unused before parts 0-3 (not saved: the report's)
	Int m_countA;					///< nA: the centre pieces of kind A (recomputed after a load, as 761A30)
	Int m_countB;					///< nB
	Real m_deckZ;					///< the deck's height (the higher end)
	Coord3D m_dir;					///< the bridge's direction (unit, two-dimensional)
	Real m_length;					///< the quadrangle's length: 2 E + nA LA + nB LB
	Int m_layer;					///< its pathfinding layer (0: none: not registered, or none free; commit 3)
	Bool m_registered;				///< (commit 3) registerLayer has run (not saved: after a load it runs again)
};
