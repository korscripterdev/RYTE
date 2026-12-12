#include "testing/TestingPanel.h"
#include "project/ProjectTools.h"
#include "testing/JUnit.h"

#include "core/Env.h"
#include "python/PythonEnv.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QProcess>
#include <QRegularExpression>
#include <QSplitter>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QMap>
#include <QSet>
#include <QVBoxLayout>

namespace {

QString keyOf(const QString &framework, const QString &file, const QString &name)
{
	return framework + QLatin1Char('|') + file + QLatin1Char('|') + name;
}

QString npx()
{
#ifdef Q_OS_WIN
	return QStringLiteral("npx.cmd");
#else
	return QStringLiteral("npx");
#endif
}

// The folder above a file that holds one of the names (Cargo.toml, package.json …).
QString nearest(const QString &file, const QString &name, const QString &root)
{
	QDir d = QFileInfo(file).absoluteDir();
	for (int guard = 0; guard < 30; ++guard) {
		if (d.exists(name)) {
			return d.absolutePath();
		}
		if (QDir::cleanPath(d.absolutePath()) == QDir::cleanPath(root) || !d.cdUp()) {
			break;
		}
	}
	return QString();
}

QString jsRunner(const QString &packageDir)
{
	QFile f(QDir(packageDir).filePath(QStringLiteral("package.json")));
	if (!f.open(QIODevice::ReadOnly)) {
		return QString();
	}
	const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
	QJsonObject all = o.value(QStringLiteral("devDependencies")).toObject();
	const QJsonObject deps = o.value(QStringLiteral("dependencies")).toObject();
	for (auto it = deps.constBegin(); it != deps.constEnd(); ++it) {
		all.insert(it.key(), it.value());
	}
	if (all.contains(QStringLiteral("vitest"))) {
		return QStringLiteral("vitest");
	}
	if (all.contains(QStringLiteral("jest"))) {
		return QStringLiteral("jest");
	}
	return QString();
}

} // namespace

TestingPanel::TestingPanel(QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 8);
	layout->setSpacing(6);
	auto *title = new QLabel(tr("TESTING"), this);
	title->setObjectName(QStringLiteral("PanelTitle"));
	auto *bar = new QHBoxLayout;
	const auto button = [this](const QString &icon, const QString &tip) {
		auto *b = new QToolButton(this);
		b->setIcon(RYTE_THEME.icon(icon));
		b->setToolTip(tip);
		b->setAutoRaise(true);
		return b;
	};
	auto *runAllButton = button(QStringLiteral("play"), tr("Run All Tests"));
	auto *runFailedButton = button(QStringLiteral("repeat"), tr("Run Failed Tests"));
	auto *refresh = button(QStringLiteral("refresh"), tr("Find Tests Again"));
	m_stop = button(QStringLiteral("stop"), tr("Stop"));
	m_stop->setEnabled(false);
	bar->addWidget(title, 1);
	bar->addWidget(runAllButton);
	bar->addWidget(runFailedButton);
	bar->addWidget(m_stop);
	bar->addWidget(refresh);
	layout->addLayout(bar);
	m_filter = new QLineEdit(this);
	m_filter->setPlaceholderText(tr("Filter tests"));
	m_filter->setClearButtonEnabled(true);
	layout->addWidget(m_filter);
	m_summary = new QLabel(this);
	m_summary->setObjectName(QStringLiteral("Muted"));
	m_summary->setWordWrap(true);
	layout->addWidget(m_summary);
	auto *split = new QSplitter(Qt::Vertical, this);
	m_tree = new QTreeWidget(split);
	m_tree->setHeaderHidden(true);
	m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
	m_tree->setIndentation(12);
	m_log = new QPlainTextEdit(split);
	m_log->setReadOnly(true);
	m_log->setMaximumBlockCount(20000);
	m_log->setPlaceholderText(tr("Test output appears here"));
	split->addWidget(m_tree);
	split->addWidget(m_log);
	split->setSizes({ 400, 160 });
	layout->addWidget(split, 1);

	connect(runAllButton, &QToolButton::clicked, this, &TestingPanel::runAll);
	connect(runFailedButton, &QToolButton::clicked, this, &TestingPanel::runFailed);
	connect(refresh, &QToolButton::clicked, this, &TestingPanel::discover);
	connect(m_stop, &QToolButton::clicked, this, [this] {
		m_queue.clear();
		if (m_process) {
			m_process->kill();
		}
	});
	connect(m_filter, &QLineEdit::textChanged, this, [this](const QString &text) {
		for (QTreeWidgetItemIterator it(m_tree); *it; ++it) {
			if ((*it)->childCount() == 0) {
				(*it)->setHidden(!text.isEmpty() && !(*it)->text(0).contains(text, Qt::CaseInsensitive));
			}
		}
	});
	connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		const QString key = item->data(0, Qt::UserRole).toString();
		if (m_tests.contains(key) && !m_tests.value(key).file.isEmpty()) {
			emit openLocation(m_tests.value(key).file, m_tests.value(key).line, 0);
		} else if (!item->data(0, Qt::UserRole + 1).toString().isEmpty()) {
			emit openLocation(item->data(0, Qt::UserRole + 1).toString(), 0, 0);
		}
	});
	connect(m_tree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		QTreeWidgetItem *item = m_tree->itemAt(pos);
		if (!item) {
			return;
		}
		const QStringList keys = keysUnder(item);
		QMenu menu(this);
		menu.addAction(RYTE_THEME.icon(QStringLiteral("play")), keys.size() == 1 ? tr("Run This Test") : tr("Run %n Test(s)", nullptr, int(keys.size())),
			this, [this, keys] { enqueue(jobsFor(keys)); });
		const QString key = item->data(0, Qt::UserRole).toString();
		if (m_tests.contains(key)) {
			menu.addAction(RYTE_THEME.icon(QStringLiteral("file-code")), tr("Go to Test"), this, [this, key] {
				emit openLocation(m_tests.value(key).file, m_tests.value(key).line, 0);
			});
			if (!m_tests.value(key).output.isEmpty()) {
				menu.addAction(tr("Show Failure Output"), this, [this, key] {
					m_log->setPlainText(m_tests.value(key).output);
				});
			}
		}
		menu.exec(m_tree->viewport()->mapToGlobal(pos));
	});
}

