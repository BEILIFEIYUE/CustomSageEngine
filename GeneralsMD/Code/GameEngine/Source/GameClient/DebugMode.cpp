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

// DebugMode.cpp -- OpenCNC (R10.13): the debug mode (see DebugMode.h): the overlay of the units' pathfinding cells,
// geometry and paths, and a window of its own with the selected objects and the pause and frame steps.
// Its window's words are Chinese, written as \u escapes (the sources are compiled in the system's code page).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/DebugMode.h"

#include "Common/GlobalData.h"
#include "Common/KindOf.h"
#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameClient/View.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameNetwork/NetworkInterface.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

extern HWND ApplicationHWnd;

namespace
{

// --- state ----------------------------------------------------------------------------------------

bool s_on = false;
bool s_atStart = false;
DebugMode::Options s_options;
DebugMode::Drawn s_drawn;

HWND s_window = nullptr;
HWND s_status = nullptr, s_pauseButton = nullptr, s_info = nullptr;
HWND s_checks[4] = {nullptr, nullptr, nullptr, nullptr};
HFONT s_font = nullptr;
std::wstring s_shownInfo, s_shownStatus;
DWORD s_lastRefresh = 0;
bool s_keyDown = false;
bool s_captureOff = false;

enum
{
	ID_STATUS = 100,
	ID_PAUSE = 101,
	ID_STEP1 = 102,
	ID_STEP10 = 103,
	ID_CELLS = 110,
	ID_PATHS = 111,
	ID_BUILDINGS = 112,
	ID_SELECTED = 113,
	ID_LEGEND = 119,
	ID_INFO = 120,
};

const int WIDTH = 520, HEIGHT = 680;	// the window's client area
const int TOP = 138;					// where the list of the selected starts

/// the names of AIStateType (AIStateMachine.h), by number
const char *const AI_STATES[] = {
	"IDLE", "MOVE_TO", "FOLLOW_WAYPOINT_PATH_AS_TEAM", "FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS",
	"FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT", "FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT", "FOLLOW_PATH",
	"FOLLOW_EXITPRODUCTION_PATH", "WAIT", "ATTACK_POSITION", "ATTACK_OBJECT", "FORCE_ATTACK_OBJECT",
	"ATTACK_AND_FOLLOW_OBJECT", "DEAD", "DOCK", "ENTER", "GUARD", "HUNT", "WANDER", "PANIC", "ATTACK_SQUAD",
	"GUARD_TUNNEL_NETWORK", "GET_REPAIRED", "MOVE_OUT_OF_THE_WAY", "MOVE_AND_TIGHTEN", "MOVE_AND_EVACUATE",
	"MOVE_AND_EVACUATE_AND_EXIT", "MOVE_AND_DELETE", "ATTACK_AREA", "HACK_INTERNET", "ATTACK_MOVE_TO",
	"ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS", "ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM", "FACE_OBJECT", "FACE_POSITION",
	"RAPPEL_INTO", "COMBATDROP", "EXIT", "PICK_UP_CRATE", "MOVE_AWAY_FROM_REPULSORS", "WANDER_IN_PLACE", "BUSY",
	"EXIT_INSTANTLY", "GUARD_RETALIATE",
};

// --- text -----------------------------------------------------------------------------------------

std::wstring widen(const char *s)
{
	std::wstring w;
	for (; s && *s; ++s)
		w += static_cast<wchar_t>(static_cast<unsigned char>(*s));
	return w;
}

std::wstring format(const wchar_t *fmt, ...)
{
	wchar_t buf[1024];
	va_list args;
	va_start(args, fmt);
	_vsnwprintf(buf, sizeof(buf) / sizeof(buf[0]) - 1, fmt, args);
	va_end(args);
	buf[sizeof(buf) / sizeof(buf[0]) - 1] = 0;
	return buf;
}

std::string utf8(const std::wstring &w)
{
	if (w.empty())
		return std::string();
	const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
	std::string s(n > 0 ? n : 0, '\0');
	if (n > 0)
		WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
	return s;
}

/// the names of the bits set, a space between them (the window's list wraps the lines)
template <class Flags>
std::wstring flagNames(const Flags &flags, int count)
{
	std::wstring out;
	for (Int i = 0; i < count; ++i)
		if (flags.test(i))
		{
			const char *name = Flags::getNameFromSingleBit(i);
			if (!out.empty())
				out += L" ";
			out += name ? widen(name) : format(L"#%d", i);
		}
	return out.empty() ? L"\uFF08\u65E0\uFF09" : out;
}

std::wstring kindOfNames(const ThingTemplate *t)
{
	KindOfMaskType mask;
	for (Int i = 0; i < KINDOF_COUNT; ++i)
		if (t->isKindOf(static_cast<KindOfType>(i)))
			mask.set(i);
	return flagNames(mask, KINDOF_COUNT);
}

std::wstring layerName(PathfindLayerEnum layer)
{
	return layer == LAYER_GROUND ? std::wstring(L"\u5730\u9762") : format(L"#%d\uFF08\u6865\u6216\u5899\uFF09", static_cast<int>(layer));
}

/// what the window says about one object
std::wstring describe(const Object *o, int number)
{
	const ThingTemplate *t = o->getTemplate();
	const Drawable *d = o->getDrawable();
	std::wstring s = format(L"[%d] ObjectID %u", number, static_cast<unsigned>(o->getID()));
	if (d)
		s += format(L"    Drawable %u", static_cast<unsigned>(d->getID()));
	s += L"\r\n";
	const UnicodeString shown = t->getDisplayName();
	s += L"    GameObject: " + widen(t->getName().str());
	if (!shown.isEmpty())
		s += std::wstring(L"\uFF08") + shown.str() + L"\uFF09";
	s += L"\r\n";
	if (o->getName().isNotEmpty())
		s += L"    \u5730\u56FE\u91CC\u7684\u540D\u5B57: " + widen(o->getName().str()) + L"\r\n";
	if (const Player *p = o->getControllingPlayer())
	{
		Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		const wchar_t *side = L"";
		if (me == p)
			side = L"\uFF08\u672C\u65B9\uFF09";
		else if (me)
		{
			const Relationship r = me->getRelationship(o->getTeam());
			side = r == ENEMIES ? L"\uFF08\u654C\u65B9\uFF09" : r == ALLIES ? L"\uFF08\u76DF\u53CB\uFF09" : L"\uFF08\u4E2D\u7ACB\uFF09";
		}
		s += format(L"    \u6240\u5C5E: \u73A9\u5BB6 %d ", static_cast<int>(p->getPlayerIndex())) +
		     const_cast<Player *>(p)->getPlayerDisplayName().str() + side + L"\r\n";
	}
	const Coord3D *at = o->getPosition();
	s += format(L"    \u4F4D\u7F6E: %.1f, %.1f, %.1f    \u671D\u5411: %.1f\u00B0    \u5C42: ", at->x, at->y, at->z, o->getOrientation() * 180.0f / PI) +
	     layerName(o->getLayer()) + L"\r\n";
	if (const BodyModuleInterface *body = o->getBodyModule())
	{
		const Real health = body->getHealth(), most = body->getMaxHealth();
		s += format(L"    \u8840\u91CF: %.1f / %.1f\uFF08%.0f%%\uFF09\r\n", health, most, most > 0 ? health * 100.0f / most : 0.0f);
	}
	if (d)
		s += L"    \u6A21\u578B\u72B6\u6001: " + flagNames(d->getModelConditionFlags(), MODELCONDITION_COUNT) + L"\r\n";
	s += L"    \u7269\u4F53\u72B6\u6001: " + flagNames(o->getStatusBits(), OBJECT_STATUS_COUNT) + L"\r\n";
	s += L"    KindOf: " + kindOfNames(t) + L"\r\n";
	s += format(L"    \u8001\u5175\u7B49\u7EA7: %d\r\n", static_cast<int>(o->getVeterancyLevel()));
	if (const AIUpdateInterface *ai = o->getAI())
	{
		const StateID state = ai->getCurrentStateID();
		const int count = static_cast<int>(sizeof(AI_STATES) / sizeof(AI_STATES[0]));
		const std::wstring name = state >= 0 && state < count ? widen(AI_STATES[state]) : format(L"#%d", static_cast<int>(state));
		s += L"    AI: \u72B6\u6001 " + name + (ai->isIdle() ? L"\uFF08\u7A7A\u95F2\uFF09" : ai->isAttacking() ? L"\uFF08\u653B\u51FB\uFF09" : ai->isMoving() ? L"\uFF08\u79FB\u52A8\uFF09" : L"");
		int points = 0;
		const Coord3D *last = nullptr;
		if (const Path *path = ai->getPath())
			for (const PathNode *n = const_cast<Path *>(path)->getFirstNode(); n; n = n->getNext())
			{
				++points;
				last = n->getPosition();
			}
		if (points)
			s += format(L"    \u8DEF\u5F84: %d \u4E2A\u70B9\uFF0C\u7EC8\u70B9 %.1f, %.1f", points, last->x, last->y);
		else
			s += L"    \u8DEF\u5F84: \u65E0";
		s += L"\r\n";
		ICoord2D atCell, toCell;
		RA3PathGrid::cellsOfTen(o, atCell, toCell);
		const ICoord2D *cur = &atCell, *goal = &toCell;
		s += format(L"    \u5BFB\u8DEF\u683C: \u5F53\u524D (%d, %d)  \u76EE\u6807 (%d, %d)\r\n", cur->x, cur->y, goal->x, goal->y);
	}
	const GeometryInfo &g = o->getGeometryInfo();
	const wchar_t *kind = g.getGeomType() == GEOMETRY_BOX ? L"\u65B9\u76D2" : g.getGeomType() == GEOMETRY_CYLINDER ? L"\u5706\u67F1" : L"\u7403";
	if (g.getGeomType() == GEOMETRY_BOX)
		s += format(L"    \u78B0\u649E\u4F53: %ls \u534A\u957F %.1f \u534A\u5BBD %.1f \u9AD8 %.1f%ls\r\n", kind, g.getMajorRadius(), g.getMinorRadius(),
		            g.getMaxHeightAbovePosition(), g.getIsSmall() ? L"\uFF08\u5C0F\uFF09" : L"");
	else
		s += format(L"    \u78B0\u649E\u4F53: %ls \u534A\u5F84 %.1f \u9AD8 %.1f%ls\r\n", kind, g.getMajorRadius(), g.getMaxHeightAbovePosition(),
		            g.getIsSmall() ? L"\uFF08\u5C0F\uFF09" : L"");
	return s;
}

bool inGame()
{
	return TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isLoadingMap();
}

std::wstring statusText()
{
	if (!inGame())
		return L"\u4E0D\u5728\u6E38\u620F\u4E2D";
	return format(L"\u903B\u8F91\u5E27 %u    %ls", static_cast<unsigned>(TheGameLogic->getFrame()),
	              TheGameLogic->isGamePaused() ? L"\u6682\u505C\u4E2D" : L"\u8FD0\u884C\u4E2D");
}

std::wstring infoText()
{
	if (!inGame())
		return L"\u8FDB\u5165\u4E00\u5C40\u6E38\u620F\u540E\uFF0C\u70B9\u9009\u5355\u4F4D\uFF0C\u8FD9\u91CC\u663E\u793A\u5B83\u7684\u60C5\u51B5\u3002";
	std::vector<const Object *> picked;
	if (const DrawableList *list = TheInGameUI ? TheInGameUI->getAllSelectedDrawables() : nullptr)
		for (DrawableList::const_iterator it = list->begin(); it != list->end(); ++it)
			if (*it && (*it)->getObject())
				picked.push_back((*it)->getObject());
	if (picked.empty())
		return L"\u6CA1\u6709\u9009\u4E2D\u7684\u7269\u4F53\u3002\u5728\u6E38\u620F\u91CC\u70B9\u9009\u4E00\u4E2A\u5355\u4F4D\u6216\u5EFA\u7B51\u3002";
	std::wstring s = format(L"\u9009\u4E2D %d \u4E2A\r\n\r\n", static_cast<int>(picked.size()));
	const size_t SHOWN = 6;
	for (size_t i = 0; i < picked.size() && i < SHOWN; ++i)
		s += describe(picked[i], static_cast<int>(i + 1)) + L"\r\n";
	if (picked.size() > SHOWN)
		s += format(L"\u2026\u2026\u8FD8\u6709 %d \u4E2A\u6CA1\u6709\u5217\u51FA\r\n", static_cast<int>(picked.size() - SHOWN));
	return s;
}

// --- the window -----------------------------------------------------------------------------------

void syncControls()
{
	if (!s_window)
		return;
	const bool paused = inGame() && TheGameLogic->isGamePaused();
	SetWindowTextW(s_pauseButton, paused ? L"\u7EE7\u7EED" : L"\u6682\u505C");
	const bool values[4] = {s_options.cells, s_options.paths, s_options.buildings, s_options.selectedOnly};
	for (int i = 0; i < 4; ++i)
		SendMessageW(s_checks[i], BM_SETCHECK, values[i] ? BST_CHECKED : BST_UNCHECKED, 0);
}

void refresh(bool force)
{
	if (!s_window)
		return;
	const DWORD now = GetTickCount();
	if (!force && now - s_lastRefresh < 200)
		return;
	s_lastRefresh = now;
	const std::wstring status = statusText();
	if (status != s_shownStatus)
	{
		s_shownStatus = status;
		SetWindowTextW(s_status, status.c_str());
		syncControls();
	}
	const std::wstring info = infoText();
	if (info != s_shownInfo)
	{
		// (where it was scrolled to: kept)
		const LRESULT first = SendMessageW(s_info, EM_GETFIRSTVISIBLELINE, 0, 0);
		s_shownInfo = info;
		SetWindowTextW(s_info, info.c_str());
		SendMessageW(s_info, EM_LINESCROLL, 0, first);
	}
}

void layout()
{
	RECT r;
	GetClientRect(s_window, &r);
	if (s_info)
		MoveWindow(s_info, 8, TOP, std::max<LONG>(r.right - 16, 50), std::max<LONG>(r.bottom - TOP - 8, 50), TRUE);
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg)
	{
		case WM_COMMAND:
			if (HIWORD(wParam) == BN_CLICKED)
			{
				switch (LOWORD(wParam))
				{
					case ID_PAUSE:
						DebugMode::pause(!(inGame() && TheGameLogic->isGamePaused()));
						break;
					case ID_STEP1:
						DebugMode::step(1);
						break;
					case ID_STEP10:
						DebugMode::step(10);
						break;
					case ID_CELLS:
					case ID_PATHS:
					case ID_BUILDINGS:
					case ID_SELECTED:
					{
						const bool checked = SendMessageW(reinterpret_cast<HWND>(lParam), BM_GETCHECK, 0, 0) == BST_CHECKED;
						switch (LOWORD(wParam))
						{
							case ID_CELLS: s_options.cells = checked; break;
							case ID_PATHS: s_options.paths = checked; break;
							case ID_BUILDINGS: s_options.buildings = checked; break;
							default: s_options.selectedOnly = checked; break;
						}
						break;
					}
				}
				refresh(true);
				syncControls();
				// (the keyboard back to the game's window: its keys are the game's)
				if (ApplicationHWnd)
					SetFocus(ApplicationHWnd);
				return 0;
			}
			break;
		case WM_SIZE:
			layout();
			return 0;
		case WM_CLOSE:
			DebugMode::setEnabled(false);
			return 0;
		case WM_CTLCOLORSTATIC:
		{
			// (the read-only list white, as an edit box)
			if (reinterpret_cast<HWND>(lParam) == s_info)
			{
				SetBkColor(reinterpret_cast<HDC>(wParam), RGB(255, 255, 255));
				return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
			}
			break;
		}
	}
	return DefWindowProcW(hwnd, msg, wParam, lParam);
}

