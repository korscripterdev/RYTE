// Hot exit (unsaved changes survive a restart), scratch tabs, the recent edit locations
// switcher (Ctrl+Tab) and the changes popup behind the branch button in the status bar.
#include "ui/MainWindow.h"

#include "core/FileSearch.h"
#include "core/Settings.h"
#include "core/TextCodec.h"
#include "core/Workspace.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "editor/Languages.h"
#include "git/GitService.h"
#include "theme/ThemeManager.h"
#include "ui/Backdrop.h"
#include "ui/CommandPalette.h"
#include "ui/PopupGrip.h"
#include "ui/Toast.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTextBlock>
#include <QTimer>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>

namespace {

constexpr int kGitSidePanel = 2; // SidePanels in MainWindow.cpp

QString dataFolder(const char *name)
{
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QLatin1Char('/') + QLatin1String(name);
}

QJsonObject readJson(const QString &path)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

bool writeJson(const QString &path, const QJsonObject &object)
{
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly)) {
		return false;
	}
	f.write(QJsonDocument(object).toJson(QJsonDocument::Compact));
	return f.commit();
}

// Replaces the whole text as one undoable edit, so Undo goes back to what is on disk.
void replaceText(CodeEditor *editor, const QString &text)
{
	if (editor->toPlainText() == text) {
		return;
	}
	QTextCursor c(editor->document());
	c.beginEditBlock();
	c.select(QTextCursor::Document);
	c.insertText(text);
	c.endEditBlock();
}

void placeCursor(CodeEditor *editor, int position)
{
	QTextCursor c = editor->textCursor();
	c.setPosition(qBound(0, position, editor->document()->characterCount() - 1));
	editor->setTextCursor(c);
	editor->ensureCursorVisible();
}

} // namespace

// ---------------------------------------------------------------------------
// Hot exit
// ---------------------------------------------------------------------------

bool MainWindow::hotExitEnabled() const
{
	return Settings::stringValue("files.hotExit") != QLatin1String("off");
}

bool MainWindow::isHotExitTab(EditorTab *tab) const
{
	auto *code = qobject_cast<CodeEditorTab *>(tab);
	return hotExitEnabled() && code && !code->isReadOnlyView() && code->scratchId().isEmpty();
}

// Writes every modified text document to the Backups folder. Runs a moment after edits
// (so a crash loses little) and when the window closes.
void MainWindow::writeBackups()
{
	QDir dir(dataFolder("Backups"));
	if (!m_backupLock) {
		dir.mkpath(QStringLiteral("."));
		m_backupId = QUuid::createUuid().toString(QUuid::WithoutBraces);
		m_backupLock = std::make_unique<QLockFile>(dir.filePath(m_backupId + QStringLiteral(".lock")));
		m_backupLock->tryLock(0);
	}
	const QString file = dir.filePath(m_backupId + QStringLiteral(".json"));
	if (!hotExitEnabled()) {
		QFile::remove(file);
		return;
	}
	QJsonArray entries;
	QSet<QTextDocument *> seen;
	for (EditorTab *tab : allTabs()) {
		auto *code = qobject_cast<CodeEditorTab *>(tab);
		if (!code || !isHotExitTab(code) || !code->isModified()) {
			continue;
		}
		QTextDocument *document = code->editor()->document();
		if (seen.contains(document)) {
			continue;
		}
		seen.insert(document);
		QJsonObject entry;
		entry.insert(QStringLiteral("path"), code->filePath());
		entry.insert(QStringLiteral("title"), code->title());
		entry.insert(QStringLiteral("language"), code->editor()->language().id);
		entry.insert(QStringLiteral("cursor"), code->editor()->textCursor().position());
		entry.insert(QStringLiteral("text"), code->editor()->toPlainText());
		entries.append(entry);
	}
	if (entries.isEmpty()) {
		QFile::remove(file);
		return;
	}
	QJsonObject index;
	index.insert(QStringLiteral("saved"), QDateTime::currentDateTime().toString(Qt::ISODate));
	index.insert(QStringLiteral("editors"), entries);
	writeJson(file, index);
}

