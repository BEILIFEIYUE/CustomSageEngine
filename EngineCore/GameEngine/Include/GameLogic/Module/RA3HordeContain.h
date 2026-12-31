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
// RA3HordeContain.h -- SAGE 2.0 infantry squad container (HordeContain.xsd,
// RA3 1.12 ctor 0x007A3BC0, CC3 1.9 update/formation/banner 0x62C64B..0x65DF9F)
// and squad member link module (RA3HordeMemberUpdate).
//
// NOTE: RA3HordeContain inherits UpdateModule (NOT RA3TransportContain), so
// Object::m_contain stays nullptr on squad objects (KindOf MOB_NEXUS) and
// transport/garrison callers never misclassify a squad as an enclosing vehicle.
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
class RA3HordeContainModuleData : public UpdateModuleData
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
	struct BannerCarrierPos
	{
		AsciiString unitType;
		Coord2D pos = {0.0f, 0.0f};
	};
	struct MemberTemplateStatus
	{
		AsciiString thing;
		AsciiString status;
	};

	using MemberSpec = Member;
	using RankSpec = Rank;

	std::vector<Member> m_members;
	std::vector<Rank> m_ranks;
	std::vector<Int> m_releaseRanks;
	Bool m_slowHordeMovement = FALSE;		///< UseSlowHordeMovement / SlowHordeMovement
	Real m_frontAngle = 6.283f;
	Real m_flankedDelaySeconds = 0.0f;
	Real m_flankedDurationSeconds = 5.0f;
	Real m_leashDistance = 60.0f;			///< MeleeAttackLeashDistance
	UnsignedInt m_minimumHordeSize = 0;
	AsciiString m_formation;
	std::vector<AsciiString> m_bannerCarriersAllowed;
	std::vector<BannerCarrierPos> m_bannerCarrierPositions;
	std::vector<MemberTemplateStatus> m_memberTemplateStatuses;
	Bool m_spawnBannerCarrierImmediately = FALSE;
	Bool m_bannerCarrierByUpgradeOnly = FALSE;
	Int m_maxSlots = 0;
	Bool m_destroyHordeOnBannerDeath = FALSE;
	Bool m_exitBannerCarrierWithHorde = FALSE;
	Bool m_followTheLeader = FALSE;
	std::vector<KWHordeOnDeathBehaviorSpec> m_onDeathBehaviors;
	KWHordeWiggleSpec m_wiggleSpec;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseMember(INI *ini, void *instance, void *store, const void *userData);
	static void parseRank(INI *ini, void *instance, void *store, const void *userData);
	static void parseInts(INI *ini, void *instance, void *store, const void *userData);
	static void parseBannerCarrierPos(INI *ini, void *instance, void *store, const void *userData);
	static void parseMemberTemplateStatus(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class RA3HordeContain : public UpdateModule, public CreateModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3HordeContain, "RA3HordeContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3HordeContain, RA3HordeContainModuleData )

	friend class CC3SpawnHordeMemberSpecialPower;
	friend class CC3KWContainExtensions;

public:
	RA3HordeContain( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_CREATE); }

	virtual CreateModuleInterface *getCreate() override { return this; }
	virtual void onCreate() override {}
	virtual void onBuildComplete() override;
	virtual Bool shouldDoOnBuildComplete() const override { return TRUE; }

	const RA3HordeContainModuleData *getCC3HordeContainModuleData() const { return getRA3HordeContainModuleData(); }

	/// IDA 25.5.1: Red Alert 3 / SAGE 2.0 HordeContain record runs in phase 1 (CSE_CC3_HORDE_CONTAIN_OLD=1: legacy phase 0 in Tiberium games)
	virtual Int getUpdatePhaseSlot() const override;

	/// the object's squad module, if it has one
	static RA3HordeContain *of(const Object *obj);

	/// a member of it died (its RA3HordeMemberUpdate tells it)
	void onMemberDeath(ObjectID member, const DamageInfo *damageInfo);
	/// whether its members are made
	Bool hasMembers() const { return m_made; }
	/// how many of its members are alive
	Int getMemberCount() const { return (Int)m_members.size(); }
	/// the i-th member (0 .. getMemberCount() - 1)
	ObjectID getMember(Int i) const { return m_members[i].id; }
	/// how far the member farthest from its place (around the squad as it stands, turned as it faces) is
	Real getFarthestFromPlace() const;
	/// how it attacks (CSE_CC3_HORDE_ATTACK_OLD=1: each member the nearest, on its way too; the released ranks as they like)
	static Bool attackOn();
	/// (61BD26, 615845) the squad's AI is given a command: a member that is not at that target stops what it does
	void onOrder(AICommandType command, const Object *target);
	/// (645BDF, 615F9D, 5FA46E) the member whose weapons say what the squad can attack: the one with the lowest id
	Object *getSpeaker() const;
	/// its member nearest that object (nullptr: none alive)
	Object *getNearestMember(const Object *from) const;
	/// its member nearest that place (nullptr: none alive)
	Object *getNearestMemberTo(const Coord3D &pos) const;
	/// whether a squad may get into that object (RA3HordeTransportContain, RA3HordeGarrisonContain, RA3TunnelContain)
	static Bool takesSquads(const Object *container);
	/// the squad teleported (a blink pack): each member there too, at its place (turned that way), at once
	void membersTeleport(const Coord3D &to, Real heading);
	/// its members at once, not at its first update
	void makeNow() { if (!m_made) makeMembers(); }
	std::vector<ObjectID> getMemberIDs() const;
	/// its members into the container it is in (each stops what it does), out of the one it left
	void membersIn(Object *container);
	void membersOut(Object *container);
	/// the squad goes in itself before its members, who walk there and get in one by one (CSE_CC3_HORDE_ENTER_OLD=1: all at once)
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
	/// each member uses its own power of that name
	void membersUsePower(const SpecialPowerTemplate *power, Object *target, const Coord3D *place, Real angle, UnsignedInt commandOptions);
	/// CC3 1.9 0x636AD6 -> 0x65DF9F: grant and spawn squad banner carrier (or defer until makeMembers runs)
	void grantBannerCarrier();
	ObjectID getBannerCarrierID() const { return m_bannerCarrierID; }
	Bool isBannerCarrierGranted() const { return m_bannerCarrierGranted; }
	Bool hasAnyMemberAway() const { return anyAway(); }
	/// CC3 1.9 0x5FBE70: true when squad has injured/missing members or missing granted banner carrier
	Bool needsHealContain() const;
	/// CC3 1.9 0x62E720: respawn missing regular members and missing granted banner carrier at 50% initial health inside container
	void replenishFromHealContain(Object *container);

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
	ObjectID addBannerCarrier();
	void syncMemberTemplateStatuses();
	/// (57E647, 616237) those still on their way into the container: in, or sent again
	void sendIn(Object *container);
	Bool anyAway() const;
	/// (62D52C) every place given out anew: the one farthest from its nearest free place chooses first
	void rerank();
	/// the members to their places, the squad as fast as its slowest; whether it is moving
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
	Bool m_goalSent;	///< its members were sent to their places at m_goal (where it is going)
	Coord3D m_goal;
	UnsignedInt m_lastIn;	///< the frame its last member got in, while others are on their way (0: none yet)
	UnsignedInt m_outUntil;	///< its members are on their way out of a container (as through its door) until then
	ObjectID m_bannerCarrierID = INVALID_ID;
	Bool m_bannerCarrierGranted = FALSE;
	Bool m_allowBackwardsReform = TRUE;
	Real m_wigglePhase = 0.0f;
};

//-------------------------------------------------------------------------------------------------
class RA3HordeMemberUpdateModuleData : public UpdateModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3HordeMemberUpdate : public UpdateModule, public SlavedUpdateInterface, public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3HordeMemberUpdate, "RA3HordeMemberUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3HordeMemberUpdate, RA3HordeMemberUpdateModuleData )

public:
	RA3HordeMemberUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_DIE); }

	/// the object's member module, if it has one
	static RA3HordeMemberUpdate *of(const Object *obj);
	/// the squad the object is a member of, which stands for it in the interface and in a selection
	static Object *squadOf(const Object *obj);
	/// the drawable that stands for this one in the interface: a member's squad's, else the drawable itself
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