HWND child(const wchar_t *cls, const wchar_t *text, DWORD style, int x, int y, int w, int h, int id)
{
	HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, s_window,
	                         reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
	if (c && s_font)
		SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(s_font), TRUE);
	return c;
}

void openWindow()
{
	if (s_window || TheGlobalData->m_headless)
		return;
	static bool registered = false;
	if (!registered)
	{
		WNDCLASSEXW wc = {};
		wc.cbSize = sizeof(wc);
		wc.lpfnWndProc = windowProc;
		wc.hInstance = GetModuleHandleW(nullptr);
		wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
		wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
		wc.lpszClassName = L"OpenCNCDebugMode";
		registered = RegisterClassExW(&wc) != 0;
	}
	if (!s_font)
		s_font = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
		                     CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
	const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX;
	RECT frame = {0, 0, WIDTH, HEIGHT};
	AdjustWindowRectEx(&frame, style, FALSE, WS_EX_TOOLWINDOW);
	const int w = frame.right - frame.left, h = frame.bottom - frame.top;
	// beside the game's window on the right, else at the right of the screen's work area
	RECT work = {0, 0, 1280, 720};
	SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
	int x = work.right - w, y = work.top;
	RECT game;
	if (ApplicationHWnd && GetWindowRect(ApplicationHWnd, &game))
	{
		if (game.right + w <= work.right)
			x = game.right;
		y = std::max<LONG>(game.top, work.top);
	}
	s_window = CreateWindowExW(WS_EX_TOOLWINDOW, L"OpenCNCDebugMode", L"OpenCNC \u8C03\u8BD5\u6A21\u5F0F", style, x, y, w, h,
	                           ApplicationHWnd, nullptr, GetModuleHandleW(nullptr), nullptr);
	if (!s_window)
		return;
	s_status = child(L"STATIC", L"", SS_LEFT, 8, 8, WIDTH - 16, 20, ID_STATUS);
	s_pauseButton = child(L"BUTTON", L"\u6682\u505C", BS_PUSHBUTTON, 8, 32, 96, 26, ID_PAUSE);
	child(L"BUTTON", L"\u4E0B\u4E00\u5E27", BS_PUSHBUTTON, 112, 32, 96, 26, ID_STEP1);
	child(L"BUTTON", L"\u524D\u8FDB 10 \u5E27", BS_PUSHBUTTON, 216, 32, 110, 26, ID_STEP10);
	s_checks[0] = child(L"BUTTON", L"\u78B0\u649E\u683C", BS_AUTOCHECKBOX, 8, 64, 84, 22, ID_CELLS);
	s_checks[1] = child(L"BUTTON", L"\u8DEF\u5F84", BS_AUTOCHECKBOX, 96, 64, 64, 22, ID_PATHS);
	s_checks[2] = child(L"BUTTON", L"\u5EFA\u7B51\u5360\u7684\u683C", BS_AUTOCHECKBOX, 164, 64, 110, 22, ID_BUILDINGS);
	s_checks[3] = child(L"BUTTON", L"\u53EA\u770B\u9009\u4E2D\u7684", BS_AUTOCHECKBOX, 278, 64, 120, 22, ID_SELECTED);
	child(L"STATIC", L"\u9EC4\uFF1A\u5355\u4F4D\u6240\u5728\u7684\u683C  \u9752\uFF1A\u5B83\u8981\u53BB\u7684\u683C  \u767D\uFF1A\u78B0\u649E\u4F53  \u7EA2\uFF1A\u5EFA\u7B51\u5360\u7684\u683C\r\n\u4EAE\u7EFF\uFF1A\u5B83\u8D70\u7684\u8DEF\u5F84\uFF08\u4F18\u5316\u540E\uFF09  \u6697\u7EFF\uFF1A\u5BFB\u8DEF\u7684\u6BCF\u4E2A\u70B9", SS_LEFT, 8, 90, WIDTH - 16, 42,
	      ID_LEGEND);
	s_info = child(L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_BORDER, 8, TOP, WIDTH - 16,
	               HEIGHT - TOP - 8, ID_INFO);
	s_shownInfo.clear();
	s_shownStatus.clear();
	syncControls();
	refresh(true);
	ShowWindow(s_window, SW_SHOWNOACTIVATE);
	fprintf(stderr, "[debugmode] window open at %d %d\n", x, y);
	fflush(stderr);
}

