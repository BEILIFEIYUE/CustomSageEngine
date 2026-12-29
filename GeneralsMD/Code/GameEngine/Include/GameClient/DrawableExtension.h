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

// FILE: DrawableExtension.h ///////////////////////////////////////////////////////////////////////
// Desc:   what a later engine adds to a Drawable: its own look and its own steps in the drawable's
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameClient/Drawable.h"

struct IRegion2D;

//-------------------------------------------------------------------------------------------------
/** Zero Hour's drawables have none (Drawable::getExtension nullptr): every step below is then Drawable's own alone.
	* The client's only: nothing of it is saved or counts for the logic. A step answers FALSE when Drawable goes on as it is */
//-------------------------------------------------------------------------------------------------
class DrawableExtension
{
public:

	/// makes a drawable's when it has one; always: whatever the drawable
	typedef DrawableExtension *(*Creator)(Drawable *draw, const ThingTemplate *tt, Bool always);
	static DrawableExtension *create(Drawable *draw, const ThingTemplate *tt, Bool always = FALSE) { return s_creator ? s_creator(draw, tt, always) : nullptr; }
	static void setCreator(Creator creator) { s_creator = creator; }
	/// the drawable's, made now when it has none
	static DrawableExtension *attach(Drawable *draw);

	/// called for a drawable the fog or the shroud hid till now, before it shows; none in Zero Hour
	typedef void (*SeenHook)(Drawable *draw);
	static void setSeenHook(SeenHook hook) { s_seenHook = hook; }
	static void seen(Drawable *draw) { if (s_seenHook != nullptr) s_seenHook(draw); }

	virtual ~DrawableExtension() {}

	typedef Drawable::PhysicsXformInfo PhysicsXformInfo;

	virtual Real getScaleFactor(const ThingTemplate *tt) = 0;
	virtual void loading() = 0;
	virtual void updating() = 0;
	virtual void stopSounds() = 0;
	virtual void conditionsChanged() = 0;
	virtual void showSubObject(const AsciiString &name, Bool show) = 0;

	// tint and opacity -----------------------------------------------------------------------------
	virtual Real getOpacity() const = 0;														///< times the drawable's
	virtual void getFriendlyOpacity(Real &opacity) const = 0;				///< a stealthed one's for its own side, when it has one of its own
	virtual const RGBColor &getDisabledTint(const RGBColor &tint) const = 0;
	virtual Bool stepTint() = 0;																		///< TRUE: this update's tint was all its own
	virtual Bool playTint() = 0;																		///< none of the drawable's own tints is on: TRUE one of its is
	virtual void tintUnchanged() = 0;																///< the tint status is as the frame before
	virtual void updateColorTint(TintEnvelope &envelope) = 0;				///< in place of the envelope's update
	virtual Real getFlashRate() const = 0;													///< the selection flash's (1: as it is)

	// body and weapons -----------------------------------------------------------------------------
	virtual Bool calcPhysicsXform(PhysicsXformInfo &info, Bool &calculated) = 0;	///< TRUE: it has a locomotor of its own
	virtual Bool posesWhileHeld() const = 0;												///< its body moves on its locomotor though its object is HELD
	virtual Bool skipsBounce(Real maxSpeed) const = 0;
	virtual void weaponFired(WeaponSlotType wslot, Int specificBarrelToUse) = 0;

	// what is drawn over it ------------------------------------------------------------------------
	virtual Bool computeOwnHealthRegion(IRegion2D &region) const { (void)region; return FALSE; }
	virtual Bool drawOwnIconUI() { return FALSE; }
	virtual void adjustOverheadPosition(const Object *obj, Coord3D &pos) const = 0;
	virtual void adjustHealthRegion(const Object *obj, const ICoord2D &center, Real width, Real height, IRegion2D &region) const = 0;
	virtual Bool drawHealing(const IRegion2D *healthBarRegion) = 0;
	virtual Bool drawHealthBar(const IRegion2D *healthBarRegion, Bool &show) = 0;	///< show: whether the drawable's own is drawn
	virtual void adjustHealthBarOutline(Color &color) const = 0;
	virtual Bool showsNothingOver() const = 0;											///< TRUE: no bar and no icon
	virtual Bool hidesConstructPercent() const = 0;

protected:

	static DrawableLocoInfo *&locoInfoOf(Drawable *draw);
	static TintEnvelope *&colorTintOf(Drawable *draw);

	static Creator s_creator;
	static SeenHook s_seenHook;
};
