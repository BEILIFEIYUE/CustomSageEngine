// CustomSageEngine test launcher.
//
// A small native Win32 program for testers: pick the game (Red Alert 3, Uprising, Zero Hour, C&C 3, Kane's Wrath,
// C&C 4), point it at the original game's folder, press Start. It then runs bin\customsageengine.exe with the right
// working folder and arguments. Nothing is unpacked, downloaded or installed, and it never asks for administrator
// rights; the only things it writes are launcher.ini, the logs folder, and (Zero Hour only, when the folder of the
// original Generals differs from what the registry says) one value under HKEY_CURRENT_USER.
//
// Layout it expects (made by scripts/win64/pack-launcher.bat):
//   CustomSageEngine-Launcher.exe      this program
//   bin\customsageengine.exe        the game and its DLLs
//   RA3Base\                  CustomSageEngine's own base data for the SAGE games (the -setCwd folder)
//
// "All switches on": the engine's new behaviours are on unless a CSE_*_OLD environment variable turns one back
// (Common/LogicSwitch.h). With the box ticked (the default) the launcher removes every such variable, and
// CSE_RULES_OFF / CSE_RULES_ON / CSE_NEW_GAME_RULES, from the game's environment, so a tester's machine cannot
// silently run an old behaviour.
//
// Build: scripts/win64/pack-launcher.bat (cl /utf-8 /MT; version_gen.h is generated there).

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <cstdio>
#include <cwchar>
#include <string>
#include <vector>

#include "version_gen.h"

#define OCN_W2(x) L##x
#define OCN_W(x) OCN_W2(x)

namespace
{

enum GameKind { KIND_RA3, KIND_SAGE, KIND_ZEROHOUR };

struct Game
{
	const wchar_t *key;		// name in launcher.ini and in log file names
	const wchar_t *name;	// shown in the list
	const wchar_t *skuPrefix;	// <prefix>*.SkuDef in the game's folder (the SAGE games)
	GameKind kind;
};

const Game GAMES[] = {
	{ L"ra3", L"红色警戒 3", L"RA3_", KIND_RA3 },
	{ L"ra3ep1", L"红色警戒 3：起义时刻", L"RA3EP1_", KIND_SAGE },
	{ L"zh", L"将军：绝命时刻", nullptr, KIND_ZEROHOUR },
	{ L"cnc3", L"命令与征服 3：泰伯利亚战争（实验）", L"CNC3_", KIND_SAGE },
	{ L"cnc3ep1", L"命令与征服 3：凯恩之怒（实验）", L"CNC3EP1_", KIND_SAGE },
	{ L"cnc4", L"命令与征服 4：泰伯利亚黄昏（实验）", L"CNC4_", KIND_SAGE },
};
const int GAME_COUNT = (int)(sizeof(GAMES) / sizeof(GAMES[0]));
const wchar_t *const GENERALS_KEY = L"generals";	// launcher.ini: the original Generals' folder (Zero Hour needs it)

const wchar_t *const RESOLUTIONS[] = { L"游戏默认", L"1280 x 720", L"1600 x 900", L"1920 x 1080", L"2560 x 1440", L"3840 x 2160" };
const int RESOLUTION_COUNT = (int)(sizeof(RESOLUTIONS) / sizeof(RESOLUTIONS[0]));

/// the resolution of a first start: 1600 x 900, or 1280 x 720 on a screen a window of that size does not fit in (the game's own
/// default is 800 x 600)
int defaultResolution()
{
	return GetSystemMetrics(SM_CXSCREEN) > 1600 && GetSystemMetrics(SM_CYSCREEN) > 900 ? 2 : 1;
}

enum
{
	ID_GAME = 100, ID_PATH, ID_BROWSE, ID_GENERALS, ID_BROWSE_GENERALS, ID_HINT, ID_WINDOWED, ID_RESOLUTION,
	ID_SWITCHES, ID_LOG, ID_EXTRA, ID_START, ID_QUIT, ID_GENERALS_LABEL
};

HWND g_window, g_game, g_path, g_generals, g_generalsLabel, g_browseGenerals, g_hint, g_windowed, g_resolution;
HWND g_switches, g_log, g_extra, g_start;
HFONT g_font, g_titleFont;
int g_dpi = 96;
int g_current = 0;						// the game the path box shows
std::wstring g_paths[GAME_COUNT];
std::wstring g_rootDir;					// the launcher's folder, no trailing backslash
std::wstring g_dataDir;					// where launcher.ini and logs go: the root, or %LOCALAPPDATA%\CustomSageEngine
std::wstring g_iniFile;

// ---------------------------------------------------------------------------------------------------------------
// small helpers

int px(int v) { return MulDiv(v, g_dpi, 96); }

bool fileExists(const std::wstring &p)
{
	const DWORD a = GetFileAttributesW(p.c_str());
	return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool dirExists(const std::wstring &p)
{
	const DWORD a = GetFileAttributesW(p.c_str());
	return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

bool anyFile(const std::wstring &pattern)
{
	WIN32_FIND_DATAW fd;
	const HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE)
		return false;
	FindClose(h);
	return true;
}

/// a folder as typed or pasted: no quotes, no spaces around it, no trailing backslashes (but "C:\" stays)
std::wstring cleanDir(std::wstring s)
{
	size_t a = 0, b = s.size();
	while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'"'))
		++a;
	while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'"'))
		--b;
	s = s.substr(a, b - a);
	for (wchar_t &c : s)
		if (c == L'/')
			c = L'\\';
	while (s.size() > 3 && s.back() == L'\\')
		s.pop_back();
	return s;
}

