#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

// Pull requests and issues of the GitHub repository behind the "origin" remote, read with the
// REST API. A token is used when one is at hand (GH_TOKEN / GITHUB_TOKEN, or the GitHub CLI's
// `gh auth token`) and is never stored; public repositories also work without one.
namespace GitHub {

struct Repo
{
	QString owner;
	QString name;
	bool isValid() const { return !owner.isEmpty() && !name.isEmpty(); }
	QString webUrl() const { return QStringLiteral("https://github.com/%1/%2").arg(owner, name); }
};

// https://github.com/o/r(.git), git@github.com:o/r.git, ssh://git@github.com/o/r.git; anything
// that is not on github.com gives an invalid Repo.
Repo parseRemote(const QString &url);

struct Item
{
	int number = 0;
	QString title;
	QString state;     // open / closed (merged pull requests: "merged")
	QString author;
	QString url;       // on github.com
	QString body;      // Markdown
	QStringList labels;
	bool pullRequest = false;
	bool draft = false;
	QString headRef;   // pull requests: the branch with the changes …
	QString baseRef;   // … and where it goes
	int comments = 0;
	QDateTime updated;
};
Item parseItem(const QJsonObject &json); // from /issues or /pulls

struct Comment
{
	QString author;
	QString body;
	QDateTime created;
};

QString token(); // empty when none is available

class Client : public QObject
{
	Q_OBJECT

public:
	explicit Client(QObject *parent = nullptr);
	// Open pull requests or issues (issues without the pull requests GitHub lists with them),
	// most recently updated first.
	void list(const Repo &repo, bool pullRequests, std::function<void(QList<Item>, QString error)> done);
	void item(const Repo &repo, int number, std::function<void(Item, QString error)> done);
	void comments(const Repo &repo, int number, std::function<void(QList<Comment>, QString error)> done);

private:
	void get(const QString &path, std::function<void(QJsonDocument, QString error)> done);
	QNetworkAccessManager m_network;
};

} // namespace GitHub
