#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

#include <functional>

// Whether a newer RYTE was released: the latest GitHub release of RYTE_UPDATE_REPO. Only reads
// public release data; nothing about the user or the machine is sent, and nothing is installed
// (the download page opens in the browser).
namespace Updates {

// <0, 0, >0 like strcmp for "0.16.0" / "v0.17.0" / "1.0.0-beta.2" (a pre-release sorts before
// the release it leads to).
int compareVersions(const QString &a, const QString &b);

struct Release
{
	QString version;     // without the leading v
	QString pageUrl;     // the release on GitHub
	QString downloadUrl; // the installer for this platform, or the page
	QString notes;       // Markdown
	bool prerelease = false;
	QDateTime published;
};
// platform: "mac", "windows" or "linux"; picks .dmg, Setup .exe / .zip, or .AppImage / .tar.gz.
Release parseRelease(const QJsonObject &json, const QString &platform);
QString currentPlatform();
QString repository(); // owner/name

class Checker : public QObject
{
	Q_OBJECT

public:
	explicit Checker(QObject *parent = nullptr);
	// error is empty on success; notFound is true when the repository has no releases yet.
	void latest(std::function<void(Release release, QString error, bool notFound)> done);

private:
	QNetworkAccessManager m_network;
};

} // namespace Updates
