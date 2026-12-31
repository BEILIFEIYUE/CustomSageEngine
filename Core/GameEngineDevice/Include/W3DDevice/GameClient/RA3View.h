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

// RA3View.h -- Standalone SAGE 2.0 tactical view and Red Alert 3 (1.12) IDA camera engine,
// completely decoupled from Generals Zero Hour's W3DView.

#pragma once

#include <vector>

#include "Common/MapObject.h"
#include "Common/STLTypedefs.h"
#include "GameClient/ParabolicEase.h"
#include "GameClient/View.h"
#include "WW3D2/camera.h"

class Drawable;
class PolygonTrigger;

class RA3View : public View, public SubsystemInterface
{
public:
	enum { RA3_MAX_WAYPOINTS = 25 };

	// RA3 1.12 map WorldInfo + Settings_Camera override helper (this + 9980, vtable 0xC0A1F8,
	// 0x5B7140..0x5B7280, 0x5BCB90, 0x5BCC50, 0x5BCDE0).
	struct CameraMapConfig112
	{
		Real m_minHeight = 350.0f;          ///< +4: 0x5B7140 ("cameraMinHeight" / DefaultMinHeight)
		Real m_maxHeight = 550.0f;          ///< +8: 0x5B7180 ("cameraMaxHeight" / DefaultMaxHeight)
		Real m_pitchAngle = 52.5f;          ///< +12: 0x5B71C0 ("cameraPitchAngle" / DefaultPitchAngle)
		Real m_yawAngle = 0.0f;             ///< +16: 0x5B7200 ("cameraYawAngle" / DefaultYawAngle)
		Real m_scrollSpeedScalar = 1.0f;    ///< +20: 0x5B7240 ("cameraScrollSpeedScalar" / DefaultScrollSpeedScalar)
		Bool m_useNewPitchMath = TRUE;      ///< +24: 0x5B7280 (0 only for legacy 37.5/0/120/300)
		PolygonTrigger *m_polyTrigger = nullptr; ///< +28: 0x5BCC50
		Coord3D m_lastValidPos = { 0.0f, 0.0f, 0.0f }; ///< +32..+40: 0x5BCC50 / 0x5BCDE0

		void refresh();
		void computeCameraOffset(Coord3D *outOffset, Real *outDefaultAngle) const;
		Bool bindPolygonConstraint(const AsciiString &triggerName, Coord3D *ioPos);
		void clearPolygonConstraint() { m_polyTrigger = nullptr; }
		Bool clampToPolygonConstraint(Coord3D *ioPos);
	};

	// RA3 1.12 4x4 cell smoothed camera heightmap (this + 9864, built by 0x540860 in
	// initHeightForMap 0x5ECE20, queried via triangle-split interpolation 0x522AB0).
	struct SmoothedHeightMap112
	{
		std::vector<Real> m_cells;
		Int m_gridW = 0;            ///< +16
		Int m_gridH = 0;            ///< +20
		Real m_cellSize = 40.0f;    ///< +24 (4 * 10.0 world units)
		Real m_borderWorld = 0.0f;  ///< +28 (borderCells * 10.0)
		Bool m_ready = FALSE;       ///< +32

		void clear();
		void buildForCurrentMap(const RA3View *owner);
		Real sample(Real x, Real y) const;
	};

	enum ScriptedFlags
	{
		Scripted_Rotate             = 1 << 0,
		Scripted_Pitch              = 1 << 1,
		Scripted_Zoom               = 1 << 2,
		Scripted_CameraLock         = 1 << 3,
		Scripted_MoveOnWaypointPath = 1 << 4,
		Scripted_Roll               = 1 << 5,
		Scripted_Fov                = 1 << 6,
		Scripted_ResetSlerp         = 1 << 7,
	};
	typedef UnsignedInt ScriptedState;

	struct MoveAlongWaypointPathInfo
	{
		Int numWaypoints = 0;
		Coord3D waypoints[RA3_MAX_WAYPOINTS + 2];
		Real waySegLength[RA3_MAX_WAYPOINTS + 2];
		Real cameraAngle[RA3_MAX_WAYPOINTS + 2];
		Int timeMultiplier[RA3_MAX_WAYPOINTS + 2];
		Real totalTimeMilliseconds = 0.0f;
		Real elapsedTimeMilliseconds = 0.0f;
		Real totalDistance = 0.0f;
		Real curSegDistance = 0.0f;
		Int shutter = 1;
		Int curSegment = 1;
		Int curShutter = 1;
		Int rollingAverageFrames = 1;
		ParabolicEase ease;
	};

