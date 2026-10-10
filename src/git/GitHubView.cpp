#include "git/GitHubView.h"

#include "theme/ThemeManager.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextList>
#include <QUrl>
#include <QVBoxLayout>

GitHubView::GitHubView(const GitHub::Repo &repo, int number, bool pullRequest, QWidget *parent)
	: EditorTab(parent)
	, m_repo(repo)
	, m_number(number)
	, m_client(new GitHub::Client(this))
{
	m_item.number = number;
	m_item.pullRequest = pullRequest; // known for sure once loaded
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(20, 14, 20, 10);
	layout->setSpacing(8);
	m_heading = new QLabel(this);
	m_heading->setObjectName(QStringLiteral("Heading"));
	m_heading->setWordWrap(true);
	m_heading->setTextInteractionFlags(Qt::TextSelectableByMouse);
	m_meta = new QLabel(this);
	m_meta->setObjectName(QStringLiteral("Muted"));
	m_meta->setWordWrap(true);
	auto *buttons = new QHBoxLayout;
	auto *open = new QPushButton(RYTE_THEME.icon(QStringLiteral("external")), tr("Open in Browser"), this);
	m_checkout = new QPushButton(RYTE_THEME.icon(QStringLiteral("branch")), tr("Check Out"), this);
	m_checkout->setToolTip(tr("Fetch the pull request's commits into a local branch pr-N and switch to it"));
	m_checkout->hide();
	auto *copy = new QPushButton(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy Link"), this);
	auto *refresh = new QPushButton(RYTE_THEME.icon(QStringLiteral("refresh")), tr("Refresh"), this);
	buttons->addWidget(open);
	buttons->addWidget(m_checkout);
	buttons->addWidget(copy);
	buttons->addStretch();
	buttons->addWidget(refresh);
	m_body = new QTextBrowser(this);
	m_body->setOpenExternalLinks(true);
	m_body->setFrameShape(QFrame::NoFrame);
	layout->addWidget(m_heading);
	layout->addWidget(m_meta);
	layout->addLayout(buttons);
	layout->addWidget(m_body, 1);
	connect(open, &QPushButton::clicked, this, [this] {
		QDesktopServices::openUrl(QUrl(m_item.url.isEmpty() ? m_repo.webUrl() + QStringLiteral("/issues/%1").arg(m_number) : m_item.url));
	});
	connect(copy, &QPushButton::clicked, this, [this] { QApplication::clipboard()->setText(m_item.url); });
	connect(m_checkout, &QPushButton::clicked, this, [this] { emit checkoutRequested(m_number, m_item.headRef); });
	connect(refresh, &QPushButton::clicked, this, &GitHubView::reload);
	reload();
}

QString GitHubView::title() const
{
	return QStringLiteral("#%1 %2").arg(m_number).arg(m_item.title.isEmpty() ? m_repo.name : m_item.title.left(40));
}

void GitHubView::reload()
{
	m_heading->setText(tr("Loading #%1…").arg(m_number));
	QPointer<GitHubView> self(this);
	m_client->item(m_repo, m_number, [self](const GitHub::Item &item, const QString &error) {
		if (!self) {
			return;
		}
		if (!error.isEmpty()) {
			self->m_heading->setText(tr("Could not load #%1").arg(self->m_number));
			self->m_meta->setText(error);
			return;
		}
		self->m_item = item;
		emit self->titleChanged();
		self->m_client->comments(self->m_repo, self->m_number, [self](const QList<GitHub::Comment> &comments, const QString &) {
			if (self) {
				self->render(comments);
			}
		});
	});
}

void GitHubView::render(const QList<GitHub::Comment> &comments)
{
	const GitHub::Item &i = m_item;
	m_heading->setText(QStringLiteral("%1  #%2").arg(i.title.toHtmlEscaped()).arg(i.number));
	const QString state = i.state == QLatin1String("merged") ? tr("Merged") : i.state == QLatin1String("closed") ? tr("Closed")
		: i.draft                                            ? tr("Draft")
															 : tr("Open");
	QStringList meta { state, tr("by %1").arg(i.author) };
	if (i.pullRequest && !i.headRef.isEmpty()) {
		meta << tr("%1 → %2").arg(i.headRef, i.baseRef);
	}
	if (!i.labels.isEmpty()) {
		meta << i.labels.join(QStringLiteral(", "));
	}
	meta << tr("updated %1").arg(QLocale().toString(i.updated.toLocalTime(), QLocale::ShortFormat));
	m_meta->setText(meta.join(QStringLiteral("  ·  ")));
	m_checkout->setVisible(i.pullRequest && i.state == QLatin1String("open"));
	// The description and the comments as one Markdown document. GitHub hides HTML comments
	// (pull request templates are full of them) and bodies often have Windows line endings.
	static const QRegularExpression htmlComment(QStringLiteral("<!--.*?-->"), QRegularExpression::DotMatchesEverythingOption);
	const auto clean = [](QString text) { return text.remove(htmlComment).replace(QLatin1String("\r\n"), QLatin1String("\n")).trimmed(); };
	const QString body = clean(i.body);
	QString markdown = body.isEmpty() ? QStringLiteral("*%1*").arg(tr("No description.")) : body;
	for (const GitHub::Comment &c : comments) {
		markdown += QStringLiteral("\n\n---\n\n**%1** · %2\n\n%3").arg(c.author, QLocale().toString(c.created.toLocalTime(), QLocale::ShortFormat), clean(c.body));
	}
	m_body->setMarkdown(markdown);
	// Code in the editor's font (Qt's fixed-pitch fallback is a serif face on macOS), and room
	// between paragraphs.
	const QString codeFamily = RYTE_THEME.editorFont().family();
	QTextCursor cursor(m_body->document());
	for (QTextBlock block = m_body->document()->begin(); block.isValid(); block = block.next()) {
		QTextBlockFormat bf = block.blockFormat();
		if (!block.textList()) {
			bf.setBottomMargin(qMax(bf.bottomMargin(), 6.0));
			cursor.setPosition(block.position());
			cursor.setBlockFormat(bf);
		}
		for (auto it = block.begin(); !it.atEnd(); ++it) {
			const QTextFragment fragment = it.fragment();
			if (fragment.charFormat().fontFixedPitch() || bf.nonBreakableLines()) {
				QTextCharFormat cf;
				cf.setFontFamilies({ codeFamily });
				cursor.setPosition(fragment.position());
				cursor.setPosition(fragment.position() + fragment.length(), QTextCursor::KeepAnchor);
				cursor.mergeCharFormat(cf);
			}
		}
	}
}
