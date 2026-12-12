#include "agent/AgentDisplay.h"

#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QHash>
#include <QPointer>
#include <QSet>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QThread>
#include <QTimer>

#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>
#import <Carbon/Carbon.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#include <csignal>
#include <libproc.h>

// CoreGraphics' virtual displays (what screen-sharing and display apps use). Not in the public headers,
// so they are declared here and looked up by name: if a macOS update drops them, win_start says so.
@interface CGVirtualDisplayDescriptor : NSObject
@property (strong) dispatch_queue_t queue;
@property (strong) NSString *name;
@property unsigned int maxPixelsWide;
@property unsigned int maxPixelsHigh;
@property CGSize sizeInMillimeters;
@property unsigned int productID;
@property unsigned int vendorID;
@property unsigned int serialNum;
@end
@interface CGVirtualDisplayMode : NSObject
- (instancetype)initWithWidth:(unsigned int)width height:(unsigned int)height refreshRate:(double)rate;
@end
@interface CGVirtualDisplaySettings : NSObject
@property (strong) NSArray *modes;
@property unsigned int hiDPI;
@end
@interface CGVirtualDisplay : NSObject
- (instancetype)initWithDescriptor:(CGVirtualDisplayDescriptor *)descriptor;
- (BOOL)applySettings:(CGVirtualDisplaySettings *)settings;
@property (readonly) CGDirectDisplayID displayID;
@end

