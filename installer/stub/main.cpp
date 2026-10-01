// RYTE-Setup.exe front end. Plain Win32 with the static C runtime so it runs
// on a clean Windows: shows a small RYTE splash while the installer UI (a Qt
// program, the "kit") is unpacked to a temporary folder, starts it, waits for
// it and removes the temporary files afterwards.

#include "../common/Pak.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>

#include <atomic>
#include <string>
#include <thread>

namespace {

constexpr UINT kProgressMessage = WM_APP + 1;
constexpr UINT kDoneMessage = WM_APP + 2;

std::atomic<int> g_percent { 0 };
HWND g_splash = nullptr;
std::wstring g_error;

// The only text of the stub, in the ten languages RYTE ships with.
struct Texts
{
	const wchar_t *preparing;
	const wchar_t *damaged;
};

Texts texts()
{
	switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
	case LANG_KOREAN: return { L"RYTE 설치 준비 중…", L"설치 파일이 손상되었습니다. 다시 다운로드해 주세요." };
	case LANG_JAPANESE: return { L"RYTE セットアップを準備しています…", L"セットアップ ファイルが壊れています。もう一度ダウンロードしてください。" };
	case LANG_CHINESE: {
		const LANGID id = GetUserDefaultUILanguage();
		const bool traditional = SUBLANGID(id) == SUBLANG_CHINESE_TRADITIONAL || SUBLANGID(id) == SUBLANG_CHINESE_HONGKONG || SUBLANGID(id) == SUBLANG_CHINESE_MACAU;
		return traditional ? Texts { L"正在準備 RYTE 安裝程式…", L"安裝檔案已損毀，請重新下載。" }
						   : Texts { L"正在准备 RYTE 安装程序…", L"安装文件已损坏，请重新下载。" };
	}
	case LANG_SPANISH: return { L"Preparando la instalación de RYTE…", L"El archivo de instalación está dañado. Descárgalo de nuevo." };
	case LANG_FRENCH: return { L"Préparation de l'installation de RYTE…", L"Le fichier d'installation est endommagé. Téléchargez-le à nouveau." };
	case LANG_GERMAN: return { L"RYTE-Setup wird vorbereitet…", L"Die Setup-Datei ist beschädigt. Bitte erneut herunterladen." };
	case LANG_RUSSIAN: return { L"Подготовка установки RYTE…", L"Файл установки повреждён. Скачайте его заново." };
	case LANG_PORTUGUESE: return { L"Preparando a instalação do RYTE…", L"O arquivo de instalação está danificado. Baixe-o novamente." };
	default: return { L"Preparing RYTE Setup…", L"The setup file is damaged. Please download it again." };
	}
}

