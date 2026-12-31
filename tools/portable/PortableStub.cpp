// CustomSageEngine portable launcher (the single exe put into the Red Alert 3 folder).
//
// Double-clicked in a Red Alert 3 installation folder it:
//   1. lists the *.SkuDef files next to itself; with more than one it shows a dialog and starts the one picked
//      (with a single one it starts that one without asking);
//   2. unpacks the game exe, its DLLs (FFmpeg, the VC++ runtime) and RA3Base from the payload appended to this
//      exe into %LOCALAPPDATA%\CustomSageEngine\portable\<id>\ (once per build; a younger copy reuses it);
//   3. starts the game there with -setCwd <RA3Base> -ra3game <this folder> -ra3skudef <the chosen .skudef>.
//
// The payload is made by scripts/win64/pack-portable.bat (tools/portable/pack_payload.py):
//   [entries, each zlib compressed or stored] + footer { "CSEPORT1", offset, size, id }
//
// Build: scripts/win64/pack-portable.bat (cl /utf-8 /MT; version_gen.h is generated there).

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <string>
#include <vector>

// stbi_zlib_decode_malloc (public domain / MIT, stb_image.h) unpacks the payload's zlib streams.
#pragma warning(push, 0)
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#pragma warning(pop)

#include "version_gen.h"

#define CSE_W2(x) L##x
#define CSE_W(x) CSE_W2(x)