namespace {

constexpr int kWidth = 1280, kHeight = 800;

id g_display = nil; // the invisible screen while a program runs
QPointer<QProcess> g_process; // the program win_start ran (RYTE owns it)
pid_t g_adopted = 0; // or a program an agent started itself, which the catcher moved out of sight
QByteArray g_output; // what the program printed since the last step
QString g_shown; // its name for the log
QTimer *g_live = nullptr; // refreshes the AI Screen between steps
pid_t g_userApp = 0; // the user's app in front, which gets the keyboard back
QTimer *g_focus = nullptr; // watches which app is in front while the program runs
bool g_userHasWindow = false; // Show the Window: the user wants to use the program, leave it in front
QSet<qint64> g_agents; // AI agents RYTE started: any window they open goes to the invisible screen (they ignore win_start)
QTimer *g_catcher = nullptr; // watches for those windows

struct Target {
	pid_t owner = 0;
	CGWindowID window = 0;
	CGRect frame = CGRectZero; // global, top-left origin, points
};

AgentScreen::Result failure(const QString &text)
{
	return { text, QString(), true };
}

void sleepMs(int ms)
{
	QEventLoop loop;
	QTimer::singleShot(ms, &loop, &QEventLoop::quit);
	loop.exec(QEventLoop::ExcludeUserInputEvents);
}

QString missingPermissions()
{
	QStringList missing;
	if (!CGPreflightScreenCaptureAccess()) missing << QStringLiteral("Screen Recording (to see the program)");
	if (!AXIsProcessTrusted()) missing << QStringLiteral("Accessibility (to move its window and send it input)");
	if (missing.isEmpty()) return {};
	return QStringLiteral("macOS has not allowed RYTE %1. Ask the user to allow RYTE in System Settings › Privacy & Security, then restart RYTE and try again.")
		.arg(missing.join(QStringLiteral(" and ")));
}

// A process and everything it started (a shell command's program is its child).
QList<pid_t> treeOf(pid_t root, int limit = 64)
{
	QList<pid_t> out;
	if (root <= 0) return out;
	out << root;
	for (int i = 0; i < out.size() && out.size() < limit; ++i) {
		pid_t children[64];
		const int n = proc_listchildpids(out[i], children, sizeof children);
		for (int k = 0; k < n && k < 64; ++k) {
			if (children[k] > 0 && !out.contains(children[k])) out << children[k];
		}
	}
	return out;
}

// The program being driven: win_start's, or one an agent started that the catcher adopted.
pid_t rootPid()
{
	if (g_process && g_process->state() != QProcess::NotRunning) return pid_t(g_process->processId());
	return g_adopted;
}

QList<pid_t> family()
{
	return treeOf(rootPid());
}

CGRect displayBounds()
{
	return g_display ? CGDisplayBounds([(CGVirtualDisplay *)g_display displayID]) : CGRectNull;
}

QString addDisplay()
{
	if (g_display) return {};
	Class descriptorClass = NSClassFromString(@"CGVirtualDisplayDescriptor"), displayClass = NSClassFromString(@"CGVirtualDisplay"),
		  settingsClass = NSClassFromString(@"CGVirtualDisplaySettings"), modeClass = NSClassFromString(@"CGVirtualDisplayMode");
	if (!descriptorClass || !displayClass || !settingsClass || !modeClass) return QStringLiteral("This macOS has no virtual displays, so programs cannot be started out of the user's sight.");
	CGVirtualDisplayDescriptor *descriptor = [[descriptorClass alloc] init];
	descriptor.queue = dispatch_get_main_queue();
	descriptor.name = @"RYTE AI Screen";
	descriptor.maxPixelsWide = kWidth;
	descriptor.maxPixelsHigh = kHeight;
	descriptor.sizeInMillimeters = CGSizeMake(kWidth * 25.4 / 96, kHeight * 25.4 / 96);
	descriptor.vendorID = 0x5259; // "RY"
	descriptor.productID = 0x5445;
	descriptor.serialNum = 1;
	CGVirtualDisplay *display = [[displayClass alloc] initWithDescriptor:descriptor];
	CGVirtualDisplaySettings *settings = [[settingsClass alloc] init];
	settings.hiDPI = 0;
	settings.modes = @[ [[modeClass alloc] initWithWidth:kWidth height:kHeight refreshRate:60] ];
	if (!display || ![display applySettings:settings]) return QStringLiteral("macOS did not add the invisible screen.");
	g_display = display;
	// shortcut: only its corner touches the user's screens (the pointer rarely wanders there), macOS may still snap it to an edge
	CGRect all = CGRectNull;
	CGDirectDisplayID ids[16];
	uint32_t count = 0;
	CGGetActiveDisplayList(16, ids, &count);
	for (uint32_t i = 0; i < count; ++i) {
		if (ids[i] != display.displayID) all = CGRectUnion(all, CGDisplayBounds(ids[i]));
	}
	CGDisplayConfigRef config = nullptr;
	if (!CGRectIsNull(all) && CGBeginDisplayConfiguration(&config) == kCGErrorSuccess) {
		CGConfigureDisplayOrigin(config, display.displayID, int32_t(CGRectGetMaxX(all)), int32_t(CGRectGetMaxY(all)));
		CGCompleteDisplayConfiguration(config, kCGConfigureForAppOnly);
	}
	sleepMs(300); // let the window server set it up
	return {};
}

// The biggest normal window of the program.
Target findWindow(int *count = nullptr)
{
	Target best;
	const QList<pid_t> pids = family();
	CFArrayRef list = CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements, kCGNullWindowID);
	if (!list) return best;
	double bestArea = 0;
	int n = 0;
	for (NSDictionary *info in (__bridge NSArray *)list) {
		const pid_t owner = [info[(id)kCGWindowOwnerPID] intValue];
		if (!pids.contains(owner) || [info[(id)kCGWindowLayer] intValue] != 0) continue;
		CGRect frame;
		if (!CGRectMakeWithDictionaryRepresentation((__bridge CFDictionaryRef)info[(id)kCGWindowBounds], &frame) || frame.size.width < 40 || frame.size.height < 40) continue;
		++n;
		if (frame.size.width * frame.size.height > bestArea) {
			bestArea = frame.size.width * frame.size.height;
			best = { owner, CGWindowID([info[(id)kCGWindowNumber] unsignedIntValue]), frame };
		}
	}
	CFRelease(list);
	if (count) *count = n;
	return best;
}