void TestingPanel::setRoot(const QString &root)
{
	if (root == m_root) {
		return;
	}
	m_root = root;
	m_queue.clear();
	if (m_process) {
		m_process->kill();
	}
	discover();
}

int TestingPanel::failedCount() const
{
	int n = 0;
	for (const Test &t : m_tests) {
		n += t.status == Failed;
	}
	return n;
}

void TestingPanel::discover()
{
	// Keep the results of tests that are still there.
	const QHash<QString, Test> before = m_tests;
	m_tests.clear();
	m_order.clear();
	if (!m_root.isEmpty()) {
		scanFiles();
	}
	for (auto it = m_tests.begin(); it != m_tests.end(); ++it) {
		if (before.contains(it.key())) {
			it->status = before.value(it.key()).status;
			it->output = before.value(it.key()).output;
		}
	}
	rebuildTree();
	discoverCTest();
}

void TestingPanel::scanFiles()
{
	static const QStringList skipped = { QStringLiteral("node_modules"), QStringLiteral(".git"), QStringLiteral("build"), QStringLiteral("dist"),
		QStringLiteral("target"), QStringLiteral(".venv"), QStringLiteral("venv"), QStringLiteral("__pycache__"), QStringLiteral(".tox"),
		QStringLiteral(".mypy_cache"), QStringLiteral("vendor"), QStringLiteral("coverage") };
	static const QRegularExpression pyFile(QStringLiteral("^(test_.*|.*_test)\\.py$"));
	static const QRegularExpression jsFile(QStringLiteral("\\.(test|spec)\\.(m?[jt]sx?|cjs)$"));
	static const QRegularExpression pyClass(QStringLiteral("^class\\s+(Test\\w*)"));
	static const QRegularExpression pyDef(QStringLiteral("^(\\s*)(?:async\\s+)?def\\s+(test\\w*)\\s*\\("));
	static const QRegularExpression goTest(QStringLiteral("^func\\s+(Test\\w+)\\s*\\(\\s*\\w+\\s+\\*testing\\.T\\s*\\)"));
	static const QRegularExpression rsAttr(QStringLiteral("^\\s*#\\[(?:tokio::|async_std::)?test\\b|^\\s*#\\[rstest\\]"));
	static const QRegularExpression rsFn(QStringLiteral("^\\s*(?:pub\\s+)?(?:async\\s+)?fn\\s+(\\w+)"));
	static const QRegularExpression jsTest(QStringLiteral("\\b(?:it|test)(?:\\.only|\\.skip|\\.concurrent)?\\s*\\(\\s*(['\"`])((?:\\\\.|(?!\\1).)*)\\1"));
	const QDir rootDir(m_root);
	int files = 0;
	QDirIterator it(m_root, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
	while (it.hasNext() && files < 30000) {
		const QString path = it.next();
		++files;
		const QFileInfo info = it.fileInfo();
		bool skip = false;
		for (const QString &part : rootDir.relativeFilePath(path).split(QLatin1Char('/'))) {
			skip = skip || skipped.contains(part) || (part.startsWith(QLatin1Char('.')) && part.size() > 1);
		}
		if (skip || info.isDir() || info.size() > 2 * 1024 * 1024) {
			continue;
		}
		const QString name = info.fileName();
		QString framework;
		if (pyFile.match(name).hasMatch()) {
			framework = QStringLiteral("pytest");
		} else if (name.endsWith(QLatin1String("_test.go"))) {
			framework = QStringLiteral("go");
		} else if (name.endsWith(QLatin1String(".rs"))) {
			framework = QStringLiteral("cargo");
		} else if (jsFile.match(name).hasMatch()) {
			const QString package = nearest(path, QStringLiteral("package.json"), m_root);
			framework = package.isEmpty() ? QString() : jsRunner(package);
		} else if (JUnit::isTestSource(path) && JUnit::moduleOf(path, m_root).tool != JUnit::Tool::None) {
			framework = QStringLiteral("junit");
		}
		if (framework.isEmpty()) {
			continue;
		}
		QFile f(path);
		if (!f.open(QIODevice::ReadOnly)) {
			continue;
		}
		const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
		const QString rel = rootDir.relativeFilePath(path);
		const auto add = [&](const QString &testName, const QString &id, int line) {
			const QString key = keyOf(framework, path, testName);
			if (m_tests.contains(key)) {
				return;
			}
			m_tests.insert(key, Test { framework, path, testName, id, line, Unknown, QString() });
			m_order << key;
		};
		if (framework == QLatin1String("junit")) {
			for (const JUnit::Found &f : JUnit::scan(lines.join(QLatin1Char('\n')), path.endsWith(QLatin1String(".kt")))) {
				add(f.method, f.className + QLatin1Char('#') + f.method, f.line);
			}
			continue;
		}
		QString cls;
		bool rustTestNext = false;
		for (int i = 0; i < lines.size(); ++i) {
			const QString &l = lines.at(i);
			if (framework == QLatin1String("pytest")) {
				if (const QRegularExpressionMatch m = pyClass.match(l); m.hasMatch()) {
					cls = m.captured(1);
					continue;
				}
				if (!l.trimmed().isEmpty() && !l.at(0).isSpace() && !l.startsWith(QLatin1Char('@')) && !l.startsWith(QLatin1Char('#'))) {
					cls.clear(); // a top-level statement ends the class
				}
				if (const QRegularExpressionMatch m = pyDef.match(l); m.hasMatch()) {
					const bool method = !m.captured(1).isEmpty();
					if (method && cls.isEmpty()) {
						continue; // a nested helper, not a test
					}
					const QString testName = method ? cls + QStringLiteral("::") + m.captured(2) : m.captured(2);
					add(testName, rel + QStringLiteral("::") + testName, i);
				}
			} else if (framework == QLatin1String("go")) {
				if (const QRegularExpressionMatch m = goTest.match(l); m.hasMatch()) {
					add(m.captured(1), m.captured(1), i);
				}
			} else if (framework == QLatin1String("cargo")) {
				if (rsAttr.match(l).hasMatch()) {
					rustTestNext = true;
					continue;
				}
				if (rustTestNext) {
					if (const QRegularExpressionMatch m = rsFn.match(l); m.hasMatch()) {
						add(m.captured(1), m.captured(1), i);
						rustTestNext = false;
					}
				}
			} else {
				auto jm = jsTest.globalMatch(l);
				while (jm.hasNext()) {
					const QString title = jm.next().captured(2);
					add(title, title, i);
				}
			}
		}
	}
	// Rust files without a Cargo project are not tests RYTE can run.
	for (const QString &key : QStringList(m_order)) {
		const Test &t = m_tests.value(key);
		if (t.framework == QLatin1String("cargo") && nearest(t.file, QStringLiteral("Cargo.toml"), m_root).isEmpty()) {
			m_tests.remove(key);
			m_order.removeAll(key);
		}
	}
}

QString TestingPanel::ctestFolder() const
{
	QStringList candidates { QDir(m_root).filePath(QStringLiteral("build")) };
	for (const QFileInfo &d : QDir(m_root).entryInfoList({ QStringLiteral("cmake-build-*"), QStringLiteral("out") }, QDir::Dirs)) {
		candidates << d.absoluteFilePath();
	}
	for (const QFileInfo &d : QDir(QDir(m_root).filePath(QStringLiteral("build"))).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
		candidates << d.absoluteFilePath();
		for (const QFileInfo &e : QDir(d.absoluteFilePath()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
			candidates << e.absoluteFilePath();
		}
	}
	for (const QString &c : std::as_const(candidates)) {
		if (QFileInfo::exists(QDir(c).filePath(QStringLiteral("CTestTestfile.cmake")))) {
			return c;
		}
	}
	return QString();
}

void TestingPanel::discoverCTest()
{
	const QString folder = ctestFolder();
	if (folder.isEmpty()) {
		updateSummary();
		return;
	}
	auto *proc = new QProcess(this);
	proc->setWorkingDirectory(folder);
	proc->setProcessEnvironment(Env::programEnvironment());
	connect(proc, &QProcess::finished, this, [this, proc, folder] {
		proc->deleteLater();
		static const QRegularExpression test(QStringLiteral("Test\\s+#\\d+:\\s+(\\S+)"));
		auto it = test.globalMatch(QString::fromUtf8(proc->readAllStandardOutput()));
		while (it.hasNext()) {
			const QString name = it.next().captured(1);
			const QString key = keyOf(QStringLiteral("ctest"), folder, name);
			if (!m_tests.contains(key)) {
				m_tests.insert(key, Test { QStringLiteral("ctest"), folder, name, name, 0, Unknown, QString() });
				m_order << key;
			}
		}
		rebuildTree();
	});
	proc->start(QStringLiteral("ctest"), { QStringLiteral("-N") });
}

void TestingPanel::rebuildTree()
{
	QSet<QString> expanded;
	for (QTreeWidgetItemIterator it(m_tree); *it; ++it) {
		if ((*it)->isExpanded()) {
			expanded << (*it)->text(0) + (*it)->data(0, Qt::UserRole + 1).toString();
		}
	}
	m_tree->clear();
	m_items.clear();
	QHash<QString, QTreeWidgetItem *> frameworks;
	QHash<QString, QTreeWidgetItem *> files;
	static const QHash<QString, QString> names = { { QStringLiteral("pytest"), QStringLiteral("pytest") }, { QStringLiteral("go"), QStringLiteral("Go") },
		{ QStringLiteral("cargo"), QStringLiteral("Rust (cargo test)") }, { QStringLiteral("jest"), QStringLiteral("Jest") },
		{ QStringLiteral("vitest"), QStringLiteral("Vitest") }, { QStringLiteral("ctest"), QStringLiteral("CTest") } };
	for (const QString &key : std::as_const(m_order)) {
		const Test &t = m_tests.value(key);
		QTreeWidgetItem *fw = frameworks.value(t.framework);
		if (!fw) {
			fw = new QTreeWidgetItem(m_tree);
			fw->setText(0, names.value(t.framework, t.framework));
			fw->setIcon(0, RYTE_THEME.icon(QStringLiteral("check")));
			fw->setExpanded(true);
			frameworks.insert(t.framework, fw);
		}
		QTreeWidgetItem *parent = fw;
		if (t.framework != QLatin1String("ctest")) {
			const QString fileKey = t.framework + t.file;
			parent = files.value(fileKey);
			if (!parent) {
				parent = new QTreeWidgetItem(fw);
				parent->setText(0, QDir(m_root).relativeFilePath(t.file));
				parent->setData(0, Qt::UserRole + 1, t.file);
				parent->setIcon(0, RYTE_THEME.icon(QStringLiteral("file-code")));
				parent->setExpanded(expanded.contains(parent->text(0) + t.file));
				files.insert(fileKey, parent);
			}
		}
		auto *item = new QTreeWidgetItem(parent);
		item->setText(0, t.name);
		item->setData(0, Qt::UserRole, key);
		m_items.insert(key, item);
		setStatus(key, t.status, t.output);
	}
	if (m_order.isEmpty()) {
		auto *none = new QTreeWidgetItem(m_tree);
		none->setText(0, m_root.isEmpty() ? tr("Open a folder to find its tests") : tr("No tests found (pytest, Go, Rust, Jest, Vitest, CTest)"));
		none->setDisabled(true);
	}
	if (!m_filter->text().isEmpty()) {
		emit m_filter->textChanged(m_filter->text());
	}
	updateSummary();
}

void TestingPanel::setStatus(const QString &key, Status status, const QString &output)
{
	if (!m_tests.contains(key)) {
		return;
	}
	m_tests[key].status = status;
	if (status == Failed) {
		m_tests[key].output = output;
	} else if (status == Passed) {
		m_tests[key].output.clear();
	}
	QTreeWidgetItem *item = m_items.value(key);
	if (!item) {
		return;
	}
	const Theme &t = RYTE_THEME.theme();
	switch (status) {
	case Passed: item->setIcon(0, RYTE_THEME.icon(QStringLiteral("check"), t.color("success"))); break;
	case Failed: item->setIcon(0, RYTE_THEME.icon(QStringLiteral("error"), t.color("error"))); break;
	case Skipped: item->setIcon(0, RYTE_THEME.icon(QStringLiteral("minus"), t.color("warning"))); break;
	case Running: item->setIcon(0, RYTE_THEME.icon(QStringLiteral("refresh"), t.color("accent"))); break;
	default: item->setIcon(0, RYTE_THEME.icon(QStringLiteral("minus"), t.color("textMuted"))); break;
	}
	item->setToolTip(0, status == Failed && !output.isEmpty() ? output.right(1500) : QString());
	if (status == Failed) {
		for (QTreeWidgetItem *p = item->parent(); p; p = p->parent()) {
			p->setExpanded(true);
		}
	}
}

QStringList TestingPanel::keysUnder(QTreeWidgetItem *item) const
{
	QStringList keys;
	const QString key = item->data(0, Qt::UserRole).toString();
	if (m_tests.contains(key)) {
		keys << key;
	}
	for (int i = 0; i < item->childCount(); ++i) {
		keys << keysUnder(item->child(i));
	}
	return keys;
}

void TestingPanel::runAll()
{
	enqueue(jobsFor(m_order));
}

void TestingPanel::runFailed()
{
	QStringList keys;
	for (const QString &key : std::as_const(m_order)) {
		if (m_tests.value(key).status == Failed) {
			keys << key;
		}
	}
	if (keys.isEmpty()) {
		m_summary->setText(tr("No failed tests to run again"));
		return;
	}
	enqueue(jobsFor(keys));
}

QList<TestingPanel::Job> TestingPanel::jobsFor(const QStringList &keys)
{
	QList<Job> jobs;
	const bool everything = keys.size() == m_order.size();
	// Group by framework and by where the runner has to start.
	QMap<QString, QStringList> groups;
	for (const QString &key : keys) {
		const Test &t = m_tests.value(key);
		QString folder = m_root;
		if (t.framework == QLatin1String("go")) {
			folder = QFileInfo(t.file).absolutePath();
		} else if (t.framework == QLatin1String("cargo")) {
			folder = nearest(t.file, QStringLiteral("Cargo.toml"), m_root);
		} else if (t.framework == QLatin1String("jest") || t.framework == QLatin1String("vitest")) {
			folder = nearest(t.file, QStringLiteral("package.json"), m_root);
		} else if (t.framework == QLatin1String("ctest")) {
			folder = t.file;
		} else if (t.framework == QLatin1String("junit")) {
			folder = JUnit::moduleOf(t.file, m_root).dir;
		}
		groups[t.framework + QLatin1Char('\n') + folder] << key;
	}
	for (auto it = groups.constBegin(); it != groups.constEnd(); ++it) {
		const QString framework = it.key().section(QLatin1Char('\n'), 0, 0);
		const QString folder = it.key().section(QLatin1Char('\n'), 1);
		const QStringList &groupKeys = it.value();
		QStringList ids;
		for (const QString &key : groupKeys) {
			ids << m_tests.value(key).id;
		}
		Job job { framework, QString(), {}, folder, groupKeys };
		if (framework == QLatin1String("pytest")) {
			const QString python = PythonEnv::interpreter(m_root);
			job.program = python.isEmpty() ? QStringLiteral("python3") : python;
			job.arguments = { QStringLiteral("-m"), QStringLiteral("pytest"), QStringLiteral("-rA"), QStringLiteral("-q"), QStringLiteral("--color=no") };
			if (!everything) {
				job.arguments << ids;
			}
		} else if (framework == QLatin1String("go")) {
			job.program = QStringLiteral("go");
			job.arguments = { QStringLiteral("test"), QStringLiteral("-v"), QStringLiteral("-count=1"), QStringLiteral("-run"),
				QStringLiteral("^(%1)$").arg(ids.join(QLatin1Char('|'))), QStringLiteral(".") };
		} else if (framework == QLatin1String("cargo")) {
			job.program = QStringLiteral("cargo");
			job.arguments = { QStringLiteral("test"), QStringLiteral("--color"), QStringLiteral("never") };
			if (ids.size() == 1 && !everything) {
				job.arguments << ids.first();
			}
		} else if (framework == QLatin1String("jest") || framework == QLatin1String("vitest")) {
			job.program = npx();
			job.arguments = framework == QLatin1String("jest")
				? QStringList { QStringLiteral("jest"), QStringLiteral("--colors=false"), QStringLiteral("--verbose") }
				: QStringList { QStringLiteral("vitest"), QStringLiteral("run"), QStringLiteral("--reporter=verbose"), QStringLiteral("--color=false") };
			if (!everything) {
				QStringList filesList;
				QStringList names;
				for (const QString &key : groupKeys) {
					const Test &t = m_tests.value(key);
					if (!filesList.contains(t.file)) {
						filesList << t.file;
					}
					names << QRegularExpression::escape(t.name);
				}
				job.arguments << filesList;
				if (names.size() <= 20) {
					job.arguments << QStringLiteral("-t") << QStringLiteral("(%1)").arg(names.join(QLatin1Char('|')));
				}
			}
		} else if (framework == QLatin1String("junit")) {
			const JUnit::Module module = JUnit::moduleOf(m_tests.value(groupKeys.first()).file, m_root);
			QString gradle = ProjectTools::gradleCommand(module.runDir);
			if (gradle.startsWith(QLatin1String("./")) || gradle.startsWith(QLatin1String("gradlew"))) {
				gradle = QDir(module.runDir).filePath(gradle.section(QLatin1Char('/'), -1)); // the wrapper, by full path
			}
			job.folder = module.runDir;
			job.moduleDir = module.dir;
			job.arguments = JUnit::command(module, gradle, everything ? QStringList() : ids, &job.program);
		} else if (framework == QLatin1String("ctest")) {
			job.program = QStringLiteral("ctest");
			job.arguments = { QStringLiteral("--output-on-failure") };
			if (!everything) {
				QStringList escaped;
				for (const QString &id : std::as_const(ids)) {
					escaped << QRegularExpression::escape(id);
				}
				job.arguments << QStringLiteral("-R") << QStringLiteral("^(%1)$").arg(escaped.join(QLatin1Char('|')));
			}
		}
		jobs << job;
	}
	return jobs;
}

void TestingPanel::enqueue(const QList<Job> &jobs)
{
	if (jobs.isEmpty()) {
		return;
	}
	if (!m_process && m_queue.isEmpty()) {
		m_log->clear();
		m_timer.start();
	}
	for (const Job &job : jobs) {
		for (const QString &key : job.tests) {
			setStatus(key, Running);
		}
	}
	m_queue << jobs;
	if (!m_process) {
		startNext();
	}
}

void TestingPanel::startNext()
{
	if (m_queue.isEmpty()) {
		m_stop->setEnabled(false);
		updateSummary();
		int passed = 0;
		int failed = 0;
		int skipped = 0;
		for (const Test &t : std::as_const(m_tests)) {
			passed += t.status == Passed;
			failed += t.status == Failed;
			skipped += t.status == Skipped;
		}
		emit finished(passed, failed, skipped);
		return;
	}
	m_current = m_queue.takeFirst();
	m_current.started = QDateTime::currentDateTime();
	m_currentOutput.clear();
	m_stop->setEnabled(true);
	auto *proc = new QProcess(this);
	m_process = proc;
	proc->setWorkingDirectory(m_current.folder);
	QProcessEnvironment env = Env::programEnvironment();
	env.insert(QStringLiteral("CI"), QStringLiteral("1")); // no watch mode, no interactive prompts
	env.insert(QStringLiteral("NO_COLOR"), QStringLiteral("1"));
	if (m_current.framework == QLatin1String("pytest")) {
		PythonEnv::activate(env, m_current.program);
	}
	proc->setProcessEnvironment(env);
	proc->setProcessChannelMode(QProcess::MergedChannels);
	m_log->appendPlainText(QStringLiteral("$ %1 %2   (%3)").arg(m_current.program, m_current.arguments.join(QLatin1Char(' ')), QDir::toNativeSeparators(m_current.folder)));
	connect(proc, &QProcess::readyRead, this, [this, proc] {
		const QString chunk = QString::fromUtf8(proc->readAll());
		m_currentOutput += chunk;
		m_log->moveCursor(QTextCursor::End);
		m_log->insertPlainText(chunk);
		m_log->moveCursor(QTextCursor::End);
	});
	connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError error) {
		if (error == QProcess::FailedToStart) {
			m_log->appendPlainText(tr("Could not start %1. Is it installed and on PATH?").arg(m_current.program));
			for (const QString &key : std::as_const(m_current.tests)) {
				setStatus(key, Unknown);
			}
			proc->deleteLater();
			m_process.clear();
			startNext();
		}
	});
	connect(proc, &QProcess::finished, this, [this, proc] {
		parseOutput(m_current, m_currentOutput);
		proc->deleteLater();
		m_process.clear();
		startNext();
	});
	proc->start(m_current.program, m_current.arguments);
}

