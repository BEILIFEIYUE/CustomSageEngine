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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: Win32Mouse.cpp ///////////////////////////////////////////////////////////////////////////
// Created:    Colin Day, July 2001
// Desc:       Interface for the mouse using only the Win32 messages
///////////////////////////////////////////////////////////////////////////////////////////////////

#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "Common/Debug.h"
#include "Common/File.h"
#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/LocalFileSystem.h"
#include "Common/SageAssetDatabase.h"
#include "GameClient/GameClient.h"
#include "Win32Device/GameClient/Win32Mouse.h"
#include "WinMain.h"


// EXTERN /////////////////////////////////////////////////////////////////////////////////////////
extern Win32Mouse *TheWin32Mouse;

HCURSOR cursorResources[Mouse::MAX_MOUSE_CURSORS][MAX_2D_CURSOR_DIRECTIONS];
///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
/** Get a mouse event from the buffer if available, we need to translate
	* from the windows message meanings to our own internal mouse
	* structure */
//-------------------------------------------------------------------------------------------------
UnsignedByte Win32Mouse::getMouseEvent( MouseIO *result, Bool flush )
{

	// if there is nothing here there is no event data to do
	if( m_eventBuffer[ m_nextGetIndex ].msg == 0 )
		return MOUSE_NONE;

	// translate the win32 mouse message to our own system
	translateEvent( m_nextGetIndex, result );

	// remove this event from the buffer by setting msg to zero
	m_eventBuffer[ m_nextGetIndex ].msg = 0;

	//
	// our next get index will now be advanced to the next index, wrapping at
	// the mad
	//
	m_nextGetIndex++;
	if( m_nextGetIndex >= Mouse::NUM_MOUSE_EVENTS )
		m_nextGetIndex = 0;

	// got event OK and all done with this one
	return MOUSE_OK;

}