void closeWindow()
{
	if (s_window)
	{
		DestroyWindow(s_window);
		s_window = nullptr;
		s_status = s_pauseButton = s_info = nullptr;
		for (HWND &c : s_checks)
			c = nullptr;
	}
}

/// windowed, the mouse is not kept inside the game's window while the debug mode is on (to reach its window)
void setCapture(bool off)
{
	if (!TheMouse || off == s_captureOff)
		return;
	s_captureOff = off;
	OptionPreferences prefs;
	CursorCaptureMode mode = prefs.getCursorCaptureMode();
	if (off)
		mode &= ~(CursorCaptureMode_EnabledInWindowedGame | CursorCaptureMode_EnabledInWindowedMenu);
	TheMouse->setCursorCaptureMode(mode);
}

// --- the overlay ----------------------------------------------------------------------------------

const UnsignedInt YELLOW = 0xFFFFD000, CYAN = 0xFF00E0FF, WHITE = 0xE0FFFFFF, GREEN = 0xFF40FF40, DARK_GREEN = 0xC0108010,
                  RED = 0xFFFF3030;

bool toScreen(Real x, Real y, Real z, ICoord2D &s)
{
	Coord3D w;
	w.x = x;
	w.y = y;
	w.z = z;
	return TheTacticalView->worldToScreenTriReturn(&w, &s) != View::WTS_INVALID;
}