std::wstring textOf(HWND w)
{
	const int n = GetWindowTextLengthW(w);
	std::wstring s((size_t)n + 1, L'\0');
	GetWindowTextW(w, &s[0], n + 1);
	s.resize((size_t)n);
	return s;
}

bool checked(HWND w) { return SendMessageW(w, BM_GETCHECK, 0, 0) == BST_CHECKED; }

/// the game reads its command line as ANSI text: a folder with characters outside the system code page cannot reach it
bool fitsAnsi(const std::wstring &s)
{
	BOOL lost = FALSE;
	WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, s.c_str(), -1, nullptr, 0, nullptr, &lost);
	return !lost;
}

std::string utf8(const std::wstring &s)
{
	if (s.empty())
		return std::string();
	const int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
	std::string out((size_t)n, '\0');
	WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], n, nullptr, nullptr);
	return out;
}

std::wstring versionLine()
{
	std::wstring v = L"版本 " OCN_W(CSE_VER_STR) L"  ·  构建 " OCN_W(OCN_BUILD_STR) L"  ·  提交 " OCN_W(OCN_COMMIT) L"  ·  " OCN_W(OCN_DATE);
	return v;
}

// ---------------------------------------------------------------------------------------------------------------
// registry (the 32-bit view: that is where the original installers wrote, and where the engine looks)

std::wstring regString(HKEY root, const wchar_t *path, const wchar_t *value)
{
	HKEY key;
	if (RegOpenKeyExW(root, path, 0, KEY_READ | KEY_WOW64_32KEY, &key) != ERROR_SUCCESS)
		return std::wstring();
	wchar_t buffer[1024];
	DWORD size = sizeof(buffer) - sizeof(wchar_t), type = 0;
	std::wstring out;
	if (RegQueryValueExW(key, value, nullptr, &type, (BYTE *)buffer, &size) == ERROR_SUCCESS && type == REG_SZ)
	{
		buffer[size / sizeof(wchar_t)] = L'\0';
		out = buffer;
	}
	RegCloseKey(key);
	return out;
}

const wchar_t *const REG_GENERALS = L"SOFTWARE\\Electronic Arts\\EA Games\\Generals";
const wchar_t *const REG_ZEROHOUR = L"SOFTWARE\\Electronic Arts\\EA Games\\Command and Conquer Generals Zero Hour";
const wchar_t *const REG_RA3 = L"SOFTWARE\\Electronic Arts\\Electronic Arts\\Red Alert 3";

/// what the engine will find: the current user's value first, then the machine's
std::wstring regEither(const wchar_t *path, const wchar_t *value)
{
	std::wstring s = regString(HKEY_CURRENT_USER, path, value);
	if (s.empty())
		s = regString(HKEY_LOCAL_MACHINE, path, value);
	return s;
}

