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
// CC3Horde.h -- OpenCNC (Command & Conquer 3, Kane's Wrath: multi-game 1.3): infantry squads.
//
// A squad is an object nobody sees (the engine's mob nexus: KindOf MOB_NEXUS), with the build cost, the commands, the
// portrait and a weapon that only says how close it goes (it does no damage); its members are infantry of their own
// (KindOf IGNORED_IN_GUI), with their own models, weapons and health. New modules, not the Angry Mob's (SpawnBehavior,
// MobMemberSlavedUpdate): Zero Hour's replays use those.
//
// CC3HordeContain (the games' HordeContain, on the squad): at its first update it makes its members (Member: what, how
// many), each at a place of a rank (Rank: its id, what stands in it, then the places, x forward and y to the left of
// the squad's middle, turned as the squad faces); where the ranks have no place left for one, around the middle. When
// the last of them dies the squad goes too (its killer scores it). (1.3.2) The members keep their places: when the squad
// sets off for somewhere, each goes to its place there (turned as the squad heads); when it stands, each that is idle
// goes back to its place and faces as the squad does. SlowHordeMovement: the squad goes as fast as its slowest member.
// (1.3.3) Fighting: the squad itself is no one's target by the AI (OBJECT_STATUS_NO_ATTACK_FROM_AI: it cannot be hurt;
// an order may still name it); its members attack what it attacks (an enemy squad: each the nearest of its members).
// ReleaseRanks: the members of those ranks keep a target of their own once they have one (one they picked themselves
// after theirs died); the others go on to the squad's.
//
//   Behavior = CC3HordeContain ModuleTag_CC3Horde
//     Member = CC3_GDIRifleSoldier 6
//     Rank = 1 CC3_GDIRifleSoldier 0 10 10 0 10 -10
//     Rank = 2 CC3_GDIRifleSoldier -10 -10 -10 0 0 -20
//     ReleaseRanks = 1 2
//     SlowHordeMovement = Yes
//   End
//
// CC3HordeMemberUpdate (on a member): the squad it is in (SlavedUpdateInterface: the pathfinder lets it through its
// squad); it dies when its squad is gone, and tells its squad when it dies.
//
//   Behavior = CC3HordeMemberUpdate ModuleTag_CC3HordeMember
//   End
//
// (1.3.4) Selection and orders: a member stands for its squad. The interface takes a member under the mouse, clicked,
// in a dragged box or double-clicked for its squad (each squad once), and shows the squad selected or under the mouse
// on its members (their outlines, their own health bars; the squad itself has none); a selection message that names a
// member selects its squad. An order to attack another squad's member is one to attack that squad. A squad answers
// with one of its members' voices.
//
// (1.3.6) Veterancy: what a member earns goes to its squad (the member's experience sink); the members are at least at
// their squad's level (so they get the level's attribute modifiers and weapon bonuses), a new one from the start.
//
// (1.3.7) A unit that is neither a squad nor a member, attacking a squad's member, goes on when that dies to the member of
// the same squad nearest to it, until the squad is gone (AIAttackState).
//
// (1.3.8) Transports (CC3HordeTransportContain.h): a squad may be told to get into one; its members get in with it and out
// with it, and inside it they keep no formation. (1.3.9) Garrisons (CC3HordeGarrisonContain.h): the same.
//
// (1.3.10) Powers (CC3DispatchSpecialPower.h): a squad's power can be used by each of its members (each at its own place
// at the target: the Zone Troopers' jump jets); a member held (in the air, inside something) is not sent to its place.
// (1.3.11) Its members attack with the source of its order (the player's: they go after the target; the fanatics run up
// to it with their bombs).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/AI.h"
#include "GameLogic/Module/CC3KWContainExtensions.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