// Puts every window of the given processes at `to` (top-left, global points).
void moveWindowsOf(const QList<pid_t> &pids, CGPoint to)
{
	for (const pid_t pid : pids) {
		AXUIElementRef app = AXUIElementCreateApplication(pid);
		CFArrayRef windows = nullptr;
		if (AXUIElementCopyAttributeValue(app, kAXWindowsAttribute, (CFTypeRef *)&windows) == kAXErrorSuccess && windows) {
			for (CFIndex i = 0; i < CFArrayGetCount(windows); ++i) {
				AXValueRef at = AXValueCreate(AXValueType(kAXValueCGPointType), &to);
				AXUIElementSetAttributeValue((AXUIElementRef)CFArrayGetValueAtIndex(windows, i), kAXPositionAttribute, at);
				CFRelease(at);
			}
			CFRelease(windows);
		}
		CFRelease(app);
	}
}

void moveWindows(CGPoint to)
{
	moveWindowsOf(family(), to);
}

// The program's window, moved back to the invisible screen if it left it (a game that recreates its window).
Target target()
{
	Target t = findWindow();
	const CGRect screen = displayBounds();
	if (t.window && !CGRectIsNull(screen) && !CGRectContainsPoint(screen, t.frame.origin)) {
		moveWindows(screen.origin);
		g_userHasWindow = false;
		sleepMs(150);
		t = findWindow();
	}
	return t;
}

QImage capture(const Target &t, QString *title, QString *error)
{
	__block CGImageRef image = nullptr;
	__block NSString *name = nil;
	__block NSString *failed = nil;
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	[SCShareableContent getShareableContentExcludingDesktopWindows:YES onScreenWindowsOnly:NO completionHandler:^(SCShareableContent *content, NSError *contentError) {
		SCWindow *window = nil;
		for (SCWindow *w in content.windows) {
			if (w.windowID == t.window) window = w;
		}
		if (!window) {
			failed = contentError ? contentError.localizedDescription : @"The window could not be captured.";
			dispatch_semaphore_signal(done);
			return;
		}
		name = window.title;
		SCContentFilter *filter = [[SCContentFilter alloc] initWithDesktopIndependentWindow:window];
		SCStreamConfiguration *config = [[SCStreamConfiguration alloc] init];
		config.width = size_t(t.frame.size.width); // points, so picture pixels are input coordinates
		config.height = size_t(t.frame.size.height);
		config.showsCursor = NO;
		config.ignoreShadowsSingleWindow = YES;
		[SCScreenshotManager captureImageWithFilter:filter configuration:config completionHandler:^(CGImageRef captured, NSError *captureError) {
			if (captured) image = CGImageRetain(captured);
			else failed = captureError ? captureError.localizedDescription : @"The window could not be captured.";
			dispatch_semaphore_signal(done);
		}];
	}];
	if (dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC)) != 0) {
		*error = QStringLiteral("Capturing the window took longer than 10 s.");
		return {};
	}
	if (!image) {
		*error = QString::fromNSString(failed);
		return {};
	}
	QImage out(int(CGImageGetWidth(image)), int(CGImageGetHeight(image)), QImage::Format_ARGB32_Premultiplied);
	out.fill(Qt::black);
	CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
	CGContextRef context = CGBitmapContextCreate(out.bits(), size_t(out.width()), size_t(out.height()), 8, size_t(out.bytesPerLine()), space,
		kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);
	CGContextDrawImage(context, CGRectMake(0, 0, out.width(), out.height()), image);
	CGContextRelease(context);
	CGColorSpaceRelease(space);
	CGImageRelease(image);
	if (title) *title = QString::fromNSString(name ?: @"");
	return out;
}

bool programRunning()
{
	if (g_process && g_process->state() != QProcess::NotRunning) return true;
	return g_adopted > 0 && ::kill(g_adopted, 0) == 0; // an adopted program: alive if it still answers
}

QString printed()
{
	const QString out = QString::fromUtf8(g_output).right(2000);
	g_output.clear();
	return out;
}