void paintSplash(HWND hwnd)
{
	PAINTSTRUCT ps;
	HDC dc = BeginPaint(hwnd, &ps);
	RECT rc;
	GetClientRect(hwnd, &rc);
	const UINT dpi = GetDpiForWindow(hwnd);
	const auto px = [dpi](int v) { return MulDiv(v, int(dpi), 96); };

	HBRUSH background = CreateSolidBrush(RGB(10, 10, 10));
	FillRect(dc, &rc, background);
	DeleteObject(background);
	SetBkMode(dc, TRANSPARENT);

	HFONT title = CreateFontW(-px(34), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
	HFONT body = CreateFontW(-px(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
	HGDIOBJ old = SelectObject(dc, title);
	SetTextColor(dc, RGB(228, 228, 228));
	RECT titleRect { rc.left, rc.top + px(26), rc.right, rc.top + px(76) };
	SetTextCharacterExtra(dc, px(6));
	DrawTextW(dc, L"RYTE", -1, &titleRect, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
	SetTextCharacterExtra(dc, 0);
	SelectObject(dc, body);
	SetTextColor(dc, RGB(124, 124, 124));
	RECT textRect { rc.left, rc.top + px(84), rc.right, rc.top + px(110) };
	DrawTextW(dc, texts().preparing, -1, &textRect, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
	SelectObject(dc, old);
	DeleteObject(title);
	DeleteObject(body);

	// Thin progress line at the bottom.
	const int margin = px(40);
	RECT track { rc.left + margin, rc.bottom - px(26), rc.right - margin, rc.bottom - px(24) };
	HBRUSH trackBrush = CreateSolidBrush(RGB(31, 31, 31));
	FillRect(dc, &track, trackBrush);
	DeleteObject(trackBrush);
	RECT bar = track;
	bar.right = track.left + (track.right - track.left) * g_percent.load() / 100;
	HBRUSH barBrush = CreateSolidBrush(RGB(214, 214, 214));
	FillRect(dc, &bar, barBrush);
	DeleteObject(barBrush);
	EndPaint(hwnd, &ps);
}

LRESULT CALLBACK splashProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	switch (message) {
	case WM_PAINT:
		paintSplash(hwnd);
		return 0;
	case WM_ERASEBKGND:
		return 1;
	case kProgressMessage:
		InvalidateRect(hwnd, nullptr, FALSE);
		return 0;
	case WM_NCHITTEST:
		return HTCAPTION; // drag anywhere
	default:
		return DefWindowProcW(hwnd, message, wParam, lParam);
	}
}

HWND createSplash(HINSTANCE instance)
{
	WNDCLASSW wc {};
	wc.lpfnWndProc = splashProc;
	wc.hInstance = instance;
	wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
	wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
	wc.lpszClassName = L"RyteSetupSplash";
	RegisterClassW(&wc);
	const UINT dpi = GetDpiForSystem();
	const int w = MulDiv(380, int(dpi), 96);
	const int h = MulDiv(170, int(dpi), 96);
	RECT work;
	SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
	HWND hwnd = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"RYTE Setup", WS_POPUP, work.left + (work.right - work.left - w) / 2,
		work.top + (work.bottom - work.top - h) / 2, w, h, nullptr, nullptr, instance, nullptr);
	// Rounded corners on Windows 11 (ignored elsewhere).
	const DWORD round = 2; // DWMWCP_ROUND
	DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &round, sizeof(round));
	const BOOL dark = TRUE;
	DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
	ShowWindow(hwnd, SW_SHOW);
	UpdateWindow(hwnd);
	return hwnd;
}

void removeDirectory(const std::wstring &dir)
{
	std::wstring from = dir;
	from.push_back(L'\0'); // double-null terminated
	SHFILEOPSTRUCTW op {};
	op.wFunc = FO_DELETE;
	op.pFrom = from.c_str();
	op.fFlags = FOF_NO_UI;
	SHFileOperationW(&op);
}

std::wstring quote(const std::wstring &arg)
{
	return L"\"" + arg + L"\"";
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int)
{
	wchar_t selfPath[MAX_PATH * 4];
	GetModuleFileNameW(nullptr, selfPath, DWORD(std::size(selfPath)));
	const std::wstring self = selfPath;

	pak::SetupTrailer trailer {};
	if (!pak::readTrailer(self, trailer)) {
		MessageBoxW(nullptr, texts().damaged, L"RYTE Setup", MB_ICONERROR);
		return 1;
	}

	wchar_t tempPath[MAX_PATH];
	GetTempPathW(MAX_PATH, tempPath);
	const std::wstring temp = std::wstring(tempPath) + L"RYTE-Setup-" + std::to_wstring(GetCurrentProcessId());

	g_splash = createSplash(instance);
	std::thread worker([&] {
		std::wstring error;
		const bool ok = pak::extract(self, trailer.kitOffset, trailer.kitSize, temp,
			[](uint64_t done, uint64_t total, const std::string &) {
				const int percent = total ? int(done * 100 / total) : 0;
				if (percent != g_percent.exchange(percent)) {
					PostMessageW(g_splash, kProgressMessage, 0, 0);
				}
				return true;
			},
			&error);
		g_error = ok ? std::wstring() : (error.empty() ? std::wstring(texts().damaged) : error);
		PostMessageW(g_splash, kDoneMessage, 0, 0);
	});

	MSG msg;
	while (GetMessageW(&msg, nullptr, 0, 0)) {
		if (msg.message == kDoneMessage) {
			break;
		}
		TranslateMessage(&msg);
		DispatchMessageW(&msg);
	}
	worker.join();
	if (!g_error.empty()) {
		DestroyWindow(g_splash);
		MessageBoxW(nullptr, g_error.c_str(), L"RYTE Setup", MB_ICONERROR);
		removeDirectory(temp);
		return 1;
	}

	// Start the installer UI with the location of the application archive.
	std::wstring command = quote(temp + L"\\RYTE-Installer.exe") + L" --setup " + quote(self) + L" --offset " + std::to_wstring(trailer.appOffset)
		+ L" --size " + std::to_wstring(trailer.appSize);
	int argc = 0;
	LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	for (int i = 1; i < argc; ++i) {
		command += L" " + quote(argv[i]); // e.g. --silent
	}
	LocalFree(argv);

	STARTUPINFOW si { sizeof(si) };
	PROCESS_INFORMATION pi {};
	DWORD exitCode = 1;
	if (CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, temp.c_str(), &si, &pi)) {
		// Keep the splash until the installer shows its window.
		WaitForInputIdle(pi.hProcess, 15000);
		Sleep(300);
		DestroyWindow(g_splash);
		while (MsgWaitForMultipleObjects(1, &pi.hProcess, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 + 1) {
			while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
				DispatchMessageW(&msg);
			}
		}
		GetExitCodeProcess(pi.hProcess, &exitCode);
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
	} else {
		DestroyWindow(g_splash);
		MessageBoxW(nullptr, texts().damaged, L"RYTE Setup", MB_ICONERROR);
	}
	removeDirectory(temp);
	return int(exitCode);
}
