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

// FILE: CC3DrawableExtension.cpp //////////////////////////////////////////////////////////////////
// Desc: Command & Conquer 3 / Kane's Wrath overhead health/progress bars & overlay icons
//       (CC3 1.9 IDA 0x00482042, 0x0047FE65, 0x0047F710, 0x004703DB, 0x0047FD02, 0x00472BD6,
//        0x00472E23, 0x0047F9C8, 0x0047F8D5, 0x004726D6, 0x0047FF5D).
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "GameClient/CC3DrawableExtension.h"

#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/SageXmlView.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/RA3HotKeys.h"
#include "GameClient/RA3UIData.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3LifetimeUpdate.h"
#include "GameLogic/Module/RA3ShieldBody.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ExperienceTracker.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSlots.h"
#include "GameLogic/Weapon.h"

namespace
{

struct CC3FactionRankIcon
{
	std::string faction;
	int rank = 0;
	const Sage::Asset *image = nullptr;
};

struct CC3OverlayExtra
{
	std::vector<const Sage::Asset *> powerStructure;
	float veterancyIconScale = 0.75f;
	std::vector<CC3FactionRankIcon> factionVeterancy;
	bool valid = false;
};

const Sage::Asset *cc3FindImageAsset(uint32_t instanceId)
{
	if (!instanceId)
		return nullptr;
	const Sage::Asset *img = TheSageAssetManager ? TheSageAssetManager->find(Sage::hash("PackedTextureImage"), instanceId) : nullptr;
	if (!img)
		img = SageAssetManager::findAny(Sage::hash("PackedTextureImage"), instanceId);
	if (!img && TheSageAssetManager)
		img = TheSageAssetManager->find(Sage::hash("OnDemandTextureImage"), instanceId);
	if (!img)
		img = SageAssetManager::findAny(Sage::hash("OnDemandTextureImage"), instanceId);
	return img;
}

/// CC3 1.9 0x005DF693 / 0x0047CA3B: GameObject HealthBoxScale (+868, default 1.5) & HealthBoxHeightOffset (+872, default 10.0)
void cc3HealthBoxParams(const ThingTemplate *what, float &outScale, float &outHeightOffset)
{
	outScale = 1.5f;
	outHeightOffset = 10.0f;
	if (!what || !TheSageAssetManager)
		return;
	static std::map<std::string, std::pair<float, float> > s_cache;
	const std::string name = Sage::dataObjectName(what->getName().str());
	std::map<std::string, std::pair<float, float> >::const_iterator it = s_cache.find(name);
	if (it != s_cache.end())
	{
		outScale = it->second.first;
		outHeightOffset = it->second.second;
		return;
	}
	Sage::ScopedGame sg(TheSageAssetManager->game());
	std::pair<float, float> val(1.5f, 10.0f);
	if (const Sage::Asset *go = TheSageAssetManager->find("GameObject", name.c_str()))
	{
		if (go->data)
		{
			const Sage::TokenObject t = Sage::TokenObject::root(*go);
			val.first = t.getFloat("HealthBoxScale", 1.5f);
			val.second = t.getFloat("HealthBoxHeightOffset", 10.0f);
		}
	}
	s_cache[name] = val;
	outScale = val.first;
	outHeightOffset = val.second;
}

const CC3OverlayExtra &cc3OverlayExtra()
{
	static CC3OverlayExtra s_extra;
	static UnsignedInt s_tried = ~0u;
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	if (!s_extra.valid && TheSageAssetManager && (s_tried == ~0u || now < s_tried || now - s_tried >= 300))
	{
		s_tried = now;
		Sage::ScopedGame sg(TheSageAssetManager->game());
		const Sage::Asset *a = TheSageAssetManager->find("UnitOverlayIconSettings", "UnitOverlayIconSettings");
		const Sage::XmlLayout *layout = Sage::structLayout();
		const Sage::XmlView v = a && a->data && layout ? Sage::XmlView::of(a, *layout) : Sage::XmlView();
		if (v.valid())
		{
			s_extra.valid = true;
			s_extra.powerStructure.clear();
			if (const Sage::Asset *seq = v.ref("PowerIconImageSequence"))
			{
				const Sage::XmlView sv = seq->data ? Sage::XmlView::of(seq, *layout) : Sage::XmlView();
				if (sv.valid())
					for (uint32_t off : sv.itemOffsets("Image"))
						if (const Sage::Asset *img = seq->reference(off))
							s_extra.powerStructure.push_back(img);
			}
			s_extra.veterancyIconScale = v.real("VeterancyIconScale", 0.75f);
			s_extra.factionVeterancy.clear();
			const Sage::TokenObject tokRoot = Sage::TokenObject::root(*a);
			for (const Sage::TokenObject &fv : tokRoot.list("FactionVeterancy"))
			{
				const std::string fac = fv.getString("Faction");
				for (const Sage::TokenObject &ri : fv.list("RankIcon"))
				{
					const int rk = ri.getInt("Rank", 0);
					const Sage::Asset *img = ri.getRef("Image");
					if (!img)
						img = cc3FindImageAsset(ri.getId("Image"));
					if (rk > 0 && img)
					{
						CC3FactionRankIcon entry;
						entry.faction = fac;
						entry.rank = rk;
						entry.image = img;
						s_extra.factionVeterancy.push_back(entry);
					}
				}
			}
		}
	}
	return s_extra;
}

/// CC3 1.9 0x0046FAC8 / 0x004726D6: faction veterancy rank icon from UnitOverlayIconSettings::FactionVeterancy
const Sage::Asset *cc3VeterancyIcon(const char *side, int rank)
{
	if (!side || rank < 2)
		return nullptr;
	const CC3OverlayExtra &extra = cc3OverlayExtra();
	auto baseSide = [](const char *s) -> const char *
	{
		if (!s || !*s)
			return "GDI";
		if (_stricmp(s, "SteelTalons") == 0 || _stricmp(s, "ZOCOM") == 0 || _strnicmp(s, "GDI", 3) == 0)
			return "GDI";
		if (_stricmp(s, "BlackHand") == 0 || _stricmp(s, "MarkedOfKane") == 0 || _strnicmp(s, "NOD", 3) == 0)
			return "NOD";
		if (_stricmp(s, "Reaper17") == 0 || _stricmp(s, "Traveler59") == 0 || _strnicmp(s, "Alien", 5) == 0)
			return "Alien";
		return s;
	};
	for (const CC3FactionRankIcon &e : extra.factionVeterancy)
		if (e.rank == rank && _stricmp(e.faction.c_str(), side) == 0)
			return e.image;
	const char *mapped = baseSide(side);
	for (const CC3FactionRankIcon &e : extra.factionVeterancy)
		if (e.rank == rank && _stricmp(e.faction.c_str(), mapped) == 0)
			return e.image;
	char fallbackName[64];
	snprintf(fallbackName, sizeof(fallbackName), "VeterancyRank%d_%s", rank, mapped);
	const Sage::Asset *img = TheSageAssetManager ? TheSageAssetManager->find("PackedTextureImage", fallbackName) : nullptr;
	if (!img)
		img = SageAssetManager::findAny("PackedTextureImage", fallbackName);
	return img;
}

/// 0x0047F663: representative drawable for anchor (banner carrier else first member for HORDE; nullptr for individual squad members)
const Drawable *cc3RepresentativeDrawable(const Drawable *draw)
{
	const Object *obj = draw ? draw->getObject() : nullptr;
	if (!obj)
		return nullptr;
	if (RA3HordeMemberUpdate::squadOf(obj) != nullptr)
		return nullptr;
	if (const RA3HordeContain *hc = RA3HordeContain::of(obj))
	{
		if (hc->getBannerCarrierID() != INVALID_ID)
			if (const Object *bc = TheGameLogic ? TheGameLogic->findObjectByID(hc->getBannerCarrierID()) : nullptr)
				if (!bc->isEffectivelyDead() && bc->getDrawable())
					return bc->getDrawable();
		for (Int i = 0; i < hc->getMemberCount(); ++i)
			if (const Object *m = TheGameLogic ? TheGameLogic->findObjectByID(hc->getMember(i)) : nullptr)
				if (!m->isEffectivelyDead() && m->getDrawable())
					return m->getDrawable();
		return nullptr;
	}
	return draw;
}

/// 0x00470EE3: true if hoverDrawableID is this drawable or a squad member contained inside this HORDE
Bool cc3IsHovered(const Drawable *draw)
{
	if (!draw || !TheInGameUI)
		return FALSE;
	const DrawableID hoverId = TheInGameUI->getMousedOverDrawableID();
	if (hoverId == INVALID_DRAWABLE_ID)
		return FALSE;
	if (draw->getID() == hoverId)
		return TRUE;
	const Object *obj = draw->getObject();
	if (!obj || RA3HordeContain::of(obj) == nullptr)
		return FALSE;
	const Drawable *hoverDraw = TheGameClient ? TheGameClient->findDrawableByID(hoverId) : nullptr;
	const Object *hoverObj = hoverDraw ? hoverDraw->getObject() : nullptr;
	return hoverObj != nullptr && RA3HordeMemberUpdate::squadOf(hoverObj) == obj;
}

/// 0x00482042 + 0x0047CA3B + 0x005DF693: compute CC3 7px tall health bar region
Bool cc3ComputeHealthRegion(const Drawable *draw, IRegion2D &region)
{
	region.lo.x = region.lo.y = region.hi.x = region.hi.y = 0;
	const Object *obj = draw ? draw->getObject() : nullptr;
	const Drawable *repDraw = cc3RepresentativeDrawable(draw);
	const Object *repObj = repDraw ? repDraw->getObject() : nullptr;
	if (!obj || !repObj || !TheTacticalView)
		return FALSE;
	if (obj->isKindOf(KINDOF_IGNORED_IN_GUI))
		return FALSE;

	float objScale = 1.5f, objOffset = 10.0f;
	cc3HealthBoxParams(obj->getTemplate(), objScale, objOffset);
	float repScale = 1.5f, repOffset = 10.0f;
	cc3HealthBoxParams(repObj->getTemplate(), repScale, repOffset);

	// 0x005DF693: v5 = clamp(boundingCircleRadius * HealthBoxScale, 20, 150); baseW = max(20, v5 * 2)
	Real radius = obj->getGeometryInfo().getBoundingCircleRadius();
	if (radius <= 0.0f)
		radius = std::max(obj->getGeometryInfo().getMajorRadius(), obj->getGeometryInfo().getMinorRadius());
	Real v5 = radius * objScale;
	if (v5 < 20.0f)
		v5 = 20.0f;
	else if (v5 > 150.0f)
		v5 = 150.0f;
	const Real baseW = std::max(20.0f, v5 * 2.0f);

	// 0x0047CA3B: repPos + repTemplate->HealthBoxHeightOffset + repObj->maxHeightAbovePosition
	Coord3D anchor;
	repDraw->getInterpolatedPosition(&anchor);
	const Coord3D basePos = anchor;
	anchor.z += repOffset + repObj->getGeometryInfo().getMaxHeightAbovePosition();

	ICoord2D screenCenter;
	if (!TheTacticalView->worldToScreen(&anchor, &screenCenter))
	{
		if (!obj->isKindOf(KINDOF_AIRCRAFT))
			return FALSE;
		anchor.z = anchor.z - (anchor.z - basePos.z) * 0.333f;
		if (!TheTacticalView->worldToScreen(&anchor, &screenCenter))
			return FALSE;
	}

	const Real invZoom = 1.0f / std::max(0.01f, TheTacticalView->getZoom());
	const Real barW = baseW * RA3UIData::interfaceScale() * invZoom + 4.0f;
	const Int loX = static_cast<Int>(static_cast<Real>(screenCenter.x) - barW * 0.5f);
	const Int loY = static_cast<Int>(static_cast<Real>(screenCenter.y) - 3.5f);
	region.lo.x = loX;
	region.lo.y = loY;
	region.hi.x = static_cast<Int>(static_cast<Real>(loX) + barW);
	region.hi.y = static_cast<Int>(static_cast<Real>(loY) + 7.0f);
	return TRUE;
}

/// 0x0046D3C9: linear RGBA interpolation
Color cc3LerpColor(const unsigned char a[4], const unsigned char b[4], float t)
{
	if (t < 0.0f)
		t = 0.0f;
	else if (t > 1.0f)
		t = 1.0f;
	const float omt = 1.0f - t;
	const Int r = static_cast<Int>(a[0] * omt + b[0] * t);
	const Int g = static_cast<Int>(a[1] * omt + b[1] * t);
	const Int bl = static_cast<Int>(a[2] * omt + b[2] * t);
	const Int al = static_cast<Int>(a[3] * omt + b[3] * t);
	return GameMakeColor(r, g, bl, al);
}

/// 0x004703DB & 0x004705B5: 7px double-bordered bar (0x9A000000 outer, 0xFF000000 inner, 0x9A000000 bg, 3 horizontal 1px fill lines)
void cc3DrawDoubleBorderBar(Int x, Int y, Int w, Int h, Real ratio, const Color rows[3])
{
	if (!TheDisplay || w < 6 || h < 5)
		return;
	if (ratio < 0.0f)
		ratio = 0.0f;
	else if (ratio > 1.0f)
		ratio = 1.0f;
	const Color outer = GameMakeColor(0, 0, 0, 0x9A); // -1711276032 = 0x9A000000
	const Color mid   = GameMakeColor(0, 0, 0, 0xFF); // -16777216   = 0xFF000000
	TheDisplay->drawOpenRect(x, y, w, h, 1.0f, outer);
	TheDisplay->drawOpenRect(x + 1, y + 1, w - 2, h - 2, 1.0f, mid);
	const Int innerW = w - 4;
	const Int innerH = h - 4;
	TheDisplay->drawFillRect(x + 2, y + 2, innerW, innerH, outer);
	const Int fillW = REAL_TO_INT_FLOOR(static_cast<Real>(innerW) * ratio);
	if (fillW > 0)
	{
		for (Int r = 0; r < 3 && r < innerH; ++r)
			TheDisplay->drawFillRect(x + 2, y + 2 + r, fillW, 1, rows[r]);
	}
}

/// 0x0046D4D0 + 0x00A38F20..0x00A38FA4: health bar 3-row colors
void cc3HealthColors(Real ratio, Color out[3])
{
	static const unsigned char RED[3][4]    = {{128, 0, 0, 255}, {192, 0, 0, 255}, {128, 0, 0, 255}};
	static const unsigned char YELLOW[3][4] = {{128, 128, 0, 255}, {192, 192, 0, 255}, {128, 128, 0, 255}};
	static const unsigned char GREEN[3][4]  = {{0, 128, 0, 255}, {0, 192, 0, 255}, {0, 128, 0, 255}};
	if (ratio < 0.33333334f)
	{
		for (int i = 0; i < 3; ++i)
			out[i] = GameMakeColor(RED[i][0], RED[i][1], RED[i][2], RED[i][3]);
	}
	else if (ratio < 0.66666669f)
	{
		const float t = (ratio - 0.33333334f) * 3.0f;
		for (int i = 0; i < 3; ++i)
			out[i] = cc3LerpColor(RED[i], YELLOW[i], t);
	}
	else
	{
		const float t = (ratio - 0.66666669f) * 3.0f;
		for (int i = 0; i < 3; ++i)
			out[i] = cc3LerpColor(YELLOW[i], GREEN[i], t);
	}
}

/// 0x0046D492 + 0x00A38EC0..0x00A38F10: secondary structure/progress bar 3-row blue->cyan colors
void cc3ProgressColors(Real ratio, Color out[3])
{
	static const unsigned char BLUE[3][4] = {{21, 86, 173, 255}, {107, 224, 245, 255}, {18, 154, 220, 255}};
	static const unsigned char CYAN[3][4] = {{28, 207, 251, 255}, {172, 255, 254, 255}, {16, 223, 229, 255}};
	for (int i = 0; i < 3; ++i)
		out[i] = cc3LerpColor(BLUE[i], CYAN[i], ratio);
}

void cc3DrawProgressRow(Int x, Int &y, Int w, Int h, Real ratio)
{
	y += 1;
	Color cols[3];
	cc3ProgressColors(ratio, cols);
	cc3DrawDoubleBorderBar(x, y, w, h, ratio, cols);
	y += h;
}

/// 0x0047F710: KindOf & stealth/construction filter for CC3 health bars
Bool cc3ShouldDrawBars(const Drawable *draw)
{
	if (!draw || !TheGlobalData || !TheGlobalData->m_showObjectHealth)
		return FALSE;
	const Object *obj = draw->getObject();
	if (!obj || obj->isEffectivelyDead() || !obj->isSelectable() || RA3HordeMemberUpdate::squadOf(obj) != nullptr)
		return FALSE;
	if (obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return FALSE;
	const Bool all = RA3HotKeys::allHealthBars();
	if (!all && !draw->isSelected() && !cc3IsHovered(draw))
		return FALSE;
	const Player *listener = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (listener && !listener->isPlayerObserver() && obj->getControllingPlayer() && obj->getControllingPlayer() != listener &&
	    obj->getTeam() && listener->getRelationship(obj->getTeam()) != ALLIES)
	{
		const ModelConditionFlags &mc = draw->getModelConditionFlags();
		if (mc.test(MODELCONDITION_INVISIBLE_STEALTH) || mc.test(MODELCONDITION_INVISIBLE_CAMOUFLAGE))
			return FALSE;
		if (obj->testStatus(OBJECT_STATUS_STEALTHED) && !obj->testStatus(OBJECT_STATUS_DETECTED) && !obj->testStatus(OBJECT_STATUS_DISGUISED))
			return FALSE;
	}
	Sage::ScopedGame sg(TheSageAssetManager ? TheSageAssetManager->game() : Sage::currentGame());
	const RA3GameObjectTemplate &t = RA3GameObjectTemplate::of(obj->getTemplate());
	static const Sage::EnumName *s_kinds = nullptr;
	static Int s_any[12] = {};
	static Int bSel = -1, bWall = -1, bBar = -1, bUnattack = -1, bRock = -1;
	if (s_kinds != Sage::KindOfNames)
	{
		s_kinds = Sage::KindOfNames;
		s_any[0]  = RA3GameObjectTemplate::gameKindOfBit("HERO");
		s_any[1]  = RA3GameObjectTemplate::gameKindOfBit("MACHINE");
		s_any[2]  = RA3GameObjectTemplate::gameKindOfBit("MONSTER");
		s_any[3]  = RA3GameObjectTemplate::gameKindOfBit("MINE");
		s_any[4]  = RA3GameObjectTemplate::gameKindOfBit("STRUCTURE");
		s_any[5]  = RA3GameObjectTemplate::gameKindOfBit("HAS_HEALTH_BAR");
		s_any[6]  = RA3GameObjectTemplate::gameKindOfBit("HORDE");
		s_any[7]  = RA3GameObjectTemplate::gameKindOfBit("HUSK");
		s_any[8]  = RA3GameObjectTemplate::gameKindOfBit("INFANTRY");
		s_any[9]  = RA3GameObjectTemplate::gameKindOfBit("VEHICLE");
		s_any[10] = RA3GameObjectTemplate::gameKindOfBit("CAVALRY");
		s_any[11] = RA3GameObjectTemplate::gameKindOfBit("AIRCRAFT");
		bSel      = RA3GameObjectTemplate::gameKindOfBit("SELECTABLE");
		bWall     = RA3GameObjectTemplate::gameKindOfBit("DEFENSIVE_WALL");
		bBar      = RA3GameObjectTemplate::gameKindOfBit("HAS_HEALTH_BAR");
		bUnattack = RA3GameObjectTemplate::gameKindOfBit("UNATTACKABLE");
		bRock     = RA3GameObjectTemplate::gameKindOfBit("ROCK_VENDOR");
	}
	if (bSel >= 0 && !t.hasGameKindOfBit(bSel))
		return FALSE;
	Bool any = FALSE;
	for (size_t i = 0; i < ARRAY_SIZE(s_any); ++i)
		if (s_any[i] >= 0 && t.hasGameKindOfBit(s_any[i]))
			any = TRUE;
	if (!any)
		return FALSE;
	if (bWall >= 0 && t.hasGameKindOfBit(bWall) && !(bBar >= 0 && t.hasGameKindOfBit(bBar)))
		return FALSE;
	if ((bUnattack >= 0 && t.hasGameKindOfBit(bUnattack)) || (bRock >= 0 && t.hasGameKindOfBit(bRock)))
		return FALSE;
	return TRUE;
}

/// 0x0047FD02: summed HORDE squad health (or normal BodyModule health)
void cc3GetHealth(const Object *obj, Real &outMax, Real &outCur)
{
	outMax = outCur = 0.0f;
	if (!obj)
		return;
	if (const RA3HordeContain *hc = RA3HordeContain::of(obj))
	{
		Real memberMax = 0.0f;
		for (Int i = 0; i < hc->getMemberCount(); ++i)
		{
			if (const Object *m = TheGameLogic ? TheGameLogic->findObjectByID(hc->getMember(i)) : nullptr)
			{
				if (const BodyModuleInterface *mb = m->getBodyModule())
				{
					outCur += mb->getHealth();
					if (mb->getMaxHealth() > memberMax)
						memberMax = mb->getMaxHealth();
					outMax += mb->getMaxHealth();
				}
			}
		}
		// 0x0047FD02 vt[+632]: full squad max health across initial member count (includes dead slots)
		if (const RA3HordeContainModuleData *md = hc->getCC3HordeContainModuleData())
		{
			Int fullSlots = 0;
			for (const RA3HordeContainModuleData::Member &ms : md->m_members)
				fullSlots += ms.count;
			if (hc->isBannerCarrierGranted())
				fullSlots += 1;
			if (fullSlots > hc->getMemberCount() && memberMax > 0.0f)
				outMax += static_cast<Real>(fullSlots - hc->getMemberCount()) * memberMax;
		}
		return;
	}
	if (const BodyModuleInterface *b = obj->getBodyModule())
	{
		outMax = b->getMaxHealth();
		outCur = b->getHealth();
	}
}

} // namespace

//-------------------------------------------------------------------------------------------------
Bool CC3DrawableExtension::isActive()
{
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only &&
	       TheSageAssetManager != nullptr && Sage::structuredGame(TheSageAssetManager->game());
}

//-------------------------------------------------------------------------------------------------
Bool CC3DrawableExtension::selectionFeedbackOn()
{
	const char *v = getenv("CSE_CC3_SELECTION_FEEDBACK_OLD");
	return isActive() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool CC3DrawableExtension::modelAnimOn()
{
	const char *v = getenv("CSE_CC3_MODEL_ANIM_OLD");
	return isActive() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
Bool CC3DrawableExtension::turnConditionsEnabled() const
{
	return RA3Pathfinder::ra3Rules4Game() && modelAnimOn();
}

//-------------------------------------------------------------------------------------------------
Bool CC3DrawableExtension::computeOwnHealthRegion(IRegion2D &region) const
{
	if (!selectionFeedbackOn())
		return FALSE;
	cc3ComputeHealthRegion(getDrawable(), region);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool CC3DrawableExtension::drawOwnIconUI()
{
	if (!selectionFeedbackOn())
		return FALSE;
	const Drawable *draw = getDrawable();
	const Object *obj = draw ? draw->getObject() : nullptr;
	if (!obj || RA3HordeMemberUpdate::squadOf(obj) != nullptr)
		return TRUE;

	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	const Bool localOrObserver = !me || me->isPlayerObserver() || obj->getControllingPlayer() == me;
	const Real invZoom = TheTacticalView ? (1.0f / std::max(0.01f, TheTacticalView->getZoom())) : 1.0f;
	const Real uiScale = RA3UIData::interfaceScale();
	const CC3OverlayExtra &extra = cc3OverlayExtra();

	// 0x0047FF5D: structure Power / Repair status icons (not while under construction, local or observer only)
	if (!obj->isEffectivelyDead() && !obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
	    obj->isKindOf(KINDOF_STRUCTURE) && localOrObserver && RA3UIData::overlayDrawer && TheTacticalView)
	{
		const RA3UIData::OverlayIcons &icons = RA3UIData::overlayIcons();
		const std::vector<const Sage::Asset *> *seqs[2] = {nullptr, nullptr};
		int seqCount = 0;
		static const Int s_cc3UserParalyzed = RA3WeaponStatuses::statusIndex("USER_PARALYZED");
		static const Int s_cc3UserPoweredDown = RA3WeaponStatuses::statusIndex("USER_POWERED_DOWN");
		const Bool unpowered = obj->isDisabledByType(DISABLED_UNDERPOWERED) ||
		                       obj->isDisabledByType(DISABLED_PARALYZED) ||
		                       (s_cc3UserParalyzed >= 0 && RA3WeaponStatuses::isOn(obj, s_cc3UserParalyzed)) ||
		                       (s_cc3UserPoweredDown >= 0 && RA3WeaponStatuses::isOn(obj, s_cc3UserPoweredDown)) ||
		                       obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNPOWERED);
		if (unpowered && !extra.powerStructure.empty())
			seqs[seqCount++] = &extra.powerStructure;
		if (obj->testStatus(OBJECT_STATUS_UNDERGOING_REPAIR) && !obj->testStatus(OBJECT_STATUS_SOLD) && !icons.repairStructure.empty())
			seqs[seqCount++] = &icons.repairStructure;
		if (seqCount > 0)
		{
			// 0x0047CAA0: pos.z + HealthBoxHeightOffset + 0.25 * maxHeightAbovePosition
			Coord3D statusPos;
			draw->getInterpolatedPosition(&statusPos);
			float hbScale = 1.5f, hbOff = 10.0f;
			cc3HealthBoxParams(obj->getTemplate(), hbScale, hbOff);
			statusPos.z += hbOff + 0.25f * obj->getGeometryInfo().getMaxHeightAbovePosition();
			ICoord2D sc;
			if (TheTacticalView->worldToScreen(&statusPos, &sc))
			{
				const Real k = uiScale * icons.statusIconScale * invZoom;
				const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0;
				Real totalW = 0.0f;
				const Sage::Asset *texs[2] = {nullptr, nullptr};
				float rects[2][4] = {};
				int validCount = 0;
				for (int s = 0; s < seqCount; ++s)
				{
					const std::vector<const Sage::Asset *> &sq = *seqs[s];
					const size_t idx = frame % sq.size();
					if (RA3UIData::packedImage(sq[idx], texs[validCount], rects[validCount]))
					{
						totalW += rects[validCount][2] * k;
						++validCount;
					}
				}
				Real curX = static_cast<Real>(sc.x) - 0.5f * totalW;
				for (int s = 0; s < validCount; ++s)
				{
					const Real iw = rects[s][2] * k, ih = rects[s][3] * k;
					const Real iy = static_cast<Real>(sc.y) - 0.5f * ih;
					const float uv[4] = {rects[s][0], rects[s][1], rects[s][0] + rects[s][2], rects[s][1] + rects[s][3]};
					const float box[4] = {curX, iy, curX + iw, iy + ih};
					RA3UIData::overlayDrawer(texs[s], uv, box, 0xFFFFFFFFu);
					curX += iw;
				}
			}
		}
	}

	IRegion2D region;
	if (!cc3ComputeHealthRegion(draw, region))
		return TRUE;

	Int x = region.lo.x;
	Int y = region.lo.y;
	Int w = region.hi.x - region.lo.x;
	const Int barH = region.hi.y - region.lo.y; // 7px
	const Bool showBars = cc3ShouldDrawBars(draw);

	if (showBars)
	{
		// 0x0047FDB1 -> 0x0047FD02 -> 0x004703DB: main health bar
		Real maxHp = 0.0f, curHp = 0.0f;
		cc3GetHealth(obj, maxHp, curHp);
		if (maxHp > 0.0f)
		{
			Color hpCols[3];
			cc3HealthColors(curHp / maxHp, hpCols);
			cc3DrawDoubleBorderBar(x, y, w, barH, curHp / maxHp, hpCols);
			y += barH;
		}
		// 0x00472800: ShieldBody (Scrin forcefield shield)
		if (const RA3ShieldBody *sb = RA3ShieldBody::of(obj))
		{
			const Real maxShield = sb->getMaxShield();
			if (maxShield > 0.0f && sb->getShield() > 0.0f)
				cc3DrawProgressRow(x, y, w, barH, sb->getShield() / maxShield);
		}
		// 0x004728D0: StructureUnpackUpdate
		if (const RA3StructureUnpackUpdate *su = RA3StructureUnpackUpdate::of(obj))
		{
			if (su->isActive())
				cc3DrawProgressRow(x, y, w, barH, su->ra3Fraction());
		}
		// 0x0047297A: LifetimeUpdate (summoned / timed units)
		if (const RA3LifetimeUpdate *lu = RA3LifetimeUpdate::of(obj))
		{
			const Real prog = lu->getLifetimeProgress();
			if (prog > 0.0f && prog < 1.0f)
				cc3DrawProgressRow(x, y, w, barH, 1.0f - prog);
		}
		// 0x00472A84: Production queues (local player or observer only)
		if (localOrObserver)
		{
			std::vector<RA3UIData::BarRow> rows;
			RA3UIData::overheadRows(obj, rows);
			for (const RA3UIData::BarRow &r : rows)
				if (r.kind == RA3UIData::BarRow::PRODUCTION)
					cc3DrawProgressRow(x, y, w, barH, r.ratio);
		}
	}

	// 0x00472BD6: Under-construction building progress bar (drawn unconditionally even when unselected/unhovered)
	if (!obj->isEffectivelyDead() && obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
	    !obj->getStatusBits().test(OBJECT_STATUS_SOLD))
	{
		cc3DrawProgressRow(x, y, w, barH, obj->getConstructionPercent() * 0.01f);
	}

	if (!showBars)
		return TRUE;

	// 0x00472CA0: Harvester cargo bar (numberBoxes / maxBoxes, or minerLoad)
	if (const AIUpdateInterface *ai = obj->getAI())
	{
		if (const SupplyTruckAIInterface *truck = ai->getSupplyTruckAIInterface())
		{
			const Int maxBoxes = truck->getMaxBoxes();
			if (maxBoxes > 0)
			{
				const Real cargoRatio = static_cast<Real>(truck->getNumberBoxes()) / static_cast<Real>(maxBoxes);
				cc3DrawProgressRow(x, y, w, barH, cargoRatio);
			}
		}
	}

	const RA3UIData::OverlayIcons &icons = RA3UIData::overlayIcons();
	if (RA3UIData::overlayDrawer)
	{
		// 0x00472E23: UnitTypeIconBackground + UnitTypeIcon beneath the bar stack on the left
		const Sage::Asset *typeImg = nullptr;
		float offX = 0.0f, offY = 0.0f;
		if (!RA3UIData::unitTypeIconOf(obj, typeImg, offX, offY))
			if (const RA3HordeContain *hc = RA3HordeContain::of(obj))
				if (const Object *sp = hc->getSpeaker())
					RA3UIData::unitTypeIconOf(sp, typeImg, offX, offY);
		const Sage::Asset *bgTex = nullptr, *iconTex = nullptr;
		float br[4], ir[4];
		if (typeImg && w > 4 && RA3UIData::packedImage(icons.unitTypeIconBg, bgTex, br) && RA3UIData::packedImage(typeImg, iconTex, ir))
		{
			Real k = uiScale * icons.unitTypeIconScale * invZoom;
			Real bgW = br[2] * k;
			if (bgW > static_cast<Real>(w) && bgW > 0.0f)
			{
				k *= static_cast<Real>(w) / bgW;
				bgW = static_cast<Real>(w);
			}
			const Real bgH = br[3] * k;
			const Real bx = static_cast<Real>(x) - k;
			const Real by = static_cast<Real>(y) - k;
			const float buv[4] = {br[0], br[1], br[0] + br[2], br[1] + br[3]};
			const float bbox[4] = {bx, by, bx + bgW, by + bgH};
			RA3UIData::overlayDrawer(bgTex, buv, bbox, 0xFFFFFFFFu);

			const Real iw = ir[2] * k, ih = ir[3] * k;
			const Real ix = bx + (bgW - iw) * 0.5f + offX * k;
			const Real iy = by + (bgH - ih) * 0.5f + offY * k;
			const float iuv[4] = {ir[0], ir[1], ir[0] + ir[2], ir[1] + ir[3]};
			const float ibox[4] = {ix, iy, ix + iw, iy + ih};
			RA3UIData::overlayDrawer(iconTex, iuv, ibox, 0xFFFFFFFFu);

			const Int shift = static_cast<Int>(ceilf(bgW));
			x += shift;
			w = std::max(0, w - shift);
		}

		// 0x0047F9C8: ContainPipFrame passenger / garrison pips
		bool isGarr = false;
		std::vector<RA3UIData::ContainPipSlot> slots;
		if (w > 0 && RA3UIData::containPipsOf(obj, isGarr, slots) && !slots.empty())
		{
			const Sage::Asset *frameTex = nullptr;
			float fr[4];
			if (RA3UIData::packedImage(icons.containPipFrame, frameTex, fr))
			{
				Real k = uiScale * icons.containPipScale * invZoom;
				Real fw = fr[2] * k, fh = fr[3] * k, gap = 1.5f * k;
				const Int n = static_cast<Int>(slots.size());
				const Real total = n * fw + (n - 1) * gap;
				if (total > static_cast<Real>(w) && total > 0.0f)
				{
					const Real f = static_cast<Real>(w) / total;
					k *= f;
					fw *= f;
					fh *= f;
					gap *= f;
				}
				const Real top = static_cast<Real>(y) + 0.5f * k;
				const float fuv[4] = {fr[0], fr[1], fr[0] + fr[2], fr[1] + fr[3]};
				for (Int i = 0; i < n; ++i)
				{
					const Real cx = static_cast<Real>(x) + i * (fw + gap);
					const float fbox[4] = {cx, top, cx + fw, top + fh};
					const RA3UIData::ContainPipSlot &sl = slots[static_cast<size_t>(i)];
					if (sl.occupied)
					{
						RA3UIData::overlayDrawer(frameTex, fuv, fbox, 0xFFFFFFFFu);
						const Sage::Asset *riderImg = sl.icon ? sl.icon : icons.containPip;
						const Sage::Asset *riderTex = nullptr;
						float rir[4];
						if (RA3UIData::packedImage(riderImg, riderTex, rir))
						{
							const Real iw = rir[2] * k, ih = rir[3] * k;
							const Real ix = cx + (fw - iw) * 0.5f + sl.offX * k;
							const Real iy = top + (fh - ih) * 0.5f + sl.offY * k;
							const float iuv[4] = {rir[0], rir[1], rir[0] + rir[2], rir[1] + rir[3]};
							const float ibox[4] = {ix, iy, ix + iw, iy + ih};
							RA3UIData::overlayDrawer(riderTex, iuv, ibox, 0xFFFFFFFFu);
						}
					}
					else
					{
						RA3UIData::overlayDrawer(frameTex, fuv, fbox, 0xFF464646u);
					}
				}
				y += static_cast<Int>(ceilf(fh + 2.0f * k));
			}
		}

		// 0x0047F8D5: AmmoPipFrame + AmmoPip for RETURN_TO_BASE_TO_RELOAD weapons (local player only)
		if (me && obj->getControllingPlayer() == me && w > 0)
		{
			const Sage::Asset *aFrameTex = nullptr, *aPipTex = nullptr;
			float afr[4], apr[4];
			if (RA3UIData::packedImage(icons.ammoPipFrame, aFrameTex, afr) && RA3UIData::packedImage(icons.ammoPip, aPipTex, apr))
			{
				for (Int slot = 0; slot < RA3_WEAPONSLOT_COUNT; ++slot)
				{
					const Weapon *wp = obj->getWeaponInWeaponSlot(static_cast<WeaponSlotType>(slot));
					if (!wp || wp->getReloadType() != RETURN_TO_BASE_TO_RELOAD || wp->getClipSize() <= 0)
						continue;
					const Int clip = wp->getClipSize();
					const Int left = static_cast<Int>(RA3Weapon::orNone(wp).ra3ShownAmmo(TheGameLogic ? TheGameLogic->getFrame() : 0));
					Real k = uiScale * icons.ammoPipScale * invZoom;
					Real fw = afr[2] * k, fh = afr[3] * k, pw = apr[2] * k, ph = apr[3] * k, gap = k;
					Real cw = std::max(fw, pw), ch = std::max(fh, ph);
					const Real total = clip * cw + (clip - 1) * gap;
					if (total > static_cast<Real>(w) && total > 0.0f)
					{
						const Real f = static_cast<Real>(w) / total;
						fw *= f;
						pw *= f;
						cw *= f;
						gap *= f;
					}
					const Real top = static_cast<Real>(y) + k;
					const float fuv[4] = {afr[0], afr[1], afr[0] + afr[2], afr[1] + afr[3]};
					const float puv[4] = {apr[0], apr[1], apr[0] + apr[2], apr[1] + apr[3]};
					for (Int i = 0; i < clip; ++i)
					{
						const Real cx = static_cast<Real>(x) + i * (cw + gap);
						const float fbox[4] = {cx + (cw - fw) * 0.5f, top + (ch - fh) * 0.5f, cx + (cw + fw) * 0.5f, top + (ch + fh) * 0.5f};
						RA3UIData::overlayDrawer(aFrameTex, fuv, fbox, 0xFFFFFFFFu);
						if (i < left)
						{
							const float pbox[4] = {cx + (cw - pw) * 0.5f, top + (ch - ph) * 0.5f, cx + (cw + pw) * 0.5f, top + (ch + ph) * 0.5f};
							RA3UIData::overlayDrawer(aPipTex, puv, pbox, 0xFFFFFFFFu);
						}
					}
					y += static_cast<Int>(ceilf(k + ch));
				}
			}
		}

		// 0x004726D6: Faction veterancy rank chevron immediately to the left of the health bar (region.lo.x - iconW, region.lo.y)
		Int rank = static_cast<Int>(obj->getVeterancyLevel()) + 1;
		if (const RA3ExperienceTracker *rxp = RA3ObjectExtension::experienceTracker(const_cast<Object *>(obj)))
			if (rxp->getCurrentRank() > rank)
				rank = rxp->getCurrentRank();
		if (rank >= 2)
		{
			const char *side = (obj->getControllingPlayer() && !obj->getControllingPlayer()->getSide().isEmpty())
				? obj->getControllingPlayer()->getSide().str()
				: obj->getTemplate()->getDefaultOwningSide().str();
			const Sage::Asset *vetImg = cc3VeterancyIcon(side, rank);
			const Sage::Asset *vetTex = nullptr;
			float vr[4];
			if (RA3UIData::packedImage(vetImg, vetTex, vr))
			{
				const Real k = uiScale * extra.veterancyIconScale * invZoom;
				const Real vw = vr[2] * k, vh = vr[3] * k;
				const Real vx = static_cast<Real>(region.lo.x) - vw;
				const Real vy = static_cast<Real>(region.lo.y);
				const float vuv[4] = {vr[0], vr[1], vr[0] + vr[2], vr[1] + vr[3]};
				const float vbox[4] = {vx, vy, vx + vw, vy + vh};
				RA3UIData::overlayDrawer(vetTex, vuv, vbox, 0xFFFFFFFFu);
			}
		}
	}
	return TRUE;
}