// A picture of the window after an action, saved where the AI Screen tab reads it.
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
	const QImage image = t.window ? capture(t, &title, &error) : QImage();
	if (!t.window) error = QStringLiteral("The program has no window open (yet).");
	AgentScreen::record(shown, x, y, !error.isEmpty());
	AgentScreen::Result r;
	if (!error.isEmpty()) {
		r = failure(QStringLiteral("Done: %1, but no picture: %2").arg(shown, error));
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

// Keys go to the program's process only (macOS delivers them even when it is not in front).
void post(const Target &t, CGEventRef e)
{
	if (!e) return;
	CGEventSetIntegerValueField(e, CGEventField(91), t.window); // window under the pointer
	CGEventSetIntegerValueField(e, CGEventField(92), t.window); // window that can handle the event
	CGEventPostToPid(t.owner, e);
	CFRelease(e);
}

// macOS drops mouse events posted to one process, so mouse input goes through the system at the window on the
// invisible screen and the pointer jumps straight back: it is away for a few milliseconds per event.
// shortcut: the user's pointer flickers during win_click/drag/scroll, find a per-process route if macOS ever allows one
pid_t frontPid();
void giveKeyboardBack(pid_t to);

class PointerAway
{
public:
	PointerAway()
	{
		CGEventRef now = CGEventCreate(nullptr);
		m_back = CGEventGetLocation(now);
		CFRelease(now);
		m_front = frontPid();
	}
	~PointerAway()
	{
		CGWarpMouseCursorPosition(m_back);
		CGAssociateMouseAndMouseCursorPosition(true);
		// a click brings the program to the front: give the user's app its keyboard back
		QThread::msleep(30);
		if (family().contains(frontPid())) giveKeyboardBack(family().contains(m_front) ? g_userApp : m_front);
	}
	void post(CGEventRef e)
	{
		CGEventPost(kCGHIDEventTap, e);
		CFRelease(e);
	}

private:
	CGPoint m_back;
	pid_t m_front;
};

CGEventRef mouse(CGEventType type, CGPoint at, CGMouseButton button, int clicks)
{
	CGEventRef e = CGEventCreateMouseEvent(nullptr, type, at, button);
	CGEventSetIntegerValueField(e, kCGMouseEventClickState, clicks);
	return e;
}

CGPoint global(const Target &t, int x, int y)
{
	return CGPointMake(t.frame.origin.x + x, t.frame.origin.y + y);
}

const QHash<QString, CGKeyCode> &keyCodes()
{
	static const QHash<QString, CGKeyCode> codes = [] {
		QHash<QString, CGKeyCode> c {
			{ "return", kVK_Return }, { "enter", kVK_Return }, { "tab", kVK_Tab }, { "space", kVK_Space }, { "backspace", kVK_Delete },
			{ "delete", kVK_ForwardDelete }, { "escape", kVK_Escape }, { "esc", kVK_Escape }, { "left", kVK_LeftArrow }, { "right", kVK_RightArrow },
			{ "up", kVK_UpArrow }, { "down", kVK_DownArrow }, { "home", kVK_Home }, { "end", kVK_End }, { "pageup", kVK_PageUp }, { "pagedown", kVK_PageDown },
			{ "shift", kVK_Shift }, { "ctrl", kVK_Control }, { "alt", kVK_Option }, { "cmd", kVK_Command },
			{ "-", kVK_ANSI_Minus }, { "=", kVK_ANSI_Equal }, { "[", kVK_ANSI_LeftBracket }, { "]", kVK_ANSI_RightBracket }, { ";", kVK_ANSI_Semicolon },
			{ "'", kVK_ANSI_Quote }, { ",", kVK_ANSI_Comma }, { ".", kVK_ANSI_Period }, { "/", kVK_ANSI_Slash }, { "\\", kVK_ANSI_Backslash }, { "`", kVK_ANSI_Grave },
		};
		const CGKeyCode letters[] = { kVK_ANSI_A, kVK_ANSI_B, kVK_ANSI_C, kVK_ANSI_D, kVK_ANSI_E, kVK_ANSI_F, kVK_ANSI_G, kVK_ANSI_H, kVK_ANSI_I, kVK_ANSI_J,
			kVK_ANSI_K, kVK_ANSI_L, kVK_ANSI_M, kVK_ANSI_N, kVK_ANSI_O, kVK_ANSI_P, kVK_ANSI_Q, kVK_ANSI_R, kVK_ANSI_S, kVK_ANSI_T, kVK_ANSI_U, kVK_ANSI_V,
			kVK_ANSI_W, kVK_ANSI_X, kVK_ANSI_Y, kVK_ANSI_Z };
		for (int i = 0; i < 26; ++i) c.insert(QString(QChar('a' + i)), letters[i]);
		const CGKeyCode digits[] = { kVK_ANSI_0, kVK_ANSI_1, kVK_ANSI_2, kVK_ANSI_3, kVK_ANSI_4, kVK_ANSI_5, kVK_ANSI_6, kVK_ANSI_7, kVK_ANSI_8, kVK_ANSI_9 };
		for (int i = 0; i < 10; ++i) c.insert(QString::number(i), digits[i]);
		const CGKeyCode f[] = { kVK_F1, kVK_F2, kVK_F3, kVK_F4, kVK_F5, kVK_F6, kVK_F7, kVK_F8, kVK_F9, kVK_F10, kVK_F11, kVK_F12 };
		for (int i = 0; i < 12; ++i) c.insert(QStringLiteral("f%1").arg(i + 1), f[i]);
		return c;
	}();
	return codes;
}

QString pressKeys(const Target &t, const QString &combo, int holdMs)
{
	CGEventFlags flags = 0;
	CGKeyCode code = 0xFFFF;
	const QStringList parts = combo.toLower().split(QLatin1Char('+'), Qt::SkipEmptyParts);
	for (int i = 0; i < parts.size(); ++i) {
		const QString p = parts[i].trimmed();
		const bool last = i == parts.size() - 1;
		if (!last && (p == QLatin1String("cmd") || p == QLatin1String("command") || p == QLatin1String("meta"))) flags |= kCGEventFlagMaskCommand;
		else if (!last && (p == QLatin1String("ctrl") || p == QLatin1String("control"))) flags |= kCGEventFlagMaskControl;
		else if (!last && (p == QLatin1String("alt") || p == QLatin1String("option"))) flags |= kCGEventFlagMaskAlternate;
		else if (!last && p == QLatin1String("shift")) flags |= kCGEventFlagMaskShift;
		else if (last && keyCodes().contains(p)) code = keyCodes().value(p);
		else return QStringLiteral("Unknown key \"%1\" in %2. Use names like A, 7, Space, Return, Escape, Left, F5, joined with Cmd/Ctrl/Alt/Shift.").arg(parts[i], combo);
	}
	if (code == 0xFFFF) return QStringLiteral("No key in \"%1\".").arg(combo);
	CGEventRef down = CGEventCreateKeyboardEvent(nullptr, code, true);
	CGEventSetFlags(down, flags);
	post(t, down);
	sleepMs(qBound(30, holdMs, 5000)); // games read how long a key is held
	CGEventRef up = CGEventCreateKeyboardEvent(nullptr, code, false);
	CGEventSetFlags(up, flags);
	post(t, up);
	return {};
}

void quitProgram()
{
	for (const pid_t pid : family()) ::kill(pid, SIGTERM);
	g_adopted = 0;
	if (!g_process) return;
	g_process->terminate();
	if (!g_process->waitForFinished(3000)) g_process->kill();
	delete g_process;
}

// The app in front right now (NSWorkspace's answer is only refreshed by notifications RYTE does not get while it works).
pid_t frontPid()
{
	ProcessSerialNumber psn;
	pid_t pid = 0;
	if (GetFrontProcess(&psn) == noErr) GetProcessPID(&psn, &pid);
	return pid;
}

void giveKeyboardBack(pid_t to)
{
	if (to > 0) [[NSRunningApplication runningApplicationWithProcessIdentifier:to] activateWithOptions:0];
}

// Whenever the program comes to the front (when it starts, on a click, or by itself), the user's app gets the keyboard back.
void watchFocus(pid_t userApp)
{
	g_userApp = userApp;
	g_userHasWindow = false;
	if (!g_focus) {
		g_focus = new QTimer;
		QObject::connect(g_focus, &QTimer::timeout, [] {
			if (!programRunning()) return;
			const pid_t front = frontPid();
			if (!family().contains(front)) g_userApp = front;
			else if (!g_userHasWindow) giveKeyboardBack(g_userApp);
		});
	}
	g_focus->start(100);
}

void unwatchFocus()
{
	if (g_focus) g_focus->stop();
	g_userApp = 0;
}

// The AI Screen tab follows the program between the AI's steps, a few pictures a second.
void startLive()
{
	if (!g_live) {
		g_live = new QTimer;
		QObject::connect(g_live, &QTimer::timeout, [] {
			if (!programRunning()) return;
			const Target t = findWindow();
			QString error;
			const QImage image = t.window ? capture(t, nullptr, &error) : QImage();
			if (image.isNull()) return;
			QSaveFile frame(AgentScreen::folder() + QStringLiteral("/frame.jpg"));
			if (frame.open(QIODevice::WriteOnly) && image.save(&frame, "JPG", 80)) frame.commit();
		});
	}
	g_live->start(400);
}

QString ownerName(pid_t pid)
{
	NSRunningApplication *app = [NSRunningApplication runningApplicationWithProcessIdentifier:pid];
	return app.localizedName.length ? QString::fromNSString(app.localizedName) : QStringLiteral("a program");
}

// An agent ignored win_start and launched a windowed program itself: move its window off the user's screen,
// and adopt it so the agent can still see and drive it with win_screenshot/win_click. The user's own apps are
// never descendants of the agent RYTE started, so they are never touched.
void catchStray()
{
	if (g_agents.isEmpty() || !AXIsProcessTrusted()) return;
	QSet<pid_t> fromAgents;
	for (const qint64 a : g_agents)
		for (const pid_t p : treeOf(pid_t(a), 256)) fromAgents.insert(p);
	const QList<pid_t> mine = family(); // already moved and driven; leave it to target()
	const CGRect screen = displayBounds();
	CFArrayRef list = CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements, kCGNullWindowID);
	if (!list) return;
	for (NSDictionary *info in (__bridge NSArray *)list) {
		const pid_t owner = [info[(id)kCGWindowOwnerPID] intValue];
		if (owner == getpid() || !fromAgents.contains(owner) || mine.contains(owner) || [info[(id)kCGWindowLayer] intValue] != 0) continue;
		CGRect frame;
		if (!CGRectMakeWithDictionaryRepresentation((__bridge CFDictionaryRef)info[(id)kCGWindowBounds], &frame) || frame.size.width < 40 || frame.size.height < 40) continue;
		if (!CGRectIsNull(screen) && CGRectContainsPoint(screen, frame.origin)) continue; // already out of sight
		if (addDisplay().isEmpty()) {
			moveWindowsOf({ owner }, displayBounds().origin);
			if (!programRunning()) { // nothing is being driven yet: make this the program the agent plays
				g_adopted = owner;
				g_shown = ownerName(owner);
				AgentScreen::beginSession(owner, g_shown, QString(), QStringLiteral("window"));
				watchFocus(0); // learns the user's app when they next focus it; until then it won't steal the keyboard
				startLive();
			}
		}
	}
	CFRelease(list);
}

