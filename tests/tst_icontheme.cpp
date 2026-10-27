#include "theme/FileIconTheme.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

class TestIconTheme : public QObject
{
	Q_OBJECT

private:
	static QJsonObject theme()
	{
		QJsonObject defs;
		for (const char *id : { "_file", "_folder", "_folder_open", "_js", "_test_js", "_npm", "_py", "_src", "_src_open", "_js_light" }) {
			defs.insert(QString::fromLatin1(id), QJsonObject { { "iconPath", QStringLiteral("./icons/%1.svg").arg(QString::fromLatin1(id).mid(1)) } });
		}
		return QJsonObject {
			{ "iconDefinitions", defs },
			{ "file", "_file" }, { "folder", "_folder" }, { "folderExpanded", "_folder_open" },
			{ "fileExtensions", QJsonObject { { "js", "_js" }, { "test.js", "_test_js" } } },
			{ "fileNames", QJsonObject { { "package.json", "_npm" } } },
			{ "languageIds", QJsonObject { { "python", "_py" } } },
			{ "folderNames", QJsonObject { { "src", "_src" } } },
			{ "folderNamesExpanded", QJsonObject { { "src", "_src_open" } } },
			{ "light", QJsonObject { { "fileExtensions", QJsonObject { { "js", "_js_light" } } } } },
		};
	}

private slots:
	void lookups()
	{
		const FileIconTheme::Definitions d = FileIconTheme::parse(theme(), QStringLiteral("/themes/x"), false);
		QCOMPARE(d.iconPath(QStringLiteral("app.js"), false, false), QStringLiteral("/themes/x/icons/js.svg"));
		QCOMPARE(d.iconPath(QStringLiteral("App.JS"), false, false), QStringLiteral("/themes/x/icons/js.svg")); // case-insensitive
		QCOMPARE(d.iconPath(QStringLiteral("a.test.js"), false, false), QStringLiteral("/themes/x/icons/test_js.svg")); // longest extension
		QCOMPARE(d.iconPath(QStringLiteral("package.json"), false, false), QStringLiteral("/themes/x/icons/npm.svg")); // name beats extension
		QCOMPARE(d.iconPath(QStringLiteral("readme"), false, false), QStringLiteral("/themes/x/icons/file.svg"));
		QCOMPARE(d.iconPath(QStringLiteral("main.py"), false, false, [] { return QStringLiteral("python"); }), QStringLiteral("/themes/x/icons/py.svg"));
		QCOMPARE(d.iconPath(QStringLiteral("src"), true, false), QStringLiteral("/themes/x/icons/src.svg"));
		QCOMPARE(d.iconPath(QStringLiteral("src"), true, true), QStringLiteral("/themes/x/icons/src_open.svg"));
		QCOMPARE(d.iconPath(QStringLiteral("lib"), true, true), QStringLiteral("/themes/x/icons/folder_open.svg"));
		QCOMPARE(d.iconPath(QStringLiteral("lib"), true, false), QStringLiteral("/themes/x/icons/folder.svg"));
	}

	void lightOverrides()
	{
		const FileIconTheme::Definitions dark = FileIconTheme::parse(theme(), QStringLiteral("/t"), false);
		const FileIconTheme::Definitions light = FileIconTheme::parse(theme(), QStringLiteral("/t"), true);
		QCOMPARE(dark.iconPath(QStringLiteral("a.js"), false, false), QStringLiteral("/t/icons/js.svg"));
		QCOMPARE(light.iconPath(QStringLiteral("a.js"), false, false), QStringLiteral("/t/icons/js_light.svg"));
		QCOMPARE(light.iconPath(QStringLiteral("a.test.js"), false, false), QStringLiteral("/t/icons/test_js.svg")); // the rest is kept
	}

	void fontThemesHaveNoImages()
	{
		const QJsonObject fontTheme { { "iconDefinitions", QJsonObject { { "_f", QJsonObject { { "fontCharacter", "\\E001" } } } } }, { "file", "_f" } };
		const FileIconTheme::Definitions d = FileIconTheme::parse(fontTheme, QStringLiteral("/t"), false);
		QVERIFY(d.iconPaths.isEmpty());
		QVERIFY(d.iconPath(QStringLiteral("a.txt"), false, false).isEmpty());
	}
};

QTEST_GUILESS_MAIN(TestIconTheme)
#include "tst_icontheme.moc"