void MainWindow::restoreBackups()
{
	// Backups of windows that are gone (closed or crashed): their lock is free.
	const QDir dir(dataFolder("Backups"));
	QJsonArray entries;
	QStringList taken;
	for (const QFileInfo &fi : dir.entryInfoList({ QStringLiteral("*.json") }, QDir::Files, QDir::Time | QDir::Reversed)) {
		if (fi.completeBaseName() == m_backupId) {
			continue;
		}
		QLockFile lock(dir.filePath(fi.completeBaseName() + QStringLiteral(".lock")));
		if (!lock.tryLock(0)) {
			continue; // another RYTE window still owns it
		}
		for (const QJsonValue &value : readJson(fi.absoluteFilePath()).value(QStringLiteral("editors")).toArray()) {
			entries.append(value);
		}
		taken << fi.absoluteFilePath();
	}
	int restored = 0;
	for (const QJsonValue &value : std::as_const(entries)) {
		const QJsonObject entry = value.toObject();
		const QString path = entry.value(QStringLiteral("path")).toString();
		const QString text = entry.value(QStringLiteral("text")).toString();
		CodeEditorTab *code = nullptr;
		if (!path.isEmpty() && QFileInfo(path).isFile()) {
			code = qobject_cast<CodeEditorTab *>(openFile(path));
		}
		if (!code) {
			// Untitled, or the file is gone: bring the text back in an untitled editor.
			QString title = entry.value(QStringLiteral("title")).toString();
			if (title.isEmpty()) {
				title = tr("Untitled-%1").arg(++m_untitledCounter);
			}
			static const QRegularExpression untitledNumber(QStringLiteral("(\\d+)$"));
			const QRegularExpressionMatch m = untitledNumber.match(title);
			if (path.isEmpty() && m.hasMatch()) {
				m_untitledCounter = qMax(m_untitledCounter, m.captured(1).toInt());
			}
			code = CodeEditorTab::untitled(title, m_activeGroup);
			code->editor()->setLanguage(path.isEmpty() ? Languages::byId(entry.value(QStringLiteral("language")).toString()) : Languages::forFile(path));
			wireCodeTab(code);
			addTab(code);
		}
		if (code->editor()->toPlainText() != text) {
			replaceText(code->editor(), text);
			placeCursor(code->editor(), entry.value(QStringLiteral("cursor")).toInt());
			++restored;
		}
	}
	// Keep the text safe under this window's own backup before dropping the old files.
	writeBackups();
	for (const QString &path : std::as_const(taken)) {
		QFile::remove(path);
	}
	if (restored > 0) {
		notify(tr("Restored unsaved changes in %n editor(s).", nullptr, restored), Toast::Success);
	}
}

// ---------------------------------------------------------------------------
// Scratch tabs: notes that live in RYTE's data folder, not in a file you save
// ---------------------------------------------------------------------------

void MainWindow::newScratchTab()
{
	QList<PaletteItem> items;
	const auto create = [this](const QString &language) {
		QDir().mkpath(dataFolder("Scratch"));
		int number = 1;
		for (const QFileInfo &fi : QDir(dataFolder("Scratch")).entryInfoList({ QStringLiteral("*.json") }, QDir::Files)) {
			number = qMax(number, readJson(fi.absoluteFilePath()).value(QStringLiteral("number")).toInt() + 1);
		}
		const QString id = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
		QJsonObject note;
		note.insert(QStringLiteral("id"), id);
		note.insert(QStringLiteral("number"), number);
		note.insert(QStringLiteral("language"), language);
		note.insert(QStringLiteral("text"), QString());
		writeJson(dataFolder("Scratch") + QLatin1Char('/') + id + QStringLiteral(".json"), note);
		if (CodeEditorTab *tab = openScratch(id)) {
			tab->editor()->setFocus();
		}
	};
	items << PaletteItem { Languages::plainText().name, tr("plain text"), QStringLiteral("file"), [create] { create(Languages::plainText().id); } };
	for (const LanguageDef *lang : Languages::all()) {
		const QString id = lang->id.isEmpty() ? lang->definitionName : lang->id;
		items << PaletteItem { lang->name, lang->section, QStringLiteral("file-code"), [create, id] { create(id); } };
	}
	m_palette->open(items, tr("Language of the new scratch tab"));
}

