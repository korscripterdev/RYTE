#include "ui/TimelineView.h"

#include "core/LocalHistory.h"
#include "git/GitService.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QClipboard>
#include <QFileInfo>
#include <QHeaderView>
#include <QMenu>
#include <QPointer>

namespace {

enum Roles { KindRole = Qt::UserRole + 1, FileRole, HashRole, TimeRole };
enum Kind { LocalKind = 1, GitKind = 2 };

} // namespace

TimelineView::TimelineView(QWidget *parent)
	: QTreeWidget(parent)
{
	setHeaderHidden(true);
	setColumnCount(2);
	setRootIsDecorated(false);
	setFrameShape(QFrame::NoFrame);
	setUniformRowHeights(true);
	setContextMenuPolicy(Qt::CustomContextMenu);
	header()->setStretchLastSection(false);
	header()->setSectionResizeMode(0, QHeaderView::Stretch);
	header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	connect(this, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item) {
		const int kind = item->data(0, KindRole).toInt();
		const QString label = QStringLiteral("%1 (%2)").arg(QFileInfo(m_path).fileName(), item->text(1));
		if (kind == LocalKind) {
			LocalHistory::Entry entry;
			entry.file = item->data(0, FileRole).toString();
			emit compareRequested(m_path, label, LocalHistory::contents(entry));
		} else if (kind == GitKind) {
			const QString path = m_path;
			QPointer<TimelineView> self(this);
			GitService::instance().showFile(item->data(0, HashRole).toString(), path, [self, path, label](bool, QByteArray data) {
				if (self) {
					emit self->compareRequested(path, label, data);
				}
			});
		}
	});
	connect(this, &QTreeWidget::customContextMenuRequested, this, &TimelineView::showMenu);
	connect(LocalHistory::notifier(), &LocalHistory::Notifier::changed, this, [this](const QString &path) {
		if (QFileInfo(path) == QFileInfo(m_path)) {
			reload();
		}
	});
}

void TimelineView::setFile(const QString &path)
{
	if (path == m_path) {
		return;
	}
	m_path = path;
	reload();
}

QString TimelineView::relativeTime(const QDateTime &time)
{
	const qint64 secs = time.secsTo(QDateTime::currentDateTime());
	if (secs < 60) {
		return tr("now");
	}
	if (secs < 3600) {
		return tr("%n min ago", nullptr, int(secs / 60));
	}
	if (secs < 86400) {
		return tr("%n hr ago", nullptr, int(secs / 3600));
	}
	if (secs < 86400 * 30) {
		return tr("%n day(s) ago", nullptr, int(secs / 86400));
	}
	return QLocale().toString(time.date(), QLocale::ShortFormat);
}

void TimelineView::reload()
{
	clear();
	if (m_path.isEmpty()) {
		return;
	}
	const int generation = ++m_generation;
	const Theme &t = RYTE_THEME.theme();
	for (const LocalHistory::Entry &e : LocalHistory::entries(m_path)) {
		auto *item = new QTreeWidgetItem(this);
		item->setText(0, e.source == QLatin1String("restore") ? tr("File Restored") : tr("File Saved"));
		item->setText(1, relativeTime(e.time));
		item->setIcon(0, RYTE_THEME.icon(QStringLiteral("save")));
		item->setForeground(1, t.color("textMuted"));
		item->setToolTip(0, QLocale().toString(e.time, QLocale::LongFormat));
		item->setData(0, KindRole, LocalKind);
		item->setData(0, FileRole, e.file);
		item->setData(0, TimeRole, e.time);
	}
	auto &git = GitService::instance();
	if (!git.isRepository()) {
		return;
	}
	QPointer<TimelineView> self(this);
	git.log(m_path, 30, [self, generation](QList<GitCommit> commits) {
		if (!self || generation != self->m_generation) {
			return;
		}
		const Theme &theme = RYTE_THEME.theme();
		for (const GitCommit &c : commits) {
			auto *item = new QTreeWidgetItem;
			item->setText(0, c.subject);
			item->setText(1, relativeTime(c.date));
			item->setIcon(0, RYTE_THEME.icon(QStringLiteral("git")));
			item->setForeground(1, theme.color("textMuted"));
			item->setToolTip(0, QStringLiteral("%1\n%2 · %3\n%4").arg(c.subject, c.author, QLocale().toString(c.date, QLocale::LongFormat), c.hash.left(10)));
			item->setData(0, KindRole, GitKind);
			item->setData(0, HashRole, c.hash);
			item->setData(0, TimeRole, c.date);
			// Keep the list in time order with the local entries.
			int at = 0;
			while (at < self->topLevelItemCount() && self->topLevelItem(at)->data(0, TimeRole).toDateTime() > c.date) {
				++at;
			}
			self->insertTopLevelItem(at, item);
		}
	});
}

void TimelineView::showMenu(const QPoint &pos)
{
	QTreeWidgetItem *item = itemAt(pos);
	if (!item) {
		return;
	}
	QMenu menu(this);
	const int kind = item->data(0, KindRole).toInt();
	if (kind == LocalKind) {
		LocalHistory::Entry entry;
		entry.file = item->data(0, FileRole).toString();
		menu.addAction(RYTE_THEME.icon(QStringLiteral("undo")), tr("Restore Contents"), this, [this, entry] {
			emit restoreRequested(m_path, LocalHistory::contents(entry));
		});
		menu.addAction(RYTE_THEME.icon(QStringLiteral("trash")), tr("Delete"), this, [entry] { LocalHistory::remove(entry); });
		menu.addSeparator();
		menu.addAction(tr("Delete All Local History of This File"), this, [this] { LocalHistory::clear(m_path); });
	} else {
		const QString hash = item->data(0, HashRole).toString();
		// This file as it was in that commit (other files stay as they are).
		menu.addAction(RYTE_THEME.icon(QStringLiteral("undo")), tr("Restore This Version of the File"), this, [this, hash] {
			const QString path = m_path;
			QPointer<TimelineView> self(this);
			GitService::instance().showFile(hash, path, [self, path](bool ok, QByteArray data) {
				if (self && ok) {
					emit self->restoreRequested(path, data);
				}
			});
		});
		menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy Commit ID"), this, [hash] { QApplication::clipboard()->setText(hash); });
	}
	menu.exec(viewport()->mapToGlobal(pos));
}