bool setUserInstallPath(const wchar_t *path, const std::wstring &dir)
{
	HKEY key;
	if (RegCreateKeyExW(HKEY_CURRENT_USER, path, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_WRITE | KEY_WOW64_32KEY, nullptr,
			&key, nullptr) != ERROR_SUCCESS)
		return false;
	const std::wstring v = dir + L"\\";	// the installers wrote it with the trailing backslash
	const LSTATUS r = RegSetValueExW(key, L"InstallPath", 0, REG_SZ, (const BYTE *)v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t)));
	RegCloseKey(key);
	return r == ERROR_SUCCESS;
}

// ---------------------------------------------------------------------------------------------------------------
// settings (launcher.ini, UTF-16 so any folder name survives)

void chooseDataDir()
{
	wchar_t exe[MAX_PATH * 4];
	GetModuleFileNameW(nullptr, exe, (DWORD)(sizeof(exe) / sizeof(exe[0])));
	g_rootDir = exe;
	g_rootDir.erase(g_rootDir.find_last_of(L'\\'));

	// beside the launcher when that folder can be written, else the user's local application data
	g_dataDir = g_rootDir;
	const std::wstring probe = g_rootDir + L"\\launcher.ini";
	HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE)
	{
		wchar_t local[MAX_PATH];
		if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, local)))
		{
			g_dataDir = std::wstring(local) + L"\\CustomSageEngine";
			CreateDirectoryW(g_dataDir.c_str(), nullptr);
		}
		h = CreateFileW((g_dataDir + L"\\launcher.ini").c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
			FILE_ATTRIBUTE_NORMAL, nullptr);
	}
	g_iniFile = g_dataDir + L"\\launcher.ini";
	if (h != INVALID_HANDLE_VALUE)
	{
		LARGE_INTEGER size;
		if (GetFileSizeEx(h, &size) && size.QuadPart == 0)
		{
			const WORD bom = 0xFEFF;	// a new file: start it as UTF-16
			DWORD written;
			WriteFile(h, &bom, sizeof(bom), &written, nullptr);
		}
		CloseHandle(h);
	}
}

std::wstring iniGet(const wchar_t *section, const wchar_t *key, const wchar_t *fallback)
{
	wchar_t buffer[2048];
	GetPrivateProfileStringW(section, key, fallback, buffer, (DWORD)(sizeof(buffer) / sizeof(buffer[0])), g_iniFile.c_str());
	return buffer;
}

void iniSet(const wchar_t *section, const wchar_t *key, const std::wstring &value)
{
	// quoted, so leading and trailing spaces and quotes inside come back as written
	WritePrivateProfileStringW(section, key, (L"\"" + value + L"\"").c_str(), g_iniFile.c_str());
}

std::wstring g_generalsDir;

void loadSettings()
{
	for (int i = 0; i < GAME_COUNT; ++i)
		g_paths[i] = cleanDir(iniGet(L"paths", GAMES[i].key, L""));
	g_generalsDir = cleanDir(iniGet(L"paths", GENERALS_KEY, L""));

	// first run: what the original installers left in the registry
	if (g_paths[0].empty())
		g_paths[0] = cleanDir(regString(HKEY_LOCAL_MACHINE, REG_RA3, L"Install Dir"));
	if (g_paths[2].empty())
		g_paths[2] = cleanDir(regEither(REG_ZEROHOUR, L"InstallPath"));
	if (g_generalsDir.empty())
		g_generalsDir = cleanDir(regEither(REG_GENERALS, L"InstallPath"));

	const std::wstring game = iniGet(L"options", L"game", GAMES[0].key);
	g_current = 0;	// Red Alert 3 unless the tester chose another last time
	for (int i = 0; i < GAME_COUNT; ++i)
		if (game == GAMES[i].key)
			g_current = i;
}

void saveSettings()
{
	g_paths[g_current] = cleanDir(textOf(g_path));
	g_generalsDir = cleanDir(textOf(g_generals));
	for (int i = 0; i < GAME_COUNT; ++i)
		iniSet(L"paths", GAMES[i].key, g_paths[i]);
	iniSet(L"paths", GENERALS_KEY, g_generalsDir);
	iniSet(L"options", L"game", GAMES[g_current].key);
	iniSet(L"options", L"windowed", checked(g_windowed) ? L"1" : L"0");
	iniSet(L"options", L"resolution", std::to_wstring((int)SendMessageW(g_resolution, CB_GETCURSEL, 0, 0)));
	iniSet(L"options", L"all_switches_on", checked(g_switches) ? L"1" : L"0");
	iniSet(L"options", L"log", checked(g_log) ? L"1" : L"0");
	iniSet(L"options", L"extra", textOf(g_extra));
}