namespace
{

const int IDI_STUB_ICON = 101;
const int ID_LIST = 1001;

struct Footer
{
	char magic[8];
	uint64_t offset;
	uint64_t size;
	char id[32];
};
static_assert(sizeof(Footer) == 56, "footer layout");

const char FOOTER_MAGIC[8] = {'C', 'S', 'E', 'P', 'O', 'R', 'T', '1'};
const char PAYLOAD_MAGIC[8] = {'C', 'S', 'E', 'P', 'A', 'K', '0', '1'};

// ---------------------------------------------------------------------------------------------------------------
// small helpers

bool fileExists(const std::wstring &p)
{
	const DWORD a = GetFileAttributesW(p.c_str());
	return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool fileSize(const std::wstring &p, uint64_t &size)
{
	WIN32_FILE_ATTRIBUTE_DATA data;
	if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &data) || (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
		return false;
	size = (static_cast<uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
	return true;
}

/// the game reads its command line and -setCwd as ANSI text: a path with characters outside the system code
/// page cannot reach it
bool fitsAnsi(const std::wstring &s)
{
	BOOL lost = FALSE;
	WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, s.c_str(), -1, nullptr, 0, nullptr, &lost);
	return !lost;
}

std::wstring modulePath()
{
	std::vector<wchar_t> buf(1024);
	for (;;)
	{
		const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
		if (n == 0)
			return std::wstring();
		if (n < buf.size() - 1)
			return std::wstring(buf.data(), n);
		buf.resize(buf.size() * 2);
		if (buf.size() > 65536)
			return std::wstring();
	}
}

std::wstring parentDir(const std::wstring &path)
{
	const size_t p = path.find_last_of(L"\\/");
	return p == std::wstring::npos ? std::wstring() : path.substr(0, p);
}

bool makeDirs(const std::wstring &path)
{
	std::wstring cur = path;
	for (wchar_t &c : cur)
		if (c == L'/')
			c = L'\\';
	if (cur.empty())
		return false;
	for (size_t i = 1; i < cur.size(); ++i)
	{
		if (cur[i] == L'\\' && !(i == 2 && cur[1] == L':'))
		{
			const std::wstring sub = cur.substr(0, i);
			if (!CreateDirectoryW(sub.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
				return false;
		}
	}
	if (!CreateDirectoryW(cur.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
		return false;
	return true;
}

void fail(const std::wstring &text)
{
	MessageBoxW(nullptr, text.c_str(), L"CustomSageEngine", MB_OK | MB_ICONWARNING);
}

std::wstring quoteArg(const std::wstring &s)
{
	if (s.empty())
		return L"\"\"";
	if (s.find_first_of(L" \t\n\v\"") == std::wstring::npos)
		return s;
	std::wstring out = L"\"";
	size_t backslashes = 0;
	for (const wchar_t c : s)
	{
		if (c == L'\\')
			++backslashes;
		else if (c == L'"')
		{
			out.append(backslashes * 2 + 1, L'\\');
			out += L'"';
			backslashes = 0;
		}
		else
		{
			out.append(backslashes, L'\\');
			backslashes = 0;
			out += c;
		}
	}
	out.append(backslashes * 2, L'\\');
	out += L'"';
	return out;
}

// ---------------------------------------------------------------------------------------------------------------
// the .skudef files of the game folder

struct SkuInfo
{
	std::wstring file;	// as on disk, e.g. RA3_chinese_t_1.12.SkuDef
	std::wstring group;	// lower case name before the version, e.g. ra3_chinese_t
	int major = 0;
	int minor = 0;
};

bool parseSkuName(const std::wstring &file, SkuInfo &out)
{
	std::wstring lower = file;
	for (wchar_t &c : lower)
		c = static_cast<wchar_t>(towlower(c));
	if (lower.size() <= 7 || lower.compare(lower.size() - 7, 7, L".skudef") != 0)
		return false;
	const std::wstring stem = lower.substr(0, lower.size() - 7);
	const size_t dot = stem.find_last_of(L'.');
	if (dot == std::wstring::npos)
		return false;
	const size_t us = stem.find_last_of(L'_', dot);
	if (us == std::wstring::npos || us == 0 || dot <= us + 1 || dot + 1 >= stem.size())
		return false;
	const std::wstring majs = stem.substr(us + 1, dot - us - 1);
	const std::wstring mins = stem.substr(dot + 1);
	if (majs.empty() || mins.empty())
		return false;
	for (const wchar_t c : majs)
		if (c < L'0' || c > L'9')
			return false;
	for (const wchar_t c : mins)
		if (c < L'0' || c > L'9')
			return false;
	out.file = file;
	out.group = stem.substr(0, us);
	out.major = static_cast<int>(wcstol(majs.c_str(), nullptr, 10));
	out.minor = static_cast<int>(wcstol(mins.c_str(), nullptr, 10));
	return true;
}

std::vector<SkuInfo> findSkuDefs(const std::wstring &dir)
{
	std::vector<SkuInfo> out;
	WIN32_FIND_DATAW fd;
	const std::wstring pattern = dir + L"\\*.SkuDef";
	HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE)
		return out;
	do
	{
		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			continue;
		const std::wstring name = fd.cFileName;
		if (name == L"." || name == L"..")
			continue;
		SkuInfo info;
		if (parseSkuName(name, info))
			out.push_back(info);
	} while (FindNextFileW(h, &fd));
	FindClose(h);
	std::sort(out.begin(), out.end(), [](const SkuInfo &a, const SkuInfo &b) {
		if (a.group != b.group)
			return a.group < b.group;
		if (a.major != b.major)
			return a.major > b.major;
		if (a.minor != b.minor)
			return a.minor > b.minor;
		return a.file < b.file;
	});
	return out;
}

/// the language the game's own launcher chose for this user ("english", "chinese_t"...), else english
std::wstring detectedLanguage()
{
	static const wchar_t *const KEYS[] = {
		L"Software\\Electronic Arts\\Electronic Arts\\Red Alert 3",
		L"Software\\Electronic Arts\\Electronic Arts\\Red Alert 3 Uprising"};
	static const DWORD VIEWS[] = {KEY_WOW64_32KEY, KEY_WOW64_64KEY};
	for (const wchar_t *key : KEYS)
		for (const DWORD view : VIEWS)
		{
			HKEY h = nullptr;
			if (RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ | view, &h) != ERROR_SUCCESS)
				continue;
			wchar_t buf[64] = {};
			DWORD size = sizeof(buf) - sizeof(wchar_t), type = 0;
			const LONG r = RegQueryValueExW(h, L"Language", nullptr, &type, reinterpret_cast<BYTE *>(buf), &size);
			RegCloseKey(h);
			if (r == ERROR_SUCCESS && type == REG_SZ && buf[0])
			{
				std::wstring s = buf;
				for (wchar_t &c : s)
					c = static_cast<wchar_t>(towlower(c));
				return s;
			}
		}
	return L"english";
}

int defaultIndex(const std::vector<SkuInfo> &skus, const std::wstring &language)
{
	const std::wstring want = L"ra3_" + language;
	for (size_t i = 0; i < skus.size(); ++i)
		if (skus[i].group == want)
			return static_cast<int>(i);
	for (size_t i = 0; i < skus.size(); ++i)
		if (skus[i].group.compare(0, 4, L"ra3_") == 0)
			return static_cast<int>(i);
	return 0;
}

// ---------------------------------------------------------------------------------------------------------------
// the dialog that asks which .skudef to start (only shown when there are several)

struct DialogState
{
	const std::vector<SkuInfo> *skus = nullptr;
	int chosen = 0;
	bool accepted = false;
	HWND list = nullptr;
	int dpi = 96;
};

DialogState *g_dialog = nullptr;

int px(int v) { return MulDiv(v, g_dialog->dpi, 96); }

HWND makeControl(HWND parent, const wchar_t *cls, const wchar_t *text, DWORD style, int x, int y, int w, int h, int id, HFONT font)
{
	const HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, px(x), px(y), px(w), px(h), parent,
		reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
	SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
	return c;
}

void accept(DialogState *st, HWND window)
{
	if (!st->list)
		return;
	const int sel = static_cast<int>(SendMessageW(st->list, LB_GETCURSEL, 0, 0));
	if (sel < 0)
	{
		MessageBeep(MB_ICONWARNING);
		return;
	}
	st->chosen = sel;
	st->accepted = true;
	DestroyWindow(window);
}

LRESULT CALLBACK dialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
	DialogState *st = g_dialog;
	switch (message)
	{
	case WM_COMMAND:
		if (st)
		{
			switch (LOWORD(wParam))
			{
			case IDOK:
				accept(st, window);
				return 0;
			case IDCANCEL:
				st->accepted = false;
				DestroyWindow(window);
				return 0;
			case ID_LIST:
				if (HIWORD(wParam) == LBN_DBLCLK)
				{
					accept(st, window);
					return 0;
				}
				break;
			}
		}
		break;
	case WM_CTLCOLORSTATIC:
		SetBkMode(reinterpret_cast<HDC>(wParam), TRANSPARENT);
		return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
	case WM_CLOSE:
		if (st)
			st->accepted = false;
		DestroyWindow(window);
		return 0;
	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;
	}
	return DefWindowProcW(window, message, wParam, lParam);
}

/// returns the index picked, -1 when the user closed the dialog
int chooseSkuDef(const std::vector<SkuInfo> &skus, int defaultIdx)
{
	DialogState st;
	st.skus = &skus;
	st.chosen = defaultIdx;
	g_dialog = &st;

	HDC screen = GetDC(nullptr);
	st.dpi = GetDeviceCaps(screen, LOGPIXELSY);
	ReleaseDC(nullptr, screen);

	HINSTANCE inst = GetModuleHandleW(nullptr);
	WNDCLASSEXW wc = {};
	wc.cbSize = sizeof(wc);
	wc.lpfnWndProc = dialogProc;
	wc.hInstance = inst;
	wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_STUB_ICON));
	wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
	wc.lpszClassName = L"CustomSagePortableSkudefDialog";
	RegisterClassExW(&wc);

	const int CLIENT_W = 520, CLIENT_H = 390;
	const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
	RECT r = {0, 0, px(CLIENT_W), px(CLIENT_H)};
	AdjustWindowRectEx(&r, style, FALSE, 0);
	const int w = r.right - r.left, h = r.bottom - r.top;
	const std::wstring title = L"CustomSageEngine " CSE_W(CSE_VER_STR) L" - 选择 skudef";
	HWND window = CreateWindowExW(0, wc.lpszClassName, title.c_str(), style, (GetSystemMetrics(SM_CXSCREEN) - w) / 2,
		(GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h, nullptr, nullptr, inst, nullptr);
	if (!window)
	{
		g_dialog = nullptr;
		return -1;
	}

	NONCLIENTMETRICSW metrics = {};
	metrics.cbSize = sizeof(metrics);
	SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
	HFONT font = CreateFontIndirectW(&metrics.lfMessageFont);

	makeControl(window, L"STATIC", L"在游戏目录里找到多个 skudef，请选择要启动的一个：", SS_LEFT, 16, 14, CLIENT_W - 32, 22, 0, font);
	st.list = makeControl(window, L"LISTBOX", L"", LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_HASSTRINGS | WS_VSCROLL | WS_BORDER |
		WS_TABSTOP, 16, 42, CLIENT_W - 32, 254, ID_LIST, font);
	for (const SkuInfo &s : skus)
		SendMessageW(st.list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.file.c_str()));
	if (defaultIdx >= 0 && defaultIdx < static_cast<int>(skus.size()))
		SendMessageW(st.list, LB_SETCURSEL, static_cast<WPARAM>(defaultIdx), 0);

	const std::wstring ver = L"版本 " CSE_W(CSE_VER_STR) L"  ·  构建 " CSE_W(OCN_BUILD_STR) L"  ·  提交 " CSE_W(OCN_COMMIT) L"  ·  " CSE_W(OCN_DATE);
	makeControl(window, L"STATIC", ver.c_str(), SS_LEFT, 16, 352, 300, 22, 0, font);
	makeControl(window, L"BUTTON", L"启动游戏", BS_DEFPUSHBUTTON | WS_TABSTOP, CLIENT_W - 16 - 110 - 8 - 96, 340, 110, 30, IDOK, font);
	makeControl(window, L"BUTTON", L"取消", BS_PUSHBUTTON | WS_TABSTOP, CLIENT_W - 16 - 96, 340, 96, 30, IDCANCEL, font);

	ShowWindow(window, SW_SHOWNORMAL);
	UpdateWindow(window);
	SetFocus(st.list);
	SendMessageW(window, DM_SETDEFID, IDOK, 0);

	MSG msg;
	while (IsWindow(window) && GetMessageW(&msg, nullptr, 0, 0) > 0)
	{
		if (!IsDialogMessageW(window, &msg))
		{
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}
	}
	if (IsWindow(window))
		DestroyWindow(window);
	DeleteObject(font);
	g_dialog = nullptr;
	return st.accepted ? st.chosen : -1;
}

// ---------------------------------------------------------------------------------------------------------------
// the payload appended to this exe

bool readAt(HANDLE h, uint64_t offset, void *buf, size_t n)
{
	LARGE_INTEGER li;
	li.QuadPart = static_cast<LONGLONG>(offset);
	if (!SetFilePointerEx(h, li, nullptr, FILE_BEGIN))
		return false;
	DWORD got = 0;
	return ReadFile(h, buf, static_cast<DWORD>(n), &got, nullptr) && got == static_cast<DWORD>(n);
}

bool readFooter(const std::wstring &self, Footer &footer)
{
	HANDLE h = CreateFileW(self.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE)
		return false;
	LARGE_INTEGER size;
	bool ok = GetFileSizeEx(h, &size) && size.QuadPart >= static_cast<LONGLONG>(sizeof(Footer));
	if (ok)
		ok = readAt(h, static_cast<uint64_t>(size.QuadPart) - sizeof(Footer), &footer, sizeof(Footer));
	CloseHandle(h);
	if (!ok)
		return false;
	if (memcmp(footer.magic, FOOTER_MAGIC, sizeof(FOOTER_MAGIC)) != 0 || footer.size == 0)
		return false;
	const uint64_t total = static_cast<uint64_t>(size.QuadPart);
	return footer.offset <= total && footer.size <= total - footer.offset;
}

uint16_t le16(const unsigned char *p)
{
	uint16_t v;
	memcpy(&v, p, sizeof(v));
	return v;
}

uint32_t le32(const unsigned char *p)
{
	uint32_t v;
	memcpy(&v, p, sizeof(v));
	return v;
}

uint64_t le64(const unsigned char *p)
{
	uint64_t v;
	memcpy(&v, p, sizeof(v));
	return v;
}

bool validRelativePath(const std::wstring &rel)
{
	if (rel.empty() || rel[0] == L'\\' || rel[0] == L'/')
		return false;
	size_t start = 0;
	while (start <= rel.size())
	{
		const size_t end = rel.find_first_of(L"\\/", start);
		const std::wstring part = rel.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
		if (part == L".." || part.find(L':') != std::wstring::npos)
			return false;
		if (end == std::wstring::npos)
			break;
		start = end + 1;
	}
	return true;
}

bool writeWholeFile(const std::wstring &path, const void *data, size_t size)
{
	HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE)
		return false;
	const unsigned char *p = static_cast<const unsigned char *>(data);
	size_t left = size;
	bool ok = true;
	while (left > 0)
	{
		const DWORD chunk = static_cast<DWORD>(std::min<size_t>(left, 1u << 30));
		DWORD written = 0;
		if (!WriteFile(h, p, chunk, &written, nullptr) || written != chunk)
		{
			ok = false;
			break;
		}
		p += chunk;
		left -= chunk;
	}
	CloseHandle(h);
	return ok;
}