void line3(const Coord3D &a, const Coord3D &b, Real width, UnsignedInt color)
{
	ICoord2D sa, sb;
	if (toScreen(a.x, a.y, a.z, sa) && toScreen(b.x, b.y, b.z, sb))
		TheDisplay->drawLine(sa.x, sa.y, sb.x, sb.y, width, color);
}

/// a pathfinding cell's outline (a little inside it), at a height
void cell(Int cx, Int cy, Real z, Real width, UnsignedInt color)
{
	const Real s = PATHFIND_CELL_SIZE_F, in = 1.0f;
	const Real x0 = cx * s + in, y0 = cy * s + in, x1 = (cx + 1) * s - in, y1 = (cy + 1) * s - in;
	ICoord2D p[4];
	if (!toScreen(x0, y0, z, p[0]) || !toScreen(x1, y0, z, p[1]) || !toScreen(x1, y1, z, p[2]) || !toScreen(x0, y1, z, p[3]))
		return;
	for (int k = 0; k < 4; ++k)
		TheDisplay->drawLine(p[k].x, p[k].y, p[(k + 1) % 4].x, p[(k + 1) % 4].y, width, color);
}

/// the object's collision geometry: its box (turned with it) or circle, at its height
void geometry(const Object *o, Real width)
{
	const GeometryInfo &g = o->getGeometryInfo();
	const Coord3D *at = o->getPosition();
	std::vector<Coord3D> ring;
	if (g.getGeomType() == GEOMETRY_BOX)
	{
		const Real c = cosf(o->getOrientation()), s = sinf(o->getOrientation());
		const Real hx = g.getMajorRadius(), hy = g.getMinorRadius();
		const Real corners[4][2] = {{hx, hy}, {-hx, hy}, {-hx, -hy}, {hx, -hy}};
		for (const auto &k : corners)
		{
			Coord3D p;
			p.x = at->x + k[0] * c - k[1] * s;
			p.y = at->y + k[0] * s + k[1] * c;
			p.z = at->z;
			ring.push_back(p);
		}
	}
	else
	{
		const int SEGMENTS = 16;
		for (int k = 0; k < SEGMENTS; ++k)
		{
			const Real a = k * 2 * PI / SEGMENTS;
			Coord3D p;
			p.x = at->x + g.getMajorRadius() * cosf(a);
			p.y = at->y + g.getMajorRadius() * sinf(a);
			p.z = at->z;
			ring.push_back(p);
		}
	}
	for (size_t k = 0; k < ring.size(); ++k)
		line3(ring[k], ring[(k + 1) % ring.size()], width, WHITE);
}

