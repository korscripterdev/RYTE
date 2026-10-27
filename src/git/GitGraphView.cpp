#include "git/GitGraphView.h"

#include "git/GitService.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBrowser>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

// Lane colors that read on dark and light themes.
const char *const kLaneColors[] = { "#4fa3f7", "#5cc77a", "#f0a33a", "#e5636e", "#b277e0", "#3fbfb0", "#ec6fae", "#a3c95a" };

QString relativeDate(const QDateTime &time)
{
	const qint64 secs = time.secsTo(QDateTime::currentDateTime());
	if (secs < 3600) {
		return QCoreApplication::translate("GitGraphView", "%n minute(s) ago", nullptr, int(qMax<qint64>(1, secs / 60)));
	}
	if (secs < 86400) {
		return QCoreApplication::translate("GitGraphView", "%n hour(s) ago", nullptr, int(secs / 3600));
	}
	if (secs < 86400 * 30) {
		return QCoreApplication::translate("GitGraphView", "%n day(s) ago", nullptr, int(secs / 86400));
	}
	return QLocale().toString(time.date(), QLocale::ShortFormat);
}

// Lane assignment: each lane waits for a commit; a commit takes the lane that waits for it,
// its first parent continues there, other parents get lanes of their own.
void layoutLanes(QList<GraphCommit> &commits)
{
	QStringList lanes;
	for (GraphCommit &c : commits) {
		c.before = lanes;
		int lane = int(lanes.indexOf(c.hash));
		if (lane < 0) {
			lane = int(lanes.indexOf(QString()));
			if (lane < 0) {
				lane = int(lanes.size());
				lanes << QString();
			}
		}
		for (int i = 0; i < lanes.size(); ++i) {
			if (i != lane && lanes.at(i) == c.hash) {
				lanes[i].clear(); // other children join here
			}
		}
		lanes[lane] = c.parents.value(0);
		for (int p = 1; p < c.parents.size(); ++p) {
			if (lanes.contains(c.parents.at(p))) {
				continue;
			}
			int free = -1;
			for (int i = 0; i < lanes.size(); ++i) {
				if (i != lane && lanes.at(i).isEmpty()) {
					free = i;
					break;
				}
			}
			if (free < 0) {
				lanes << c.parents.at(p);
			} else {
				lanes[free] = c.parents.at(p);
			}
		}
		while (!lanes.isEmpty() && lanes.last().isEmpty()) {
			lanes.removeLast();
		}
		c.lane = lane;
		c.after = lanes;
	}
}

} // namespace

// ---------------------------------------------------------------------------
// GraphList
// ---------------------------------------------------------------------------

GraphList::GraphList(QWidget *parent)
	: QAbstractScrollArea(parent)
{
	setFocusPolicy(Qt::StrongFocus);
	m_rowHeight = qMax(22, fontMetrics().height() + 8);
}

void GraphList::setCommits(const QList<GraphCommit> &commits)
{
	m_commits = commits;
	layoutLanes(m_commits);
	m_lanes = 1;
	for (const GraphCommit &c : std::as_const(m_commits)) {
		m_lanes = qMax(m_lanes, int(qMax(c.before.size(), c.after.size())));
	}
	m_lanes = qMin(m_lanes, 24);
	if (m_current >= m_commits.size()) {
		m_current = -1;
	}
	updateScrollBar();
	viewport()->update();
}

void GraphList::setCurrent(int row)
{
	if (m_commits.isEmpty()) {
		return;
	}
	m_current = qBound(0, row, int(m_commits.size()) - 1);
	const int visible = viewport()->height() / m_rowHeight;
	if (m_current < verticalScrollBar()->value()) {
		verticalScrollBar()->setValue(m_current);
	} else if (m_current >= verticalScrollBar()->value() + visible) {
		verticalScrollBar()->setValue(m_current - visible + 1);
	}
	viewport()->update();
	emit currentChanged(m_current);
}

void GraphList::setHighlight(const QString &text)
{
	m_highlight = text;
	viewport()->update();
}

int GraphList::graphWidth() const
{
	return 14 + m_lanes * 14;
}

QColor GraphList::laneColor(int lane) const
{
	return QColor(QString::fromLatin1(kLaneColors[lane % 8]));
}

int GraphList::rowAt(int y) const
{
	const int row = verticalScrollBar()->value() + y / m_rowHeight;
	return row < m_commits.size() ? row : -1;
}