//-------------------------------------------------------------------------------------------------
/** Translate a win32 mouse event to our own event info */
//-------------------------------------------------------------------------------------------------
void Win32Mouse::translateEvent( UnsignedInt eventIndex, MouseIO *result )
{
	UINT msg = m_eventBuffer[ eventIndex ].msg;
	WPARAM wParam = m_eventBuffer[ eventIndex ].wParam;
	LPARAM lParam = m_eventBuffer[ eventIndex ].lParam;

	// set these to defaults
	result->leftState = result->middleState = result->rightState = MBS_None;
	result->pos.x = result->pos.y = result->wheelPos = 0;

	// Time is the same for all events
	result->time = m_eventBuffer[ eventIndex ].time;

	switch( msg )
	{

		// ------------------------------------------------------------------------
		case WM_LBUTTONDOWN:
		{

			result->leftState = MBS_Down;
			result->pos.x = LOWORD( lParam );
			result->pos.y = HIWORD( lParam );
			break;

		}

		// ------------------------------------------------------------------------
		case WM_LBUTTONUP:
		{

			result->leftState = MBS_Up;
			result->pos.x = LOWORD( lParam );
			result->pos.y = HIWORD( lParam );
			break;

		}

		// ------------------------------------------------------------------------
		case WM_LBUTTONDBLCLK:
		{

			result->leftState = MBS_DoubleClick;
			result->pos.x = LOWORD( lParam );
			result->pos.y = HIWORD( lParam );
			break;

		}

		// ------------------------------------------------------------------------
		case WM_MBUTTONDOWN:
		{

			result->middleState = MBS_Down;
			result->pos.x = LOWORD( lParam );
			result->pos.y = HIWORD( lParam );
			break;

		}

		// ------------------------------------------------------------------------
		case WM_MBUTTONUP:
		{

			result->middleState = MBS_Up;
			result->pos.x = LOWORD( lParam );
			result->pos.y = HIWORD( lParam );
			break;

		}

		// ------------------------------------------------------------------------
		case WM_MBUTTONDBLCLK:
		{

			result->middleState = MBS_DoubleClick;
			result->pos.x = LOWORD( lParam );
			result->pos.y = HIWORD( lParam );
			break;

		}

		// ------------------------------------------------------------------------
		case WM_RBUTTONDOWN:
		{

			result->rightState = MBS_Down;
			result->pos.x = LOWORD( lParam );
			result->pos.y = HIWORD( lParam );
			break;

		}

		// ------------------------------------------------------------------------
		case WM_RBUTTONUP:
		{

			result->rightState = MBS_Up;
			result->pos.x = LOWORD( lParam );
			result->pos.y = HIWORD( lParam );
			break;

		}

		// ------------------------------------------------------------------------
		case WM_RBUTTONDBLCLK:
		{

			result->rightState = MBS_DoubleClick;
			result->pos.x = LOWORD( lParam );
			result->pos.y = HIWORD( lParam );
			break;

		}

		// ------------------------------------------------------------------------
		case WM_MOUSEMOVE:
		{

			result->pos.x = LOWORD( lParam );
			result->pos.y = HIWORD( lParam );
			break;

		}

		// ------------------------------------------------------------------------
		case 0x020A:	// WM_MOUSEWHEEL
		{
			POINT p;

			// translate the screen mouse position to be relative to the application window
			p.x = LOWORD( lParam );
			p.y = HIWORD( lParam );
			ScreenToClient( ApplicationHWnd, &p );

			// note the short cast here to keep signed information in tact
			result->wheelPos = (Short)HIWORD( wParam );
			result->pos.x = p.x;
			result->pos.y = p.y;
			break;

		}

		// ------------------------------------------------------------------------
		default:
		{

			DEBUG_CRASH(( "translateEvent: Unknown Win32 mouse event [%d,%d,%d]",
							 msg, wParam, lParam ));
			return;

		}

	}

}

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Win32Mouse::Win32Mouse()
{

	// zero our event list
	memset( &m_eventBuffer, 0, sizeof( m_eventBuffer ) );

	m_nextFreeIndex = 0;
	m_nextGetIndex = 0;
	m_currentWin32Cursor = NONE;
	for (Int i=0; i<Mouse::getCursorCount(); i++)
		for (Int j=0; j<MAX_2D_CURSOR_DIRECTIONS; j++)
			cursorResources[i][j]=nullptr;
	m_directionFrame=0; //points up.
	m_lostFocus = FALSE;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Win32Mouse::~Win32Mouse()
{

	// remove our global reference that was for the WndProc() only
	TheWin32Mouse = nullptr;

}

//-------------------------------------------------------------------------------------------------
/** Initialize our device */
//-------------------------------------------------------------------------------------------------
void Win32Mouse::init()
{

	// extending functionality
	Mouse::init();

	//
	// when we receive messages from a Windows message procedure, the mouse
	// moves report the current cursor position and not deltas, our mouse
	// needs to process those positions as absolute and not relative
	//
	m_inputMovesAbsolute = TRUE;

}

//-------------------------------------------------------------------------------------------------
/** Reset */
//-------------------------------------------------------------------------------------------------
void Win32Mouse::reset()
{

	// extend
	Mouse::reset();

}

//-------------------------------------------------------------------------------------------------
/** Update, called once per frame */
//-------------------------------------------------------------------------------------------------
void Win32Mouse::update()
{

	// extend
	Mouse::update();

}

//-------------------------------------------------------------------------------------------------
/** Add a window message event along with its WPARAM and LPARAM parameters
	* to our input storage buffer */
//-------------------------------------------------------------------------------------------------
void Win32Mouse::addWin32Event( UINT msg, WPARAM wParam, LPARAM lParam, DWORD time )
{

	//
	// we can only add this event if our next free index does not already
	// have an event in it, if it does ... our buffer is full and this input
	// event will be lost
	//
	if( m_eventBuffer[ m_nextFreeIndex ].msg != 0 )
		return;

	// add to this index
	m_eventBuffer[ m_nextFreeIndex ].msg = msg;
	m_eventBuffer[ m_nextFreeIndex ].wParam = wParam;
	m_eventBuffer[ m_nextFreeIndex ].lParam = lParam;
	m_eventBuffer[ m_nextFreeIndex ].time = time;

	// wrap index at max
	m_nextFreeIndex++;
	if( m_nextFreeIndex >= Mouse::NUM_MOUSE_EVENTS )
		m_nextFreeIndex = 0;

}

extern HINSTANCE ApplicationHInstance;

void Win32Mouse::setVisibility(Bool visible)
{
	//Extend
	Mouse::setVisibility(visible);
	//Maybe need to set cursor to force hiding of some cursors.
	Win32Mouse::setCursor(getMouseCursor());
}

//-------------------------------------------------------------------------------------------------
void Win32Mouse::loseFocus()
{
	Mouse::loseFocus();
	m_lostFocus = true;
}

//-------------------------------------------------------------------------------------------------
void Win32Mouse::regainFocus()
{
	Mouse::regainFocus();
	m_lostFocus = false;
}

/**Preload all the cursors we may need during the game.  This must be done before the D3D device
is created to avoid cursor corruption on buggy ATI Radeon cards. */
void Win32Mouse::initCursorResources()
{
	for (Int cursor=FIRST_CURSOR; cursor<Mouse::getCursorCount(); cursor++)
	{
		for (Int direction=0; direction<m_cursorInfo[cursor].numDirections; direction++)
		{	if (!cursorResources[cursor][direction] && !m_cursorInfo[cursor].textureName.isEmpty())
			{
				//this cursor has never been loaded before.
				char resourcePath[256];
				//Check if this is a directional cursor
				if (m_cursorInfo[cursor].numDirections > 1)
					snprintf(resourcePath, ARRAY_SIZE(resourcePath), "data\\cursors\\%s%d.ANI",
						m_cursorInfo[cursor].textureName.str(), direction);
				else
					snprintf(resourcePath, ARRAY_SIZE(resourcePath), "data\\cursors\\%s.ANI",
						m_cursorInfo[cursor].textureName.str());

				// check for a MOD cursor.
				Bool loaded = FALSE;
				if (TheGlobalData->m_modDir.isNotEmpty())
				{
					AsciiString fname;
					if (m_cursorInfo[cursor].numDirections > 1)
						fname.format("%sdata\\cursors\\%s%d.ANI", TheGlobalData->m_modDir.str(), m_cursorInfo[cursor].textureName.str(), direction);
					else
						fname.format("%sdata\\cursors\\%s.ANI", TheGlobalData->m_modDir.str(), m_cursorInfo[cursor].textureName.str());

					if (TheLocalFileSystem->doesFileExist(fname.str()))
					{
						cursorResources[cursor][direction]=LoadCursorFromFile(fname.str());
						loaded = TRUE;
					}
				}

				// OpenCNC (R10.1): Red Alert 3's and Uprising's cursors are loose files in Data\Data\Cursors (Data\Cursors
				// from the Data folder, where the retail executable runs); CC3 and Kane's Wrath keep theirs in
				// Data\Cursors, RetailExe\<ver>\Data\Cursors, and inside Misc.big (data\cursors\*.ani / *.cur)
				if (!loaded && TheGlobalData->m_ra3Only)
				{
					std::string baseTex = m_cursorInfo[cursor].textureName.str();
					if (baseTex.size() > 4)
					{
						const char *tail = baseTex.c_str() + baseTex.size() - 4;
						if (_stricmp(tail, ".cur") == 0 || _stricmp(tail, ".ani") == 0)
							baseTex.resize(baseTex.size() - 4);
					}

					const AsciiString *gameDirs[] = { &TheGlobalData->m_ra3GameDir, &TheGlobalData->m_rauGameDir };
					for (const AsciiString *gameDir : gameDirs)
					{
						if (loaded || gameDir->isEmpty())
							continue;
						std::vector<std::string> folders = { "\\Data\\Data\\Cursors\\", "\\Data\\Cursors\\" };
						std::string retailSearch = std::string(gameDir->str()) + "\\RetailExe\\*";
						WIN32_FIND_DATAA fd;
						HANDLE hFind = FindFirstFileA(retailSearch.c_str(), &fd);
						if (hFind != INVALID_HANDLE_VALUE)
						{
							std::vector<std::string> vers;
							do
							{
								if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 &&
								    strcmp(fd.cFileName, ".") != 0 && strcmp(fd.cFileName, "..") != 0)
								{
									vers.push_back(fd.cFileName);
								}
							} while (FindNextFileA(hFind, &fd));
							FindClose(hFind);
							std::sort(vers.begin(), vers.end(), std::greater<std::string>());
							for (const std::string &ver : vers)
								folders.push_back("\\RetailExe\\" + ver + "\\Data\\Cursors\\");
						}
						for (const std::string &folder : folders)
						{
							if (loaded)
								break;
							for (const char *ext : { ".ani", ".cur" })
							{
								AsciiString fname;
								if (m_cursorInfo[cursor].numDirections > 1)
									fname.format("%s%s%s%d%s", gameDir->str(), folder.c_str(), baseTex.c_str(), direction, ext);
								else
									fname.format("%s%s%s%s", gameDir->str(), folder.c_str(), baseTex.c_str(), ext);
								char path[_MAX_PATH * 2];
								strlcpy(path, fname.str(), ARRAY_SIZE(path));
								for (char *c = path; *c; ++c)
									if (*c == '/')
										*c = '\\';
								wchar_t wpath[_MAX_PATH * 2];
								if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, ARRAY_SIZE(wpath)) > 0 &&
								    GetFileAttributesW(wpath) != INVALID_FILE_ATTRIBUTES)
								{
									cursorResources[cursor][direction] = LoadCursorFromFileW(wpath);
									loaded = cursorResources[cursor][direction] != nullptr;
									if (loaded)
										break;
								}
								if (TheLocalFileSystem->doesFileExist(path))
								{
									cursorResources[cursor][direction] = LoadCursorFromFileA(path);
									loaded = cursorResources[cursor][direction] != nullptr;
									if (loaded)
										break;
								}
							}
						}
					}

					// Fallback to BIG archive cursors (data\cursors\<name>.ani / .cur in Misc.big)
					if (!loaded && TheFileSystem)
					{
						char tempDir[_MAX_PATH] = {};
						const DWORD tlen = GetTempPathA(ARRAY_SIZE(tempDir), tempDir);
						if (tlen > 0 && tlen < ARRAY_SIZE(tempDir) - 32)
						{
							std::string cacheDir = std::string(tempDir) + "OpenCNC_Cursors";
							CreateDirectoryA(cacheDir.c_str(), nullptr);
							for (const char *ext : { ".ani", ".cur" })
							{
								AsciiString vpath, leaf;
								if (m_cursorInfo[cursor].numDirections > 1)
								{
									leaf.format("%s%d%s", baseTex.c_str(), direction, ext);
									vpath.format("data\\cursors\\%s", leaf.str());
								}
								else
								{
									leaf.format("%s%s", baseTex.c_str(), ext);
									vpath.format("data\\cursors\\%s", leaf.str());
								}
								File *f = TheFileSystem->openFile(vpath.str(), File::READ | File::BINARY);
								if (!f)
									continue;
								const Int sz = f->size();
								std::vector<uint8_t> bytes(sz > 0 ? static_cast<size_t>(sz) : 1);
								const bool ok = sz > 0 && f->read(bytes.data(), sz) == sz;
								f->close();
								if (!ok)
									continue;
								if (Sage::isRefPack(bytes.data(), bytes.size()))
								{
									std::vector<uint8_t> plain;
									std::string err;
									if (Sage::refPackDecompress(bytes.data(), bytes.size(), plain, err))
										bytes.swap(plain);
								}
								std::string outPath = cacheDir + "\\" + leaf.str();
								if (FILE *wf = fopen(outPath.c_str(), "wb"))
								{
									fwrite(bytes.data(), 1, bytes.size(), wf);
									fclose(wf);
									cursorResources[cursor][direction] = LoadCursorFromFileA(outPath.c_str());
									loaded = cursorResources[cursor][direction] != nullptr;
									if (loaded)
										break;
								}
							}
						}
					}
				}

				if (!loaded)
					cursorResources[cursor][direction]=LoadCursorFromFile(resourcePath);
				DEBUG_ASSERTCRASH(cursorResources[cursor][direction], ("MissingCursor %s",resourcePath));
			}
		}