	struct RotateCameraInfo
	{
		Int numFrames = 0;
		Int curFrame = 0;
		Int startTimeMultiplier = 1;
		Int endTimeMultiplier = 1;
		Int numHoldFrames = 0;
		ParabolicEase ease;
		Bool trackObject = FALSE;
		ObjectID targetObjectID = INVALID_ID;
		Coord3D targetObjectPos = { 0.0f, 0.0f, 0.0f };
		Real startAngle = 0.0f;
		Real endAngle = 0.0f;
	};

	struct ScalarInterpInfo
	{
		Int numFrames = 0;
		Int curFrame = 0;
		Real startVal = 0.0f;
		Real endVal = 0.0f;
		Int startTimeMultiplier = 1;
		Int endTimeMultiplier = 1;
		ParabolicEase ease;
	};

	struct ResetSlerpInfo
	{
		Int numFrames = 0;
		Int curFrame = 0;
		Matrix3D startTransform;
		Matrix3D endTransform;
		ParabolicEase ease;
	};

public:
	RA3View();
	virtual ~RA3View() override;

	// SubsystemInterface
	virtual void init() override;
	virtual void reset() override;
	virtual void draw() override;
	virtual void update() override;

	// View lifecycle & rendering
	virtual void drawView() override;
	virtual void updateView() override;
	virtual void stepView() override;
	virtual CameraClass *get3DCamera() const override { return m_3DCamera; }
	virtual Bool updateCameraMovements() override;

	// Picking & projection
	virtual Drawable *pickDrawable(const ICoord2D *screen, Bool forceAttack, PickType pickType) override;
	virtual Bool pickRemembered(const ICoord2D *screen, ObjectID &object, GhostClientInfo &seen) override;
	virtual Int iterateDrawablesInRegion(IRegion2D *screenRegion,
	                                     Bool (*callback)(Drawable *draw, void *userData),
	                                     void *userData) override;
	virtual WorldToScreenReturn worldToScreenTriReturn(const Coord3D *w, ICoord2D *s) override;
	virtual Bool screenToTerrain(const ICoord2D *screen, Coord3D *world) override;
	virtual PlaneClass::IntersectionResType screenToWorldAtZ(const ICoord2D *screen, Coord3D *world, Real z) override;

	// Viewport dimensions
	virtual void setWidth(Int width) override;
	virtual void setHeight(Int height) override;
	virtual void setOrigin(Int x, Int y) override;
	virtual void forceRedraw() override;
	virtual void onHeightMapChanged() override { m_lastScreenToTerrainValid = FALSE; }
	virtual void onBridgeChanged() override { m_lastScreenToTerrainValid = FALSE; }

	// User locks & scrolling
	virtual Bool isUserScrollLocked() const override;
	virtual Bool isUserCameraLocked() const override;
	virtual void setUserControlled(Bool value) override;
	virtual void scrollBy(const Coord2D *delta) override;
	virtual void getScrollStops(Bool &inX, Bool &inY) const override { inX = m_stopsInX; inY = m_stopsInY; }

	// Orientation, pitch, zoom, height
	virtual void lookAt(const Coord3D *o) override;
	virtual void initHeightForMap() override;
	virtual void resetPivotToGround() override;
	virtual void setAngle(Real radians) override;
	virtual void setPitch(Real radians) override;
	virtual void setDefaultPitch(Real radians) override;
	virtual Real getDefaultPitch() override;
	virtual void setAngleToDefault() override;
	virtual void setPitchToDefault() override;
	virtual void setDefaultView(Real pitch, Real angle, Real maxHeight) override;
	virtual void setHeightAboveGround(Real z) override;
	virtual void setZoom(Real z) override;
	virtual void setZoomToDefault() override;
	virtual void setFieldOfView(Real angle) override;
	virtual void getLocation(ViewLocation *location) override;
	virtual void setLocation(const ViewLocation *location) override;

	// 3D camera direct queries
	virtual Coord3D get3DCameraPosition() const override;
	virtual Coord3D get3DCameraDirection() const override;
	virtual void set3DCameraLookAt(const Coord3D &pos, const Coord3D &dir, Real roll) override;

	// Camera lock (follow / tether)
	virtual void setCameraLock(ObjectID id) override;
	virtual void setSnapMode(CameraLockType lockType, Real lockDist) override;
	virtual void followAtHeight(Real height) override;
	virtual void setFarClipScale(Real scale) override { m_farClipScale = scale; }