class Drawable;
class SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class CC3HordeContainModuleData : public UpdateModuleData
{
public:
	struct Member
	{
		AsciiString thing;
		Int count = 0;
	};
	struct Rank
	{
		Int id = 0;
		AsciiString thing;
		std::vector<Coord2D> places;
	};
	std::vector<Member> m_members;
	std::vector<Rank> m_ranks;
	std::vector<Int> m_releaseRanks;
	Bool m_slowHordeMovement = FALSE;
	Real m_leashDistance = 60.0f;		///< MeleeAttackLeashDistance
	Int m_maxSlots = 0;					///< Slots (+212, KW Mechapede = 8)
	AsciiString m_bannerThing;			///< BannerCarrierPosition.UnitType / BannerCarriersAllowed[0]
	Coord2D m_bannerPlace = {0.0f, 0.0f};	///< BannerCarrierPosition.Pos (+620)
	Bool m_destroyHordeOnBannerDeath = FALSE;	///< DestroyHordeOnBannerDeath (+667)
	Bool m_exitBannerCarrierWithHorde = FALSE;	///< ExitBannerCarrierWithHorde (+668)
	Bool m_bannerCarrierByUpgradeOnly = FALSE;	///< BannerCarrierByUpgradeOnly (+624)
	Bool m_followTheLeader = FALSE;		///< FollowTheLeader (+669)
	std::vector<KWHordeOnDeathBehaviorSpec> m_onDeathBehaviors;	///< OnDeathBehavior (+644)
	KWHordeWiggleSpec m_wiggleSpec;		///< WiggleBehavior (+660)

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseMember(INI *ini, void *instance, void *store, const void *userData);
	static void parseRank(INI *ini, void *instance, void *store, const void *userData);
	static void parseInts(INI *ini, void *instance, void *store, const void *userData);
	static void parseBannerCarrierPos(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class CC3HordeContain : public UpdateModule, public CreateModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3HordeContain, "CC3HordeContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3HordeContain, CC3HordeContainModuleData )

public:
	CC3HordeContain( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual CreateModuleInterface *getCreate() override { return this; }
	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_CREATE); }
	virtual void onCreate() override {}
	virtual void onBuildComplete() override;
	virtual Bool shouldDoOnBuildComplete() const override { return TRUE; }

	/// OpenCNC (rules 4, round 25 C (a), E1: 25.5.1) Red Alert 3's HordeContain record runs in phase 1
	virtual Int getUpdatePhaseSlot() const override { return 1; }

	/// the object's squad module, if it has one
	static CC3HordeContain *of(const Object *obj);

	/// a member of it died (its CC3HordeMemberUpdate tells it)
	void onMemberDeath(ObjectID member, const DamageInfo *damageInfo);
	/// whether its members are made
	Bool hasMembers() const { return m_made; }
	/// how many of its members are alive
	Int getMemberCount() const { return (Int)m_members.size(); }
	/// the i-th member (0 .. getMemberCount() - 1)
	ObjectID getMember(Int i) const { return m_members[i].id; }
	/// (1.3.2) how far the member farthest from its place (around the squad as it stands, turned as it faces) is
	Real getFarthestFromPlace() const;
	/// how it attacks (GGC_CC3_HORDE_ATTACK_OLD=1: each member the nearest, on its way too; the released ranks as they like)
	static Bool attackOn();
	/// (61BD26, 615845) the squad's AI is given a command: a member that is not at that target stops what it does
	void onOrder(AICommandType command, const Object *target);
	/// (645BDF, 615F9D, 5FA46E) the member whose weapons say what the squad can attack: the one with the lowest id
	Object *getSpeaker() const;
	/// (1.3.3) its member nearest that object (nullptr: none alive)
	Object *getNearestMember(const Object *from) const;
	/// (1.3.4) its member nearest that place (nullptr: none alive)
	Object *getNearestMemberTo(const Coord3D &pos) const;
	/// (1.3.8) whether a squad may get into that object (one that takes squads: CC3HordeTransportContain, (1.3.9)
	/// CC3HordeGarrisonContain)
	static Bool takesSquads(const Object *container);
	/// (1.3.17a) the squad teleported (a blink pack): each member there too, at its place (turned that way), at once
	void membersTeleport(const Coord3D &to, Real heading);
	/// its members at once, not at its first update
	void makeNow() { if (!m_made) makeMembers(); }
	std::vector<ObjectID> getMemberIDs() const;
	/// (1.3.8) its members into the container it is in (each stops what it does), out of the one it left (each where the
	/// container is, then back to its place)
	void membersIn(Object *container);
	void membersOut(Object *container);
	/// the squad goes in itself before its members, who walk there and get in one by one (GGC_CC3_HORDE_ENTER_OLD=1: all
	/// at once with the squad when it is there)
	static Bool enterOn();
	/// (5F2C13, 615A4F, 5859F0) the squad told to get into that: it is in it at once, its members on their way
	Bool mayEnter(const Object *container) const;
	void enter(Object *container, CommandSourceType cmdSource);
	/// (5A48B0) one of its members is that near to the place
	Bool isMemberWithin(const Coord3D &place, Real radius) const;
	/// one of its members got in (its container tells it)
	void onMemberIn(ObjectID member);
	/// whether that is a squad's member whose squad is in that container (5F0AED, 5FB86A)
	static Bool isMemberOfOneInside(const Object *obj, const Object *container);
	/// on the way out (63FB68, 63F996): a member still inside with the squad, nullptr: none; it goes on its own from here
	Object *nextInside(const Object *container) const;
	void letOut(ObjectID member);
	/// (1.3.10) each member uses its own power of that name: at a place, each at its place there (turned the way the squad
	/// goes to it); at a unit, or none, as given
	void membersUsePower(const SpecialPowerTemplate *power, Object *target, const Coord3D *place, Real angle, UnsignedInt commandOptions);

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;

private:
	/// a member and its place (x forward, y to the left of the squad's middle) in its rank
	struct Slot
	{
		ObjectID id = INVALID_ID;
		Int rank = 0;
		Coord2D place = {0, 0};
		Bool away = FALSE;	///< on its own: on its way into the squad's container, or out of it before the squad
	};