// ---------------------------------------------------------------------------------------------------------------
// checks

/// empty when the folder is the chosen game's; else what is wrong, for the tester
std::wstring checkGameDir(const Game &game, const std::wstring &dir)
{
	if (dir.empty())
		return L"请先填写游戏目录（原版游戏的安装文件夹）。";
	if (!dirExists(dir))
		return L"找不到这个文件夹：" + dir;
	if (game.kind == KIND_ZEROHOUR)
	{
		if (!fileExists(dir + L"\\INIZH.big"))
			return L"这个文件夹里没有 INIZH.big，不是绝命时刻的安装目录。";
	}
	else if (!anyFile(dir + L"\\" + game.skuPrefix + L"*.SkuDef"))
		return std::wstring(L"这个文件夹里没有 ") + game.skuPrefix + L"*.SkuDef，不是所选游戏的安装目录。";
	if (!fitsAnsi(dir))
		return L"目录名里有当前系统语言显示不了的字符，游戏读不到。请把游戏放到只含英文或本机语言文字的路径下。";
	return std::wstring();
}

std::wstring checkGeneralsDir(const std::wstring &dir)
{
	if (dir.empty())
		return L"绝命时刻还要用原版《将军》的数据，请填写将军原版目录。";
	if (!dirExists(dir) || !anyFile(dir + L"\\*.big"))
		return L"将军原版目录里没有 .big 文件：" + dir;
	if (fileExists(dir + L"\\INIZH.big"))
		return L"“将军原版目录”填的是绝命时刻的目录，请改成原版《将军》的目录。";
	if (!fitsAnsi(dir))
		return L"将军原版目录的名字里有当前系统语言显示不了的字符。";
	return std::wstring();
}

void refreshHint()
{
	const Game &game = GAMES[g_current];
	const bool zeroHour = game.kind == KIND_ZEROHOUR;
	EnableWindow(g_generals, zeroHour);
	EnableWindow(g_generalsLabel, zeroHour);
	EnableWindow(g_browseGenerals, zeroHour);

	std::wstring problem = checkGameDir(game, cleanDir(textOf(g_path)));
	if (problem.empty() && zeroHour)
		problem = checkGeneralsDir(cleanDir(textOf(g_generals)));
	if (problem.empty())
	{
		if (zeroHour)
			problem = L"目录正确，可以启动。";
		else if (game.kind == KIND_RA3 || wcscmp(game.key, L"ra3ep1") == 0)
			problem = L"目录正确，可以启动。游戏只读取这个目录，不会改动里面的文件。";
		else
			problem = L"目录正确。这个游戏目前是实验内容：资源能读、部分单位能玩。";
	}
	SetWindowTextW(g_hint, problem.c_str());
}

// ---------------------------------------------------------------------------------------------------------------
// starting the game

/// the launcher's environment without the variables that turn a new behaviour off; `removed` gets their names
std::vector<wchar_t> switchesOnEnvironment(std::wstring &removed)
{
	std::vector<wchar_t> block;
	wchar_t *const all = GetEnvironmentStringsW();
	for (const wchar_t *p = all; p && *p; p += wcslen(p) + 1)
	{
		const wchar_t *eq = wcschr(p + 1, L'=');	// (+1: the "=C:=..." entries start with '=')
		std::wstring name = eq ? std::wstring(p, eq) : std::wstring(p);
		for (wchar_t &c : name)
			c = (wchar_t)towupper(c);
		const bool ours = name.compare(0, 4, L"CSE_") == 0 || name.compare(0, 4, L"RA3_") == 0 || name.compare(0, 8, L"CSE_") == 0;
		const bool old = name.size() > 4 && name.compare(name.size() - 4, 4, L"_OLD") == 0;
		const bool rules = name == L"CSE_RULES_OFF" || name == L"CSE_RULES_ON" || name == L"CSE_NEW_GAME_RULES";
		if ((ours && old) || rules)
		{
			removed += removed.empty() ? L"" : L" ";
			removed += name;
			continue;
		}
		block.insert(block.end(), p, p + wcslen(p) + 1);
	}
	if (all)
		FreeEnvironmentStringsW(all);
	block.push_back(L'\0');
	return block;
}