void GraphList::updateScrollBar()
{
	const int visible = qMax(1, viewport()->height() / m_rowHeight);
	verticalScrollBar()->setRange(0, qMax(0, int(m_commits.size()) - visible));
	verticalScrollBar()->setPageStep(visible);
}

void GraphList::resizeEvent(QResizeEvent *event)
{
	QAbstractScrollArea::resizeEvent(event);
	updateScrollBar();
}

void GraphList::scrollContentsBy(int, int)
{
	viewport()->update();
	if (verticalScrollBar()->value() >= verticalScrollBar()->maximum() - 5 && !m_commits.isEmpty()) {
		emit nearEnd();
	}
}

void GraphList::paintEvent(QPaintEvent *)
{
	QPainter p(viewport());
	p.setRenderHint(QPainter::Antialiasing);
	const Theme &t = RYTE_THEME.theme();
	const int h = m_rowHeight;
	const int first = verticalScrollBar()->value();
	const int rows = viewport()->height() / h + 2;
	const int gw = graphWidth();
	const int width = viewport()->width();
	// Columns: graph | refs and subject | author | date | hash
	const int hashWidth = fontMetrics().horizontalAdvance(QStringLiteral("0000000")) + 16;
	const int dateWidth = fontMetrics().horizontalAdvance(QStringLiteral("00 hours ago")) + 20;
	const int authorWidth = qMin(180, width / 6);
	const int subjectRight = width - hashWidth - dateWidth - authorWidth;
	const auto laneX = [](int lane) { return 14.0 + lane * 14.0; };
	QColor selection = t.color("editorSelection");
	QColor highlight = t.color("editorFindMatch");
	highlight.setAlpha(70);
	for (int r = 0; r < rows; ++r) {
		const int row = first + r;
		if (row >= m_commits.size()) {
			break;
		}
		const GraphCommit &c = m_commits.at(row);
		const int y = r * h;
		const QRect rowRect(0, y, width, h);
		if (row == m_current) {
			p.fillRect(rowRect, selection);
		} else if (!m_highlight.isEmpty() && (c.subject.contains(m_highlight, Qt::CaseInsensitive) || c.author.contains(m_highlight, Qt::CaseInsensitive)
					   || c.hash.startsWith(m_highlight, Qt::CaseInsensitive) || c.refs.join(QLatin1Char(' ')).contains(m_highlight, Qt::CaseInsensitive))) {
			p.fillRect(rowRect, highlight);
		}
		// Lines: from the lanes above into this row, and from this commit to its parents below.
		const qreal top = y;
		const qreal mid = y + h / 2.0;
		const qreal bottom = y + h;
		const qreal nodeX = laneX(c.lane);
		for (int i = 0; i < c.before.size() && i < 24; ++i) {
			const QString &waiting = c.before.at(i);
			if (waiting.isEmpty()) {
				continue;
			}
			p.setPen(QPen(laneColor(i), 2));
			if (waiting == c.hash) {
				QPainterPath path(QPointF(laneX(i), top));
				path.cubicTo(QPointF(laneX(i), mid), QPointF(nodeX, top), QPointF(nodeX, mid));
				p.drawPath(path);
			} else {
				const int k = int(c.after.indexOf(waiting));
				if (k >= 0) {
					QPainterPath path(QPointF(laneX(i), top));
					path.cubicTo(QPointF(laneX(i), mid), QPointF(laneX(k), mid), QPointF(laneX(k), bottom));
					p.drawPath(path);
				}
			}
		}
		for (const QString &parent : c.parents) {
			const int k = int(c.after.indexOf(parent));
			if (k < 0) {
				continue;
			}
			p.setPen(QPen(laneColor(k), 2));
			QPainterPath path(QPointF(nodeX, mid));
			path.cubicTo(QPointF(nodeX, bottom), QPointF(laneX(k), mid), QPointF(laneX(k), bottom));
			p.drawPath(path);
		}
		const bool head = c.refs.join(QLatin1Char(' ')).contains(QLatin1String("HEAD"));
		p.setPen(QPen(laneColor(c.lane), 2));
		p.setBrush(c.parents.size() > 1 ? t.color("editorBackground") : laneColor(c.lane));
		p.drawEllipse(QPointF(nodeX, mid), head ? 5.5 : 4.0, head ? 5.5 : 4.0);
		p.setBrush(Qt::NoBrush);

		// Ref chips, then the subject.
		int x = gw + 6;
		QFont small = font();
		small.setPointSizeF(qMax(7.0, font().pointSizeF() - 1));
		const QFontMetrics sfm(small);
		for (const QString &ref : c.refs) {
			const bool tag = ref.startsWith(QLatin1String("tag: "));
			const bool remote = !tag && ref.contains(QLatin1Char('/')) && !ref.startsWith(QLatin1String("HEAD"));
			QString text = ref;
			text.replace(QStringLiteral("HEAD -> "), QStringLiteral("HEAD → ")).remove(QStringLiteral("tag: "));
			const QColor chip = tag ? t.color("warning") : remote ? t.color("textMuted") : t.color("accent");
			const int w = sfm.horizontalAdvance(text) + 12;
			if (x + w > subjectRight - 40) {
				break;
			}
			QColor fill = chip;
			fill.setAlpha(45);
			p.setPen(Qt::NoPen);
			p.setBrush(fill);
			p.drawRoundedRect(QRectF(x, y + 4, w, h - 8), 4, 4);
			p.setBrush(Qt::NoBrush);
			p.setPen(chip);
			p.setFont(small);
			p.drawText(QRect(x, y, w, h), Qt::AlignCenter, (tag ? QStringLiteral("🏷 ") : QString()) + text);
			x += w + 4;
		}
		p.setFont(font());
		p.setPen(t.color("text"));
		p.drawText(QRect(x, y, qMax(0, subjectRight - x - 8), h), Qt::AlignVCenter | Qt::AlignLeft,
			fontMetrics().elidedText(c.subject, Qt::ElideRight, qMax(0, subjectRight - x - 8)));
		p.setPen(t.color("textMuted"));
		p.drawText(QRect(subjectRight, y, authorWidth - 8, h), Qt::AlignVCenter | Qt::AlignLeft,
			fontMetrics().elidedText(c.author, Qt::ElideRight, authorWidth - 8));
		p.drawText(QRect(subjectRight + authorWidth, y, dateWidth - 8, h), Qt::AlignVCenter | Qt::AlignLeft, relativeDate(c.date));
		p.drawText(QRect(width - hashWidth, y, hashWidth - 8, h), Qt::AlignVCenter | Qt::AlignRight, c.hash.left(7));
	}
	if (m_commits.isEmpty()) {
		p.setPen(t.color("textMuted"));
		p.drawText(viewport()->rect(), Qt::AlignCenter, tr("No commits"));
	}
}