void TestingPanel::parseOutput(const Job &job, const QString &output)
{
	QHash<QString, Status> results; // by test name / id
	const QStringList lines = output.split(QLatin1Char('\n'));
	if (job.framework == QLatin1String("pytest")) {
		static const QRegularExpression re(QStringLiteral("^(PASSED|FAILED|ERROR|XFAIL|XPASS)\\s+(\\S+)"));
		for (const QString &l : lines) {
			if (const QRegularExpressionMatch m = re.match(l.trimmed()); m.hasMatch()) {
				QString id = m.captured(2);
				id = id.section(QLatin1Char('['), 0, 0); // parametrized: test_x[1]
				const QString word = m.captured(1);
				results.insert(id, word == QLatin1String("PASSED") || word == QLatin1String("XFAIL") ? Passed : Failed);
			}
		}
	} else if (job.framework == QLatin1String("go")) {
		static const QRegularExpression re(QStringLiteral("--- (PASS|FAIL|SKIP): (\\S+)"));
		for (const QString &l : lines) {
			if (const QRegularExpressionMatch m = re.match(l); m.hasMatch()) {
				const QString name = m.captured(2).section(QLatin1Char('/'), 0, 0);
				const Status s = m.captured(1) == QLatin1String("PASS") ? Passed : m.captured(1) == QLatin1String("FAIL") ? Failed : Skipped;
				if (results.value(name) != Failed) {
					results.insert(name, s);
				}
			}
		}
	} else if (job.framework == QLatin1String("cargo")) {
		static const QRegularExpression re(QStringLiteral("^test (\\S+) \\.\\.\\. (ok|FAILED|ignored)"));
		for (const QString &l : lines) {
			if (const QRegularExpressionMatch m = re.match(l.trimmed()); m.hasMatch()) {
				results.insert(m.captured(1).section(QStringLiteral("::"), -1),
					m.captured(2) == QLatin1String("ok") ? Passed : m.captured(2) == QLatin1String("FAILED") ? Failed : Skipped);
			}
		}
	} else if (job.framework == QLatin1String("jest") || job.framework == QLatin1String("vitest")) {
		static const QRegularExpression re(QStringLiteral("^\\s*([✓√✔✕×✗○↓])\\s+(?:skipped\\s+)?(.+?)(?:\\s+\\(?\\d+\\s*m?s\\)?)?\\s*$"));
		for (const QString &l : lines) {
			if (const QRegularExpressionMatch m = re.match(l); m.hasMatch()) {
				QString title = m.captured(2);
				if (title.contains(QLatin1String(" > "))) {
					title = title.section(QStringLiteral(" > "), -1);
				}
				const QString mark = m.captured(1);
				const Status s = (mark == QLatin1String("✓") || mark == QLatin1String("√") || mark == QLatin1String("✔")) ? Passed
					: (mark == QLatin1String("○") || mark == QLatin1String("↓")) ? Skipped : Failed;
				results.insert(title.trimmed(), s);
			}
		}
	} else if (job.framework == QLatin1String("ctest")) {
		static const QRegularExpression re(QStringLiteral("Test\\s+#\\d+:\\s+(\\S+)\\s+\\.+\\s*(?:\\*+)?\\s*(Passed|Failed|Not Run|Exception|Timeout)"));
		for (const QString &l : lines) {
			if (const QRegularExpressionMatch m = re.match(l); m.hasMatch()) {
				results.insert(m.captured(1), m.captured(2) == QLatin1String("Passed") ? Passed : m.captured(2) == QLatin1String("Not Run") ? Skipped : Failed);
			}
		}
	}
	QString tail = output.right(4000);
	if (job.framework == QLatin1String("junit")) {
		// The build tool's output is long; the XML reports say exactly what passed.
		JUnit::Module module;
		module.dir = job.moduleDir;
		module.tool = QFileInfo::exists(QDir(job.moduleDir).filePath(QStringLiteral("pom.xml"))) ? JUnit::Tool::Maven : JUnit::Tool::Gradle;
		QString failures;
		const QHash<QString, JUnit::Result> junit = JUnit::readReports(module, job.started, &failures);
		for (auto it = junit.constBegin(); it != junit.constEnd(); ++it) {
			results.insert(it.key(), it.value() == JUnit::Result::Passed ? Passed : it.value() == JUnit::Result::Failed ? Failed : Skipped);
		}
		if (!failures.isEmpty()) {
			tail = failures.right(4000);
		}
	}
	for (const QString &key : job.tests) {
		const Test &t = m_tests.value(key);
		const QString lookup = job.framework == QLatin1String("pytest") ? QDir(m_root).relativeFilePath(t.file) + QStringLiteral("::") + t.name : t.name;
		if (results.contains(lookup)) {
			setStatus(key, results.value(lookup), tail);
		} else if (results.contains(t.id)) {
			setStatus(key, results.value(t.id), tail);
		} else {
			setStatus(key, Unknown);
		}
	}
	updateSummary();
}

void TestingPanel::updateSummary()
{
	int passed = 0;
	int failed = 0;
	int skipped = 0;
	for (const Test &t : std::as_const(m_tests)) {
		passed += t.status == Passed;
		failed += t.status == Failed;
		skipped += t.status == Skipped;
	}
	QString text = tr("%n test(s)", nullptr, int(m_tests.size()));
	if (passed + failed + skipped > 0) {
		text += QStringLiteral("  ·  ") + tr("%1 passed").arg(passed) + QStringLiteral("  ·  ") + tr("%1 failed").arg(failed);
		if (skipped > 0) {
			text += QStringLiteral("  ·  ") + tr("%1 skipped").arg(skipped);
		}
	}
	if (m_process || !m_queue.isEmpty()) {
		text += QStringLiteral("  ·  ") + tr("running…");
	} else if (m_timer.isValid() && passed + failed > 0) {
		text += QStringLiteral("  ·  %1 s").arg(QString::number(m_timer.elapsed() / 1000.0, 'f', 1));
	}
	m_summary->setText(text);
}
