#include "editor/CodeEditorTab.h"

#include "editor/CodeEditor.h"
#include "editor/FindBar.h"
#include "lsp/LanguageServers.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QTextBlock>
#include <QTimer>
#include <QVBoxLayout>

CodeEditorTab::CodeEditorTab(const QString &filePath, QWidget *parent)
	: EditorTab(parent)
	, m_path(QDir::cleanPath(filePath))
{
	setupEditor();
	m_editor->setFilePath(m_path);
	m_editor->setLanguage(Languages::forFile(m_path));
	load();
	m_watcher.addPath(m_path);
	connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
		if (m_saving) {
			return;
		}
		// Editors often replace files atomically; re-arm the watcher.
		QTimer::singleShot(150, this, [this] {
			if (!m_watcher.files().contains(m_path) && QFileInfo::exists(m_path)) {
				m_watcher.addPath(m_path);
			}
			if (!isModified()) {
				reload();
			}
		});
	});
	attachLanguageServer();
}

CodeEditorTab::CodeEditorTab(const QString &title, const QString &content, const QString &languageId, QWidget *parent)
	: EditorTab(parent)
	, m_virtualTitle(title)
{
	setupEditor();
	m_editor->setLanguage(Languages::byId(languageId));
	m_editor->setPlainText(content);
	m_editor->setReadOnly(true);
	m_editor->document()->setModified(false);
}

void CodeEditorTab::setupEditor()
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	m_editor = new CodeEditor(this);
	layout->addWidget(m_editor);
	m_findBar = new FindBar(m_editor, this);
	connect(m_editor->document(), &QTextDocument::modificationChanged, this, [this](bool modified) {
		emit modificationChanged(modified);
		emit titleChanged();
	});
}

void CodeEditorTab::attachLanguageServer()
{
	auto &servers = LanguageServers::instance();
	const QString languageId = m_editor->language().id;
	const QString serverId = LanguageServers::serverForLanguage(languageId);
	if (serverId.isEmpty()) {
		return;
	}
	if (servers.workspace().isEmpty()) {
		servers.setWorkspace(QFileInfo(m_path).absolutePath());
	}
	connect(&servers, &LanguageServers::clientReady, this, [this, serverId](const QString &id, LspClient *client) {
		if (id == serverId) {
			m_editor->setLspClient(client);
		}
	});
	connect(&servers, &LanguageServers::diagnosticsChanged, this, [this](const QString &path, const QList<LspDiagnostic> &diags) {
		if (samePath(path, m_path)) {
			m_editor->setDiagnostics(diags);
		}
	});
	if (LspClient *client = servers.clientFor(languageId)) {
		m_editor->setLspClient(client);
	}
}

bool CodeEditorTab::samePath(const QString &a, const QString &b)
{
#ifdef Q_OS_WIN
	return QDir::cleanPath(a).compare(QDir::cleanPath(b), Qt::CaseInsensitive) == 0;
#else
	return QDir::cleanPath(a) == QDir::cleanPath(b);
#endif
}

QString CodeEditorTab::title() const
{
	return m_virtualTitle.isEmpty() ? QFileInfo(m_path).fileName() : m_virtualTitle;
}

bool CodeEditorTab::isModified() const
{
	return !m_editor->isReadOnly() && m_editor->document()->isModified();
}

CodeEditorTab *CodeEditorTab::untitled(const QString &title, QWidget *parent)
{
	auto *tab = new CodeEditorTab(title, QString(), QStringLiteral("plaintext"), parent);
	tab->m_editor->setReadOnly(false);
	return tab;
}

bool CodeEditorTab::load()
{
	QFile f(m_path);
	if (!f.open(QIODevice::ReadOnly)) {
		m_editor->setPlainText(QString());
		return false;
	}
	QByteArray data = f.readAll();
	m_bom = data.startsWith("\xEF\xBB\xBF");
	if (m_bom) {
		data.remove(0, 3);
	}
	QString text = QString::fromUtf8(data);
	m_crlf = text.contains(QLatin1String("\r\n"));
	text.replace(QLatin1String("\r\n"), QLatin1String("\n"));

	m_editor->setPlainText(text);
	m_editor->document()->setModified(false);
	return true;
}

void CodeEditorTab::reload()
{
	if (!m_virtualTitle.isEmpty()) {
		return;
	}
	const int line = m_editor->textCursor().blockNumber();
	const int col = m_editor->textCursor().positionInBlock();
	load();
	m_editor->goToLine(line, col);
	if (auto *lsp = m_editor->lspClient()) {
		lsp->changeDocument(m_path, m_editor->toPlainText());
	}
}

bool CodeEditorTab::save()
{
	if (m_path.isEmpty()) {
		return false;
	}
	QString text = m_editor->toPlainText();
	if (QSettings().value(QStringLiteral("editor/trimTrailingWhitespace"), true).toBool()) {
		QStringList lines = text.split(QLatin1Char('\n'));
		for (QString &l : lines) {
			int end = l.size();
			while (end > 0 && (l[end - 1] == QLatin1Char(' ') || l[end - 1] == QLatin1Char('\t'))) {
				--end;
			}
			l.truncate(end);
		}
		const QString trimmed = lines.join(QLatin1Char('\n'));
		if (trimmed != text) {
			const int line = m_editor->textCursor().blockNumber();
			const int col = m_editor->textCursor().positionInBlock();
			QTextCursor c(m_editor->document());
			c.select(QTextCursor::Document);
			c.insertText(trimmed);
			m_editor->goToLine(line, qMin(col, m_editor->document()->findBlockByNumber(line).length() - 1));
			text = trimmed;
		}
	}
	if (m_crlf) {
		text.replace(QLatin1Char('\n'), QLatin1String("\r\n"));
	}
	m_saving = true;
	QSaveFile f(m_path);
	bool ok = f.open(QIODevice::WriteOnly);
	if (ok) {
		if (m_bom) {
			f.write("\xEF\xBB\xBF");
		}
		f.write(text.toUtf8());
		ok = f.commit();
	}
	QTimer::singleShot(300, this, [this] {
		m_saving = false;
		if (!m_watcher.files().contains(m_path)) {
			m_watcher.addPath(m_path);
		}
	});
	if (ok) {
		m_editor->document()->setModified(false);
		if (auto *lsp = m_editor->lspClient()) {
			lsp->saveDocument(m_path);
		}
	}
	return ok;
}

bool CodeEditorTab::saveAs(const QString &path)
{
	if (!m_path.isEmpty()) {
		m_watcher.removePath(m_path);
	}
	m_path = QDir::cleanPath(path);
	m_virtualTitle.clear();
	m_editor->setFilePath(m_path);
	m_editor->setLanguage(Languages::forFile(m_path));
	const bool ok = save();
	m_watcher.addPath(m_path);
	emit titleChanged();
	attachLanguageServer();
	return ok;
}

void CodeEditorTab::showFind(bool replace)
{
	positionFindBar();
	m_findBar->open(replace);
	positionFindBar();
}

void CodeEditorTab::positionFindBar()
{
	m_findBar->adjustSize();
	const int w = qMin(520, width() - 40);
	m_findBar->resize(w, m_findBar->sizeHint().height());
	m_findBar->move(width() - w - 24, 8);
}

void CodeEditorTab::resizeEvent(QResizeEvent *event)
{
	EditorTab::resizeEvent(event);
	positionFindBar();
}

bool CodeEditorTab::isReadOnlyView() const
{
	return m_editor->isReadOnly();
}
