#include "agent/AgentDisplay.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPointer>

#ifdef Q_OS_WIN
// Windows has no movable virtual display and a window cannot change desktop, so "invisible" here means moved far off
// every monitor: RYTE pushes the program's window past the left edge of the virtual screen, captures it with
// PrintWindow and sends it input with PostMessage, so the user's screen and mouse stay as they are.
// shortcut: PrintWindow can return black for some GPU/DirectX game windows, and PostMessage misses games that read
// raw/DirectInput; move to a hidden desktop + DXGI duplication if those turn out to matter.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>

#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QProcess>
#include <QSaveFile>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <set>
#include <utility>
#include <vector>

#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002
#endif

namespace {

QPointer<QProcess> g_process;     // the program win_start ran (RYTE owns it)
DWORD g_adopted = 0;              // or a program an agent started itself, which the catcher moved out of sight
QByteArray g_output;             // what the program printed since the last step
QString g_shown;                 // its name for the log
QTimer *g_live = nullptr;        // refreshes the AI Screen between steps
QTimer *g_focus = nullptr;       // keeps the user's window in front while the program runs
QTimer *g_catcher = nullptr;     // watches for windows an agent opens itself
HWND g_userFg = nullptr;         // the user's window, which gets the foreground back
bool g_userHasWindow = false;    // Show the Window: the user wants to use the program, leave it in front
QSet<qint64> g_agents;           // AI agents RYTE started: any window they open is moved out of sight

struct Target {
	DWORD owner = 0;
	HWND hwnd = nullptr;
	RECT client {}; // client size (0,0,w,h)
};

AgentScreen::Result failure(const QString &text) { return { text, QString(), true }; }

void sleepMs(int ms)
{
	QEventLoop loop;
	QTimer::singleShot(ms, &loop, &QEventLoop::quit);
	loop.exec(QEventLoop::ExcludeUserInputEvents);
}

RECT virtualScreen()
{
	return { GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
		GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
		GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN) };
}

POINT offscreen() { const RECT v = virtualScreen(); return { v.left - 6000, v.top }; } // far left of every monitor

bool onScreen(const RECT &r) { RECT tmp, v = virtualScreen(); return IntersectRect(&tmp, &r, &v); }

// A process and everything it started (a shell command's program is its child).
std::vector<DWORD> treeOf(DWORD root, int limit = 64)
{
	std::vector<DWORD> out;
	if (!root) return out;
	out.push_back(root);
	HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snap == INVALID_HANDLE_VALUE) return out;
	std::vector<std::pair<DWORD, DWORD>> procs; // (pid, parent pid)
	PROCESSENTRY32W pe {};
	pe.dwSize = sizeof(pe);
	if (Process32FirstW(snap, &pe))
		do { procs.push_back({ pe.th32ProcessID, pe.th32ParentProcessID }); } while (Process32NextW(snap, &pe));
	CloseHandle(snap);
	for (size_t i = 0; i < out.size() && int(out.size()) < limit; ++i)
		for (const auto &pr : procs)
			if (pr.second == out[i] && pr.first && std::find(out.begin(), out.end(), pr.first) == out.end()) out.push_back(pr.first);
	return out;
}

DWORD rootPid()
{
	if (g_process && g_process->state() != QProcess::NotRunning) return DWORD(g_process->processId());
	return g_adopted;
}

std::set<DWORD> familySet()
{
	const std::vector<DWORD> v = treeOf(rootPid());
	return std::set<DWORD>(v.begin(), v.end());
}

bool programRunning()
{
	if (g_process && g_process->state() != QProcess::NotRunning) return true;
	if (!g_adopted) return false;
	HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, g_adopted);
	if (!h) return false;
	const bool alive = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
	CloseHandle(h);
	return alive;
}

struct Enum {
	const std::set<DWORD> *pids;
	std::vector<HWND> *out;
};

