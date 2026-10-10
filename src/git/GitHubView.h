#pragma once

#include "editor/EditorTab.h"
#include "git/GitHub.h"

class QLabel;
class QPushButton;
class QTextBrowser;

// A pull request or issue in a tab: title, state, branches, labels, the description and the
// comments (Markdown). Open in Browser, Check Out (pull requests), Copy Link, Refresh.
class GitHubView : public EditorTab
{
	Q_OBJECT

public:
	GitHubView(const GitHub::Repo &repo, int number, bool pullRequest, QWidget *parent = nullptr);
	QString title() const override;
	QString iconName() const override { return m_item.pullRequest ? QStringLiteral("branch") : QStringLiteral("info"); }
	void reload() override;
	int number() const { return m_number; }
	const GitHub::Repo &repo() const { return m_repo; }

signals:
	void checkoutRequested(int number, const QString &headRef);

private:
	void render(const QList<GitHub::Comment> &comments);

	GitHub::Repo m_repo;
	int m_number;
	GitHub::Item m_item;
	GitHub::Client *m_client;
	QLabel *m_heading;
	QLabel *m_meta;
	QTextBrowser *m_body;
	QPushButton *m_checkout;
};