/// the unit has that cell (of 10) by its claim on Red Alert 3's cell of 20 under it, or in the 10-unit cells themselves
bool holds(const Object *o, Int x, Int y, bool goal)
{
	const RA3Pathfinder *grid = RA3Pathfinder::get();
	if (grid != nullptr && !grid->ra3Claims10())
	{
		if (x < 0 || y < 0)
			return false;
		const Int L = (Int)o->getLayer() >= 2 ? (Int)o->getLayer() : 1;
		for (const RA3PathGrid::Claim *c = grid->firstClaim(L, x / 2, y / 2, goal ? RA3PathGrid::CLAIM_GOAL : RA3PathGrid::CLAIM_POS); c != nullptr; c = c->next)
			if (c->obj == o)
				return true;
		return false;
	}
	const PathfindCell *c = TheAI->pathfinder()->getCell(o->getLayer(), x, y);
	return c != nullptr && (goal ? c->getGoalUnit() : c->getPosUnit()) == o->getID();
}

void unitCells(const Object *o, const AIUpdateInterface *ai, Real width)
{
	const PathfindLayerEnum layer = o->getLayer();
	ICoord2D atCell, toCell;
	RA3PathGrid::cellsOfTen(o, atCell, toCell);
	const ICoord2D *cur = &atCell;
	const Int R = 4;
	for (Int y = cur->y - R; y <= cur->y + R; ++y)
		for (Int x = cur->x - R; x <= cur->x + R; ++x)
		{
			if (holds(o, x, y, false))
			{
				cell(x, y, o->getPosition()->z, width, YELLOW);
				++s_drawn.cells;
			}
		}
	const ICoord2D *goal = &toCell;
	if (goal->x < 0 || goal->y < 0)
		return;
	for (Int y = goal->y - R; y <= goal->y + R; ++y)
		for (Int x = goal->x - R; x <= goal->x + R; ++x)
		{
			if (holds(o, x, y, true))
			{
				const Real mx = (x + 0.5f) * PATHFIND_CELL_SIZE_F, my = (y + 0.5f) * PATHFIND_CELL_SIZE_F;
				cell(x, y, TheTerrainLogic->getLayerHeight(mx, my, layer), width, CYAN);
				++s_drawn.goalCells;
			}
		}
}