BOOL CALLBACK enumProc(HWND h, LPARAM lp)
{
	auto *e = reinterpret_cast<Enum *>(lp);
	if (!IsWindowVisible(h) || GetWindow(h, GW_OWNER)) return TRUE; // only top-level, owner-less app windows
	if (GetWindowLongPtr(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
	RECT r;
	if (!GetWindowRect(h, &r) || r.right - r.left < 40 || r.bottom - r.top < 40) return TRUE;
	DWORD pid = 0;
	GetWindowThreadProcessId(h, &pid);
	if (e->pids->count(pid)) e->out->push_back(h);
	return TRUE;
}

std::vector<HWND> windowsOf(const std::set<DWORD> &pids)
{
	std::vector<HWND> out;
	Enum e { &pids, &out };
	EnumWindows(enumProc, reinterpret_cast<LPARAM>(&e));
	return out;
}

// The program's biggest normal window.
Target findWindow(int *count = nullptr)
{
	const std::vector<HWND> all = windowsOf(familySet());
	if (count) *count = int(all.size());
	Target t;
	long best = 0;
	for (HWND h : all) {
		RECT r;
		if (!GetClientRect(h, &r)) continue;
		const long area = long(r.right) * r.bottom;
		if (area > best) {
			best = area;
			DWORD pid = 0;
			GetWindowThreadProcessId(h, &pid);
			t = { pid, h, r };
		}
	}
	return t;
}

void moveOffscreen(HWND h)
{
	const POINT p = offscreen();
	SetWindowPos(h, nullptr, p.x, p.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

// The program's window, pushed back off screen if it came back (a game that recreates its window).
Target target()
{
	Target t = findWindow();
	RECT r;
	if (t.hwnd && GetWindowRect(t.hwnd, &r) && onScreen(r)) {
		moveOffscreen(t.hwnd);
		g_userHasWindow = false;
		sleepMs(80);
		t = findWindow();
	}
	return t;
}

QString windowTitle(HWND h)
{
	wchar_t buf[256];
	const int n = GetWindowTextW(h, buf, 256);
	return QString::fromWCharArray(buf, n);
}

// A picture of the window's client area, same byte layout as QImage (BGRX), via PrintWindow.
QImage capture(const Target &t, QString *title, QString *error)
{
	if (title) *title = windowTitle(t.hwnd);
	const int w = t.client.right, h = t.client.bottom;
	if (w <= 0 || h <= 0) { if (error) *error = QStringLiteral("The window has no drawable area yet."); return {}; }
	HDC win = GetDC(t.hwnd);
	HDC mem = CreateCompatibleDC(win);
	BITMAPINFO bi {};
	bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bi.bmiHeader.biWidth = w;
	bi.bmiHeader.biHeight = -h; // top-down
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	void *bits = nullptr;
	HBITMAP bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
	QImage image;
	if (bmp && bits) {
		HGDIOBJ old = SelectObject(mem, bmp);
		const BOOL ok = PrintWindow(t.hwnd, mem, PW_CLIENTONLY | PW_RENDERFULLCONTENT);
		if (ok) {
			image = QImage(w, h, QImage::Format_RGB32);
			for (int y = 0; y < h; ++y) memcpy(image.scanLine(y), static_cast<BYTE *>(bits) + size_t(y) * w * 4, size_t(w) * 4);
		} else if (error) {
			*error = QStringLiteral("Windows could not copy the window's picture.");
		}
		SelectObject(mem, old);
	} else if (error) {
		*error = QStringLiteral("Could not make a bitmap for the picture.");
	}
	if (bmp) DeleteObject(bmp);
	DeleteDC(mem);
	ReleaseDC(t.hwnd, win);
	return image;
}

QString printed()
{
	const QString out = QString::fromUtf8(g_output).right(2000);
	g_output.clear();
	return out;
}

AgentScreen::Result picture(const QString &shown, int x = -1, int y = -1, const QString &actionError = {})
{
	if (!programRunning()) {
		AgentScreen::record(shown, x, y, true);
		const QString said = printed();
		return failure(QStringLiteral("The program is not running (start it with win_start).%1").arg(said.isEmpty() ? QString() : QStringLiteral(" It printed:\n") + said));
	}
	if (!actionError.isEmpty()) {
		AgentScreen::record(shown, x, y, true);
		return failure(actionError);
	}
	sleepMs(250); // let it draw the result
	int windows = 0;
	findWindow(&windows);
	const Target t = target();
	QString title, error;
	const QImage image = t.hwnd ? capture(t, &title, &error) : QImage();
	if (!t.hwnd) error = QStringLiteral("The program has no window open (yet).");
	AgentScreen::record(shown, x, y, !error.isEmpty());
	AgentScreen::Result r;
	if (!error.isEmpty() || image.isNull()) {
		r = failure(QStringLiteral("Done: %1, but no picture: %2").arg(shown, error.isEmpty() ? QStringLiteral("empty picture") : error));
	} else {
		r.text = QStringLiteral("Done: %1. The picture (%2) is %3×%4; coordinates are its pixels.")
					 .arg(shown, title.isEmpty() ? QStringLiteral("the program's window") : title)
					 .arg(image.width())
					 .arg(image.height());
		if (windows > 1) r.text += QStringLiteral("\nThe program has %1 windows open; this is the biggest.").arg(windows);
		r.image = AgentScreen::keepFrame(image);
	}
	if (const QString said = printed(); !said.isEmpty()) r.text += QStringLiteral("\nThe program printed: ") + said;
	return r;
}

LPARAM clientLParam(int x, int y) { return MAKELPARAM(x, y); }

void mouseClick(HWND h, int x, int y, const QString &button)
{
	const bool right = button == QLatin1String("right");
	const LPARAM lp = clientLParam(x, y);
	PostMessageW(h, WM_MOUSEMOVE, 0, lp);
	if (button == QLatin1String("double")) {
		PostMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, lp);
		PostMessageW(h, WM_LBUTTONUP, 0, lp);
		PostMessageW(h, WM_LBUTTONDBLCLK, MK_LBUTTON, lp);
		PostMessageW(h, WM_LBUTTONUP, 0, lp);
		return;
	}
	PostMessageW(h, right ? WM_RBUTTONDOWN : WM_LBUTTONDOWN, right ? MK_RBUTTON : MK_LBUTTON, lp);
	QThread::msleep(50);
	PostMessageW(h, right ? WM_RBUTTONUP : WM_LBUTTONUP, 0, lp);
}

void mouseDrag(HWND h, int x, int y, int x2, int y2)
{
	PostMessageW(h, WM_MOUSEMOVE, 0, clientLParam(x, y));
	PostMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, clientLParam(x, y));
	for (int i = 1; i <= 12; ++i) {
		QThread::msleep(16);
		PostMessageW(h, WM_MOUSEMOVE, MK_LBUTTON, clientLParam(x + (x2 - x) * i / 12, y + (y2 - y) * i / 12));
	}
	PostMessageW(h, WM_LBUTTONUP, 0, clientLParam(x2, y2));
}

void mouseScroll(HWND h, int x, int y, int notches)
{
	POINT pt { x, y };
	ClientToScreen(h, &pt); // WM_MOUSEWHEEL takes screen coordinates
	PostMessageW(h, WM_MOUSEWHEEL, MAKEWPARAM(0, notches * WHEEL_DELTA), MAKELPARAM(pt.x, pt.y));
}

const QHash<QString, UINT> &keyCodes()
{
	static const QHash<QString, UINT> codes = [] {
		QHash<QString, UINT> c {
			{ "return", VK_RETURN }, { "enter", VK_RETURN }, { "tab", VK_TAB }, { "space", VK_SPACE }, { "backspace", VK_BACK },
			{ "delete", VK_DELETE }, { "escape", VK_ESCAPE }, { "esc", VK_ESCAPE }, { "left", VK_LEFT }, { "right", VK_RIGHT },
			{ "up", VK_UP }, { "down", VK_DOWN }, { "home", VK_HOME }, { "end", VK_END }, { "pageup", VK_PRIOR }, { "pagedown", VK_NEXT },
			{ "shift", VK_SHIFT }, { "ctrl", VK_CONTROL }, { "control", VK_CONTROL }, { "alt", VK_MENU }, { "cmd", VK_LWIN }, { "meta", VK_LWIN },
			{ "-", VK_OEM_MINUS }, { "=", VK_OEM_PLUS }, { "[", VK_OEM_4 }, { "]", VK_OEM_6 }, { ";", VK_OEM_1 },
			{ "'", VK_OEM_7 }, { ",", VK_OEM_COMMA }, { ".", VK_OEM_PERIOD }, { "/", VK_OEM_2 }, { "\\", VK_OEM_5 }, { "`", VK_OEM_3 },
		};
		for (int i = 0; i < 26; ++i) c.insert(QString(QChar('a' + i)), UINT('A' + i));
		for (int i = 0; i < 10; ++i) c.insert(QString::number(i), UINT('0' + i));
		for (int i = 0; i < 12; ++i) c.insert(QStringLiteral("f%1").arg(i + 1), VK_F1 + i);
		return c;
	}();
	return codes;
}

void keyEvent(HWND h, UINT vk, bool down)
{
	const UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
	LPARAM lp = 1 | (LPARAM(scan) << 16);
	if (!down) lp |= (LPARAM(1) << 30) | (LPARAM(1) << 31);
	PostMessageW(h, down ? WM_KEYDOWN : WM_KEYUP, vk, lp);
}

QString pressKeys(HWND h, const QString &combo, int holdMs)
{
	std::vector<UINT> mods;
	UINT code = 0;
	const QStringList parts = combo.toLower().split(QLatin1Char('+'), Qt::SkipEmptyParts);
	for (int i = 0; i < parts.size(); ++i) {
		const QString p = parts[i].trimmed();
		const bool last = i == parts.size() - 1;
		if (!last && (p == QLatin1String("cmd") || p == QLatin1String("command") || p == QLatin1String("meta"))) mods.push_back(VK_LWIN);
		else if (!last && (p == QLatin1String("ctrl") || p == QLatin1String("control"))) mods.push_back(VK_CONTROL);
		else if (!last && (p == QLatin1String("alt") || p == QLatin1String("option"))) mods.push_back(VK_MENU);
		else if (!last && p == QLatin1String("shift")) mods.push_back(VK_SHIFT);
		else if (last && keyCodes().contains(p)) code = keyCodes().value(p);
		else return QStringLiteral("Unknown key \"%1\" in %2. Use names like A, 7, Space, Return, Escape, Left, F5, joined with Cmd/Ctrl/Alt/Shift.").arg(parts[i], combo);
	}
	if (!code) return QStringLiteral("No key in \"%1\".").arg(combo);
	for (UINT m : mods) keyEvent(h, m, true);
	keyEvent(h, code, true);
	QThread::msleep(qBound(1, holdMs, 5000));
	keyEvent(h, code, false);
	for (auto it = mods.rbegin(); it != mods.rend(); ++it) keyEvent(h, *it, false);
	return {};
}

void giveForegroundBack()
{
	if (g_userFg && IsWindow(g_userFg)) {
		AllowSetForegroundWindow(ASFW_ANY);
		SetForegroundWindow(g_userFg);
	}
}

// Whenever the program comes to the front (when it starts, on a click, or by itself), the user's window gets it back.
void watchFocus(HWND userWindow)
{
	g_userFg = userWindow;
	g_userHasWindow = false;
	if (!g_focus) {
		g_focus = new QTimer;
		QObject::connect(g_focus, &QTimer::timeout, [] {
			if (!programRunning()) return;
			HWND fg = GetForegroundWindow();
			DWORD pid = 0;
			if (fg) GetWindowThreadProcessId(fg, &pid);
			const std::set<DWORD> fam = familySet();
			if (fam.count(pid)) { if (!g_userHasWindow) giveForegroundBack(); }
			else if (fg) g_userFg = fg;
		});
	}
	g_focus->start(100);
}

void unwatchFocus()
{
	if (g_focus) g_focus->stop();
	g_userFg = nullptr;
}

void startLive()
{
	if (!g_live) {
		g_live = new QTimer;
		QObject::connect(g_live, &QTimer::timeout, [] {
			if (!programRunning()) return;
			const Target t = findWindow();
			QString error;
			const QImage image = t.hwnd ? capture(t, nullptr, &error) : QImage();
			if (image.isNull()) return;
			QSaveFile frame(AgentScreen::folder() + QStringLiteral("/frame.jpg"));
			if (frame.open(QIODevice::WriteOnly) && image.save(&frame, "JPG", 80)) frame.commit();
		});
	}
	g_live->start(400);
}

QString ownerName(DWORD pid)
{
	HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snap == INVALID_HANDLE_VALUE) return QStringLiteral("a program");
	PROCESSENTRY32W pe {};
	pe.dwSize = sizeof(pe);
	QString name = QStringLiteral("a program");
	if (Process32FirstW(snap, &pe))
		do {
			if (pe.th32ProcessID == pid) { name = QFileInfo(QString::fromWCharArray(pe.szExeFile)).completeBaseName(); break; }
		} while (Process32NextW(snap, &pe));
	CloseHandle(snap);
	return name;
}

void quitProgram()
{
	for (DWORD pid : treeOf(rootPid())) {
		HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
		if (h) { TerminateProcess(h, 0); CloseHandle(h); }
	}
	g_adopted = 0;
	if (!g_process) return;
	g_process->terminate();
	if (!g_process->waitForFinished(3000)) g_process->kill();
	delete g_process;
}

// An agent ignored win_start and launched a windowed program itself: move its window off the user's screen, and adopt
// it so the agent can still see and drive it. The user's own apps are never descendants of the agent RYTE started.
void catchStray()
{
	if (g_agents.isEmpty()) return;
	std::set<DWORD> fromAgents;
	for (const qint64 a : g_agents)
		for (DWORD p : treeOf(DWORD(a), 256)) fromAgents.insert(p);
	const std::set<DWORD> mine = familySet();
	const DWORD self = GetCurrentProcessId();
	for (HWND h : windowsOf(fromAgents)) {
		DWORD owner = 0;
		GetWindowThreadProcessId(h, &owner);
		if (owner == self || mine.count(owner)) continue;
		RECT r;
		if (!GetWindowRect(h, &r) || !onScreen(r)) continue; // already out of sight
		moveOffscreen(h);
		if (!programRunning()) { // nothing is being driven yet: make this the program the agent plays
			g_adopted = owner;
			g_shown = ownerName(owner);
			AgentScreen::beginSession(owner, g_shown, QString(), QStringLiteral("window"));
			watchFocus(nullptr); // learns the user's window when they next focus it
			startLive();
		}
	}
}

AgentScreen::Result start(const QJsonObject &args)
{
	quitProgram();
	const QString cwd = args.value(QStringLiteral("cwd")).toString();
	QString program = args.value(QStringLiteral("app")).toString();
	QStringList arguments;
	QString shown = QFileInfo(program).fileName();
	if (program.isEmpty()) {
		const QString command = args.value(QStringLiteral("command")).toString();
		if (command.trimmed().isEmpty()) return failure(QStringLiteral("Give `app` (an .exe) or `command` (a shell command that runs the program)."));
		program = QStringLiteral("cmd.exe");
		arguments = { QStringLiteral("/c"), command };
		shown = command.left(60);
	} else if (!QFileInfo(program).isExecutable()) {
		return failure(QStringLiteral("%1 is not a program that can be run.").arg(program));
	}
	g_output.clear();
	g_userFg = GetForegroundWindow();
	watchFocus(g_userFg);
	g_process = new QProcess;
	g_process->setProcessChannelMode(QProcess::MergedChannels);
	QObject::connect(g_process, &QProcess::finished, g_process, [] {
		QTimer::singleShot(0, [] { // the program quit by itself
			if (programRunning()) return;
			if (g_live) g_live->stop();
			unwatchFocus();
		});
	});
	if (!cwd.isEmpty()) g_process->setWorkingDirectory(cwd);
	QObject::connect(g_process, &QProcess::readyRead, g_process, [] { g_output += g_process->readAll().right(64 * 1024); });
	g_process->start(program, arguments);
	if (!g_process->waitForStarted(10000)) {
		const QString error = g_process->errorString();
		delete g_process;
		return failure(QStringLiteral("Could not start it: ") + error);
	}
	g_shown = shown;
	AgentScreen::beginSession(g_process->processId(), shown, cwd, QStringLiteral("window"));
	// its first window appears wherever Windows puts it; push it off screen as soon as it exists
	const int waitMs = qBound(1, args.value(QStringLiteral("wait_s")).toInt(5), 120) * 1000;
	for (int waited = 0; waited < waitMs && programRunning(); waited += 50) {
		const Target t = findWindow();
		if (t.hwnd) {
			RECT r;
			if (GetWindowRect(t.hwnd, &r) && onScreen(r)) moveOffscreen(t.hwnd);
			giveForegroundBack(); // a game grabs the foreground when it starts; give the user's window it back
			break;
		}
		sleepMs(50);
	}
	startLive();
	sleepMs(qMax(0, waitMs - 1000));
	return picture(QStringLiteral("start ") + shown);
}

} // namespace

