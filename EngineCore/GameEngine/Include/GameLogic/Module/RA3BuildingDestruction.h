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

#include "GameLogic/Module/DamageModule.h"
#include "GameLogic/Module/RA3DieModule.h"
#include "WWMath/matrix3d.h"

#include <vector>

class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class SageFXList;
class WeaponTemplate;

class RA3BuildingDestructionModuleData : public RA3DieModuleData
{
public:
	struct Item
	{
		AsciiString bonePrefix;
		const SageFXList *fx = nullptr;
	};
	std::vector<Item> m_items;
	/// (rules 4, E48 11-27, M-31) RA3Debris: every Item of the original's, in its order (its pieces: the bones <bonePrefix>01,
	/// 02 ...; the debris a piece makes when it breaks: object, none when empty); RA3DebrisPerSecond: MaxDebrisCloudsPerSecond
	struct Debris
	{
		AsciiString bonePrefix;
		AsciiString object;
		Real fling = 1.0f;	///< FlingVelocity (the debris' DynamicsDraw: client only)
	};
	std::vector<Debris> m_debris;
	Real m_debrisPerSecond = 2.0f;
	/// CustomSageEngine (rules 4, E154 12-05, the package 10 A2: DRW-9; 703200 / 6E1E20, E1) RA3DebrisDraw: the draw module its pieces' bones
	/// come from (its AssociatedModule's place in the GameObject's Draws; not written: 0, the first)
	Int m_debrisDraw = 0;
	/// CustomSageEngine (Phase 6, CSE_RA3_DRAW_PARITY_P6_OLD: 703200 / 71BFD0 / 7A0810 / 6E1E80, E1) FillerMesh sub-object hidden while all pieces intact
	AsciiString m_fillerMesh;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseItem(INI *ini, void *instance, void *store, const void *userData);
	static void parseDebris(INI *ini, void *instance, void *store, const void *userData);
};

class RA3BuildingDestruction : public RA3DieModule, public DamageModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3BuildingDestruction, "RA3BuildingDestruction" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3BuildingDestruction, RA3BuildingDestructionModuleData )

public:
	RA3BuildingDestruction( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void onDie( const DamageInfo *damageInfo ) override;

	// (rules 4, E48 11-27, M-31) a damage module too (the original's 6E1BA0: C20ED0's 74B900 / 7C3860)
	static Int getInterfaceMask() { return RA3DieModule::getInterfaceMask() | MODULEINTERFACE_DAMAGE; }
	virtual DamageModuleInterface* getDamage() override { return this; }
	/// 74B900: the damage (its amount after the armour) to the piece nearest the hit point, the rest to the next ...
	virtual void onDamage( DamageInfo *damageInfo ) override;
	/// 7C3860: the healing (its amount asked) to the pieces in their order; a piece full again kills its debris
	virtual void onHealing( DamageInfo *damageInfo ) override;
	virtual void onBodyDamageStateChange( const DamageInfo *, BodyDamageType, BodyDamageType ) override {}

	/// ThingFactory::newObject, after the create modules (703200, Object_create's second module loop): the object's pieces
	static void setUpPieces( Object *obj );
	/// the debris objects (RA3Debris) a template's RA3BuildingDestruction modules name (RA3Game imports them)
	static std::vector<AsciiString> debrisObjectsOf( const ThingTemplate *tt );
	/// WeaponEffect's DamageEffect::deal: where the damage it deals lands (75B330's DamageInfo +0x24), for that DamageInfo
	/// only, while it lives (other damage: the world's origin, as the original's that leave it 0)
	class HitScope
	{
	public:
		HitScope( const DamageInfo *info, const Coord3D &at );
		~HitScope();
		static Bool hitPointFor( const DamageInfo *info, Coord3D &out );
	private:
		const DamageInfo *m_prevInfo;
		Coord3D m_prevAt;
	};
	/// Weapon.cpp, a weapon centred on its shooter (DamageDealtAtSelfPosition: its damage has no victim): the object it was
	/// fired at (75B330's target), for that weapon and shooter only, while it lives (aimedFor: none for any other)
	class AimScope
	{
	public:
		AimScope( const WeaponTemplate *weapon, ObjectID source, ObjectID aimed );
		~AimScope();
		static ObjectID aimedFor( const WeaponTemplate *weapon, ObjectID source );
	private:
		const WeaponTemplate *m_prevWeapon;
		ObjectID m_prevSource;
		ObjectID m_prevAimed;
	};

private:
	struct Piece
	{
		ObjectID debris = INVALID_ID;	///< what it made when it broke (none: not made, or killed when healed)
		Real health = 0.0f;
		Int item = 0;					///< its Item (m_debris)
		Int bone = 0;					///< <bonePrefix><bone>
		Coord3D local;					///< its bone's place in the object's frame
		Matrix3D mtx;					///< and its bone's transform
	};
	void setUp();
	void breakPiece( Int index );
	void playPieceFx( const Piece &piece, const Matrix3D &at ) const;		///< its Item's FX where it is

	std::vector<Piece> m_pieces;
	Real m_pieceHealth;				///< each piece's full health
	UnsignedInt m_nextDebrisFrame;	///< no debris before this frame (71BFD0's +0x28)
};