bool extractPayload(const std::wstring &self, const Footer &footer, const std::wstring &target, std::wstring &error)
{
	HANDLE h = CreateFileW(self.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE)
	{
		error = L"无法打开自身文件";
		return false;
	}
	uint64_t pos = footer.offset;
	char magic[8];
	unsigned char header[20];
	uint32_t count = 0;
	bool ok = readAt(h, pos, magic, sizeof(magic)) && memcmp(magic, PAYLOAD_MAGIC, sizeof(PAYLOAD_MAGIC)) == 0 &&
		readAt(h, pos + 8, header, 8) && (count = le32(header)) > 0 && count < 100000;
	pos += 16;
	for (uint32_t i = 0; ok && i < count; ++i)
	{
		if (!readAt(h, pos, header, sizeof(header)))
		{
			ok = false;
			break;
		}
		const uint16_t pathLen = le16(header);
		const uint8_t flags = header[2];
		const uint64_t rawSize = le64(header + 4);
		const uint64_t storedSize = le64(header + 12);
		pos += sizeof(header);
		if (pathLen == 0 || pathLen > 4096 || storedSize > (uint64_t(1) << 31) || rawSize > (uint64_t(1) << 31))
		{
			error = L"内置数据损坏";
			ok = false;
			break;
		}
		std::vector<char> pathBytes(pathLen);
		if (!readAt(h, pos, pathBytes.data(), pathLen))
		{
			ok = false;
			break;
		}
		pos += pathLen;
		const int wideLen = MultiByteToWideChar(CP_UTF8, 0, pathBytes.data(), pathLen, nullptr, 0);
		if (wideLen <= 0)
		{
			error = L"内置文件名损坏";
			ok = false;
			break;
		}
		std::wstring rel(static_cast<size_t>(wideLen), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, pathBytes.data(), pathLen, &rel[0], wideLen);
		for (wchar_t &c : rel)
			if (c == L'/')
				c = L'\\';
		if (!validRelativePath(rel))
		{
			error = L"内置文件名无效：" + rel;
			ok = false;
			break;
		}
		const std::wstring targetFile = target + L"\\" + rel;
		uint64_t existing = 0;
		if (fileExists(targetFile) && fileSize(targetFile, existing) && existing == rawSize)
		{
			pos += storedSize;
			continue;
		}
		std::vector<unsigned char> stored(static_cast<size_t>(storedSize));
		if (!readAt(h, pos, stored.data(), stored.size()))
		{
			ok = false;
			break;
		}
		pos += storedSize;

		std::vector<unsigned char> unpacked;
		const unsigned char *out = stored.data();
		size_t outSize = stored.size();
		if (flags == 1)
		{
			int outLen = 0;
			char *decoded = stbi_zlib_decode_malloc(reinterpret_cast<const char *>(stored.data()), static_cast<int>(stored.size()), &outLen);
			if (!decoded || outLen < 0 || static_cast<uint64_t>(outLen) != rawSize)
			{
				if (decoded)
					free(decoded);
				error = L"解压失败：" + rel;
				ok = false;
				break;
			}
			unpacked.assign(decoded, decoded + outLen);
			free(decoded);
			out = unpacked.data();
			outSize = unpacked.size();
		}
		else if (flags != 0 || storedSize != rawSize)
		{
			error = L"内置数据格式不支持：" + rel;
			ok = false;
			break;
		}
		if (!makeDirs(parentDir(targetFile)) || !writeWholeFile(targetFile, out, outSize))
		{
			error = L"无法写入：" + targetFile;
			ok = false;
			break;
		}
	}
	CloseHandle(h);
	if (!ok && error.empty())
		error = L"内置数据不完整";
	return ok;
}