void MainWindow::scratchPicker()
{
	QList<PaletteItem> items;
	items << PaletteItem { tr("New Scratch Tab…"), QString(), QStringLiteral("plus"), [this] { QTimer::singleShot(0, this, &MainWindow::newScratchTab); } };
	QFileInfoList notes = QDir(dataFolder("Scratch")).entryInfoList({ QStringLiteral("*.json") }, QDir::Files, QDir::Time);
	for (const QFileInfo &fi : std::as_const(notes)) {
		const QJsonObject note = readJson(fi.absoluteFilePath());
		const QString id = note.value(QStringLiteral("id")).toString();
		if (id.isEmpty()) {
			continue;
		}
		const QString firstLine = note.value(QStringLiteral("text")).toString().section(QLatin1Char('\n'), 0, 0).trimmed().left(80);
		const QString language = Languages::byId(note.value(QStringLiteral("language")).toString()).name;
		items << PaletteItem { tr("Scratch %1").arg(note.value(QStringLiteral("number")).toInt()),
			(firstLine.isEmpty() ? language : firstLine + QStringLiteral("  ·  ") + language), QStringLiteral("file-code"), [this, id] {
				if (CodeEditorTab *tab = openScratch(id)) {
					tab->editor()->setFocus();
				}
			} };
	}
	m_palette->open(items, tr("Open a scratch tab"));
}

CodeEditorTab *MainWindow::openScratch(const QString &id)
{
	for (EditorTab *tab : allTabs()) {
		auto *code = qobject_cast<CodeEditorTab *>(tab);
		if (code && code->scratchId() == id) {
			if (QTabWidget *g = groupOf(code)) {
				setActiveGroup(g);
				g->setCurrentWidget(code);
			}
			return code;
		}
	}
	const QJsonObject note = readJson(dataFolder("Scratch") + QLatin1Char('/') + id + QStringLiteral(".json"));
	if (note.isEmpty()) {
		return nullptr;
	}
	auto *code = CodeEditorTab::untitled(tr("Scratch %1").arg(note.value(QStringLiteral("number")).toInt()), m_activeGroup);
	code->setScratchId(id);
	code->editor()->setLanguage(Languages::byId(note.value(QStringLiteral("language")).toString()));
	code->editor()->setPlainText(note.value(QStringLiteral("text")).toString());
	code->editor()->document()->setModified(false);
	placeCursor(code->editor(), note.value(QStringLiteral("cursor")).toInt());
	wireCodeTab(code);
	// Kept as you type; no "save changes?" questions for scratch tabs.
	connect(code->editor()->document(), &QTextDocument::contentsChanged, &m_scratchTimer, qOverload<>(&QTimer::start));
	addTab(code);
	return code;
}

void MainWindow::saveScratches()
{
	for (EditorTab *tab : allTabs()) {
		auto *code = qobject_cast<CodeEditorTab *>(tab);
		if (!code || code->scratchId().isEmpty()) {
			continue;
		}
		const QString path = dataFolder("Scratch") + QLatin1Char('/') + code->scratchId() + QStringLiteral(".json");
		QJsonObject note = readJson(path);
		if (note.isEmpty()) {
			continue; // deleted
		}
		note.insert(QStringLiteral("text"), code->editor()->toPlainText());
		note.insert(QStringLiteral("language"), code->editor()->language().id);
		note.insert(QStringLiteral("cursor"), code->editor()->textCursor().position());
		writeJson(path, note);
	}
}

void MainWindow::deleteScratch(CodeEditorTab *tab)
{
	if (!tab || tab->scratchId().isEmpty()) {
		notify(tr("This is not a scratch tab."), Toast::Warning);
		return;
	}
	const QString id = tab->scratchId();
	if (!tab->editor()->toPlainText().trimmed().isEmpty()
		&& QMessageBox::question(this, tr("Delete Scratch Tab"), tr("Delete %1 and its text?").arg(tab->title())) != QMessageBox::Yes) {
		return;
	}
	QFile::remove(dataFolder("Scratch") + QLatin1Char('/') + id + QStringLiteral(".json"));
	tab->setScratchId(QString());
	tab->editor()->document()->setModified(false);
	closeTab(tab);
}

void MainWindow::restoreScratches()
{
	const QStringList ids = QSettings().value(QStringLiteral("session/scratch")).toStringList();
	for (const QString &id : ids) {
		openScratch(id);
	}
}

// ---------------------------------------------------------------------------
// Recent edit locations (Ctrl+Tab)
// ---------------------------------------------------------------------------

void MainWindow::recordEditLocation(CodeEditorTab *tab, int position)
{
	const QTextBlock block = tab->editor()->document()->findBlock(position);
	const int line = block.isValid() ? block.blockNumber() : 0;
	const QString path = tab->filePath();
	const auto same = [&](const EditLocation &l) {
		return (path.isEmpty() ? l.tab == tab : CodeEditorTab::samePath(l.path, path)) && qAbs(l.line - line) <= 5;
	};
	if (!m_editLocations.isEmpty() && same(m_editLocations.first())) {
		m_editLocations.first().line = line;
		return;
	}
	m_editLocations.removeIf(same);
	m_editLocations.prepend(EditLocation { path, path.isEmpty() ? QPointer<CodeEditorTab>(tab) : QPointer<CodeEditorTab>(), line });
	while (m_editLocations.size() > 40) {
		m_editLocations.removeLast();
	}
}

