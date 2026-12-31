// VulkanFailure.cpp -- see VulkanFailure.h. (With a byte order mark: the message is in Chinese and in English.)

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "W3DDevice/GameClient/VulkanFailure.h"
#include "WW3D2/vulkan/vk8_core.h"

namespace
{

std::wstring wide( const char *text )
{
	std::wstring out;
	for (const char *c = text; c && *c; ++c)
		out += static_cast<wchar_t>(static_cast<unsigned char>(*c));
	return out;
}

/// the graphics cards as Windows names them (Vulkan may know none), one a line
std::wstring graphicsCards()
{
	std::wstring out;
	DISPLAY_DEVICEW d = {};
	d.cb = sizeof(d);
	for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &d, 0); ++i)
	{
		const std::wstring name = d.DeviceString;
		if (!name.empty() && (L"\n" + out + L"\n").find(L"\n" + name + L"\n") == std::wstring::npos)
			out += (out.empty() ? L"" : L"\n") + name;
	}
	return out;
}

std::string utf8( const std::wstring &text )
{
	const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
	std::string out(size > 0 ? size : 1, '\0');
	if (size > 0)
		WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, &out[0], size, nullptr, nullptr);
	out.resize(strlen(out.c_str()));
	return out;
}

} // namespace

void ExitIfNoVulkan( void *window, bool quiet )
{
	if (VK8_IsReady())
		return;

	const std::string error = VK8_LastError() && *VK8_LastError() ? VK8_LastError() : "unknown";
	const std::wstring cards = graphicsCards();
	fprintf(stderr, "[vulkan] the renderer did not start: %s\n", error.c_str());
	fprintf(stderr, "[vulkan] graphics cards:\n%s\n", utf8(cards).c_str());
	fprintf(stderr, "[vulkan] how far it came:\n%s\n", VK8_InitTrace() ? VK8_InitTrace() : "");
	fflush(stderr);

	const char *allow = getenv("VK8_ALLOW_NO_DEVICE");
	if (allow && allow[0] == '1')
		return;

	if (!quiet)
	{
		const bool noDriver = error.find("vulkan-1.dll") != std::string::npos || error.find("vkCreateInstance") != std::string::npos ||
			error.find("no Vulkan physical devices") != std::string::npos || error.find("instance extension") != std::string::npos;
		const bool tooOld = error.find("no Vulkan 1.3 device") != std::string::npos;
		const bool chinese = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE;
		std::wstring text;
		if (chinese)
		{
			text = L"游戏画面启动失败，无法继续运行。\n\n原因：";
			text += noDriver ? L"没有找到可用的 Vulkan 显卡驱动。"
				: tooOld ? L"显卡或驱动不支持 Vulkan 1.3。" : L"显卡初始化时出错。";
			text += L"\n\n可以这样试：\n1. 到显卡官网（NVIDIA、AMD 或 Intel）下载安装最新驱动，重启电脑再试。\n"
				L"2. 不要在虚拟机或远程桌面里运行。\n3. 更新后仍然这样，可能是显卡太旧，不支持 Vulkan 1.3。";
			text += L"\n\n这台电脑的显卡：\n" + cards + L"\n\n详细信息：" + wide(error.c_str());
			text += L"\n\n反馈时请附上这个窗口的截图和 logs 文件夹里最新的日志。";
		}
		else
		{
			text = L"The game cannot start its graphics and has to close.\n\nWhy: ";
			text += noDriver ? L"no usable Vulkan driver was found."
				: tooOld ? L"the graphics card or its driver does not support Vulkan 1.3." : L"the graphics card could not be set up.";
			text += L"\n\nWhat to try:\n1. Install the latest driver from NVIDIA, AMD or Intel, and restart the computer.\n"
				L"2. Do not run the game in a virtual machine or over a remote desktop.\n"
				L"3. If it stays like this, the graphics card may be too old for Vulkan 1.3.";
			text += L"\n\nGraphics cards here:\n" + cards + L"\n\nDetails: " + wide(error.c_str());
			text += L"\n\nWhen you report this, please add a picture of this message and the newest file in the logs folder.";
		}
		// (the game's window is still empty)
		if (window)
			ShowWindow(static_cast<HWND>(window), SW_HIDE);
		MessageBoxW(nullptr, text.c_str(), chinese ? L"CustomSageEngine - 画面启动失败" : L"CustomSageEngine - no graphics",
			MB_OK | MB_ICONERROR | MB_SETFOREGROUND | MB_TOPMOST);
	}
	// (not exit(): the engine is only half made)
	TerminateProcess(GetCurrentProcess(), VULKAN_FAILURE_EXIT_CODE);
}