void GraphList::mousePressEvent(QMouseEvent *event)
{
	const int row = rowAt(int(event->position().y()));
	if (row < 0) {
		return;
	}
	setCurrent(row);
	if (event->button() == Qt::RightButton) {
		emit menuRequested(row, event->globalPosition().toPoint());
	}
}

void GraphList::mouseDoubleClickEvent(QMouseEvent *event)
{
	const int row = rowAt(int(event->position().y()));
	if (row >= 0) {
		emit activated(row);
	}
}

void GraphList::keyPressEvent(QKeyEvent *event)
{
	const int page = qMax(1, viewport()->height() / m_rowHeight - 1);
	switch (event->key()) {
	case Qt::Key_Up: setCurrent(m_current - 1); return;
	case Qt::Key_Down: setCurrent(m_current + 1); return;
	case Qt::Key_PageUp: setCurrent(m_current - page); return;
	case Qt::Key_PageDown: setCurrent(m_current + page); return;
	case Qt::Key_Home: setCurrent(0); return;
	case Qt::Key_End: setCurrent(int(m_commits.size()) - 1); return;
	case Qt::Key_Return:
	case Qt::Key_Enter:
		if (m_current >= 0) {
			emit activated(m_current);
		}
		return;
	case Qt::Key_Menu:
		if (m_current >= 0) {
			emit menuRequested(m_current, viewport()->mapToGlobal(QPoint(40, (m_current - verticalScrollBar()->value()) * m_rowHeight)));
		}
		return;
	default:
		QAbstractScrollArea::keyPressEvent(event);
	}
}

// ---------------------------------------------------------------------------
// GitGraphView
// ---------------------------------------------------------------------------