// The list of recent edits with a preview of the code around each; it stays while the
// modifier of the shortcut is held and goes to the selected place when it is released.
class RecentLocationsPopup : public QFrame
{
public:
	struct Row
	{
		QString title;
		QString detail;
		QString preview;
		int previewLine = 0; // line of the edit inside the preview
	};

	explicit RecentLocationsPopup(QWidget *parent)
		: QFrame(parent)
	{
		setObjectName(QStringLiteral("Popup"));
		auto *layout = new QHBoxLayout(this);
		layout->setContentsMargins(8, 8, 8, 8);
		layout->setSpacing(8);
		m_list = new QListWidget(this);
		m_list->setFixedWidth(300);
		m_list->setIconSize(QSize(16, 16));
		m_list->setTextElideMode(Qt::ElideMiddle);
		m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		m_preview = new QPlainTextEdit(this);
		m_preview->setReadOnly(true);
		m_preview->setLineWrapMode(QPlainTextEdit::NoWrap);
		m_preview->setFocusPolicy(Qt::NoFocus);
		m_preview->setFrameShape(QFrame::NoFrame);
		layout->addWidget(m_list);
		layout->addWidget(m_preview, 1);
		m_list->installEventFilter(this);
		connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) { showPreview(row); });
		connect(m_list, &QListWidget::itemClicked, this, [this] { accept(); });
		PopupGrip::attach(this, QStringLiteral("recentLocations"));
		hide();
	}

	std::function<void(int)> onAccept;

	void open(const QList<Row> &rows, int start, const QFont &font)
	{
		m_rows = rows;
		m_list->clear();
		for (const Row &row : rows) {
			auto *item = new QListWidgetItem(RYTE_THEME.icon(QStringLiteral("file-code")), row.title + QStringLiteral("\n") + row.detail, m_list);
			item->setToolTip(row.detail);
		}
		m_preview->setFont(font);
		QWidget *host = parentWidget();
		const QSize size = PopupGrip::remembered(QStringLiteral("recentLocations"), QSize(900, 380), QSize(host->width() - 60, host->height() - 120));
		setGeometry((host->width() - size.width()) / 2, 56, size.width(), size.height());
		raise();
		show();
		m_list->setFocus();
		m_list->setCurrentRow(qBound(0, start, int(rows.size()) - 1));
		showPreview(m_list->currentRow());
#ifdef Q_OS_MACOS
		m_holdKey = Qt::Key_Meta; // the Control key
		const Qt::KeyboardModifier hold = Qt::MetaModifier;
#else
		m_holdKey = Qt::Key_Control;
		const Qt::KeyboardModifier hold = Qt::ControlModifier;
#endif
		// Ctrl+Tab tapped and already let go: switch right away, like Alt+Tab.
		if (!(QGuiApplication::queryKeyboardModifiers() & hold)) {
			QTimer::singleShot(0, this, [this] { accept(); });
		}
	}

	void step(int delta)
	{
		const int n = m_list->count();
		if (n > 0) {
			m_list->setCurrentRow((m_list->currentRow() + delta + n) % n);
		}
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() == QEvent::ShortcutOverride) {
			// Ctrl+Tab again moves through the list instead of reopening it.
			const auto *key = static_cast<QKeyEvent *>(event);
			if (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) {
				event->accept();
				return true;
			}
		} else if (event->type() == QEvent::KeyPress) {
			const auto *key = static_cast<QKeyEvent *>(event);
			switch (key->key()) {
			case Qt::Key_Tab:
				step(key->modifiers() & Qt::ShiftModifier ? -1 : 1);
				return true;
			case Qt::Key_Backtab:
				step(-1);
				return true;
			case Qt::Key_Return:
			case Qt::Key_Enter:
				accept();
				return true;
			case Qt::Key_Escape:
				hide();
				return true;
			default:
				break;
			}
		} else if (event->type() == QEvent::KeyRelease) {
			if (static_cast<QKeyEvent *>(event)->key() == m_holdKey) {
				accept();
				return true;
			}
		} else if (event->type() == QEvent::FocusOut && isVisible()) {
			hide();
		}
		return QFrame::eventFilter(watched, event);
	}