//		SetCursor(cursorResources[cursor][m_directionFrame]);
	}
	// OpenCNC (R10.1): what Red Alert 3 mode found
	if (TheGlobalData->m_ra3Only)
	{
		Int wanted = 0, loaded = 0;
		for (Int cursor = FIRST_CURSOR; cursor < Mouse::getCursorCount(); cursor++)
			for (Int direction = 0; direction < m_cursorInfo[cursor].numDirections; direction++)
				if (!m_cursorInfo[cursor].textureName.isEmpty())
				{
					++wanted;
					loaded += cursorResources[cursor][direction] != nullptr;
				}
		fprintf(stderr, "[ra3game] cursors: %d of %d loaded\n", loaded, wanted);
	}
}

//-------------------------------------------------------------------------------------------------
/** Super basic simplistic cursor */
//-------------------------------------------------------------------------------------------------
void Win32Mouse::setCursor( MouseCursor cursor )
{
	// OpenCNC (R10.2): the interface's command mode shows its own cursor
	if (getCursorOverride() != INVALID_MOUSE_CURSOR && cursor != NONE)
		cursor = getCursorOverride();

	// extend
	Mouse::setCursor( cursor );

	if (m_lostFocus)
		return;	//stop messing with mouse cursor if we don't have focus.

	if (cursor == NONE || !m_visible)
		SetCursor( nullptr );
	else
	{
		HCURSOR hcur = cursorResources[cursor][m_directionFrame];
		if (!hcur)
			hcur = cursorResources[cursor][0];
		if (!hcur && cursor != ARROW)
			hcur = cursorResources[ARROW][0];
		if (!hcur && cursor != NORMAL)
			hcur = cursorResources[NORMAL][0];
		if (!hcur)
			hcur = LoadCursor(nullptr, IDC_ARROW);
		SetCursor(hcur);
	}

	// OpenCNC (R10.1): GGC_CURSOR_LOG=1: each change of the cursor, and whether Windows shows ours
	static const Bool s_log = getenv("GGC_CURSOR_LOG") != nullptr;
	if (s_log && cursor != m_currentWin32Cursor)
		fprintf(stderr, "[cursor] %d %s (%s)\n", (Int)cursor, m_cursorInfo[cursor].textureName.str(),
		        cursor == NONE || !m_visible ? "hidden"
		        : GetCursor() && GetCursor() == cursorResources[cursor][m_directionFrame] ? "shown" : "not loaded");

	// save current cursor
	m_currentWin32Cursor=m_currentCursor = cursor;

}

//-------------------------------------------------------------------------------------------------
/** Capture the mouse to our application */
//-------------------------------------------------------------------------------------------------
void Win32Mouse::capture()
{

	RECT rect;
	::GetClientRect(ApplicationHWnd, &rect);

	POINT leftTop;
	leftTop.x = rect.left;
	leftTop.y = rect.top;

	POINT rightBottom;
	rightBottom.x = rect.right;
	rightBottom.y = rect.bottom;

	::ClientToScreen(ApplicationHWnd, &leftTop);
	::ClientToScreen(ApplicationHWnd, &rightBottom);

	rect.left = leftTop.x;
	rect.top = leftTop.y;
	rect.right = rightBottom.x;
	rect.bottom = rightBottom.y;

	if (::ClipCursor(&rect))
	{
		onCursorCaptured(true);
	}

}

//-------------------------------------------------------------------------------------------------
/** Release the mouse capture for our app window */
//-------------------------------------------------------------------------------------------------
void Win32Mouse::releaseCapture()
{

	if (::ClipCursor(nullptr))
	{
		onCursorCaptured(false);
	}

}