namespace AgentDisplay {

bool running() { return programRunning(); }

void stop()
{
	if (g_live) g_live->stop();
	unwatchFocus();
	const bool had = g_process || g_adopted;
	quitProgram();
	if (had) AgentScreen::endSession();
}

void watchAgent(qint64 pid)
{
	if (pid <= 0) return;
	g_agents.insert(pid);
	if (!g_catcher) {
		g_catcher = new QTimer;
		QObject::connect(g_catcher, &QTimer::timeout, [] { catchStray(); });
	}
	g_catcher->start(40); // a frame or two, so a window the agent opens is gone before the eye catches it
}

void unwatchAgent(qint64 pid)
{
	g_agents.remove(pid);
	if (!g_agents.isEmpty()) return;
	if (g_catcher) g_catcher->stop();
	if (g_adopted && !g_process) stop(); // a caught program: shut it down
}

void showWindow()
{
	const Target t = findWindow();
	if (!t.hwnd) return;
	RECT win;
	GetWindowRect(t.hwnd, &win);
	const int mw = GetSystemMetrics(SM_CXSCREEN), mh = GetSystemMetrics(SM_CYSCREEN);
	SetWindowPos(t.hwnd, HWND_TOP, qMax(0L, (mw - (win.right - win.left)) / 2), qMax(0L, (mh - (win.bottom - win.top)) / 2),
		0, 0, SWP_NOSIZE | SWP_SHOWWINDOW);
	g_userHasWindow = true;
	AllowSetForegroundWindow(ASFW_ANY);
	SetForegroundWindow(t.hwnd);
}

AgentScreen::Result call(const QString &tool, const QJsonObject &args)
{
	if (tool == QLatin1String("win_start")) return start(args);
	if (tool == QLatin1String("win_stop")) {
		const bool was = programRunning();
		stop();
		if (!was) return { QStringLiteral("Nothing was running."), QString(), false };
		AgentScreen::record(QStringLiteral("quit ") + g_shown, -1, -1, false);
		return { QStringLiteral("Quit %1.").arg(g_shown), QString(), false };
	}
	if (tool == QLatin1String("win_screenshot")) return picture(QStringLiteral("look"));
	if (tool == QLatin1String("win_wait")) {
		const int ms = qBound(0, args.value(QStringLiteral("ms")).toInt(), 10000);
		sleepMs(ms);
		return picture(QStringLiteral("wait %1 ms").arg(ms));
	}
	if (!programRunning()) return picture(tool);
	const Target t = target();
	if (!t.hwnd) return picture(tool, -1, -1, QStringLiteral("The program has no window open (yet)."));
	const int x = args.value(QStringLiteral("x")).toInt(), y = args.value(QStringLiteral("y")).toInt();
	if (tool == QLatin1String("win_click")) {
		const QString button = args.value(QStringLiteral("button")).toString(QStringLiteral("left"));
		mouseClick(t.hwnd, x, y, button);
		return picture(QStringLiteral("%1 click at %2, %3").arg(button).arg(x).arg(y), x, y);
	}
	if (tool == QLatin1String("win_drag")) {
		const int x2 = args.value(QStringLiteral("x2")).toInt(), y2 = args.value(QStringLiteral("y2")).toInt();
		mouseDrag(t.hwnd, x, y, x2, y2);
		return picture(QStringLiteral("drag %1, %2 → %3, %4").arg(x).arg(y).arg(x2).arg(y2), x2, y2);
	}
	if (tool == QLatin1String("win_scroll")) {
		const int notches = args.value(QStringLiteral("notches")).toInt();
		mouseScroll(t.hwnd, x, y, notches);
		return picture(QStringLiteral("scroll %1 at %2, %3").arg(notches).arg(x).arg(y), x, y);
	}
	if (tool == QLatin1String("win_key")) {
		const QString keys = args.value(QStringLiteral("keys")).toString();
		const int hold = args.value(QStringLiteral("hold_ms")).toInt(60);
		const QString error = pressKeys(t.hwnd, keys, hold);
		return picture(hold > 100 ? QStringLiteral("hold %1 for %2 ms").arg(keys).arg(hold) : QStringLiteral("press ") + keys, -1, -1, error);
	}
	if (tool == QLatin1String("win_type")) {
		const QString text = args.value(QStringLiteral("text")).toString();
		for (const QChar c : text) {
			if (c == QLatin1Char('\n')) {
				keyEvent(t.hwnd, VK_RETURN, true);
				keyEvent(t.hwnd, VK_RETURN, false);
			} else {
				PostMessageW(t.hwnd, WM_CHAR, WPARAM(c.unicode()), 0);
			}
			sleepMs(8);
		}
		return picture(QStringLiteral("type \"%1\"").arg(text.left(60)));
	}
	return failure(QStringLiteral("No tool named %1").arg(tool));
}

}