private:
	void showPreview(int row)
	{
		if (row < 0 || row >= m_rows.size()) {
			m_preview->clear();
			return;
		}
		const Row &r = m_rows.at(row);
		m_preview->setPlainText(r.preview);
		QTextEdit::ExtraSelection line;
		line.format.setBackground(RYTE_THEME.theme().color("editorSelection"));
		line.format.setProperty(QTextFormat::FullWidthSelection, true);
		line.cursor = QTextCursor(m_preview->document()->findBlockByNumber(r.previewLine));
		m_preview->setExtraSelections({ line });
		m_preview->setTextCursor(line.cursor);
		m_preview->centerCursor();
	}

	void accept()
	{
		if (!isVisible()) {
			return;
		}
		const int row = m_list->currentRow();
		hide();
		if (row >= 0 && onAccept) {
			onAccept(row);
		}
	}

	QListWidget *m_list;
	QPlainTextEdit *m_preview;
	QList<Row> m_rows;
	int m_holdKey = Qt::Key_Control;
};

void MainWindow::showRecentLocations(bool backwards)
{
	if (m_recentLocations && m_recentLocations->isVisible()) {
		m_recentLocations->step(backwards ? -1 : 1);
		return;
	}
	// Drop places whose file or tab is gone.
	m_editLocations.removeIf([](const EditLocation &l) { return l.path.isEmpty() ? l.tab.isNull() : !QFileInfo::exists(l.path); });
	if (m_editLocations.isEmpty()) {
		notify(tr("No recent edits yet."));
		return;
	}
	QList<RecentLocationsPopup::Row> rows;
	for (const EditLocation &l : std::as_const(m_editLocations)) {
		// Text from the open editor (it may be unsaved), else from the file.
		CodeEditorTab *open = l.tab;
		if (!open) {
			for (EditorTab *t : allTabs()) {
				auto *code = qobject_cast<CodeEditorTab *>(t);
				if (code && CodeEditorTab::samePath(code->filePath(), l.path)) {
					open = code;
					break;
				}
			}
		}
		QStringList lines;
		if (open) {
			lines = open->editor()->toPlainText().split(QLatin1Char('\n'));
		} else {
			QFile f(l.path);
			if (f.size() < 4 * 1024 * 1024 && f.open(QIODevice::ReadOnly)) {
				const QByteArray data = f.readAll();
				lines = TextCodec::decode(data, TextCodec::detect(data, true)).remove(QLatin1Char('\r')).split(QLatin1Char('\n'));
			}
		}
		const int first = qMax(0, l.line - 8);
		const int last = qMin(int(lines.size()) - 1, l.line + 8);
		QStringList preview;
		const int width = int(QString::number(last + 1).size());
		for (int i = first; i <= last; ++i) {
			preview << QStringLiteral("%1  %2").arg(i + 1, width).arg(lines.at(i));
		}
		RecentLocationsPopup::Row row;
		row.title = (open ? open->title() : QFileInfo(l.path).fileName()) + tr(" : line %1").arg(l.line + 1);
		row.detail = l.path.isEmpty() ? tr("not saved") : FileSearch::displayPath(l.path);
		row.preview = preview.join(QLatin1Char('\n'));
		row.previewLine = l.line - first;
		rows << row;
	}
	// The first entry is usually where the cursor already is: start on the one before.
	int start = 0;
	if (CodeEditorTab *code = currentCodeTab(); code && !m_editLocations.isEmpty()) {
		const EditLocation &l = m_editLocations.first();
		const bool here = l.path.isEmpty() ? l.tab == code : CodeEditorTab::samePath(l.path, code->filePath());
		if (here && qAbs(code->editor()->textCursor().blockNumber() - l.line) <= 5) {
			start = 1;
		}
	}
	if (backwards) {
		start = int(rows.size()) - 1;
	}
	if (!m_recentLocations) {
		m_recentLocations = new RecentLocationsPopup(m_backdrop);
		m_recentLocations->onAccept = [this](int row) {
			if (row >= m_editLocations.size()) {
				return;
			}
			const EditLocation l = m_editLocations.at(row);
			if (l.path.isEmpty()) {
				if (l.tab) {
					if (QTabWidget *g = groupOf(l.tab)) {
						setActiveGroup(g);
						g->setCurrentWidget(l.tab);
					}
					l.tab->editor()->goToLine(l.line, 0);
					l.tab->editor()->setFocus();
				}
				return;
			}
			if (auto *code = qobject_cast<CodeEditorTab *>(openFile(l.path, l.line, 0))) {
				code->editor()->setFocus();
			}
		};
	}
	const QFont font = currentCodeTab() ? currentCodeTab()->editor()->font() : QFontDatabase::systemFont(QFontDatabase::FixedFont);
	m_recentLocations->open(rows, qMin(start, int(rows.size()) - 1), font);
}