	// Scripted camera movements
	virtual Bool isDoingScriptedCamera() override;
	virtual void stopDoingScriptedCamera() override;
	virtual void moveCameraTo(const Coord3D *o, Int milliseconds, Int shutter, Bool orient, Real easeIn, Real easeOut) override;
	virtual void moveCameraAlongWaypointPath(Waypoint *pWay, Int milliseconds, Int shutter, Bool orient, Real easeIn, Real easeOut) override;
	virtual Bool isCameraMovementFinished() override;
	virtual void resetCamera(const Coord3D *location, Int milliseconds, Real easeIn, Real easeOut) override;
	virtual void rotateCamera(Real rotations, Int milliseconds, Real easeIn, Real easeOut) override;
	virtual void rotateCameraTowardObject(ObjectID id, Int milliseconds, Int holdMilliseconds, Real easeIn, Real easeOut) override;
	virtual void rotateCameraTowardPosition(const Coord3D *pLoc, Int milliseconds, Real easeIn, Real easeOut, Bool reverseRotation) override;
	virtual void zoomCamera(Real finalZoom, Int milliseconds, Real easeIn, Real easeOut) override;
	virtual void pitchCamera(Real finalPitch, Int milliseconds, Real easeIn, Real easeOut) override;
	virtual void cameraModFreezeTime() override { m_freezeTimeForCameraMovement = TRUE; }
	virtual void cameraModFreezeAngle() override;
	virtual Bool isTimeFrozen() override { return m_freezeTimeForCameraMovement; }
	virtual void cameraModFinalZoom(Real finalZoom, Real easeIn, Real easeOut) override;
	virtual void cameraModRollingAverage(Int framesToAverage) override;
	virtual void cameraModFinalTimeMultiplier(Int finalMultiplier) override;
	virtual void cameraModFinalPitch(Real finalPitch, Real easeIn, Real easeOut) override;
	virtual void cameraModLookToward(Coord3D *pLoc) override;
	virtual void cameraModFinalLookToward(Coord3D *pLoc) override;
	virtual void cameraModFinalMoveTo(Coord3D *pLoc) override;
	virtual void cameraEnableSlaveMode(const AsciiString &thingtemplateName, const AsciiString &boneName) override;
	virtual void cameraDisableSlaveMode() override;
	virtual Int getTimeMultiplier() override { return m_timeMultiplier; }
	virtual void setTimeMultiplier(Int multiple) override { m_timeMultiplier = multiple; }

	// Post effects, view filters, shake
	virtual void setBloomIntensity(Real intensity) override;
	virtual void setLookupTexture(const AsciiString &name) override;
	virtual void Add_Camera_Shake(const Coord3D &position, float radius, float duration, float power) override;
	virtual void shake(const Coord3D *epicenter, CameraShakeType shakeType) override;
	virtual Real getFXPitch() const override { return m_FXPitch; }
	virtual FilterModes getViewFilterMode() override { return m_viewFilterMode; }
	virtual FilterTypes getViewFilterType() override { return m_viewFilter; }
	virtual Bool setViewFilterMode(FilterModes filterMode) override;
	virtual Bool setViewFilter(FilterTypes filter) override;
	virtual void setViewFilterPos(const Coord3D *pos) override;
	virtual void setFadeParameters(Int fadeFrames, Int direction) override;
	virtual void set3DWireFrameMode(Bool enable) override { m_nextWireFrameEnabled = enable; }
	virtual void forceCameraAreaConstraintRecalc() override { m_cameraAreaConstraintsValid = FALSE; }
	virtual void restrictCameraToArea(const AsciiString &areaName) override
	{
		if (areaName.isNotEmpty())
			setPolygonCameraConstraint112(areaName);
		else
			clearPolygonCameraConstraint112();
	}
	virtual void setGuardBandBias(const Coord2D *gb) override { m_guardBandBias.x = gb->x; m_guardBandBias.y = gb->y; }