	void makeMembers();
	/// (57E647, 616237) those still on their way into the container: in, or sent again
	void sendIn(Object *container);
	Bool anyAway() const;
	/// (62D52C) every place given out anew: the one farthest from its nearest free place chooses first
	void rerank();
	/// (1.3.2) the members to their places, the squad as fast as its slowest; whether it is moving
	Bool formUp();
	/// (SlowHordeMovement) the squad as fast as its slowest member
	void setSlowest();
	/// (1.9: 62C90E, 65273A) each member driven by the squad towards its place, every frame
	void placeMembers();
	/// (state 202, 584BC5) within its weapon's reach of its target, and turned to it as far as that weapon wants it
	Bool aimsAt( const Object *victim ) const;
	/// each member at the squad's target, or at one of that squad's members
	void attackWith( Object *victim );
	/// (599DB7) one of its members that one can attack, drawn at random (nullptr: none)
	Object *pickFor( const Object *attacker, CommandSourceType source ) const;
	/// (63EC5F) one member: there, turning, one step away, or still on its way
	void driveMember( Object *member, const Coord3D &place, Real angle );
	/// (62C64B) a free place in front taken by the nearest member of the next rank behind it; FALSE: none to take
	Bool fillGap();

	std::vector<Slot> m_members;
	std::vector<Slot> m_gaps;	///< the places of the members that died, no one in them
	Bool m_made;		///< its members are made (once)
	Bool m_goalSent;	///< (1.3.2) its members were sent to their places at m_goal (where it is going)
	Coord3D m_goal;
	UnsignedInt m_lastIn;	///< the frame its last member got in, while others are on their way (0: none yet)
	UnsignedInt m_outUntil;	///< (1.3.9) its members are on their way out of a container (as through its door) until then
	ObjectID m_bannerCarrierID = INVALID_ID;	///< (+0x2AC) BannerCarrier head
	Bool m_allowBackwardsReform = TRUE;			///< (+0x2E9) AllowBackwardsReformMovement
	Real m_wigglePhase = 0.0f;					///< (+0x348) WiggleBehavior sinusoidal phase

	friend class CC3SpawnHordeMemberSpecialPower;
	friend class CC3KWContainExtensions;
};

//-------------------------------------------------------------------------------------------------
class CC3HordeMemberUpdateModuleData : public UpdateModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3HordeMemberUpdate : public UpdateModule, public SlavedUpdateInterface, public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3HordeMemberUpdate, "CC3HordeMemberUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3HordeMemberUpdate, CC3HordeMemberUpdateModuleData )

public:
	CC3HordeMemberUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_DIE); }

	/// the object's member module, if it has one
	static CC3HordeMemberUpdate *of(const Object *obj);
	/// (1.3.4) the squad the object is a member of, which stands for it in the interface and in a selection (nullptr:
	/// none: not a member, or its squad is gone)
	static Object *squadOf(const Object *obj);
	/// (1.3.4) the drawable that stands for this one in the interface: a member's squad's, else the drawable itself
	static Drawable *standIn(Drawable *draw);
	static const Drawable *standIn(const Drawable *draw);

	virtual SlavedUpdateInterface* getSlavedUpdateInterface() override { return this; }
	virtual ObjectID getSlaverID() const override { return m_squad; }
	virtual void onEnslave( const Object *slaver ) override;
	virtual void onSlaverDie( const DamageInfo *info ) override {}
	virtual void onSlaverDamage( const DamageInfo *info ) override {}
	virtual Bool isSelfTasking() const override { return FALSE; }

	virtual DieModuleInterface* getDie() override { return this; }
	virtual void onDie( const DamageInfo *damageInfo ) override;

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;

private:
	ObjectID m_squad;
};