// ---------------------------------------------------------------------------
// Changes popup (status bar branch button)
// ---------------------------------------------------------------------------

namespace {

struct LineCounts
{
	int added = 0;
	int deleted = 0;
	bool binary = false;
};

// git diff --numstat: "added<TAB>deleted<TAB>path" ("-" for binary files).
void addNumstat(QHash<QString, LineCounts> &counts, const QString &output)
{
	for (const QString &line : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
		const QStringList parts = line.split(QLatin1Char('\t'));
		if (parts.size() < 3) {
			continue;
		}
		LineCounts &c = counts[parts.mid(2).join(QLatin1Char('\t'))];
		if (parts[0] == QLatin1String("-")) {
			c.binary = true;
		} else {
			c.added += parts[0].toInt();
			c.deleted += parts[1].toInt();
		}
	}
}

} // namespace

void MainWindow::showChangesPopup()
{
	auto &git = GitService::instance();
	if (!git.isRepository()) {
		showSidePanel(kGitSidePanel);
		return;
	}
	QPointer<MainWindow> self(this);
	const QStringList numstat = { QStringLiteral("diff"), QStringLiteral("--numstat"), QStringLiteral("--no-renames"), QStringLiteral("--no-color") };
	git.run(numstat, [self, numstat](bool, const QString &unstaged) {
		if (!self) {
			return;
		}
		GitService::instance().run(numstat + QStringList { QStringLiteral("--cached") }, [self, unstaged](bool, const QString &staged) {
			if (!self) {
				return;
			}
			QHash<QString, LineCounts> counts;
			addNumstat(counts, unstaged);
			addNumstat(counts, staged);
			auto &git = GitService::instance();
			const QString root = git.root();
			const Theme &t = RYTE_THEME.theme();

			auto *popup = new QFrame(self, Qt::Popup);
			popup->setObjectName(QStringLiteral("Popup"));
			popup->setAttribute(Qt::WA_DeleteOnClose);
			auto *layout = new QVBoxLayout(popup);
			layout->setContentsMargins(10, 10, 10, 10);
			layout->setSpacing(8);
			auto *header = new QLabel(popup);
			layout->addWidget(header);
			auto *list = new QListWidget(popup);
			list->setFrameShape(QFrame::NoFrame);
			list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
			layout->addWidget(list, 1);

			int totalAdded = 0;
			int totalDeleted = 0;
			const QList<GitFileStatus> files = git.files();
			for (const GitFileStatus &f : files) {
				LineCounts c = counts.value(f.path);
				const QString absolute = QDir(root).filePath(f.path);
				if (f.isUntracked()) {
					QFile file(absolute);
					if (file.size() < 2 * 1024 * 1024 && file.open(QIODevice::ReadOnly)) {
						const QByteArray data = file.readAll();
						c.binary = data.contains('\0');
						c.added = c.binary ? 0 : int(data.count('\n')) + (data.isEmpty() || data.endsWith('\n') ? 0 : 1);
					}
				}
				totalAdded += c.added;
				totalDeleted += c.deleted;
				const QChar status = f.isUntracked() ? QLatin1Char('U') : f.isConflicted() ? QLatin1Char('!') : f.worktree != QLatin1Char(' ') ? f.worktree : f.index;
				const QColor color = status == QLatin1Char('D') ? t.color("gitDeleted")
					: (status == QLatin1Char('U') || status == QLatin1Char('A')) ? t.color("gitAdded")
					: status == QLatin1Char('!') ? t.color("error")
					: t.color("gitModified");

				auto *row = new QWidget(list);
				auto *rowLayout = new QHBoxLayout(row);
				rowLayout->setContentsMargins(6, 3, 8, 3);
				rowLayout->setSpacing(8);
				auto *letter = new QLabel(QString(status), row);
				letter->setFixedWidth(14);
				letter->setStyleSheet(QStringLiteral("color: %1; font-weight: 600;").arg(color.name()));
				auto *name = new QLabel(QFileInfo(f.path).fileName(), row);
				const QString folder = QFileInfo(f.path).path();
				auto *dir = new QLabel(folder == QLatin1String(".") ? QString() : QDir::toNativeSeparators(folder), row);
				dir->setStyleSheet(QStringLiteral("color: %1;").arg(t.color("textMuted").name()));
				dir->setMinimumWidth(0);
				dir->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
				auto *stat = new QLabel(row);
				stat->setTextFormat(Qt::RichText);
				stat->setText(c.binary ? self->tr("binary")
									   : QStringLiteral("<span style='color:%1'>+%2</span>&nbsp;&nbsp;<span style='color:%3'>−%4</span>")
											 .arg(t.color("gitAdded").name())
											 .arg(c.added)
											 .arg(t.color("gitDeleted").name())
											 .arg(c.deleted));
				rowLayout->addWidget(letter);
				rowLayout->addWidget(name);
				rowLayout->addWidget(dir, 1);
				rowLayout->addWidget(stat);
				auto *item = new QListWidgetItem(list);
				item->setSizeHint(QSize(0, row->sizeHint().height() + 2));
				item->setToolTip(QDir::toNativeSeparators(absolute));
				item->setData(Qt::UserRole, absolute);
				// Untracked files open as they are; staged-only changes compare HEAD with the index.
				item->setData(Qt::UserRole + 1, f.isUntracked() ? 2 : (f.worktree == QLatin1Char(' ') ? 1 : 0));
				list->setItemWidget(item, row);
			}
			const QString summary = files.isEmpty()
				? self->tr("No changes")
				: self->tr("%n file(s) changed", nullptr, int(files.size()))
					+ QStringLiteral("&nbsp;&nbsp;<span style='color:%1'>+%2</span>&nbsp;&nbsp;<span style='color:%3'>−%4</span>")
						  .arg(t.color("gitAdded").name())
						  .arg(totalAdded)
						  .arg(t.color("gitDeleted").name())
						  .arg(totalDeleted);
			header->setTextFormat(Qt::RichText);
			header->setText(QStringLiteral("<b>%1</b>&nbsp;&nbsp;·&nbsp;&nbsp;%2").arg(git.branch().toHtmlEscaped(), summary));

			QObject::connect(list, &QListWidget::itemClicked, popup, [self, popup](QListWidgetItem *item) {
				const QString path = item->data(Qt::UserRole).toString();
				const int kind = item->data(Qt::UserRole + 1).toInt();
				popup->close();
				if (!self) {
					return;
				}
				if (kind == 2 || !QFileInfo::exists(path)) {
					self->openFile(path);
				} else {
					self->openGitChanges(path, kind == 1);
				}
			});

			auto *buttons = new QHBoxLayout;
			buttons->setSpacing(6);
			auto *branchButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("branch")), self->tr("Switch Branch…"), popup);
			auto *panelButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("git")), self->tr("Source Control"), popup);
			buttons->addWidget(branchButton);
			buttons->addStretch(1);
			buttons->addWidget(panelButton);
			layout->addLayout(buttons);
			QObject::connect(branchButton, &QPushButton::clicked, popup, [self, popup] {
				popup->close();
				if (!self) {
					return;
				}
				for (QAction *a : std::as_const(self->m_commands)) {
					if (a->property("commandId").toString() == QLatin1String("Git: Checkout to…")) {
						a->trigger();
					}
				}
			});
			QObject::connect(panelButton, &QPushButton::clicked, popup, [self, popup] {
				popup->close();
				if (self) {
					self->showSidePanel(kGitSidePanel);
				}
			});

			const int rowHeight = list->count() ? list->sizeHintForRow(0) : 0;
			const QSize size = PopupGrip::remembered(QStringLiteral("changes"), QSize(520, qBound(130, 100 + rowHeight * int(files.size()), 460)));
			const int height = size.height();
			popup->resize(size);
			PopupGrip::attach(popup, QStringLiteral("changes"));
			const QPoint anchor = self->m_branchStatus->mapToGlobal(QPoint(0, 0));
			popup->move(anchor.x(), anchor.y() - height - 4);
			popup->show();
			list->setFocus();
		}, true);
	}, true);
}