std::wstring extractRoot()
{
	wchar_t buf[32768];
	const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, 32768);
	if (n > 0 && n < 32768)
	{
		std::wstring p(buf, n);
		while (p.size() > 3 && p.back() == L'\\')
			p.pop_back();
		if (fitsAnsi(p))
			return p;
	}
	// (the engine reads its -setCwd path as ANSI text: a user folder it cannot show must not break it)
	return L"C:\\Users\\Public";
}

bool readyExtracted(const std::wstring &target)
{
	return fileExists(target + L"\\.ready") && fileExists(target + L"\\customsageengine.exe") &&
		fileExists(target + L"\\RA3Base\\Data\\INI\\GameData.ini");
}

}	// namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
	const std::wstring self = modulePath();
	if (self.empty())
	{
		fail(L"无法取得程序路径。");
		return 1;
	}
	const std::wstring dir = parentDir(self);
	if (!fitsAnsi(dir))
	{
		fail(L"程序所在的路径里有当前系统语言显示不了的字符，游戏读不到：\n" + dir + L"\n\n请把游戏放到只含英文或本机语言文字的路径下。");
		return 1;
	}

	std::vector<SkuInfo> skus = findSkuDefs(dir);
	if (skus.empty())
	{
		fail(L"这个文件夹里没有找到 .SkuDef 文件。\n\n请把 CustomSageEngine.exe 放到《红色警戒 3》的安装文件夹"
			L"（和 RA3.exe、RA3_xxx_1.12.SkuDef 放在一起），然后再双击运行。");
		return 1;
	}

	// -skudef <file>: start that .skudef without the dialog (shortcuts / batch files); the rest of the
	// command line is passed on to the game
	std::vector<std::wstring> forwardArgs;
	int explicitChosen = -1;
	int argc = 0;
	LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	if (argv)
	{
		for (int i = 1; i < argc; ++i)
		{
			if ((_wcsicmp(argv[i], L"-skudef") == 0 || _wcsicmp(argv[i], L"/skudef") == 0) && i + 1 < argc)
			{
				for (size_t k = 0; k < skus.size(); ++k)
					if (_wcsicmp(skus[k].file.c_str(), argv[i + 1]) == 0)
					{
						explicitChosen = static_cast<int>(k);
						break;
					}
				if (explicitChosen < 0)
				{
					fail(std::wstring(L"找不到这个 skudef：") + argv[i + 1] + L"\n\n请填写游戏目录里 .SkuDef 文件的文件名。");
					LocalFree(argv);
					return 1;
				}
				++i;
				continue;
			}
			forwardArgs.push_back(argv[i]);
		}
		LocalFree(argv);
	}

	int chosen = explicitChosen;
	if (chosen < 0)
	{
		chosen = 0;
		if (skus.size() > 1)
		{
			chosen = chooseSkuDef(skus, defaultIndex(skus, detectedLanguage()));
			if (chosen < 0)
				return 0;
		}
	}

	Footer footer = {};
	if (!readFooter(self, footer))
	{
		fail(L"程序文件不完整（找不到内置数据）。\n请重新复制完整的 CustomSageEngine.exe。");
		return 1;
	}
	const size_t idLen = strnlen(footer.id, sizeof(footer.id));
	const std::wstring id(footer.id, footer.id + idLen);
	const std::wstring target = extractRoot() + L"\\CustomSageEngine\\portable\\" + id;
	if (!readyExtracted(target))
	{
		std::wstring error;
		if (!extractPayload(self, footer, target, error))
		{
			fail(L"解压内置文件失败：\n" + error + L"\n\n" + target);
			return 1;
		}
		writeWholeFile(target + L"\\.ready", footer.id, idLen);
	}

	const std::wstring engine = target + L"\\customsageengine.exe";
	const std::wstring base = target + L"\\RA3Base";
	const std::wstring sku = dir + L"\\" + skus[static_cast<size_t>(chosen)].file;
	if (!fileExists(engine) || !fileExists(base + L"\\Data\\INI\\GameData.ini") || !fileExists(sku))
	{
		fail(L"解压后的文件不完整：\n" + target + L"\n\n请删除这个文件夹后重试。");
		return 1;
	}

	std::wstring cmd = quoteArg(engine) + L" -setCwd " + quoteArg(base) + L" -ra3game " + quoteArg(dir) + L" -ra3skudef " +
		quoteArg(sku);
	for (const std::wstring &arg : forwardArgs)
		cmd += L" " + quoteArg(arg);

	std::vector<wchar_t> cmdBuffer(cmd.begin(), cmd.end());
	cmdBuffer.push_back(L'\0');
	STARTUPINFOW si = {};
	si.cb = sizeof(si);
	PROCESS_INFORMATION pi = {};
	if (!CreateProcessW(engine.c_str(), cmdBuffer.data(), nullptr, nullptr, TRUE, 0, nullptr, base.c_str(), &si, &pi))
	{
		fail(L"游戏程序没能启动（错误 " + std::to_wstring(GetLastError()) + L"）：\n" + engine);
		return 1;
	}

	// gone again within a few seconds: say so instead of leaving the player with nothing on the screen
	const DWORD wait = WaitForSingleObject(pi.hProcess, 4000);
	DWORD code = 0;
	GetExitCodeProcess(pi.hProcess, &code);
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	if (wait == WAIT_OBJECT_0 && code != 0)
	{
		wchar_t hex[32];
		swprintf_s(hex, L"0x%08lX", code);
		fail(std::wstring(L"游戏刚启动就退出了（退出码 ") + hex + L"）。\n\n常见原因：显卡或驱动不支持 Vulkan 1.3；游戏数据不完整。");
		return 1;
	}
	return 0;
}
