// Security: secrets in code and commits, risky code (built-in rules and Semgrep), and known
// vulnerabilities in dependencies (OSV.dev).

#include "ui/MainWindow.h"

#include "core/Diagnostics.h"
#include "core/Env.h"
#include "core/Settings.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "git/GitService.h"
#include "security/CodeRules.h"
#include "security/Dependencies.h"
#include "security/DependencyReport.h"
#include "security/SecretScanner.h"
#include "theme/ThemeManager.h"
#include "ui/MainWindowPanels.h"
#include "ui/Toast.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextBlock>
#include <QtConcurrent>

namespace {

const QString kSecretsOwner = QStringLiteral("security:secrets");
const QString kCodeOwner = QStringLiteral("security:code");
const QString kDependencyOwner = QStringLiteral("security:dependencies");
const QString kSemgrepOwner = QStringLiteral("semgrep");

LspDiagnostic diagnostic(int line, int column, int length, int severity, const QString &message, const QString &source)
{
	LspDiagnostic d;
	d.line = d.endLine = line;
	d.character = column;
	d.endCharacter = column + length;
	d.severity = severity;
	d.message = message;
	d.source = source;
	return d;
}

LspDiagnostic secretDiagnostic(const SecretScanner::Finding &f)
{
	return diagnostic(f.line, f.column, f.length, 2,
		MainWindow::tr("%1 in the source. Anyone who can read the file or the Git history can use it: move it to an environment variable or a "
					   "secrets manager, and replace the key if it was ever pushed. (Mark a false alarm with ryte:ignore-secret.)")
			.arg(f.name),
		QStringLiteral("RYTE secrets (%1)").arg(f.rule));
}

QList<LspDiagnostic> codeDiagnostics(const QString &text, const QString &languageId)
{
	QList<LspDiagnostic> out;
	for (const CodeRules::Finding &f : CodeRules::scan(text, languageId, Settings::listValue("security.disabledRules"))) {
		out << diagnostic(f.line, f.column, f.length, 2, QStringLiteral("%1: %2\n%3 %4").arg(f.title, f.why, MainWindow::tr("Instead:"), f.fix),
			QStringLiteral("RYTE security (%1)").arg(f.rule));
	}
	return out;
}

// A secret's variable as an environment variable name: apiKey → API_KEY.
QString envName(const SecretScanner::Finding &f)
{
	QString name = f.variable.isEmpty() ? f.rule : f.variable.section(QLatin1Char('.'), -1);
	name.replace(QRegularExpression(QStringLiteral("([a-z0-9])([A-Z])")), QStringLiteral("\\1_\\2"));
	name = name.toUpper().replace(QRegularExpression(QStringLiteral("[^A-Z0-9]+")), QStringLiteral("_"));
	return name.isEmpty() || name.at(0).isDigit() ? QStringLiteral("SECRET_") + name : name;
}

QString envRead(const QString &languageId, const QString &name)
{
	static const QHash<QString, QString> forms = {
		{ QStringLiteral("python"), QStringLiteral("os.environ[\"%1\"]") },
		{ QStringLiteral("javascript"), QStringLiteral("process.env.%1") },
		{ QStringLiteral("typescript"), QStringLiteral("process.env.%1") },
		{ QStringLiteral("javascriptreact"), QStringLiteral("process.env.%1") },
		{ QStringLiteral("typescriptreact"), QStringLiteral("process.env.%1") },
		{ QStringLiteral("go"), QStringLiteral("os.Getenv(\"%1\")") },
		{ QStringLiteral("rust"), QStringLiteral("std::env::var(\"%1\").unwrap_or_default()") },
		{ QStringLiteral("java"), QStringLiteral("System.getenv(\"%1\")") },
		{ QStringLiteral("kotlin"), QStringLiteral("System.getenv(\"%1\")") },
		{ QStringLiteral("csharp"), QStringLiteral("Environment.GetEnvironmentVariable(\"%1\")") },
		{ QStringLiteral("ruby"), QStringLiteral("ENV[\"%1\"]") },
		{ QStringLiteral("php"), QStringLiteral("getenv('%1')") },
		{ QStringLiteral("shellscript"), QStringLiteral("\"$%1\"") },
	};
	return forms.contains(languageId) ? forms.value(languageId).arg(name) : QString();
}

bool appendLine(const QString &path, const QString &line)
{
	QFile f(path);
	QByteArray existing;
	if (f.open(QIODevice::ReadOnly)) {
		existing = f.readAll();
		f.close();
	}
	if (!f.open(QIODevice::Append)) {
		return false;
	}
	if (!existing.isEmpty() && !existing.endsWith('\n')) {
		f.write("\n");
	}
	f.write(line.toUtf8() + '\n');
	return true;
}

// The files of a folder worth scanning: what Git tracks or would track (so ignored files are
// skipped), or a walk that leaves out dependency and build folders.
QStringList projectFiles(const QString &root)
{
	QStringList out;
	QProcess git;
	git.setWorkingDirectory(root);
	git.start(QStringLiteral("git"), { QStringLiteral("ls-files"), QStringLiteral("-co"), QStringLiteral("--exclude-standard"), QStringLiteral("-z") });
	if (git.waitForFinished(15000) && git.exitStatus() == QProcess::NormalExit && git.exitCode() == 0) {
		for (const QByteArray &name : git.readAllStandardOutput().split('\0')) {
			if (!name.isEmpty()) {
				out << root + QLatin1Char('/') + QString::fromUtf8(name);
			}
		}
		// Empty also when the folder sits in a path the enclosing repository ignores: walk it then.
		if (!out.isEmpty()) {
			return out;
		}
	}
	static const QStringList skipped = { QStringLiteral("node_modules"), QStringLiteral(".git"), QStringLiteral("build"), QStringLiteral("dist"),
		QStringLiteral("target"), QStringLiteral("vendor"), QStringLiteral(".venv"), QStringLiteral("venv"), QStringLiteral("__pycache__") };
	QDirIterator it(root, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
	while (it.hasNext() && out.size() < 50000) {
		const QString path = it.next();
		bool skip = false;
		for (const QString &part : QDir(root).relativeFilePath(path).split(QLatin1Char('/'))) {
			skip |= skipped.contains(part);
		}
		if (!skip) {
			out << path;
		}
	}
	return out;
}

// .env files are where secrets belong: they are hidden on screen but not reported (committing
// one is still caught by the commit check).
bool isEnvFile(const QString &path)
{
	const QString name = QFileInfo(path).fileName();
	return (name == QLatin1String(".env") || name.startsWith(QLatin1String(".env.")) || name.endsWith(QLatin1String(".env")))
		&& !name.contains(QLatin1String("example")) && !name.contains(QLatin1String("sample")) && !name.contains(QLatin1String("template"));
}

} // namespace

void MainWindow::buildSecurityCommands(QMenu *tools)
{
	QMenu *security = tools->addMenu(RYTE_THEME.icon(QStringLiteral("shield")), tr("Security"));
	addCommand(security, QT_TR_NOOP("Security: Scan URL for Reflected XSS"), QKeySequence(), [this] { openWebScanner(0); }, QStringLiteral("shield"));
	addCommand(security, QT_TR_NOOP("Security: Scan URL for SQL Injection"), QKeySequence(), [this] { openWebScanner(1); }, QStringLiteral("shield"));
	addCommand(security, QT_TR_NOOP("Security: Scan URL for Exposed Secrets"), QKeySequence(), [this] { openWebScanner(2); }, QStringLiteral("shield"));
	addCommand(security, QT_TR_NOOP("Security: Scan URL for Injection Flaws"), QKeySequence(), [this] { openWebScanner(3); }, QStringLiteral("shield"));
	addCommand(security, QT_TR_NOOP("Security: Scan URL for Misconfiguration"), QKeySequence(), [this] { openWebScanner(4); }, QStringLiteral("shield"));
	addCommand(security, QT_TR_NOOP("Forensics: Detect Attacks in Access Log"), QKeySequence(), [this] { openForensics(0); }, QStringLiteral("shield"));
	addCommand(security, QT_TR_NOOP("Forensics: Scan Files with YARA Rules"), QKeySequence(), [this] { openForensics(1); }, QStringLiteral("shield"));
	addCommand(security, QT_TR_NOOP("Forensics: Identify or Crack a Hash"), QKeySequence(), [this] { openForensics(2); }, QStringLiteral("shield"));
	addCommand(security, QT_TR_NOOP("Forensics: Inspect a JWT"), QKeySequence(), [this] { openForensics(3); }, QStringLiteral("shield"));
	addCommand(security, QT_TR_NOOP("Security: Check Dependencies for Vulnerabilities"), QKeySequence(), [this] { checkDependencies(false); }, QStringLiteral("shield"));
	addCommand(security, QT_TR_NOOP("Security: Scan Workspace for Secrets"), QKeySequence(), [this] { scanWorkspaceSecrets(); }, QStringLiteral("shield"));
	addCommand(security, QT_TR_NOOP("Security: Scan Git History for Secrets"), QKeySequence(), [this] { scanHistorySecrets(); });
	addCommand(security, QT_TR_NOOP("Security: Move Secret to .env"), QKeySequence(), [this] { moveSecretToEnv(); });
	addCommand(security, QT_TR_NOOP("Security: Run Semgrep on Workspace"), QKeySequence(), [this] { runSemgrep(QString()); });
	addCommand(security, QT_TR_NOOP("Security: Run Semgrep on Current File"), QKeySequence(), [this] {
		if (auto *tab = currentCodeTab(); tab && !tab->filePath().isEmpty()) {
			runSemgrep(tab->filePath());
		}
	});
	addCommand(security, QT_TR_NOOP("Security: Clear Security Problems"), QKeySequence(), [] {
		for (const QString &owner : { kSecretsOwner, kCodeOwner, kDependencyOwner, kSemgrepOwner }) {
			Diagnostics::instance().clearOwner(owner);
		}
	});

	connect(&GitService::instance(), &GitService::commitHasLeftovers, this, [this](const QString &message, bool amend, const QStringList &findings) {
		QMessageBox box(this);
		box.setIcon(QMessageBox::Information);
		box.setWindowTitle(tr("Leftovers in This Commit"));
		box.setText(tr("The staged changes add %n TODO note(s) or debug line(s).", nullptr, int(findings.size())));
		box.setInformativeText(tr("Notes such as TODO and FIXME, and debug output such as console.log or print(, are often left in by mistake. "
								  "Turn this check off with the setting git.checkLeftovers."));
		box.setDetailedText(findings.join(QLatin1Char('\n')));
		QPushButton *anyway = box.addButton(tr("Commit Anyway"), QMessageBox::AcceptRole);
		box.addButton(QMessageBox::Cancel);
		box.setDefaultButton(anyway);
		box.exec();
		if (box.clickedButton() == static_cast<QAbstractButton *>(anyway)) {
			GitService::instance().commitUnchecked(message, amend);
		}
	});
	connect(&GitService::instance(), &GitService::commitHasSecrets, this, [this](const QString &message, bool amend, const QStringList &findings) {
		QMessageBox box(this);
		box.setIcon(QMessageBox::Warning);
		box.setWindowTitle(tr("Secrets in This Commit"));
		box.setText(tr("The staged changes look like they contain %n secret(s).", nullptr, int(findings.size())));
		box.setInformativeText(tr("Once committed, a secret stays in the Git history even after it is removed. Move it to an environment variable "
								  "(Security: Move Secret to .env), or mark a false alarm with ryte:ignore-secret."));
		box.setDetailedText(findings.join(QLatin1Char('\n')));
		QPushButton *anyway = box.addButton(tr("Commit Anyway"), QMessageBox::DestructiveRole);
		box.addButton(QMessageBox::Cancel);
		box.setDefaultButton(QMessageBox::Cancel);
		box.exec();
		if (box.clickedButton() == static_cast<QAbstractButton *>(anyway)) {
			GitService::instance().commitUnchecked(message, amend);
		}
	});
}

void MainWindow::wireSecurity(CodeEditorTab *code)
{
	auto *timer = new QTimer(code);
	timer->setSingleShot(true);
	timer->setInterval(800);
	QPointer<CodeEditorTab> tab(code);
	connect(timer, &QTimer::timeout, this, [this, tab] {
		if (tab) {
			scanTabSecurity(tab);
		}
	});
	connect(code->editor()->document(), &QTextDocument::contentsChanged, timer, qOverload<>(&QTimer::start));
	connect(code, &EditorTab::modificationChanged, this, [this, tab](bool modified) {
		// Saved: Semgrep looks at the file on disk.
		if (tab && !modified && Settings::boolValue("security.semgrep.onSave") && !tab->filePath().isEmpty()) {
			runSemgrep(tab->filePath());
		}
	});
	QTimer::singleShot(0, this, [this, tab] {
		if (tab) {
			scanTabSecurity(tab);
		}
	});
}

void MainWindow::scanTabSecurity(CodeEditorTab *tab)
{
	const QString path = tab->filePath();
	if (path.isEmpty()) {
		return;
	}
	const QString text = tab->editor()->document()->characterCount() < 4 * 1024 * 1024 ? tab->editor()->toPlainText() : QString();
	const bool ignored = !m_root.isEmpty() && SecretScanner::isIgnored(QDir(m_root).relativeFilePath(path), SecretScanner::ignoreGlobs(m_root));
	QList<LspDiagnostic> secrets;
	QList<QPair<int, int>> masked;
	if (Settings::boolValue("security.secrets.enabled") && !ignored && !text.isEmpty()) {
		const bool envFile = isEnvFile(path);
		for (const SecretScanner::Finding &f : SecretScanner::scan(text)) {
			if (!envFile) {
				secrets << secretDiagnostic(f);
			}
			const QTextBlock block = tab->editor()->document()->findBlockByNumber(f.line);
			if (block.isValid() && f.rule != QLatin1String("private-key")) {
				masked << qMakePair(block.position() + f.column, f.length);
			}
		}
	}
	Diagnostics::instance().set(kSecretsOwner, path, secrets);
	tab->editor()->setMaskedRanges(Settings::boolValue("security.secrets.mask") ? masked : QList<QPair<int, int>>());
	Diagnostics::instance().set(kCodeOwner, path,
		Settings::boolValue("security.codeRules.enabled") && !text.isEmpty() ? codeDiagnostics(text, tab->editor()->language().id) : QList<LspDiagnostic>());
}

void MainWindow::scanWorkspaceSecrets()
{
	if (m_root.isEmpty()) {
		notify(tr("Open a folder to scan it"), Toast::Warning);
		return;
	}
	notify(tr("Scanning %1 for secrets…").arg(QFileInfo(m_root).fileName()));
	const QString root = m_root;
	auto *watcher = new QFutureWatcher<QHash<QString, QList<LspDiagnostic>>>(this);
	connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
		const QHash<QString, QList<LspDiagnostic>> found = watcher->result();
		watcher->deleteLater();
		Diagnostics::instance().clearOwner(kSecretsOwner);
		int count = 0;
		for (auto it = found.constBegin(); it != found.constEnd(); ++it) {
			Diagnostics::instance().set(kSecretsOwner, it.key(), it.value());
			count += int(it.value().size());
		}
		// Open files keep their live results.
		for (EditorTab *tab : allTabs()) {
			if (auto *code = qobject_cast<CodeEditorTab *>(tab)) {
				scanTabSecurity(code);
			}
		}
		if (count == 0) {
			notify(tr("No secrets found"), Toast::Success);
		} else {
			notify(tr("Found %n possible secret(s) in %1 file(s); see Problems", nullptr, count).arg(found.size()), Toast::Warning);
			showBottomTab(ProblemsTab);
		}
	});
	watcher->setFuture(QtConcurrent::run([root] {
		QHash<QString, QList<LspDiagnostic>> out;
		const QStringList globs = SecretScanner::ignoreGlobs(root);
		for (const QString &path : projectFiles(root)) {
			if (isEnvFile(path) || SecretScanner::isIgnored(QDir(root).relativeFilePath(path), globs)) {
				continue;
			}
			QFile f(path);
			if (f.size() > 2 * 1024 * 1024 || !f.open(QIODevice::ReadOnly)) {
				continue;
			}
			const QByteArray data = f.readAll();
			if (data.contains('\0')) {
				continue; // binary
			}
			QList<LspDiagnostic> list;
			for (const SecretScanner::Finding &finding : SecretScanner::scan(QString::fromUtf8(data))) {
				list << secretDiagnostic(finding);
			}
			if (!list.isEmpty()) {
				out.insert(path, list);
			}
		}
		return out;
	}));
}