// ---------------------------------------------------------------------------
// Undo history and Copy Reference
// ---------------------------------------------------------------------------

void MainWindow::undoHistoryPicker()
{
	auto *code = currentCodeTab();
	if (!code) {
		return;
	}
	CodeEditor *editor = code->editor();
	const QList<CodeEditor::UndoStep> steps = editor->undoSteps();
	const int position = editor->undoPosition();
	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	const auto ago = [now](qint64 time) {
		const qint64 seconds = (now - time) / 1000;
		return seconds < 60 ? MainWindow::tr("%n second(s) ago", nullptr, int(seconds))
							: seconds < 3600 ? MainWindow::tr("%n minute(s) ago", nullptr, int(seconds / 60))
											 : QDateTime::fromMSecsSinceEpoch(time).toString(QStringLiteral("HH:mm"));
	};
	QPointer<CodeEditor> target(editor);
	QList<PaletteItem> items;
	// Newest first; picking a step undoes (or redoes) everything after it.
	for (int i = int(steps.size()) - 1; i >= 0; --i) {
		const CodeEditor::UndoStep &step = steps.at(i);
		const int keep = i + 1;
		QString label = tr("Line %1: %2").arg(step.line + 1).arg(step.text.left(60));
		QString detail = ago(step.time);
		if (keep == position) {
			detail += QStringLiteral("  ·  ") + tr("current");
		} else if (keep > position) {
			detail += QStringLiteral("  ·  ") + tr("undone");
		}
		items << PaletteItem { label, detail, keep > position ? QStringLiteral("refresh") : QStringLiteral("undo"), [target, keep] {
			if (target) {
				target->goToUndoStep(keep);
				target->setFocus();
			}
		}, QString() };
	}
	items << PaletteItem { tr("Before all edits"), QString(), QStringLiteral("undo"), [target] {
		if (target) {
			target->goToUndoStep(0);
			target->setFocus();
		}
	}, QString() };
	m_palette->open(items, tr("Undo history of %1 (%n step(s))", nullptr, int(steps.size())).arg(code->title()));
}

