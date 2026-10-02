#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <functional>

class QNetworkAccessManager;
#include <QNetworkReply>

// Inline suggestions (ghost text): what probably comes after the caret.
namespace InlineCompletion {

struct Context
{
	QString languageId;
	QString before;            // the current line up to the caret
	QString after;             // the rest of the line
	QStringList lines;         // the whole document
	int line = 0;              // caret line
	QList<QStringList> others; // other open documents in the same language
};

struct Proposal
{
	QString text;   // may span lines ('\n')
	QString source; // "analogy", "repeat", "model"
	int score = 0;
};

// Local, offline proposals: lines that repeat a nearby pattern with the
// differences carried over, and a token model learned from the open files.
QList<Proposal> propose(const Context &context, int maxResults = 3);

// Optional AI completion: Claude (Anthropic API) or a local Ollama model.
class AiProvider : public QObject
{
	Q_OBJECT

public:
	static AiProvider &instance();
	bool isEnabled() const;
	// prefix / suffix: the document text before and after the caret.
	void complete(const QString &languageId, const QString &fileName, const QString &prefix, const QString &suffix,
		QObject *receiver, std::function<void(QString text, QString error)> callback);
	void cancel(QObject *receiver);

signals:
	void statusChanged(const QString &message);

private:
	AiProvider();
	QNetworkAccessManager *m_network = nullptr;
	QHash<QObject *, QPointer<QNetworkReply>> m_pending;
};

// Removes code fences and text the model repeated from around the caret.
QString cleanAiText(QString text, const QString &before, const QString &after);

} // namespace InlineCompletion