void MainWindow::scanHistorySecrets()
{
	auto &g = GitService::instance();
	if (!g.isRepository()) {
		notify(tr("The open folder is not a Git repository"), Toast::Warning);
		return;
	}
	notify(tr("Searching the last 500 commits for secrets…"));
	QPointer<MainWindow> self(this);
	g.run({ QStringLiteral("log"), QStringLiteral("-p"), QStringLiteral("-U0"), QStringLiteral("--no-color"), QStringLiteral("--no-ext-diff"), QStringLiteral("-n"),
			  QStringLiteral("500"), QStringLiteral("--format=commit %h %ad %s"), QStringLiteral("--date=short") },
		[self](bool ok, const QString &log) {
			if (!self) {
				return;
			}
			if (!ok) {
				self->notify(log.trimmed().left(300), Toast::Error);
				return;
			}
			QStringList report;
			QSet<QString> seen;
			QString commit;
			QString file;
			for (const QString &l : log.split(QLatin1Char('\n'))) {
				if (l.startsWith(QLatin1String("commit "))) {
					commit = l.mid(7);
				} else if (l.startsWith(QLatin1String("+++ "))) {
					file = l.mid(4).startsWith(QLatin1String("b/")) ? l.mid(6) : QString();
				} else if (l.startsWith(QLatin1Char('+')) && !file.isEmpty()) {
					for (const SecretScanner::Finding &f : SecretScanner::scan(l.mid(1))) {
						// Each secret once, at the newest commit that added it.
						if (!seen.contains(f.value)) {
							seen.insert(f.value);
							report << QStringLiteral("%1  %2  %3  %4").arg(commit.section(QLatin1Char(' '), 0, 1), file, f.name, SecretScanner::masked(f.value));
						}
					}
				}
			}
			if (report.isEmpty()) {
				self->notify(tr("No secrets found in the last 500 commits"), Toast::Success);
				return;
			}
			self->appendOutput(tr("Secrets in the Git history (commit, date, file, kind):"));
			for (const QString &line : std::as_const(report)) {
				self->appendOutput(QStringLiteral("  ") + line);
			}
			self->appendOutput(tr("Removing them from the files does not remove them from the history: replace (rotate) these keys, then rewrite the "
								  "history (git filter-repo) only if the repository is not shared yet."));
			self->showBottomTab(OutputTab);
			self->notify(tr("%n secret(s) found in the Git history; see Output", nullptr, int(report.size())), Toast::Warning);
		},
		true);
}