void dot(const Coord3D &at, Int size, UnsignedInt color)
{
	ICoord2D s;
	if (toScreen(at.x, at.y, at.z, s))
		TheDisplay->drawFillRect(s.x - size / 2, s.y - size / 2, size, size, color);
}

/// the path: the pathfinder's points (dark green, a dot each), the path it drives along them (its optimized one:
/// bright green), a cross on its end
void path(const Object *o, const AIUpdateInterface *ai, Real width)
{
	const Path *p = ai->getPath();
	if (!p)
		return;
	const PathNode *first = const_cast<Path *>(p)->getFirstNode();
	const PathNode *prev = nullptr;
	for (const PathNode *n = first; n; n = n->getNext())
	{
		if (prev)
			line3(*prev->getPosition(), *n->getPosition(), 1.0f, DARK_GREEN);
		dot(*n->getPosition(), 3, DARK_GREEN);
		prev = n;
		++s_drawn.pathPoints;
	}
	const Coord3D *last = prev ? prev->getPosition() : nullptr;
	int guard = 0;
	for (const PathNode *n = first; n && n->getNextOptimized() && guard < 4096; n = n->getNextOptimized(), ++guard)
	{
		const PathNode *next = n->getNextOptimized();
		line3(*n->getPosition(), *next->getPosition(), width, GREEN);
		dot(*next->getPosition(), 5, GREEN);
		last = next->getPosition();
	}
	if (last)
	{
		const Real k = 6;
		Coord3D a = *last, b = *last;
		a.x -= k, a.y -= k, b.x += k, b.y += k;
		line3(a, b, width + 1, GREEN);
		a = *last, b = *last;
		a.x -= k, a.y += k, b.x += k, b.y -= k;
		line3(a, b, width + 1, GREEN);
	}
}

void buildingCells(const Object *o, Real width)
{
	Pathfinder *pf = TheAI->pathfinder();
	const ObjectID id = o->getID();
	const Coord3D *at = o->getPosition();
	const Real reach = o->getGeometryInfo().getBoundingCircleRadius() + 2 * PATHFIND_CELL_SIZE_F;
	const Int x0 = REAL_TO_INT_FLOOR((at->x - reach) / PATHFIND_CELL_SIZE_F), x1 = REAL_TO_INT_FLOOR((at->x + reach) / PATHFIND_CELL_SIZE_F);
	const Int y0 = REAL_TO_INT_FLOOR((at->y - reach) / PATHFIND_CELL_SIZE_F), y1 = REAL_TO_INT_FLOOR((at->y + reach) / PATHFIND_CELL_SIZE_F);
	for (Int y = y0; y <= y1; ++y)
		for (Int x = x0; x <= x1; ++x)
		{
			const PathfindCell *c = pf->getCell(o->getLayer(), x, y);
			const RA3Pathfinder *grid = RA3Pathfinder::get();
			const RA3PathGrid::RA3Cell *c20 = grid != nullptr && !grid->ra3Map10() && x >= 0 && y >= 0 ? grid->ra3Cell(x / 2, y / 2) : nullptr;
			if (c20 != nullptr ? c20->owner == id : c && c->getObstacleID() == id)
			{
				cell(x, y, at->z, width, RED);
				++s_drawn.buildingCells;
			}
		}
}

// --- GGC_WATCH ------------------------------------------------------------------------------------

