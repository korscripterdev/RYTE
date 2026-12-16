#include "collab/Collab.h"
#include "collab/CollabSettingsDialog.h"
#include "collab/UnityCollab.h"
#include <QApplication>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QSignalSpy>
#include <QTabWidget>
#include <QTest>
#include <QUuid>

class TestUnityCollab : public QObject
{
	Q_OBJECT
	static bool write(const QString &root, const QString &path, const QByteArray &bytes)
	{
		const auto full = QDir(root).filePath(path);
		QDir().mkpath(QFileInfo(full).absolutePath());
		QFile f(full);
		return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
	}
	static QByteArray read(const QString &root, const QString &path)
	{
		QFile f(QDir(root).filePath(path));
		return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
	}
	static bool project(const QString &root)
	{
		return write(root, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.6.8f1\n") &&
			   write(root, "Packages/manifest.json", "{\"dependencies\":{}}") &&
			   write(root, "Assets/Game.cs", "class Game {}\n") &&
			   write(root, "Assets/Game.cs.meta",
					 "fileFormatVersion: 2\nguid: 01234567890123456789012345678901\n") &&
			   write(root, "Assets/Main.unity", QByteArray(100000, 's')) &&
			   write(root, "Assets/Main.unity.meta",
					 "fileFormatVersion: 2\nguid: 11234567890123456789012345678901\n");
	}
	struct Pair {
		QTemporaryDir hostRoot, guestRoot;
		CollabSession host, guest;
		UnityCollab a{&host}, b{&guest};
		bool join()
		{
			QString error;
			if (!project(hostRoot.path()) || !host.host(hostRoot.path(), 0, "Mac", &error, true))
				return false;
			QObject::connect(&host, &CollabSession::joinRequested, &host,
							 [this](const QString &id) { host.admit(id, true); });
			QSignalSpy joined(&guest, &CollabSession::joined);
			guest.join("127.0.0.1", host.port(), host.code(), "Windows");
			return joined.wait(3000);
		}
	};
  private slots:
	void settingsKeepTabsStableAndCancelOnEscape()
	{
		auto *dialog = new CollabSettingsDialog({}, nullptr);
		auto *tabs = dialog->findChild<QTabWidget *>();
		QVERIFY(tabs);
		QCOMPARE(tabs->count(), 3);
		dialog->findChild<QComboBox *>("CollabEngine")->setCurrentIndex(2);
		QCOMPARE(dialog->options().engine, 2);
		QVERIFY(tabs->isTabEnabled(1));
		auto *panel = new QWidget;
		dialog->setPanel(1, panel);
		delete panel; // Session destruction must not remove a tab or shift AI into its slot.
		QCOMPARE(tabs->count(), 3);
		dialog->setPanel(1, new QWidget);
		QCOMPARE(tabs->count(), 3);
		CollabSession host;
		QTemporaryDir root;
		QString error;
		QVERIFY(host.host(root.path(), 0, "Host", &error, true));
		dialog->setSession(&host);
		QVERIFY(!dialog->findChild<QComboBox *>("CollabEngine")->isEnabled());
		host.leave();
		QVERIFY(dialog->findChild<QComboBox *>("CollabEngine")->isEnabled());
		QSignalSpy closing(dialog, &CollabSettingsDialog::closing);
		dialog->show();
		QTest::keyClick(dialog, Qt::Key_Escape);
		QCOMPARE(closing.size(), 1);
	}
	void unrealProfileAndBinarySidecars()
	{
		using Kind = UnityProject::Kind;
		QTemporaryDir source, destination;
		QVERIFY(write(source.path(), "Demo.uproject", R"({"FileVersion":3,"EngineAssociation":"5.6"})"));
		QVERIFY(write(source.path(), "Config/DefaultEngine.ini", "[/Script/Engine.Engine]"));
		QVERIFY(write(source.path(), "Source/Demo/Game.cpp", "void tick() {}"));
		QVERIFY(write(source.path(), "Content/Main.umap", QByteArray(90000, 'm')));
		QVERIFY(write(source.path(), "Content/Main.uexp", QByteArray(20000, 'e')));
		QVERIFY(write(source.path(), "Content/Main.ubulk", QByteArray(50000, 'b')));
		QVERIFY(write(source.path(), "Plugins/Test/Source/Test.cpp", "void run() {}"));
		QVERIFY(write(source.path(), "Plugins/Test/Binaries/Win64/plugin.dll", "local"));
		QVERIFY(write(source.path(), "Saved/Autosaves/temp.umap", "local"));
		QVERIFY(write(source.path(), "Intermediate/build.tmp", "local"));
		const auto snapshot = UnityProject::scan(source.path(), {}, Kind::Unreal);
		QVERIFY2(snapshot.error.isEmpty(), qPrintable(snapshot.error));
		QCOMPARE(snapshot.files.size(), 7);
		QVERIFY(!UnityProject::portablePath("Plugins/Test/Binaries/Win64/plugin.dll", Kind::Unreal));
		QVERIFY(!UnityProject::portablePath("Content/CON.uasset", Kind::Unreal));
		QVERIFY(UnityProject::liveText("Source/Demo/Game.cpp", Kind::Unreal));
		QVERIFY(!UnityProject::liveText("Content/Main.umap", Kind::Unreal));
		CollabSession host, guest;
		UnityCollab a(&host, Kind::Unreal), b(&guest, Kind::Unreal);
		QString error;
		QVERIFY(host.host(source.path(), 0, "Mac", &error, true));
		connect(&host, &CollabSession::joinRequested, &host,
				[&](const QString &id) { host.admit(id, true); });
		QSignalSpy joined(&guest, &CollabSession::joined);
		guest.join("127.0.0.1", host.port(), host.code(), "Windows");
		QVERIFY(joined.wait(3000));
		QVERIFY(a.configure(source.path(), &error));
		QVERIFY(b.configure(destination.path(), &error));
		b.synchronize();
		QTRY_COMPARE_WITH_TIMEOUT(UnityProject::scan(destination.path(), {}, Kind::Unreal).files.size(), 7,
								  10000);
		QTRY_VERIFY_WITH_TIMEOUT(!b.busy(), 5000);
		for (const auto &path : snapshot.files.keys())
			QCOMPARE(read(source.path(), path), read(destination.path(), path));
		QVERIFY(!QFileInfo::exists(QDir(destination.path()).filePath("Saved")));
		b.reserve("Content/Main");
		QTRY_VERIFY(!b.reservations().value("Content/Main").isEmpty());
		QVERIFY(write(destination.path(), "Content/Main.umap", QByteArray(90001, 'n')));
		b.refresh();
		QTRY_VERIFY(!b.busy());
		QVERIFY(b.publish("Content/Main"));
		QTRY_COMPARE_WITH_TIMEOUT(read(source.path(), "Content/Main.umap"), QByteArray(90001, 'n'), 10000);
		QCOMPARE(read(source.path(), "Content/Main.uexp"), QByteArray(20000, 'e'));
	}
	void engineMismatchCannotMixProjects()
	{
		QTemporaryDir source, destination;
		QVERIFY(project(source.path()));
		CollabSession host, guest;
		UnityCollab a(&host), b(&guest, UnityProject::Kind::Unreal);
		QString error;
		QVERIFY(host.host(source.path(), 0, "Host", &error, true));
		connect(&host, &CollabSession::joinRequested, &host,
				[&](const QString &id) { host.admit(id, true); });
		QSignalSpy joined(&guest, &CollabSession::joined);
		guest.join("127.0.0.1", host.port(), host.code(), "Guest");
		QVERIFY(joined.wait(3000));
		QVERIFY(a.configure(source.path(), &error));
		QVERIFY(b.configure(destination.path(), &error));
		b.synchronize();
		QTRY_COMPARE(b.status(), QString("engine-mismatch"));
		QVERIFY(QDir(destination.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty());
	}
	void portablePathsAndGeneratedFolders()
	{
		QVERIFY(UnityProject::portablePath("Assets/코드/Game.cs"));
		for (const auto &p :
			 {"Assets/../secret", "C:/Assets/a", "Assets/NUL.txt", "Assets/a:ads", "Assets/a\\b",
			  "Library/file", "Assets/dir./file", "Assets/CON.meta", "Assets/.git/config"})
			QVERIFY2(!UnityProject::portablePath(p), p);
		QTemporaryDir root;
		QVERIFY(project(root.path()));
		QVERIFY(write(root.path(), "Library/cache", "private"));
		QVERIFY(write(root.path(), "Temp/build", "private"));
		const auto scan = UnityProject::scan(root.path());
		QVERIFY2(scan.error.isEmpty(), qPrintable(scan.error));
		QCOMPARE(scan.version, QStringLiteral("6000.6.8f1"));
		QCOMPARE(scan.files.size(), 6);
		QVERIFY(write(root.path(), "Assets/missing.png", "x"));
		QVERIFY(UnityProject::scan(root.path()).error.startsWith("missing-meta"));
	}
	void godotFlatLayoutImportSidecarsAndApply()
	{
		using Kind = UnityProject::Kind;
		QTemporaryDir root, stage;
		// A minimal Godot project: flat layout, project.godot descriptor, a script, a scene and an imported asset.
		QVERIFY(write(root.path(), "project.godot", "config_version=5\n[application]\nconfig/name=\"Demo\"\n"));
		QVERIFY(write(root.path(), "player.gd", "extends Node\n"));
		QVERIFY(write(root.path(), "scenes/Main.tscn", "[gd_scene]\n"));
		QVERIFY(write(root.path(), "icon.svg", "<svg/>"));
		QVERIFY(write(root.path(), "icon.svg.import", "[remap]\n"));
		QVERIFY(write(root.path(), ".godot/cache.bin", QByteArray(100, 'x'))); // engine cache: must stay local
		QVERIFY(write(root.path(), ".gitignore", "*\n"));

		const auto snap = UnityProject::scan(root.path(), {}, Kind::Godot);
		QVERIFY2(snap.error.isEmpty(), qPrintable(snap.error));
		QVERIFY(snap.files.contains("project.godot"));
		QVERIFY(snap.files.contains("player.gd"));
		QVERIFY(snap.files.contains("scenes/Main.tscn"));
		QVERIFY(snap.files.contains("icon.svg.import"));
		QVERIFY(!snap.files.contains(".godot/cache.bin")); // dot-dir cache excluded, not an error
		QVERIFY(!snap.files.contains(".gitignore"));

		QVERIFY(UnityProject::liveText("player.gd", Kind::Godot));
		QVERIFY(!UnityProject::liveText("icon.svg", Kind::Godot));
		QVERIFY(UnityProject::portablePath("scenes/Main.tscn", Kind::Godot));
		QVERIFY(!UnityProject::portablePath(".godot/x", Kind::Godot));
		QCOMPARE(UnityProject::group("icon.svg.import", Kind::Godot), QStringLiteral("icon.svg"));
		QCOMPARE(UnityProject::engineName(Kind::Godot), QStringLiteral("godot"));
		QVERIFY(UnityProject::scan(QDir::tempPath(), {}, Kind::Godot).error.startsWith("not-godot-project"));

		// Apply an incoming code change through the safe path (compare-and-swap).
		QVERIFY(write(stage.path(), "new", "extends Node2D\n"));
		UnityProject::Staged update;
		update.path = "player.gd";
		update.base = UnityProject::hash(root.path(), "player.gd", nullptr, Kind::Godot);
		update.source = stage.filePath("new");
		update.size = 15;
		update.hash = QString::fromLatin1(
			QCryptographicHash::hash("extends Node2D\n", QCryptographicHash::Sha256).toHex());
		QString error;
		QVERIFY2(UnityProject::apply(root.path(), {update}, &error, Kind::Godot), qPrintable(error));
		QCOMPARE(read(root.path(), "player.gd"), QByteArray("extends Node2D\n"));
	}
	void compareAndSwapAndRecovery()
	{
		QTemporaryDir root, stage;
		QVERIFY(project(root.path()));
		const auto old = UnityProject::hash(root.path(), "Assets/Game.cs");
		QVERIFY(write(stage.path(), "new", "class New {}"));
		UnityProject::Staged update;
		update.path = "Assets/Game.cs";
		update.base = old;
		update.source = stage.filePath("new");
		update.size = 12;
		update.hash =
			QString::fromLatin1(QCryptographicHash::hash("class New {}", QCryptographicHash::Sha256).toHex());
		QString error;
		QVERIFY(write(root.path(), "Assets/Game.cs", "local unsent work"));
		QVERIFY(!UnityProject::apply(root.path(), {update}, &error));
		QCOMPARE(error, QStringLiteral("conflict"));
		QCOMPARE(read(root.path(), "Assets/Game.cs"), QByteArray("local unsent work"));
		update.base = UnityProject::hash(root.path(), update.path);
		QVERIFY2(UnityProject::apply(root.path(), {update}, &error), qPrintable(error));
		QCOMPARE(read(root.path(), update.path), QByteArray("class New {}"));
		QVERIFY(
			QDir(root.filePath(".ryte-unity/recovery")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() ==
			1);
	}
	void synchronizeBinaryMetadataAndBidirectionalCode()
	{
		Pair p;
		QVERIFY(p.join());
		QString error;
		QVERIFY(p.a.configure(p.hostRoot.path(), &error));
		QTRY_VERIFY(!p.a.local().isEmpty());
		QVERIFY(p.b.configure(p.guestRoot.path(), &error));
		p.b.synchronize();
		QTRY_COMPARE_WITH_TIMEOUT(read(p.guestRoot.path(), "Assets/Main.unity").size(), 100000, 10000);
		QTRY_VERIFY_WITH_TIMEOUT(!p.b.busy(), 10000);
		QCOMPARE(read(p.hostRoot.path(), "Assets/Main.unity.meta"),
				 read(p.guestRoot.path(), "Assets/Main.unity.meta"));
		QCOMPARE(read(p.hostRoot.path(), "Assets/Game.cs"), read(p.guestRoot.path(), "Assets/Game.cs"));
		QVERIFY(write(p.guestRoot.path(), "Assets/Game.cs", "class FromWindows {}\r\n"));
		QVERIFY(p.b.publish("Assets/Game.cs"));
		QTRY_COMPARE_WITH_TIMEOUT(read(p.hostRoot.path(), "Assets/Game.cs"),
								  QByteArray("class FromWindows {}\r\n"), 5000);
		QTRY_VERIFY(!p.b.busy());
		QVERIFY(write(p.hostRoot.path(), "Assets/Game.cs", "class FromMac {}\n"));
		p.a.refresh();
		QTRY_COMPARE_WITH_TIMEOUT(read(p.guestRoot.path(), "Assets/Game.cs"),
								  QByteArray("class FromMac {}\n"), 7000);
		p.guest.leave();
		QVERIFY(!p.b.enabled());
		QVERIFY(p.host.isActive());
	}
	void reservationAndConflict()
	{
		Pair p;
		QVERIFY(p.join());
		QString error;
		QVERIFY(p.a.configure(p.hostRoot.path(), &error));
		QTRY_VERIFY(!p.a.local().isEmpty());
		QVERIFY(p.b.configure(p.guestRoot.path(), &error));
		p.b.synchronize();
		QTRY_VERIFY_WITH_TIMEOUT(!p.b.busy() && QFileInfo::exists(p.guestRoot.filePath("Assets/Main.unity")),
								 10000);
		QVERIFY(write(p.guestRoot.path(), "Assets/Main.unity", "Windows scene"));
		QVERIFY(!p.b.publish("Assets/Main.unity"));
		p.b.reserve("Assets/Main.unity");
		QTRY_COMPARE(p.b.reservations().value("Assets/Main.unity"), p.guest.myId());
		QVERIFY(write(p.hostRoot.path(), "Assets/Main.unity", "Mac scene"));
		p.a.refresh();
		QTRY_VERIFY(p.b.conflicts().contains("Assets/Main.unity"));
		QVERIFY(p.b.publish("Assets/Main.unity"));
		QTRY_COMPARE(p.b.status(), QStringLiteral("conflict"));
		QCOMPARE(read(p.hostRoot.path(), "Assets/Main.unity"), QByteArray("Mac scene"));
		QVERIFY(p.b.publish("Assets/Main.unity", true));
		QTRY_COMPARE(read(p.hostRoot.path(), "Assets/Main.unity"), QByteArray("Windows scene"));
		QTRY_VERIFY(!p.b.busy());
		p.guest.leave();
		QTRY_VERIFY(!p.a.reservations().contains("Assets/Main.unity"));
	}
	void existingIdenticalCopyDoesNotConflictDuringInitialScan()
	{
		Pair p;
		QVERIFY(p.join());
		QVERIFY(project(p.guestRoot.path()));
		QString error;
		QVERIFY(p.a.configure(p.hostRoot.path(), &error));
		QVERIFY(p.b.configure(p.guestRoot.path(), &error));
		p.b.synchronize();
		QTRY_VERIFY_WITH_TIMEOUT(!p.b.busy() && !p.b.remote().isEmpty(), 10000);
		QVERIFY(p.b.conflicts().isEmpty());
		QVERIFY(write(p.hostRoot.path(), "Assets/Game.cs", "class LatestHostSave {}\n"));
		p.a.refresh();
		QTRY_COMPARE_WITH_TIMEOUT(read(p.guestRoot.path(), "Assets/Game.cs"),
								  QByteArray("class LatestHostSave {}\n"), 7000);
	}

	void caseOnlyDifferencesBetweenExistingCopiesAreBlocked()
	{
		Pair p;
		QVERIFY(p.join());
		QVERIFY(project(p.guestRoot.path()));
		for (const auto &suffix : QStringList{"", ".meta"}) {
			const auto root = p.guestRoot.path() + "/Assets/";
			QVERIFY(QFile::rename(root + "Game.cs" + suffix, root + "temporary.cs" + suffix));
			QVERIFY(QFile::rename(root + "temporary.cs" + suffix, root + "game.cs" + suffix));
		}
		QString error;
		QVERIFY(p.a.configure(p.hostRoot.path(), &error));
		QVERIFY(p.b.configure(p.guestRoot.path(), &error));
		p.b.synchronize();
		QTRY_VERIFY_WITH_TIMEOUT(p.b.status().startsWith("case-collision"), 7000);
		QVERIFY(!p.b.pull("Assets/Game.cs", true));
		QCOMPARE(read(p.guestRoot.path(), "Assets/game.cs"), QByteArray("class Game {}\n"));
	}

	void localPackageCannotBypassValidationWithMetadata()
	{
		Pair p;
		QVERIFY(p.join());
		QString error;
		QVERIFY(p.a.configure(p.hostRoot.path(), &error));
		QTRY_VERIFY(!p.a.local().isEmpty());
		QVERIFY(p.b.configure(p.guestRoot.path(), &error));
		p.b.synchronize();
		QTRY_VERIFY_WITH_TIMEOUT(
			!p.b.busy() && QFileInfo::exists(p.guestRoot.filePath("Packages/manifest.json")), 10000);
		p.b.reserve("Packages/manifest.json");
		QTRY_COMPARE(p.b.reservations().value("Packages/manifest.json"), p.guest.myId());
		QVERIFY(write(p.guestRoot.path(), "Packages/manifest.json",
					  "{\"dependencies\":{\"local\":\"file:C:/private/package\"}}"));
		QVERIFY(write(p.guestRoot.path(), "Packages/manifest.json.meta", "{}"));
		QVERIFY(p.b.publish("Packages/manifest.json"));
		QTRY_COMPARE(p.b.status(), QStringLiteral("local-package"));
		QCOMPARE(read(p.hostRoot.path(), "Packages/manifest.json"), QByteArray("{\"dependencies\":{}}"));
	}

	void reservationProtectsAnOpenUnityScene()
	{
		Pair p;
		QVERIFY(p.join());
		QString error;
		QVERIFY(p.a.configure(p.hostRoot.path(), &error));
		QTRY_VERIFY(!p.a.local().isEmpty());
		QVERIFY(p.b.configure(p.guestRoot.path(), &error));
		p.b.synchronize();
		QTRY_VERIFY_WITH_TIMEOUT(!p.b.busy() && QFileInfo::exists(p.guestRoot.filePath("Assets/Main.unity")),
								 10000);
		p.b.reserve("Assets/Main.unity");
		QTRY_COMPARE(p.b.reservations().value("Assets/Main.unity"), p.guest.myId());
		QVERIFY(write(p.hostRoot.path(), "Assets/Main.unity", "a concurrent host save"));
		p.a.refresh();
		QTRY_VERIFY(p.b.conflicts().contains("Assets/Main.unity"));
		QCOMPARE(read(p.guestRoot.path(), "Assets/Main.unity"), QByteArray(100000, 's'));
		QVERIFY(p.b.pull("Assets/Main.unity", true));
		QTRY_COMPARE(read(p.guestRoot.path(), "Assets/Main.unity"), QByteArray("a concurrent host save"));
	}

	void protectLiveCodeAndSceneReservationBoundary()
	{
		Pair p;
		QVERIFY(p.join());
		QTextDocument scene;
		scene.setPlainText("scene text");
		p.host.share("Assets/Main.unity", &scene);
		QString error;
		QVERIFY(p.a.configure(p.hostRoot.path(), &error));
		QTRY_VERIFY(!p.a.local().isEmpty());
		QSignalSpy opens(&p.host, &CollabSession::openOnHost);
		p.guest.requestFile("Assets/Main.unity");
		QTest::qWait(30);
		QCOMPARE(opens.size(), 0);
		p.guest.requestFile("Assets/Game.cs");
		QTRY_COMPARE(opens.size(), 1);
		QVERIFY(p.b.configure(p.guestRoot.path(), &error));
		p.b.synchronize();
		QTRY_VERIFY_WITH_TIMEOUT(!p.b.busy() && QFileInfo::exists(p.guestRoot.filePath("Assets/Game.cs")),
								 10000);
		QVERIFY(write(p.guestRoot.path(), "Assets/Game.cs", "local unpublished code"));
		QVERIFY(!p.b.canAttachText("Assets/Game.cs", "class Game {}\n"));
		QCOMPARE(read(p.guestRoot.path(), "Assets/Game.cs"), QByteArray("local unpublished code"));
		QVERIFY(!p.b.canAttachText("Assets/Main.unity", "replace scene through text"));
	}

	void rejectVersionAndUnsolicitedWrites()
	{
		Pair p;
		QVERIFY(p.join());
		QString error;
		QVERIFY(p.a.configure(p.hostRoot.path(), &error));
		QTRY_VERIFY(!p.a.local().isEmpty());
		QVERIFY(project(p.guestRoot.path()));
		QVERIFY(
			write(p.guestRoot.path(), "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 2022.3.0f1\n"));
		QVERIFY(p.b.configure(p.guestRoot.path(), &error));
		QTRY_COMPARE(p.b.status(), QStringLiteral("version-mismatch"));
		QCOMPARE(read(p.guestRoot.path(), "Assets/Game.cs"), QByteArray("class Game {}\n"));
		QJsonObject file{{"path", "Assets/Game.cs"},
						 {"hash", QString(64, 'a')},
						 {"base", ""},
						 {"size", 5},
						 {"removed", false}};
		QJsonObject offer{{"v", 1},
						  {"kind", "offer"},
						  {"id", QUuid::createUuid().toString(QUuid::WithoutBraces)},
						  {"asset", "Assets/Game.cs"},
						  {"files", QJsonArray{file}}};
		QVERIFY(p.host.sendUnityMessage(offer));
		QTest::qWait(30);
		QCOMPARE(read(p.guestRoot.path(), "Assets/Game.cs"), QByteArray("class Game {}\n"));
	}
};
int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	if (app.arguments().value(1) == "--mirror") {
		const auto source = app.arguments().value(2), destination = app.arguments().value(3);
		QDir().mkpath(destination);
		CollabSession host, guest;
		UnityCollab sender(&host), receiver(&guest);
		QString error;
		if (!host.host(source, 0, "Source", &error, true))
			return 2;
		QObject::connect(&host, &CollabSession::joinRequested, &host,
						 [&](const QString &id) { host.admit(id, true); });
		QObject::connect(&guest, &CollabSession::joined, &guest, [&](const QStringList &) {
			if (!receiver.configure(destination, &error)) {
				qWarning() << error;
				app.exit(3);
				return;
			}
			receiver.synchronize();
		});
		QObject::connect(&receiver, &UnityCollab::changed, &receiver, [&] {
			if (receiver.busy() || receiver.local().isEmpty() || receiver.remote().isEmpty())
				return;
			if (receiver.local().size() != receiver.remote().size())
				return;
			const auto local = receiver.local(), remote = receiver.remote();
			for (auto it = remote.cbegin(); it != remote.cend(); ++it)
				if (local.value(it.key()).hash != it->hash)
					return;
			qInfo() << "Mirrored" << local.size() << "Unity files with identical hashes";
			app.exit(0);
		});
		if (!sender.configure(source, &error)) {
			qWarning() << error;
			return 4;
		}
		guest.join("127.0.0.1", host.port(), host.code(), "Destination");
		QTimer::singleShot(60000, &app, [&] {
			qWarning() << "Mirror timeout" << receiver.status();
			app.exit(5);
		});
		return app.exec();
	}
	TestUnityCollab test;
	return QTest::qExec(&test, argc, argv);
}
#include "tst_unitycollab.moc"