void MainWindow::moveSecretToEnv()
{
	auto *tab = currentCodeTab();
	if (!tab) {
		return;
	}
	CodeEditor *editor = tab->editor();
	const int line = editor->textCursor().blockNumber();
	const QTextBlock block = editor->textCursor().block();
	SecretScanner::Finding finding;
	bool found = false;
	for (const SecretScanner::Finding &f : SecretScanner::scan(block.text())) {
		if (!found || (editor->textCursor().positionInBlock() >= f.column && editor->textCursor().positionInBlock() <= f.column + f.length)) {
			finding = f;
			found = true;
		}
	}
	if (!found) {
		notify(tr("There is no secret on this line"), Toast::Warning);
		return;
	}
	const QString language = editor->language().id;
	const QString name = envName(finding);
	const QString read = envRead(language, name);
	if (read.isEmpty()) {
		notify(tr("RYTE doesn't know how %1 reads environment variables; move the value to .env by hand").arg(editor->language().name), Toast::Warning);
		return;
	}
	const QString root = m_root.isEmpty() ? QFileInfo(tab->filePath()).absolutePath() : m_root;
	const QString envPath = root + QStringLiteral("/.env");
	QFile envFile(envPath);
	if (envFile.open(QIODevice::ReadOnly) && QString::fromUtf8(envFile.readAll()).contains(QRegularExpression(QStringLiteral("^\\s*%1\\s*=").arg(name), QRegularExpression::MultilineOption))) {
		notify(tr("%1 is already in .env; change the code by hand or rename the variable").arg(name), Toast::Warning);
		return;
	}
	envFile.close();
	if (!appendLine(envPath, name + QLatin1Char('=') + finding.value)) {
		notify(tr("Could not write %1").arg(envPath), Toast::Error);
		return;
	}
	// Keep .env out of Git.
	const QString ignorePath = root + QStringLiteral("/.gitignore");
	QFile ignore(ignorePath);
	const QString ignoreText = ignore.open(QIODevice::ReadOnly) ? QString::fromUtf8(ignore.readAll()) : QString();
	ignore.close();
	if (!ignoreText.contains(QRegularExpression(QStringLiteral("^/?\\.env\\s*$"), QRegularExpression::MultilineOption))) {
		appendLine(ignorePath, QStringLiteral(".env"));
	}
	// Replace the value, with its quotes, by the read of the variable: one undo step.
	const QString text = block.text();
	int start = finding.column;
	int end = finding.column + finding.length;
	if (start > 0 && end < text.size() && (text.at(start - 1) == QLatin1Char('"') || text.at(start - 1) == QLatin1Char('\''))
		&& text.at(end) == text.at(start - 1)) {
		--start;
		++end;
	}
	QTextCursor c(block);
	c.beginEditBlock();
	c.setPosition(block.position() + start);
	c.setPosition(block.position() + end, QTextCursor::KeepAnchor);
	c.insertText(read);
	if (language == QLatin1String("python") && !editor->toPlainText().contains(QRegularExpression(QStringLiteral("^\\s*import\\s+os\\b"), QRegularExpression::MultilineOption))) {
		QTextCursor top(editor->document());
		if (editor->document()->firstBlock().text().startsWith(QLatin1String("#!"))) {
			top.movePosition(QTextCursor::NextBlock);
		}
		top.insertText(QStringLiteral("import os\n"));
	}
	c.endEditBlock();
	Q_UNUSED(line);
	notify(tr("Moved the value to .env as %1; load .env when the program starts (python-dotenv, dotenv, direnv …)").arg(name), Toast::Success);
}