AgentScreen::Result start(const QJsonObject &args)
{
	quitProgram();
	if (const QString missing = missingPermissions(); !missing.isEmpty()) {
		CGRequestScreenCaptureAccess(); // the system asks once
		const void *keys[] = { kAXTrustedCheckOptionPrompt };
		const void *values[] = { kCFBooleanTrue };
		CFDictionaryRef options = CFDictionaryCreate(nullptr, keys, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
		AXIsProcessTrustedWithOptions(options);
		CFRelease(options);
		return failure(missing);
	}
	const QString cwd = args.value(QStringLiteral("cwd")).toString();
	QString program = args.value(QStringLiteral("app")).toString();
	QStringList arguments;
	QString shown = QFileInfo(program).fileName();
	if (program.endsWith(QLatin1String(".app")) || program.endsWith(QLatin1String(".app/"))) {
		const QString contents = QDir(program).filePath(QStringLiteral("Contents"));
		const QString exe = QSettings(contents + QStringLiteral("/Info.plist"), QSettings::NativeFormat).value(QStringLiteral("CFBundleExecutable")).toString();
		program = contents + QStringLiteral("/MacOS/") + exe; // run directly, so it is our child and its pid is known
	}
	if (program.isEmpty()) {
		const QString command = args.value(QStringLiteral("command")).toString();
		if (command.trimmed().isEmpty()) return failure(QStringLiteral("Give `app` (a .app or executable) or `command` (a shell command that runs the program)."));
		program = QStringLiteral("/bin/zsh");
		arguments = { QStringLiteral("-lc"), command }; // the user's PATH, so cargo, npm, python and friends are found
		shown = command.left(60);
	} else if (!QFileInfo(program).isExecutable()) {
		return failure(QStringLiteral("%1 is not a program that can be run.").arg(program));
	}
	if (const QString error = addDisplay(); !error.isEmpty()) return failure(error);
	g_output.clear();
	const pid_t before = frontPid();
	watchFocus(before);
	g_process = new QProcess;
	g_process->setProcessChannelMode(QProcess::MergedChannels);
	QObject::connect(g_process, &QProcess::finished, g_process, [] {
		QTimer::singleShot(0, [] { // the program quit by itself: take the invisible screen away too
			if (programRunning()) return;
			if (g_live) g_live->stop();
			unwatchFocus();
			g_display = nil;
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
	// its first window appears wherever macOS puts it; move it to the invisible screen as soon as it exists
	const int waitMs = qBound(1, args.value(QStringLiteral("wait_s")).toInt(5), 120) * 1000;
	for (int waited = 0; waited < waitMs && programRunning(); waited += 50) {
		if (findWindow().window) {
			target();
			// a program comes to the front when it starts (games do): give the user's app its keyboard back; keys reach the program anyway
			if (family().contains(frontPid())) giveKeyboardBack(before);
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

bool running()
{
	return programRunning();
}

void stop()
{
	if (g_live) g_live->stop();
	unwatchFocus();
	const bool had = g_process || g_adopted || g_display;
	quitProgram();
	g_display = nil; // releasing it removes the screen
	if (had) AgentScreen::endSession();
}

void watchAgent(qint64 pid)
{
	if (pid <= 0) return;
	g_agents.insert(pid);
	addDisplay(); // make the invisible screen now, so catching a window is instant: no 300 ms setup while it shows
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
	if (g_adopted && !g_process) { stop(); return; } // a caught program: shut it down and take the screen away
	if (!programRunning() && g_display) g_display = nil; // the screen we made up front but never needed
}

void showWindow()
{
	const Target t = findWindow();
	if (!t.window) return;
	const CGRect main = CGDisplayBounds(CGMainDisplayID());
	moveWindows(CGPointMake(main.origin.x + qMax(0.0, (main.size.width - t.frame.size.width) / 2), main.origin.y + 60));
	g_userHasWindow = true;
	[[NSRunningApplication runningApplicationWithProcessIdentifier:t.owner] activateWithOptions:NSApplicationActivateAllWindows];
}

AgentScreen::Result call(const QString &tool, const QJsonObject &args)
{
	if (tool == QLatin1String("win_start")) return start(args);
	if (tool == QLatin1String("win_stop")) {
		const bool was = programRunning();
		stop(); // also takes the invisible screen away when the program had quit by itself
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
	if (!t.window) return picture(tool, -1, -1, QStringLiteral("The program has no window open (yet)."));
	const int x = args.value(QStringLiteral("x")).toInt(), y = args.value(QStringLiteral("y")).toInt();
	if (tool == QLatin1String("win_click")) {
		const QString button = args.value(QStringLiteral("button")).toString(QStringLiteral("left"));
		const CGPoint at = global(t, x, y);
		const bool right = button == QLatin1String("right");
		const CGMouseButton b = right ? kCGMouseButtonRight : kCGMouseButtonLeft;
		for (int i = 1; i <= (button == QLatin1String("double") ? 2 : 1); ++i) {
			PointerAway away; // about 60 ms per click
			away.post(mouse(right ? kCGEventRightMouseDown : kCGEventLeftMouseDown, at, b, i));
			// a program that is not in front gets no pointer moves, so a drag at the same spot tells it where the button went down (GLFW games)
			away.post(mouse(right ? kCGEventRightMouseDragged : kCGEventLeftMouseDragged, at, b, i));
			QThread::msleep(50); // a frame or more, so a game sees the button down
			away.post(mouse(right ? kCGEventRightMouseUp : kCGEventLeftMouseUp, at, b, i));
		}
		return picture(QStringLiteral("%1 click at %2, %3").arg(button).arg(x).arg(y), x, y);
	}
	if (tool == QLatin1String("win_drag")) {
		const int x2 = args.value(QStringLiteral("x2")).toInt(), y2 = args.value(QStringLiteral("y2")).toInt();
		{
			PointerAway away; // the whole drag, about 0.2 s
			away.post(mouse(kCGEventLeftMouseDown, global(t, x, y), kCGMouseButtonLeft, 1));
			for (int i = 1; i <= 12; ++i) {
				QThread::msleep(16);
				away.post(mouse(kCGEventLeftMouseDragged, global(t, x + (x2 - x) * i / 12, y + (y2 - y) * i / 12), kCGMouseButtonLeft, 1));
			}
			away.post(mouse(kCGEventLeftMouseUp, global(t, x2, y2), kCGMouseButtonLeft, 1));
		}
		return picture(QStringLiteral("drag %1, %2 → %3, %4").arg(x).arg(y).arg(x2).arg(y2), x2, y2);
	}
	if (tool == QLatin1String("win_scroll")) {
		const int notches = args.value(QStringLiteral("notches")).toInt();
		PointerAway away;
		away.post(mouse(kCGEventMouseMoved, global(t, x, y), kCGMouseButtonLeft, 0));
		CGEventRef e = CGEventCreateScrollWheelEvent(nullptr, kCGScrollEventUnitLine, 1, -notches);
		CGEventSetLocation(e, global(t, x, y));
		away.post(e);
		return picture(QStringLiteral("scroll %1 at %2, %3").arg(notches).arg(x).arg(y), x, y);
	}
	if (tool == QLatin1String("win_key")) {
		const QString keys = args.value(QStringLiteral("keys")).toString();
		const int hold = args.value(QStringLiteral("hold_ms")).toInt(60);
		const QString error = pressKeys(t, keys, hold);
		return picture(hold > 100 ? QStringLiteral("hold %1 for %2 ms").arg(keys).arg(hold) : QStringLiteral("press ") + keys, -1, -1, error);
	}
	if (tool == QLatin1String("win_type")) {
		const QString text = args.value(QStringLiteral("text")).toString();
		for (const QChar c : text) {
			if (c == QLatin1Char('\n')) {
				post(t, CGEventCreateKeyboardEvent(nullptr, kVK_Return, true));
				post(t, CGEventCreateKeyboardEvent(nullptr, kVK_Return, false));
			} else {
				const UniChar u = c.unicode();
				for (const bool down : { true, false }) {
					CGEventRef e = CGEventCreateKeyboardEvent(nullptr, 0, down);
					CGEventKeyboardSetUnicodeString(e, 1, &u);
					post(t, e);
				}
			}
			sleepMs(8);
		}
		return picture(QStringLiteral("type \"%1\"").arg(text.left(60)));
	}
	return failure(QStringLiteral("No tool named %1").arg(tool));
}

}