	// RA3 1.12 / CC3 1.9 camera diagnostics & polygon restriction API (used by scripts and ra3camera matrix tests)
	void setCpuOnlyProbe(Bool enable) { m_cpuOnlyProbe = enable; }
	virtual Bool isUsingDecoupled112Camera() const;
	virtual Real sampleCameraSurfaceHeight(Real x, Real y) const;
	Real sample5PtMaxCameraHeight(Real x, Real y) const;
	virtual void getAltCameraOverrides(Real &outPitch, Real &outZoom) const;
	const CameraMapConfig112 &getMapConfig112() const { return m_mapConfig; }
	const Coord3D &getCameraOffset112() const { return m_cameraOffset; }
	Real getScrollPitchOffset112() const { return m_scrollPitchOffset; }
	Bool isSmoothedHeightMapReady112() const { return m_smoothedHeightMap.m_ready; }
	Real sampleSmoothedHeight112(Real x, Real y) const { return m_smoothedHeightMap.sample(x, y); }
	static Real sampleSurfaceHeight112(Real x, Real y);
	static Real sample5PtMaxHeight112(Real x, Real y);
	const Region2D &getCameraAreaConstraints() const { return m_cameraAreaConstraints; }
	Real getShakeIntensity() const { return m_shakeIntensity; }
	Real getRoll112() const { return m_roll; }
	void setRoll112(Real radians);
	Real getCurAltCamPitch112() const { return m_curAltCamPitch; }
	Real getCurAltCamZoom112() const { return m_curAltCamZoom; }
	Bool setPolygonCameraConstraint112(const AsciiString &triggerName);
	void clearPolygonCameraConstraint112() { m_mapConfig.clearPolygonConstraint(); }

protected:
	// Shared helpers
	void applyFieldOfView();
	void getPickRay(const ICoord2D *screen, Vector3 *rayStart, Vector3 *rayEnd) const;
	void getAxisAlignedViewRegion(Region3D &axisAlignedRegion);
	void widenViewRegion(const Region3D &mapExtent, Region3D &region);
	void drawDrawablesIn(Region3D &region);
	void renderScene();
	void updateCameraClipPlanes(const Matrix3D &transform);
	void setCameraTransform(const Matrix3D &transform);
	bool getDesiredTerrainDrawSize(ICoord2D &dimensions) const;
	void updateTerrain();
	void calcDeltaScroll(Coord2D &screenDelta);
	Bool hasScriptedState(ScriptedState state) const { return (m_scriptedState & state) != 0; }
	void addScriptedState(ScriptedState state);
	void removeScriptedState(ScriptedState state) { m_scriptedState &= ~state; }
	void setupWaypointPath(Bool orient);
	void moveAlongWaypointPath(Real milliseconds);
	void rotateCameraOneFrame();
	void zoomCameraOneFrame();
	void pitchCameraOneFrame();
	void rollCameraOneFrame();
	void fovCameraOneFrame();
	void resetSlerpOneFrame();
	static void logViewRegion(const Region3D &zeroHour, const Region3D &region);

	// 1.12 / CC3 1.9 IDA decoupled camera methods
	Real queryCameraTerrainHeight112(Real x, Real y) const;
	Real calcZoomForWorldHeight112(Real worldZ) const;
	void updateScrollPitchOffset112();
	void calcCameraAreaConstraints112();
	Bool isKeptOnMap112() const;
	void buildCameraMatrix112(Matrix3D *outTransform, Bool applyAreaClamp);
	void recalcCameraTransformAndClamp112();
	void update112();

	// Legacy HEAD fallback methods (CSE_RA3_CAMERA_ENGINE_OLD=1 or CSE_CC3_CAMERA_ENGINE_OLD=1)
	Real getHeightAroundPosLegacy(Real x, Real y, Real terrainSampleSize) const;
	Real getDefaultPitchLegacy() const;
	Real getCameraOffsetZLegacy() const;
	Real getDesiredHeightLegacy(Real x, Real y) const;
	Real getDesiredZoomLegacy(Real x, Real y) const;
	Real getMaxHeightLegacy(Real x, Real y) const;
	Real getMaxZoomLegacy(Real x, Real y) const;
	void buildCameraPositionLegacy(Vector3 &sourcePos, Vector3 &targetPos);
	void buildCameraTransformLegacy(Matrix3D *transform, const Vector3 &sourcePos, const Vector3 &targetPos);
	void updateCameraTransformLegacy();
	Bool zoomCameraToDesiredHeightLegacy();
	Bool movePivotToGroundLegacy();
	void updateCameraAreaConstraintsLegacy();
	void calcCameraAreaConstraintsLegacy();
	Real calcCameraAreaOffsetLegacy(Real maxEdgeZ);
	void clipCameraIntoAreaConstraintsLegacy();
	Bool isWithinCameraAreaConstraintsLegacy() const;
	Bool isWithinCameraHeightConstraintsLegacy() const;
	Bool calcCameraAreaOnMapLegacy(Region3D &out);
	Bool isKeptOnMapLegacy(Bool scriptedMovement) const;
	void updateLegacy();

protected:
	CameraClass *m_3DCamera = nullptr;
	CameraClass *m_2DCamera = nullptr;
	FilterModes m_viewFilterMode;
	FilterTypes m_viewFilter;
	Bool m_isWireFrameEnabled = FALSE;
	Bool m_nextWireFrameEnabled = FALSE;
	Bool m_cpuOnlyProbe = FALSE;