void MainWindow::runSemgrep(const QString &file)
{
	const QString semgrep = Env::findTool(QStringLiteral("semgrep"));
	if (semgrep.isEmpty()) {
		notify(tr("Semgrep is not installed (pip install semgrep, or brew install semgrep); the built-in security rules still run"), Toast::Warning);
		return;
	}
	const QString root = m_root.isEmpty() ? QFileInfo(file).absolutePath() : m_root;
	if (root.isEmpty()) {
		return;
	}
	auto *process = new QProcess(this);
	process->setWorkingDirectory(root);
	process->setProcessEnvironment(Env::environment());
	QStringList args { QStringLiteral("scan"), QStringLiteral("--config"), Settings::stringValue("security.semgrep.config"), QStringLiteral("--json"),
		QStringLiteral("--quiet"), QStringLiteral("--metrics=off") };
	args << (file.isEmpty() ? root : file);
	if (file.isEmpty()) {
		notify(tr("Running Semgrep on %1…").arg(QFileInfo(root).fileName()));
	}
	QPointer<MainWindow> self(this);
	connect(process, &QProcess::finished, this, [self, process, root, file](int, QProcess::ExitStatus) {
		process->deleteLater();
		if (!self) {
			return;
		}
		const QJsonObject result = QJsonDocument::fromJson(process->readAllStandardOutput()).object();
		if (!result.contains(QStringLiteral("results"))) {
			self->notify(tr("Semgrep failed: %1").arg(QString::fromUtf8(process->readAllStandardError()).trimmed().left(300)), Toast::Error);
			return;
		}
		QHash<QString, QList<LspDiagnostic>> byPath;
		for (const QJsonValue &v : result.value(QStringLiteral("results")).toArray()) {
			const QJsonObject r = v.toObject();
			const QJsonObject extra = r.value(QStringLiteral("extra")).toObject();
			const QJsonObject start = r.value(QStringLiteral("start")).toObject();
			const QJsonObject end = r.value(QStringLiteral("end")).toObject();
			QString path = r.value(QStringLiteral("path")).toString();
			if (QFileInfo(path).isRelative()) {
				path = QDir(root).filePath(path);
			}
			const QString severity = extra.value(QStringLiteral("severity")).toString();
			LspDiagnostic d;
			d.line = qMax(0, start.value(QStringLiteral("line")).toInt() - 1);
			d.character = qMax(0, start.value(QStringLiteral("col")).toInt() - 1);
			d.endLine = qMax(0, end.value(QStringLiteral("line")).toInt() - 1);
			d.endCharacter = qMax(0, end.value(QStringLiteral("col")).toInt() - 1);
			d.severity = severity == QLatin1String("ERROR") ? 1 : severity == QLatin1String("INFO") ? 3 : 2;
			d.message = extra.value(QStringLiteral("message")).toString().trimmed();
			d.source = QStringLiteral("Semgrep (%1)").arg(r.value(QStringLiteral("check_id")).toString().section(QLatin1Char('.'), -1));
			byPath[QDir::cleanPath(path)] << d;
		}
		if (file.isEmpty()) {
			Diagnostics::instance().clearOwner(kSemgrepOwner);
		} else {
			Diagnostics::instance().set(kSemgrepOwner, file, {});
		}
		int count = 0;
		for (auto it = byPath.constBegin(); it != byPath.constEnd(); ++it) {
			Diagnostics::instance().set(kSemgrepOwner, it.key(), it.value());
			count += int(it.value().size());
		}
		if (file.isEmpty()) {
			self->notify(count ? tr("Semgrep: %n finding(s); see Problems", nullptr, count) : tr("Semgrep found nothing"), count ? Toast::Warning : Toast::Success);
			if (count) {
				self->showBottomTab(ProblemsTab);
			}
		}
	});
	process->start(semgrep, args);
}