#elif !defined(Q_OS_MACOS)
// shortcut: only macOS and Windows have the invisible screen, add Linux (Xvfb) when asked
namespace AgentDisplay {
AgentScreen::Result call(const QString &, const QJsonObject &)
{
	return { QStringLiteral("Starting and playing programs is only available on macOS and Windows so far."), QString(), true };
}
bool running() { return false; }
void stop() {}
void showWindow() {}
void watchAgent(qint64) {}
void unwatchAgent(qint64) {}
}
#endif

namespace AgentDisplay {

QString serverName()
{
	return QStringLiteral("ryte-agent-display-") + qEnvironmentVariable("USER");
}

void serve()
{
	static QPointer<QLocalServer> server;
	if (server) return;
	server = new QLocalServer(qApp);
	QLocalServer::removeServer(serverName());
	server->setSocketOptions(QLocalServer::UserAccessOption);
	if (!server->listen(serverName())) return; // another RYTE serves already
	QObject::connect(server, &QLocalServer::newConnection, server, [] {
		while (QLocalSocket *socket = server->nextPendingConnection()) {
			QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
			QObject::connect(socket, &QLocalSocket::readyRead, socket, [socket] {
				while (socket->canReadLine()) {
					const QJsonObject o = QJsonDocument::fromJson(socket->readLine()).object();
					const AgentScreen::Result r = call(o.value(QStringLiteral("tool")).toString(), o.value(QStringLiteral("args")).toObject());
					socket->write(QJsonDocument(QJsonObject { { QStringLiteral("text"), r.text }, { QStringLiteral("image"), r.image }, { QStringLiteral("error"), r.error } })
							.toJson(QJsonDocument::Compact) + '\n');
					socket->flush();
				}
			});
		}
	});
	QObject::connect(qApp, &QCoreApplication::aboutToQuit, [] { stop(); });
}

}