GitGraphView::GitGraphView(QWidget *parent)
	: EditorTab(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 4);
	layout->setSpacing(6);
	auto *bar = new QHBoxLayout;
	m_search = new QLineEdit(this);
	m_search->setPlaceholderText(tr("Find a commit: message, author, hash or branch (Enter: next)"));
	m_search->setClearButtonEnabled(true);
	m_scope = new QComboBox(this);
	m_scope->addItem(tr("All branches"));
	m_scope->addItem(tr("Current branch"));
	auto *refresh = new QToolButton(this);
	refresh->setIcon(RYTE_THEME.icon(QStringLiteral("refresh")));
	refresh->setToolTip(tr("Refresh"));
	bar->addWidget(m_search, 1);
	bar->addWidget(m_scope);
	bar->addWidget(refresh);
	layout->addLayout(bar);

	auto *split = new QSplitter(Qt::Vertical, this);
	m_list = new GraphList(split);
	auto *details = new QSplitter(Qt::Horizontal, split);
	m_details = new QTextBrowser(details);
	m_details->setOpenLinks(false);
	m_files = new QTreeWidget(details);
	m_files->setHeaderLabels({ tr("Changed files (double-click for the diff)"), QString() });
	m_files->setRootIsDecorated(false);
	m_files->header()->setStretchLastSection(false);
	m_files->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_files->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	details->setSizes({ 500, 400 });
	split->addWidget(m_list);
	split->addWidget(details);
	split->setSizes({ 500, 220 });
	layout->addWidget(split, 1);
	m_info = new QLabel(this);
	m_info->setObjectName(QStringLiteral("Muted"));
	layout->addWidget(m_info);

	connect(refresh, &QToolButton::clicked, this, &GitGraphView::reload);
	connect(m_scope, &QComboBox::currentIndexChanged, this, &GitGraphView::reload);
	connect(m_search, &QLineEdit::textChanged, m_list, &GraphList::setHighlight);
	connect(m_search, &QLineEdit::returnPressed, this, &GitGraphView::findNext);
	connect(m_list, &GraphList::currentChanged, this, &GitGraphView::showDetails);
	connect(m_list, &GraphList::menuRequested, this, &GitGraphView::showMenu);
	connect(m_list, &GraphList::activated, this, [this](int row) {
		if (m_files->topLevelItemCount() == 1) {
			emit m_files->itemDoubleClicked(m_files->topLevelItem(0), 0);
		}
		Q_UNUSED(row);
	});
	connect(m_list, &GraphList::nearEnd, this, [this] {
		if (!m_loading && m_list->commits().size() >= m_limit) {
			m_limit += 1500;
			load();
		}
	});
	connect(m_files, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		const int row = m_list->current();
		if (row < 0) {
			return;
		}
		const GraphCommit &c = m_list->commits().at(row);
		emit diffRequested(c.hash, c.parents.value(0), item->data(0, Qt::UserRole).toString());
	});
	reload();
}

void GitGraphView::reload()
{
	m_limit = 1500;
	load();
}

void GitGraphView::load()
{
	auto &git = GitService::instance();
	if (!git.isRepository()) {
		m_info->setText(tr("The open folder is not a Git repository"));
		m_list->setCommits({});
		return;
	}
	m_loading = true;
	QStringList args { QStringLiteral("--no-optional-locks"), QStringLiteral("log"), QStringLiteral("--date-order"), QStringLiteral("-n"),
		QString::number(m_limit), QStringLiteral("--pretty=format:%H%x1f%P%x1f%an%x1f%ae%x1f%at%x1f%D%x1f%s%x1e") };
	if (m_scope->currentIndex() == 0) {
		args << QStringLiteral("--all");
	}
	const QString keep = m_list->current() >= 0 ? m_list->commits().at(m_list->current()).hash : QString();
	QPointer<GitGraphView> self(this);
	git.run(args, [self, keep](bool ok, const QString &out) {
		if (!self) {
			return;
		}
		self->m_loading = false;
		if (!ok) {
			self->m_info->setText(out.trimmed().section(QLatin1Char('\n'), -1));
			return;
		}
		QList<GraphCommit> commits;
		for (const QString &record : out.split(QChar(0x1e), Qt::SkipEmptyParts)) {
			const QStringList f = record.trimmed().split(QChar(0x1f));
			if (f.size() < 7) {
				continue;
			}
			GraphCommit c;
			c.hash = f.at(0);
			c.parents = f.at(1).split(QLatin1Char(' '), Qt::SkipEmptyParts);
			c.author = f.at(2);
			c.email = f.at(3);
			c.date = QDateTime::fromSecsSinceEpoch(f.at(4).toLongLong());
			c.refs = f.at(5).isEmpty() ? QStringList() : f.at(5).split(QStringLiteral(", "));
			c.subject = f.at(6);
			commits << c;
		}
		self->m_list->setCommits(commits);
		int select = 0;
		for (int i = 0; i < commits.size(); ++i) {
			if (commits.at(i).hash == keep) {
				select = i;
				break;
			}
		}
		if (!commits.isEmpty()) {
			self->m_list->setCurrent(select);
		}
		self->m_info->setText(tr("%n commit(s)", nullptr, int(commits.size())) + QStringLiteral("  ·  ") + GitService::instance().branch()
			+ QStringLiteral("  ·  ") + tr("right-click a commit for actions"));
	}, true);
}