void MainWindow::checkDependencies(bool automatic)
{
	if (m_root.isEmpty()) {
		if (!automatic) {
			notify(tr("Open a folder to check its dependencies"), Toast::Warning);
		}
		return;
	}
	const QStringList locks = Dependencies::lockFiles(m_root);
	QList<Dependencies::Package> packages;
	for (const QString &lock : locks) {
		packages += Dependencies::parseLockFile(lock);
	}
	// Watch the lock files so an automatic check runs again after installs.
	if (automatic || Settings::boolValue("security.dependencies.checkOnOpen")) {
		if (!m_lockWatcher) {
			m_lockWatcher = new QFileSystemWatcher(this);
			auto *again = new QTimer(m_lockWatcher);
			again->setSingleShot(true);
			again->setInterval(3000);
			connect(m_lockWatcher, &QFileSystemWatcher::fileChanged, again, qOverload<>(&QTimer::start));
			connect(again, &QTimer::timeout, this, [this] {
				if (Settings::boolValue("security.dependencies.checkOnOpen")) {
					checkDependencies(true);
				}
			});
		}
		if (!m_lockWatcher->files().isEmpty()) {
			m_lockWatcher->removePaths(m_lockWatcher->files());
		}
		if (!locks.isEmpty()) {
			m_lockWatcher->addPaths(locks);
		}
	}
	if (packages.isEmpty()) {
		if (!automatic) {
			notify(tr("No lock file with exact versions was found (package-lock.json, pnpm-lock.yaml, yarn.lock, requirements.txt with ==, poetry.lock, "
					  "Pipfile.lock, Cargo.lock, go.sum, composer.lock)"),
				Toast::Warning);
		}
		return;
	}
	if (!automatic) {
		if (!m_dependencyReport) {
			m_dependencyReport = new DependencyReport;
			connect(m_dependencyReport, &DependencyReport::refreshRequested, this, [this] { checkDependencies(false); });
			connect(m_dependencyReport, &DependencyReport::openLocation, this, [this](const QString &path, int line) { openFile(path, line); });
			connect(m_dependencyReport, &DependencyReport::runCommand, this, [this](const QString &command, const QString &cwd) { runInTerminal(command, cwd); });
			addTab(m_dependencyReport, true);
		} else if (QTabWidget *g = groupOf(m_dependencyReport)) {
			g->setCurrentWidget(m_dependencyReport);
		}
		m_dependencyReport->setChecking(int(packages.size()), int(locks.size()));
	}
	if (!m_dependencyChecker) {
		m_dependencyChecker = new Dependencies::Checker(this);
	}
	QPointer<MainWindow> self(this);
	m_dependencyChecker->check(packages, [self, packages, automatic](const QList<Dependencies::Finding> &findings, const QString &error) {
		if (!self) {
			return;
		}
		if (self->m_dependencyReport) {
			self->m_dependencyReport->setFindings(findings, int(packages.size()), error);
		}
		if (!error.isEmpty()) {
			if (!automatic) {
				self->notify(tr("Could not reach OSV.dev: %1").arg(error), Toast::Error);
			}
			return;
		}
		// Each vulnerable package marked on its line in the lock file.
		Diagnostics::instance().clearOwner(kDependencyOwner);
		QHash<QString, QList<LspDiagnostic>> byFile;
		int serious = 0;
		for (const Dependencies::Finding &f : findings) {
			const int rank = Dependencies::severityRank(f.vulnerability.severity);
			serious += rank >= 3;
			const QString fixed = f.vulnerability.fixedVersions.isEmpty() ? tr("no fixed version yet") : tr("fixed in %1").arg(f.vulnerability.fixedVersions.join(QStringLiteral(", ")));
			byFile[f.package.file] << diagnostic(f.package.line, 0, 1, rank >= 3 ? 1 : 2,
				QStringLiteral("%1 %2: %3 (%4, %5)").arg(f.package.name, f.package.version, f.vulnerability.summary,
					f.vulnerability.aliases.value(0, f.vulnerability.id), fixed),
				QStringLiteral("OSV"));
		}
		for (auto it = byFile.constBegin(); it != byFile.constEnd(); ++it) {
			Diagnostics::instance().set(kDependencyOwner, it.key(), it.value());
		}
		if (automatic && !findings.isEmpty()) {
			self->notify(tr("%n known vulnerability(ies) in the dependencies", nullptr, int(findings.size()))
					+ (serious ? tr(" (%n high or critical)", nullptr, serious) : QString()),
				Toast::Warning, { Toast::Action { tr("Show"), [self] {
					if (self) {
						self->checkDependencies(false);
					}
				} } });
		} else if (!automatic && findings.isEmpty()) {
			self->notify(tr("No known vulnerabilities in %n package(s)", nullptr, int(packages.size())), Toast::Success);
		}
	});
}