/// GGC_WATCH=<part>[,<part>...]: each change of the objects whose template's name has one of those in it (owner, alive,
/// health, object status, model condition, its drawable hidden, the shroud for the local player), and when one is gone,
/// written with the logic frame (what happened to an object in a replay played back)
void watchObjects()
{
	static std::vector<std::string> parts;
	static bool read = false;
	if (!read)
	{
		read = true;
		if (const char *w = getenv("GGC_WATCH"))
		{
			std::string list = w;
			size_t at = 0;
			while (at <= list.size())
			{
				const size_t comma = list.find(',', at);
				const std::string part = list.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
				if (!part.empty())
					parts.push_back(part);
				if (comma == std::string::npos)
					break;
				at = comma + 1;
			}
		}
	}
	if (parts.empty() || !TheGameLogic || !TheGameLogic->isInGame())
		return;
	static std::map<ObjectID, std::string> seen;
	static UnsignedInt lastFrame = ~0u;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame == lastFrame)
		return;
	if (frame < lastFrame && lastFrame != ~0u)
		seen.clear();	// (another game)
	lastFrame = frame;
	Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	std::set<ObjectID> alive;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		const std::string name = o->getTemplate()->getName().str();
		bool wanted = false;
		for (const std::string &part : parts)
			wanted = wanted || name.find(part) != std::string::npos;
		if (!wanted)
			continue;
		alive.insert(o->getID());
		char line[1024];
		const BodyModuleInterface *body = o->getBodyModule();
		const Drawable *d = o->getDrawable();
		std::string status, model;
		for (Int i = 0; i < OBJECT_STATUS_COUNT; ++i)
			if (o->getStatusBits().test(i) && ObjectStatusMaskType::getNameFromSingleBit(i))
				status += std::string(" ") + ObjectStatusMaskType::getNameFromSingleBit(i);
		if (d)
			for (Int i = 0; i < MODELCONDITION_COUNT; ++i)
				if (d->getModelConditionFlags().test(i) && ModelConditionFlags::getNameFromSingleBit(i))
					model += std::string(" ") + ModelConditionFlags::getNameFromSingleBit(i);
		snprintf(line, sizeof(line), "owner %d%s, health %.0f, %s, status%s, model%s, drawable %s, shroud %d",
		         o->getControllingPlayer() ? static_cast<int>(o->getControllingPlayer()->getPlayerIndex()) : -1,
		         o->isEffectivelyDead() ? " (dead)" : "", body ? body->getHealth() : 0.0f,
		         o->getName().isNotEmpty() ? o->getName().str() : "-", status.c_str(), model.c_str(),
		         !d ? "none" : d->isDrawableEffectivelyHidden() ? "hidden" : "shown",
		         me ? static_cast<int>(o->getShroudedStatus(me->getPlayerIndex())) : -1);
		std::string &was = seen[o->getID()];
		if (was != line)
		{
			fprintf(stderr, "[watch] frame %u %s %u at %.0f %.0f: %s\n", static_cast<unsigned>(frame), name.c_str(),
			        static_cast<unsigned>(o->getID()), o->getPosition()->x, o->getPosition()->y, line);
			fflush(stderr);
			was = line;
		}
	}
	for (std::map<ObjectID, std::string>::iterator it = seen.begin(); it != seen.end();)
		if (!alive.count(it->first))
		{
			fprintf(stderr, "[watch] frame %u object %u gone\n", static_cast<unsigned>(frame), static_cast<unsigned>(it->first));
			fflush(stderr);
			it = seen.erase(it);
		}
		else
			++it;
}

} // namespace

//-------------------------------------------------------------------------------------------------
void DebugMode::enableAtStart()
{
	s_atStart = true;
}

bool DebugMode::enabled()
{
	return s_on;
}

void DebugMode::setEnabled(bool on)
{
	if (on == s_on)
		return;
	s_on = on;
	fprintf(stderr, "[debugmode] %s\n", on ? "on" : "off");
	fflush(stderr);
	if (on)
		openWindow();
	else
		closeWindow();
	setCapture(on);
}

DebugMode::Options DebugMode::options()
{
	return s_options;
}

void DebugMode::setOptions(const Options &o)
{
	s_options = o;
	syncControls();
}

bool DebugMode::pause(bool on, const char **why)
{
	const char *no = !inGame() ? "not in a game"
	               : (TheNetwork != nullptr || TheGameLogic->isInMultiplayerGame()) ? "a network game: it cannot be paused" : nullptr;
	if (why)
		*why = no;
	if (no)
		return false;
	TheGameLogic->setGamePaused(on, FALSE, FALSE);
	refresh(true);
	syncControls();
	return true;
}

bool DebugMode::step(int frames, const char **why)
{
	const char *no = !inGame() ? "not in a game"
	               : (TheNetwork != nullptr || TheGameLogic->isInMultiplayerGame()) ? "a network game: it cannot be paused" : nullptr;
	if (why)
		*why = no;
	if (no)
		return false;
	// (the game's own STEP_FRAME: going again, paused again when that frame comes)
	TheGameLogic->setGamePaused(FALSE, FALSE, FALSE);
	TheGameLogic->setGamePausedInFrame(TheGameLogic->getFrame() + static_cast<UnsignedInt>(std::max(frames, 1)), TRUE);
	return true;
}

std::string DebugMode::text()
{
	return utf8(statusText() + L"\r\n" + infoText());
}

DebugMode::Drawn DebugMode::lastDrawn()
{
	return s_drawn;
}

void DebugMode::watch()
{
	watchObjects();
}

void DebugMode::update()
{
	watchObjects();
	// Ctrl+Shift+D in the game's window (or this one): on, off
	const bool down = (GetAsyncKeyState('D') & 0x8000) && (GetAsyncKeyState(VK_CONTROL) & 0x8000) &&
	                  (GetAsyncKeyState(VK_SHIFT) & 0x8000);
	const HWND fore = GetForegroundWindow();
	if (down && !s_keyDown && (fore == ApplicationHWnd || (s_window && fore == s_window)))
		setEnabled(!s_on);
	s_keyDown = down;
	if (s_atStart)
	{
		s_atStart = false;
		setEnabled(true);
	}
	if (s_on)
		refresh(false);
}

