#include "git/GitHub.h"

#include "core/Env.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QUrl>

namespace GitHub {

Repo parseRemote(const QString &url)
{
	static const QRegularExpression pattern(
		QStringLiteral("^(?:https?://(?:[^@/]+@)?github\\.com/|git@github\\.com:|ssh://git@github\\.com(?::\\d+)?/)([^/]+)/([^/]+?)(?:\\.git)?/?$"));
	const QRegularExpressionMatch m = pattern.match(url.trimmed());
	if (!m.hasMatch()) {
		return {};
	}
	return { m.captured(1), m.captured(2) };
}

Item parseItem(const QJsonObject &json)
{
	Item item;
	item.number = json.value(QStringLiteral("number")).toInt();
	item.title = json.value(QStringLiteral("title")).toString();
	item.state = json.value(QStringLiteral("state")).toString();
	item.author = json.value(QStringLiteral("user")).toObject().value(QStringLiteral("login")).toString();
	item.url = json.value(QStringLiteral("html_url")).toString();
	item.body = json.value(QStringLiteral("body")).toString();
	for (const QJsonValue &label : json.value(QStringLiteral("labels")).toArray()) {
		item.labels << label.toObject().value(QStringLiteral("name")).toString();
	}
	// /pulls has "head" / "base"; /issues marks pull requests with a "pull_request" object.
	item.pullRequest = json.contains(QStringLiteral("head")) || json.contains(QStringLiteral("pull_request"));
	item.draft = json.value(QStringLiteral("draft")).toBool();
	item.headRef = json.value(QStringLiteral("head")).toObject().value(QStringLiteral("ref")).toString();
	item.baseRef = json.value(QStringLiteral("base")).toObject().value(QStringLiteral("ref")).toString();
	if (!json.value(QStringLiteral("merged_at")).isNull() && json.contains(QStringLiteral("merged_at"))) {
		item.state = QStringLiteral("merged");
	}
	item.comments = json.value(QStringLiteral("comments")).toInt();
	item.updated = QDateTime::fromString(json.value(QStringLiteral("updated_at")).toString(), Qt::ISODate);
	return item;
}

QString token()
{
	for (const char *name : { "GH_TOKEN", "GITHUB_TOKEN" }) {
		const QString value = qEnvironmentVariable(name).trimmed();
		if (!value.isEmpty()) {
			return value;
		}
	}
	// The GitHub CLI's login, when it is installed. Asked once per run.
	static QString fromCli = [] {
		const QString gh = Env::findTool(QStringLiteral("gh"));
		if (gh.isEmpty()) {
			return QString();
		}
		QProcess process;
		process.setProcessEnvironment(Env::environment());
		process.start(gh, { QStringLiteral("auth"), QStringLiteral("token") });
		if (!process.waitForFinished(4000) || process.exitCode() != 0) {
			return QString();
		}
		return QString::fromUtf8(process.readAllStandardOutput()).trimmed();
	}();
	return fromCli;
}

Client::Client(QObject *parent)
	: QObject(parent)
{
}

void Client::get(const QString &path, std::function<void(QJsonDocument, QString)> done)
{
	QNetworkRequest request(QUrl(QStringLiteral("https://api.github.com") + path));
	request.setRawHeader("Accept", "application/vnd.github+json");
	request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("RYTE"));
	if (const QString t = token(); !t.isEmpty()) {
		request.setRawHeader("Authorization", "Bearer " + t.toUtf8());
	}
	QNetworkReply *reply = m_network.get(request);
	connect(reply, &QNetworkReply::finished, this, [reply, done] {
		reply->deleteLater();
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		const QByteArray data = reply->readAll();
		if (reply->error() != QNetworkReply::NoError) {
			QString message = QJsonDocument::fromJson(data).object().value(QStringLiteral("message")).toString();
			if (status == 404) {
				message = QCoreApplication::translate("GitHub", "Not found (a private repository needs a token: GH_TOKEN or `gh auth login`)");
			} else if (status == 403 && reply->rawHeader("X-RateLimit-Remaining") == "0") {
				message = QCoreApplication::translate("GitHub", "GitHub's rate limit for requests without a token was reached; set GH_TOKEN or run `gh auth login`");
			} else if (message.isEmpty()) {
				message = reply->errorString();
			}
			done({}, message);
			return;
		}
		done(QJsonDocument::fromJson(data), QString());
	});
}

void Client::list(const Repo &repo, bool pullRequests, std::function<void(QList<Item>, QString)> done)
{
	const QString path = QStringLiteral("/repos/%1/%2/%3?state=open&sort=updated&direction=desc&per_page=100")
							 .arg(repo.owner, repo.name, pullRequests ? QStringLiteral("pulls") : QStringLiteral("issues"));
	get(path, [pullRequests, done](const QJsonDocument &doc, const QString &error) {
		QList<Item> items;
		for (const QJsonValue &v : doc.array()) {
			const Item item = parseItem(v.toObject());
			if (item.pullRequest == pullRequests) {
				items << item;
			}
		}
		done(items, error);
	});
}

void Client::item(const Repo &repo, int number, std::function<void(Item, QString)> done)
{
	// /issues/N answers for pull requests too; /pulls/N adds the branches.
	get(QStringLiteral("/repos/%1/%2/issues/%3").arg(repo.owner, repo.name).arg(number), [this, repo, number, done](const QJsonDocument &doc, const QString &error) {
		Item item = parseItem(doc.object());
		if (!error.isEmpty() || !item.pullRequest) {
			done(item, error);
			return;
		}
		get(QStringLiteral("/repos/%1/%2/pulls/%3").arg(repo.owner, repo.name).arg(number), [item, done](const QJsonDocument &pull, const QString &pullError) {
			Item merged = pullError.isEmpty() ? parseItem(pull.object()) : item;
			merged.comments = item.comments;
			done(merged, QString());
		});
	});
}

void Client::comments(const Repo &repo, int number, std::function<void(QList<Comment>, QString)> done)
{
	get(QStringLiteral("/repos/%1/%2/issues/%3/comments?per_page=100").arg(repo.owner, repo.name).arg(number), [done](const QJsonDocument &doc, const QString &error) {
		QList<Comment> out;
		for (const QJsonValue &v : doc.array()) {
			const QJsonObject o = v.toObject();
			out << Comment { o.value(QStringLiteral("user")).toObject().value(QStringLiteral("login")).toString(), o.value(QStringLiteral("body")).toString(),
				QDateTime::fromString(o.value(QStringLiteral("created_at")).toString(), Qt::ISODate) };
		}
		done(out, error);
	});
}

} // namespace GitHub