	// 2D & 3D camera shake
	Coord2D m_shakeOffset = { 0.0f, 0.0f };
	Real m_shakeAngleCos = 0.0f;
	Real m_shakeAngleSin = 0.0f;
	Real m_shakeIntensity = 0.0f;
	Vector3 m_shakerAngles = Vector3(0.0f, 0.0f, 0.0f);

	// Scripted camera state
	ScriptedState m_scriptedState = 0;
	RotateCameraInfo m_rcInfo;
	ScalarInterpInfo m_pcInfo;
	ScalarInterpInfo m_zcInfo;
	ScalarInterpInfo m_rollInfo;
	ScalarInterpInfo m_fovInfo;
	ResetSlerpInfo m_resetSlerpInfo;
	MoveAlongWaypointPathInfo m_mcwpInfo;
	Bool m_cameraArrivedAtWaypointOnPathFlag = FALSE;
	Bool m_syncHeightAfterInstantZoom112 = FALSE;

	Real m_roll = 0.0f;     ///< +48: 0x523340 / 0x5EC650
	Real m_FXPitch = 1.0f;  ///< +120: 0x5EACE0
	Bool m_freezeTimeForCameraMovement = FALSE;
	Int m_timeMultiplier = 1;

	// Screen-to-terrain cache
	Bool m_lastScreenToTerrainValid = FALSE;
	ICoord2D m_lastScreenToTerrainScreen = { 0, 0 };
	Coord3D m_lastScreenToTerrainWorld = { 0.0f, 0.0f, 0.0f };

	// Movement & constraints
	Coord3D m_previousLookAtPosition = { 0.0f, 0.0f, 0.0f };
	Coord2D m_scrollAmount = { 0.0f, 0.0f };
	Real m_scrollAmountCutoffSqr = 0.0f;
	Real m_initialGroundLevel = 10.0f;

	Region2D m_cameraAreaConstraints;
	Bool m_cameraAreaConstraintsValid = FALSE;
	Bool m_recalcCameraConstraintsAfterScrolling = FALSE;
	Bool m_recalcCamera = FALSE;

	// Animation slave camera
	Bool m_isCameraSlaved = FALSE;
	Bool m_useRealZoomCam = FALSE;
	AsciiString m_cameraSlaveObjectName;
	AsciiString m_cameraSlaveObjectBoneName;

	// RA3 camera fields
	CameraMapConfig112 m_mapConfig;
	SmoothedHeightMap112 m_smoothedHeightMap;
	Coord3D m_cameraOffset = { 0.0f, -550.0f, 716.768f }; ///< +9756..+9764: 0x5BCB90 / 0x5ECE20
	Real m_scrollPitchOffset = 0.0f;   ///< +9792: 0x5C3000 -> 0x5EAE20
	PolygonTrigger *m_altCameraTrigger = nullptr; ///< +9968: "AltCamera" (0x5ECE20 / 0x5EB7D0)
	Bool m_inAltCameraZone = FALSE;    ///< +9972
	Real m_targetAltCamPitch = 1.0f;   ///< +156
	Real m_curAltCamPitch = 1.0f;      ///< +160
	Real m_targetAltCamZoom = 1.0f;    ///< +164
	Real m_curAltCamZoom = 1.0f;       ///< +168

	Real m_followFactor = -1.0f;       ///< +9844: 0x5EB7D0 (0.05 step ramp)
	Real m_followHeight = 0.0f;        ///< +108: 0x51C960
	Real m_followHeightNow = 0.0f;     ///< +112: 0x51C960 / 0x5EB7D0
	Real m_farClipScale = 1.0f;        ///< +52: 0x5EB2F0 (farClip = 1800 * scale)
	Bool m_stopsInX = FALSE;
	Bool m_stopsInY = FALSE;

	// Legacy HEAD area state
	Bool m_retailArea = FALSE;
	Real m_retailMargin = 0.0f;
	Bool m_areaOnMapKnown = FALSE;
	Region3D m_areaOnMap;
	Region3D m_innerRegion;
};