void GitGraphView::showDetails(int row)
{
	if (row < 0 || row >= m_list->commits().size()) {
		return;
	}
	const GraphCommit c = m_list->commits().at(row);
	QPointer<GitGraphView> self(this);
	GitService::instance().run({ QStringLiteral("--no-optional-locks"), QStringLiteral("show"), QStringLiteral("-s"), QStringLiteral("--format=%B"), c.hash },
		[self, c](bool, const QString &body) {
			if (!self) {
				return;
			}
			const Theme &t = RYTE_THEME.theme();
			QString html = QStringLiteral("<p style='color:%1'><b>%2</b></p>").arg(t.color("text").name(), body.trimmed().section(QLatin1Char('\n'), 0, 0).toHtmlEscaped());
			const QString rest = body.trimmed().section(QLatin1Char('\n'), 1).trimmed();
			if (!rest.isEmpty()) {
				html += QStringLiteral("<pre style='white-space:pre-wrap'>%1</pre>").arg(rest.toHtmlEscaped());
			}
			html += QStringLiteral("<p style='color:%1'>%2 &lt;%3&gt;<br>%4<br>%5<br>%6</p>")
						.arg(t.color("textMuted").name(), c.author.toHtmlEscaped(), c.email.toHtmlEscaped(), QLocale().toString(c.date, QLocale::LongFormat), c.hash,
							c.parents.isEmpty() ? QString() : tr("Parents: %1").arg(c.parents.join(QStringLiteral(", "))));
			self->m_details->setHtml(html);
		}, true);
	GitService::instance().run({ QStringLiteral("--no-optional-locks"), QStringLiteral("show"), QStringLiteral("--name-status"), QStringLiteral("--format="),
								   QStringLiteral("-m"), QStringLiteral("--first-parent"), c.hash },
		[self](bool, const QString &out) {
			if (!self) {
				return;
			}
			self->m_files->clear();
			const Theme &t = RYTE_THEME.theme();
			for (const QString &line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
				const QStringList parts = line.split(QLatin1Char('\t'));
				if (parts.size() < 2) {
					continue;
				}
				const QString status = parts.first().left(1);
				auto *item = new QTreeWidgetItem(self->m_files);
				item->setText(0, parts.last());
				item->setData(0, Qt::UserRole, parts.last());
				item->setText(1, status);
				item->setForeground(1, t.color(status == QLatin1String("A") ? QStringLiteral("success") : status == QLatin1String("D") ? QStringLiteral("error") : QStringLiteral("warning")));
				item->setIcon(0, RYTE_THEME.icon(QStringLiteral("file-code")));
			}
		}, true);
}

void GitGraphView::findNext()
{
	const QString text = m_search->text().trimmed();
	const QList<GraphCommit> &commits = m_list->commits();
	if (text.isEmpty() || commits.isEmpty()) {
		return;
	}
	for (int k = 1; k <= commits.size(); ++k) {
		const int i = (m_list->current() + k) % int(commits.size());
		const GraphCommit &c = commits.at(i);
		if (c.subject.contains(text, Qt::CaseInsensitive) || c.author.contains(text, Qt::CaseInsensitive) || c.hash.startsWith(text, Qt::CaseInsensitive)
			|| c.refs.join(QLatin1Char(' ')).contains(text, Qt::CaseInsensitive)) {
			m_list->setCurrent(i);
			return;
		}
	}
	m_info->setText(tr("No commit matches \"%1\" in the loaded history").arg(text));
}

void GitGraphView::runGit(const QStringList &args, const QString &done)
{
	QPointer<GitGraphView> self(this);
	GitService::instance().run(args, [self, done](bool ok, const QString &out) {
		if (!self) {
			return;
		}
		emit self->message(ok ? done : out.trimmed().section(QLatin1Char('\n'), -2), !ok);
		GitService::instance().refresh();
		self->load();
	});
}