void MainWindow::copyReferencePicker()
{
	auto *code = currentCodeTab();
	if (!code) {
		return;
	}
	const QTextCursor c = code->editor()->textCursor();
	const int line = c.blockNumber() + 1;
	const int lastLine = c.hasSelection() ? code->editor()->document()->findBlock(c.selectionEnd()).blockNumber() + 1 : line;
	const QString lines = lastLine > line ? QStringLiteral("%1-%2").arg(line).arg(lastLine) : QString::number(line);
	const QString path = code->filePath();
	QString relative = path.isEmpty() ? code->title() : path;
	for (const QString &root : Workspace::paths()) {
		if (!path.isEmpty() && QDir::cleanPath(path).startsWith(QDir::cleanPath(root) + QLatin1Char('/'))) {
			relative = QDir(root).relativeFilePath(path);
		}
	}
	QString selected = c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
	if (selected.isEmpty()) {
		selected = c.block().text();
	}
	const auto copy = [this](const QString &text) {
		QApplication::clipboard()->setText(text);
		notify(tr("Copied %1").arg(text.section(QLatin1Char('\n'), 0, 0).left(80)));
	};
	QList<PaletteItem> items;
	const QString rel = QStringLiteral("%1:%2").arg(relative, lines);
	items << PaletteItem { rel, tr("relative path and line"), QStringLiteral("copy"), [copy, rel] { copy(rel); }, QString() };
	if (!path.isEmpty()) {
		const QString abs = QStringLiteral("%1:%2").arg(QDir::toNativeSeparators(path), lines);
		items << PaletteItem { abs, tr("full path and line"), QStringLiteral("copy"), [copy, abs] { copy(abs); }, QString() };
	}
	const QString block = QStringLiteral("%1\n```%2\n%3\n```").arg(rel, code->editor()->language().id, selected);
	items << PaletteItem { tr("Markdown code block"), rel, QStringLiteral("copy"), [copy, block] { copy(block); }, QString() };
	const QString markdownLink = QStringLiteral("[%1](%2#L%3)").arg(QFileInfo(relative).fileName(), relative).arg(line);
	items << PaletteItem { markdownLink, tr("Markdown link"), QStringLiteral("copy"), [copy, markdownLink] { copy(markdownLink); }, QString() };
	if (!path.isEmpty() && GitService::instance().isRepository()) {
		items << PaletteItem { tr("Link on GitHub / GitLab"), tr("the file at this line on the remote"), QStringLiteral("globe"), [this] {
			for (QAction *a : std::as_const(m_commands)) {
				if (a->property("commandId").toString() == QLatin1String("Git: Copy Remote File URL")) {
					a->trigger();
				}
			}
		}, QString() };
	}
	m_palette->open(items, tr("Copy a reference to this place"));
}