void DebugMode::drawOverlay()
{
	s_drawn = Drawn();
	if (!s_on || !inGame() || !TheTacticalView || !TheDisplay || !TheAI || !TheAI->pathfinder() || !TheTerrainLogic)
		return;
	if (!s_options.cells && !s_options.paths && !s_options.buildings)
		return;
	std::set<ObjectID> selected;
	if (const DrawableList *list = TheInGameUI ? TheInGameUI->getAllSelectedDrawables() : nullptr)
		for (DrawableList::const_iterator it = list->begin(); it != list->end(); ++it)
			if (*it && (*it)->getObject())
				selected.insert((*it)->getObject()->getID());
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isEffectivelyDead())
			continue;
		const bool picked = selected.count(o->getID()) != 0;
		if (s_options.selectedOnly && !picked)
			continue;
		const Real width = picked ? 2.0f : 1.0f;
		ICoord2D s;
		const bool onScreen = TheTacticalView->worldToScreen(o->getPosition(), &s);
		const bool structure = o->isKindOf(KINDOF_STRUCTURE);
		if (structure)
		{
			if (s_options.buildings && onScreen)
			{
				buildingCells(o, width);
				geometry(o, width);
				++s_drawn.objects;
			}
			continue;
		}
		const AIUpdateInterface *ai = o->getAI();
		if (!ai)
			continue;
		// (a selected unit's path also when it is off the screen)
		if (!onScreen && !picked)
			continue;
		++s_drawn.objects;
		if (s_options.cells && onScreen)
		{
			unitCells(o, ai, width);
			geometry(o, width);
		}
		if (s_options.paths)
			path(o, ai, width + 1);
		// GGC_DEBUGMODE_LOG=1: what the pathfinder has of the selected, every 60 frames drawn
		static const bool log = getenv("GGC_DEBUGMODE_LOG") != nullptr;
		static unsigned drawnFrames = 0;
		if (log && picked && ++drawnFrames % 60 == 0)
		{
			ICoord2D atCell, toCell;
			RA3PathGrid::cellsOfTen(o, atCell, toCell);
			const ICoord2D *cur = &atCell, *goal = &toCell;
			int pos = 0, goals = 0, nodes = 0;
			for (Int y = cur->y - 10; y <= cur->y + 10; ++y)
				for (Int x = cur->x - 10; x <= cur->x + 10; ++x)
					{
						pos += holds(o, x, y, false);
						goals += holds(o, x, y, true);
					}
			if (const Path *p = ai->getPath())
				for (const PathNode *n = const_cast<Path *>(p)->getFirstNode(); n; n = n->getNext())
					++nodes;
			fprintf(stderr, "[debugmode] %u %s at %.0f %.0f: cell %d %d goal %d %d, ground %d, %d position cells and %d goal cells "
			        "near, path %d nodes, on screen %d\n", (unsigned)o->getID(), o->getTemplate()->getName().str(),
			        o->getPosition()->x, o->getPosition()->y, cur->x, cur->y, goal->x, goal->y,
			        (int)ai->isDoingGroundMovement(), pos, goals, nodes, (int)onScreen);
			fflush(stderr);
		}
	}
}

bool DebugMode::saveWindow(const char *file)
{
	if (!s_window || !file)
		return false;
	RedrawWindow(s_window, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
	RECT r;
	GetWindowRect(s_window, &r);
	const int w = r.right - r.left, h = r.bottom - r.top;
	if (w <= 0 || h <= 0)
		return false;
	HDC screen = GetDC(nullptr);
	HDC dc = CreateCompatibleDC(screen);
	BITMAPINFO bi = {};
	bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
	bi.bmiHeader.biWidth = w;
	bi.bmiHeader.biHeight = h;
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 24;
	bi.bmiHeader.biCompression = BI_RGB;
	void *bits = nullptr;
	HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
	bool ok = false;
	if (bmp && bits)
	{
		HGDIOBJ old = SelectObject(dc, bmp);
		const int stride = (w * 3 + 3) & ~3;
		// the window drawn into the picture (PrintWindow; where that gives nothing, WM_PRINT; then what is on the screen)
		auto blank = [&]() {
			GdiFlush();
			const unsigned char *b = static_cast<const unsigned char *>(bits);
			for (int k = 0; k < stride * h; ++k)
				if (b[k])
					return false;
			return true;
		};
		ok = PrintWindow(s_window, dc, 0) != 0 && !blank();
		if (!ok)
		{
			SendMessageW(s_window, WM_PRINT, reinterpret_cast<WPARAM>(dc),
			             PRF_CHILDREN | PRF_CLIENT | PRF_NONCLIENT | PRF_ERASEBKGND);
			ok = !blank();
		}
		if (!ok)
			ok = BitBlt(dc, 0, 0, w, h, screen, r.left, r.top, SRCCOPY) != 0 && !blank();
		SelectObject(dc, old);
		GdiFlush();
		BITMAPFILEHEADER fh = {};
		fh.bfType = 0x4D42;
		fh.bfOffBits = sizeof(fh) + sizeof(bi.bmiHeader);
		fh.bfSize = fh.bfOffBits + stride * h;
		if (ok)
		{
			FILE *f = fopen(file, "wb");
			ok = f != nullptr;
			if (f)
			{
				fwrite(&fh, sizeof(fh), 1, f);
				fwrite(&bi.bmiHeader, sizeof(bi.bmiHeader), 1, f);
				fwrite(bits, stride * h, 1, f);
				fclose(f);
			}
		}
		DeleteObject(bmp);
	}
	DeleteDC(dc);
	ReleaseDC(nullptr, screen);
	return ok;
}