void GitGraphView::showMenu(int row, const QPoint &globalPos)
{
	const GraphCommit c = m_list->commits().at(row);
	const QString shortHash = c.hash.left(7);
	QMenu menu(this);
	// Local branches on this commit can be checked out by name.
	for (QString ref : c.refs) {
		ref.remove(QStringLiteral("HEAD -> "));
		if (ref.startsWith(QLatin1String("tag: ")) || ref == QLatin1String("HEAD") || ref.contains(QLatin1Char('/'))) {
			continue;
		}
		menu.addAction(RYTE_THEME.icon(QStringLiteral("branch")), tr("Checkout %1").arg(ref), this, [this, ref] {
			runGit({ QStringLiteral("checkout"), ref }, tr("Switched to %1").arg(ref));
		});
	}
	menu.addAction(tr("Checkout This Commit (detached)"), this, [this, c, shortHash] {
		if (QMessageBox::question(this, tr("Checkout"), tr("Check out %1 without a branch (detached HEAD)?").arg(shortHash)) == QMessageBox::Yes) {
			runGit({ QStringLiteral("checkout"), QStringLiteral("--detach"), c.hash }, tr("Checked out %1").arg(shortHash));
		}
	});
	menu.addAction(RYTE_THEME.icon(QStringLiteral("plus")), tr("Create Branch Here…"), this, [this, c] {
		bool ok = false;
		const QString name = QInputDialog::getText(this, tr("Create Branch"), tr("Branch name (it is checked out right away)"), QLineEdit::Normal, QString(), &ok).trimmed();
		if (ok && !name.isEmpty()) {
			runGit({ QStringLiteral("checkout"), QStringLiteral("-b"), name, c.hash }, tr("Created and switched to %1").arg(name));
		}
	});
	menu.addAction(tr("Create Tag Here…"), this, [this, c] {
		bool ok = false;
		const QString name = QInputDialog::getText(this, tr("Create Tag"), tr("Tag name"), QLineEdit::Normal, QString(), &ok).trimmed();
		if (ok && !name.isEmpty()) {
			runGit({ QStringLiteral("tag"), name, c.hash }, tr("Tagged %1").arg(name));
		}
	});
	menu.addSeparator();
	menu.addAction(tr("Cherry-Pick onto the Current Branch"), this, [this, c, shortHash] {
		runGit({ QStringLiteral("cherry-pick"), c.hash }, tr("Cherry-picked %1").arg(shortHash));
	});
	menu.addAction(tr("Revert This Commit"), this, [this, c, shortHash] {
		runGit({ QStringLiteral("revert"), QStringLiteral("--no-edit"), c.hash }, tr("Reverted %1 with a new commit").arg(shortHash));
	});
	menu.addAction(tr("Interactive Rebase from Here…"), this, [this, c] { emit rebaseRequested(c.hash); });
	QMenu *reset = menu.addMenu(tr("Reset the Current Branch to Here"));
	reset->addAction(tr("Soft: keep the changes staged"), this, [this, c, shortHash] {
		runGit({ QStringLiteral("reset"), QStringLiteral("--soft"), c.hash }, tr("Reset to %1 (soft)").arg(shortHash));
	});
	reset->addAction(tr("Mixed: keep the changes, unstaged"), this, [this, c, shortHash] {
		runGit({ QStringLiteral("reset"), QStringLiteral("--mixed"), c.hash }, tr("Reset to %1 (mixed)").arg(shortHash));
	});
	reset->addAction(tr("Hard: throw the changes away…"), this, [this, c, shortHash] {
		if (QMessageBox::warning(this, tr("Hard Reset"), tr("Reset to %1 and discard every uncommitted change and the commits after it on this branch?").arg(shortHash),
				QMessageBox::Yes | QMessageBox::Cancel) == QMessageBox::Yes) {
			runGit({ QStringLiteral("reset"), QStringLiteral("--hard"), c.hash }, tr("Reset to %1 (hard)").arg(shortHash));
		}
	});
	menu.addSeparator();
	menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy Hash"), this, [c] { QApplication::clipboard()->setText(c.hash); });
	menu.addAction(tr("Copy Subject"), this, [c] { QApplication::clipboard()->setText(c.subject); });
	menu.exec(globalPos);
}