void fail(const std::wstring &text)
{
	MessageBoxW(g_window, text.c_str(), L"CustomSageEngine 启动器", MB_OK | MB_ICONWARNING);
}

void startGame()
{
	saveSettings();
	const Game &game = GAMES[g_current];
	const std::wstring gameDir = g_paths[g_current];

	std::wstring problem = checkGameDir(game, gameDir);
	if (problem.empty() && game.kind == KIND_ZEROHOUR)
		problem = checkGeneralsDir(g_generalsDir);
	if (!problem.empty())
	{
		fail(problem);
		return;
	}

	const std::wstring binDir = g_rootDir + L"\\bin";
	const std::wstring exe = binDir + L"\\customsageengine.exe";
	const std::wstring baseDir = g_rootDir + L"\\RA3Base";
	if (!fileExists(exe))
	{
		fail(L"找不到游戏程序：\n" + exe + L"\n\n请把整个压缩包解压到同一个文件夹里，不要只拿出启动器。");
		return;
	}
	if (game.kind != KIND_ZEROHOUR && !dirExists(baseDir + L"\\Data"))
	{
		fail(L"找不到基础数据：\n" + baseDir + L"\n\n请把整个压缩包解压到同一个文件夹里。");
		return;
	}
	if (!fitsAnsi(g_rootDir))
	{
		fail(L"启动器所在的路径里有当前系统语言显示不了的字符，游戏读不到：\n" + g_rootDir + L"\n\n请把整个文件夹挪到只含英文的路径下。");
		return;
	}

	// Zero Hour also loads the original Generals' archives, from the folder the registry names
	if (game.kind == KIND_ZEROHOUR)
	{
		const std::wstring now = cleanDir(regEither(REG_GENERALS, L"InstallPath"));
		if (_wcsicmp(now.c_str(), g_generalsDir.c_str()) != 0 && !setUserInstallPath(REG_GENERALS, g_generalsDir))
		{
			fail(L"没能把将军原版目录记到注册表（当前用户）。游戏会找不到《将军》的数据。");
			return;
		}
	}

	std::wstring cmd = L"\"" + exe + L"\"";
	std::wstring cwd;
	if (game.kind == KIND_ZEROHOUR)
	{
		cmd += L" -useCwd";	// (the engine otherwise moves to the program's folder, where there are no .big files)
		cwd = gameDir;
	}
	else
	{
		cmd += L" -setCwd \"" + baseDir + L"\"";
		cmd += (game.kind == KIND_RA3 ? L" -ra3game \"" : L" -cncgame \"") + gameDir + L"\"";
		cwd = binDir;
	}
	if (checked(g_windowed))
		cmd += L" -win";
	const int res = (int)SendMessageW(g_resolution, CB_GETCURSEL, 0, 0);
	int width = 0, height = 0;
	if (res > 0 && res < RESOLUTION_COUNT && swscanf_s(RESOLUTIONS[res], L"%d x %d", &width, &height) == 2)
		cmd += L" -xres " + std::to_wstring(width) + L" -yres " + std::to_wstring(height);
	const std::wstring extra = textOf(g_extra);
	if (!extra.empty())
		cmd += L" " + extra;

	std::wstring removed;
	std::vector<wchar_t> environment;
	const bool allOn = checked(g_switches);
	if (allOn)
		environment = switchesOnEnvironment(removed);

	// the game's own diagnostics (standard output and error) go to a log the tester can send back
	STARTUPINFOW si = {};
	si.cb = sizeof(si);
	HANDLE log = INVALID_HANDLE_VALUE;
	std::wstring logFile;
	if (checked(g_log))
	{
		const std::wstring logDir = g_dataDir + L"\\logs";
		CreateDirectoryW(logDir.c_str(), nullptr);
		SYSTEMTIME t;
		GetLocalTime(&t);
		wchar_t stamp[64];
		swprintf_s(stamp, L"%04d%02d%02d_%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
		logFile = logDir + L"\\" + game.key + L"_" + stamp + L".log";
		SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
		log = CreateFileW(logFile.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS,
			FILE_ATTRIBUTE_NORMAL, nullptr);
		if (log != INVALID_HANDLE_VALUE)
		{
			std::wstring head = L"[launcher] CustomSageEngine " OCN_W(CSE_VER_STR) L" build " OCN_W(OCN_BUILD_STR) L" commit " OCN_W(OCN_COMMIT) L" " OCN_W(OCN_DATE) L"\r\n";
			head += L"[launcher] " + cmd + L"\r\n";
			head += L"[launcher] working folder: " + cwd + L"\r\n";
			head += allOn ? (L"[launcher] all switches on; removed from the environment: " + (removed.empty() ? std::wstring(L"(none set)") : removed) + L"\r\n")
				: std::wstring(L"[launcher] switches: the environment as it is\r\n");
			const std::string bytes = utf8(head);
			DWORD written;
			WriteFile(log, bytes.data(), (DWORD)bytes.size(), &written, nullptr);
			si.dwFlags |= STARTF_USESTDHANDLES;
			si.hStdOutput = log;
			si.hStdError = log;
			si.hStdInput = nullptr;
		}
	}

	std::vector<wchar_t> cmdBuffer(cmd.begin(), cmd.end());
	cmdBuffer.push_back(L'\0');
	PROCESS_INFORMATION pi = {};
	SetWindowTextW(g_start, L"正在启动…");
	EnableWindow(g_start, FALSE);
	const BOOL ok = CreateProcessW(exe.c_str(), cmdBuffer.data(), nullptr, nullptr, log != INVALID_HANDLE_VALUE,
		CREATE_UNICODE_ENVIRONMENT, allOn ? environment.data() : nullptr, cwd.c_str(), &si, &pi);
	const DWORD error = GetLastError();
	if (log != INVALID_HANDLE_VALUE)
		CloseHandle(log);
	if (!ok)
	{
		SetWindowTextW(g_start, L"启动游戏");
		EnableWindow(g_start, TRUE);
		fail(L"游戏程序没能启动（错误 " + std::to_wstring(error) + L"）：\n" + exe);
		return;
	}

	// gone again within a few seconds: tell the tester instead of leaving them with nothing on the screen
	const DWORD wait = WaitForSingleObject(pi.hProcess, 4000);
	DWORD code = 0;
	GetExitCodeProcess(pi.hProcess, &code);
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	if (wait == WAIT_OBJECT_0 && code != 0)
	{
		SetWindowTextW(g_start, L"启动游戏");
		EnableWindow(g_start, TRUE);
		if (code == 0x564B0001)		// (the game has said why itself: VULKAN_FAILURE_EXIT_CODE, VulkanFailure.h)
			return;
		wchar_t hex[32];
		swprintf_s(hex, L"0x%08lX", code);
		std::wstring text = std::wstring(L"游戏刚启动就退出了（退出码 ") + hex + L"）。\n\n常见原因：显卡或驱动不支持 Vulkan 1.3；游戏目录不完整或补丁不全。";
		if (!logFile.empty())
			text += L"\n\n反馈时请附上日志：\n" + logFile;
		fail(text);
		return;
	}
	DestroyWindow(g_window);
}

// ---------------------------------------------------------------------------------------------------------------
// the window

void browse(HWND edit)
{
	IFileOpenDialog *dialog = nullptr;
	if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
		return;
	DWORD options = 0;
	dialog->GetOptions(&options);
	dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
	dialog->SetTitle(L"选择原版游戏的安装文件夹");
	const std::wstring now = cleanDir(textOf(edit));
	if (dirExists(now))
	{
		IShellItem *start = nullptr;
		if (SUCCEEDED(SHCreateItemFromParsingName(now.c_str(), nullptr, IID_PPV_ARGS(&start))))
		{
			dialog->SetFolder(start);
			start->Release();
		}
	}
	if (SUCCEEDED(dialog->Show(g_window)))
	{
		IShellItem *item = nullptr;
		if (SUCCEEDED(dialog->GetResult(&item)))
		{
			PWSTR path = nullptr;
			if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
			{
				SetWindowTextW(edit, cleanDir(path).c_str());
				CoTaskMemFree(path);
			}
			item->Release();
		}
	}
	dialog->Release();
	refreshHint();
}

HWND make(const wchar_t *cls, const wchar_t *text, DWORD style, int x, int y, int w, int h, int id, DWORD exStyle = 0)
{
	const HWND c = CreateWindowExW(exStyle, cls, text, WS_CHILD | WS_VISIBLE | style, px(x), px(y), px(w), px(h), g_window,
		(HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
	SendMessageW(c, WM_SETFONT, (WPARAM)g_font, TRUE);
	return c;
}

const int CLIENT_W = 600, CLIENT_H = 424;

void createControls()
{
	NONCLIENTMETRICSW metrics = {};
	metrics.cbSize = sizeof(metrics);
	SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
	g_font = CreateFontIndirectW(&metrics.lfMessageFont);
	LOGFONTW big = metrics.lfMessageFont;
	big.lfHeight = big.lfHeight * 3 / 2;
	big.lfWeight = FW_SEMIBOLD;
	g_titleFont = CreateFontIndirectW(&big);

	const int L = 18, X = 122, W = CLIENT_W - X - 18, B = 84;
	const HWND title = make(L"STATIC", L"CustomSageEngine 测试启动器", SS_LEFT, L, 14, CLIENT_W - 2 * L, 28, -1);
	SendMessageW(title, WM_SETFONT, (WPARAM)g_titleFont, TRUE);
	make(L"STATIC", versionLine().c_str(), SS_LEFT, L, 46, CLIENT_W - 2 * L, 20, -1);

	make(L"STATIC", L"游戏内容", SS_LEFT, L, 84, 100, 20, -1);
	g_game = make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, X, 80, W, 240, ID_GAME);
	for (int i = 0; i < GAME_COUNT; ++i)
		SendMessageW(g_game, CB_ADDSTRING, 0, (LPARAM)GAMES[i].name);

	make(L"STATIC", L"游戏目录", SS_LEFT, L, 120, 100, 20, -1);
	g_path = make(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, X, 116, W - B - 8, 24, ID_PATH, WS_EX_CLIENTEDGE);
	make(L"BUTTON", L"浏览…", BS_PUSHBUTTON | WS_TABSTOP, X + W - B, 115, B, 26, ID_BROWSE);

	g_generalsLabel = make(L"STATIC", L"将军原版目录", SS_LEFT, L, 154, 100, 20, ID_GENERALS_LABEL);
	g_generals = make(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, X, 150, W - B - 8, 24, ID_GENERALS, WS_EX_CLIENTEDGE);
	g_browseGenerals = make(L"BUTTON", L"浏览…", BS_PUSHBUTTON | WS_TABSTOP, X + W - B, 149, B, 26, ID_BROWSE_GENERALS);

	g_hint = make(L"STATIC", L"", SS_LEFT, X, 182, W, 40, ID_HINT);

	g_windowed = make(L"BUTTON", L"窗口模式", BS_AUTOCHECKBOX | WS_TABSTOP, X, 230, 110, 22, ID_WINDOWED);
	make(L"STATIC", L"分辨率", SS_LEFT, X + 130, 233, 56, 20, -1);
	g_resolution = make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, X + 190, 229, 160, 200, ID_RESOLUTION);
	for (int i = 0; i < RESOLUTION_COUNT; ++i)
		SendMessageW(g_resolution, CB_ADDSTRING, 0, (LPARAM)RESOLUTIONS[i]);

	g_switches = make(L"BUTTON", L"新做法开关全部打开（默认；取消后沿用本机已设的 CSE_*_OLD 环境变量）", BS_AUTOCHECKBOX | WS_TABSTOP,
		X, 264, W, 22, ID_SWITCHES);
	g_log = make(L"BUTTON", L"保存运行日志到 logs 文件夹（反馈问题时请附上）", BS_AUTOCHECKBOX | WS_TABSTOP, X, 290, W, 22, ID_LOG);

	make(L"STATIC", L"附加参数", SS_LEFT, L, 328, 100, 20, -1);
	g_extra = make(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, X, 324, W, 24, ID_EXTRA, WS_EX_CLIENTEDGE);
	SendMessageW(g_extra, EM_SETCUEBANNER, FALSE, (LPARAM)L"一般留空；开发者让加参数时填在这里");

	g_start = make(L"BUTTON", L"启动游戏", BS_DEFPUSHBUTTON | WS_TABSTOP, CLIENT_W - 18 - 96 - 10 - 130, 372, 130, 34, ID_START);
	make(L"BUTTON", L"退出", BS_PUSHBUTTON | WS_TABSTOP, CLIENT_W - 18 - 96, 372, 96, 34, ID_QUIT);

	// the saved choices
	SendMessageW(g_game, CB_SETCURSEL, (WPARAM)g_current, 0);
	SetWindowTextW(g_path, g_paths[g_current].c_str());
	SetWindowTextW(g_generals, g_generalsDir.c_str());
	SendMessageW(g_windowed, BM_SETCHECK, iniGet(L"options", L"windowed", L"1") == L"0" ? BST_UNCHECKED : BST_CHECKED, 0);
	int res = _wtoi(iniGet(L"options", L"resolution", std::to_wstring(defaultResolution()).c_str()).c_str());
	if (res < 0 || res >= RESOLUTION_COUNT)
		res = defaultResolution();
	SendMessageW(g_resolution, CB_SETCURSEL, (WPARAM)res, 0);
	SendMessageW(g_switches, BM_SETCHECK, iniGet(L"options", L"all_switches_on", L"1") == L"0" ? BST_UNCHECKED : BST_CHECKED, 0);
	SendMessageW(g_log, BM_SETCHECK, iniGet(L"options", L"log", L"1") == L"0" ? BST_UNCHECKED : BST_CHECKED, 0);
	SetWindowTextW(g_extra, iniGet(L"options", L"extra", L"").c_str());
	refreshHint();
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
	switch (message)
	{
	case WM_COMMAND:
		switch (LOWORD(wParam))
		{
		case ID_GAME:
			if (HIWORD(wParam) == CBN_SELCHANGE)
			{
				g_paths[g_current] = cleanDir(textOf(g_path));
				g_current = (int)SendMessageW(g_game, CB_GETCURSEL, 0, 0);
				if (g_current < 0 || g_current >= GAME_COUNT)
					g_current = 0;
				SetWindowTextW(g_path, g_paths[g_current].c_str());
				refreshHint();
			}
			return 0;
		case ID_PATH:
		case ID_GENERALS:
			if (HIWORD(wParam) == EN_CHANGE && g_hint)
				refreshHint();
			return 0;
		case ID_BROWSE:
			browse(g_path);
			return 0;
		case ID_BROWSE_GENERALS:
			browse(g_generals);
			return 0;
		case ID_START:
		case IDOK:
			startGame();
			return 0;
		case ID_QUIT:
		case IDCANCEL:
			SendMessageW(window, WM_CLOSE, 0, 0);
			return 0;
		}
		break;
	case WM_CTLCOLORSTATIC:
		SetBkMode((HDC)wParam, TRANSPARENT);
		return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
	case WM_CLOSE:
		saveSettings();
		DestroyWindow(window);
		return 0;
	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;
	}
	return DefWindowProcW(window, message, wParam, lParam);
}

}	// namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show)
{
	CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	INITCOMMONCONTROLSEX controls = { sizeof(controls), ICC_STANDARD_CLASSES };
	InitCommonControlsEx(&controls);

	chooseDataDir();
	loadSettings();

	const HDC screen = GetDC(nullptr);
	g_dpi = GetDeviceCaps(screen, LOGPIXELSY);
	ReleaseDC(nullptr, screen);

	WNDCLASSEXW wc = {};
	wc.cbSize = sizeof(wc);
	wc.lpfnWndProc = windowProc;
	wc.hInstance = instance;
	wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
	wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
	wc.lpszClassName = L"CustomSageLauncher";
	RegisterClassExW(&wc);

	const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
	RECT r = { 0, 0, px(CLIENT_W), px(CLIENT_H) };
	AdjustWindowRectEx(&r, style, FALSE, 0);
	const int w = r.right - r.left, h = r.bottom - r.top;
	g_window = CreateWindowExW(0, wc.lpszClassName, L"CustomSageEngine 启动器 " OCN_W(CSE_VER_STR), style,
		(GetSystemMetrics(SM_CXSCREEN) - w) / 2, (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h, nullptr, nullptr, instance, nullptr);
	if (!g_window)
		return 1;
	createControls();
	ShowWindow(g_window, show);
	UpdateWindow(g_window);
	SetFocus(g_start);

	MSG msg;
	while (GetMessageW(&msg, nullptr, 0, 0) > 0)
	{
		if (!IsDialogMessageW(g_window, &msg))
		{
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}
	}
	CoUninitialize();
	return 0;
}
