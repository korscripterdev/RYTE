#include "coverage/CoverageView.h"

#include "theme/ThemeManager.h"

#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProcess>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

enum Column { ColFile, ColPercent, ColCovered, ColLines };

class CoverageItem : public QTreeWidgetItem
{
public:
	using QTreeWidgetItem::QTreeWidgetItem;
	bool operator<(const QTreeWidgetItem &other) const override
	{
		const int c = treeWidget() ? treeWidget()->sortColumn() : 0;
		if (c == ColFile) {
			return text(c).compare(other.text(c), Qt::CaseInsensitive) < 0;
		}
		return data(c, Qt::UserRole).toDouble() < other.data(c, Qt::UserRole).toDouble();
	}
};

QString percentText(int covered, int total)
{
	return total > 0 ? QStringLiteral("%1%").arg(100.0 * covered / total, 0, 'f', 1) : QStringLiteral("–");
}

} // namespace

CoverageView::CoverageView(const QString &root, QWidget *parent)
	: EditorTab(parent)
	, m_root(root)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	auto *bar = new QHBoxLayout;
	bar->setContentsMargins(8, 4, 8, 4);
	auto *reload = new QToolButton(this);
	reload->setIcon(RYTE_THEME.icon(QStringLiteral("refresh")));
	reload->setText(tr("Reload"));
	reload->setToolTip(tr("Read the report again"));
	reload->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	reload->setAutoRaise(true);
	m_show = new QCheckBox(tr("Show in editors"), this);
	m_show->setChecked(true);
	m_show->setToolTip(tr("Color lines that ran green and lines that never ran red in the editors"));
	m_filter = new QLineEdit(this);
	m_filter->setPlaceholderText(tr("Filter files"));
	m_filter->setClearButtonEnabled(true);
	m_filter->setMaximumWidth(240);
	m_summary = new QLabel(this);
	m_summary->setObjectName(QStringLiteral("Muted"));
	m_summary->setTextInteractionFlags(Qt::TextSelectableByMouse);
	bar->addWidget(reload);
	bar->addWidget(m_show);
	bar->addWidget(m_filter);
	bar->addWidget(m_summary, 1);
	layout->addLayout(bar);

	m_tabs = new QTabWidget(this);
	m_tabs->setDocumentMode(true);
	m_table = new QTreeWidget(m_tabs);
	m_table->setRootIsDecorated(false);
	m_table->setUniformRowHeights(true);
	m_table->setHeaderLabels({ tr("File"), tr("Coverage"), tr("Covered"), tr("Lines") });
	m_table->header()->setSectionResizeMode(ColFile, QHeaderView::Stretch);
	m_table->header()->setStretchLastSection(false);
	m_output = new QPlainTextEdit(m_tabs);
	m_output->setReadOnly(true);
	m_output->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
	m_output->setMaximumBlockCount(20000);
	m_tabs->addTab(m_table, tr("Files"));
	m_tabs->addTab(m_output, tr("Output"));
	layout->addWidget(m_tabs, 1);

	connect(reload, &QToolButton::clicked, this, [this] {
		if (!m_coverage.report.isEmpty()) {
			loadReport(m_coverage.report);
		}
	});
	connect(m_show, &QCheckBox::toggled, this, &CoverageView::coverageChanged);
	connect(m_filter, &QLineEdit::textChanged, this, &CoverageView::applyFilter);
	connect(m_table, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		const FileCoverage *f = m_coverage.file(item->data(ColFile, Qt::UserRole).toString());
		if (!f || !f->found) {
			return;
		}
		int line = 0; // the first line that never ran, else the top
		for (auto it = f->lines.cbegin(); it != f->lines.cend(); ++it) {
			if (it.value() == 0) {
				line = it.key() - 1;
				break;
			}
		}
		emit openLocation(f->path, line, 0);
	});
	// Test runners rewrite the report in several steps; read it once they are done.
	connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &path) {
		QTimer::singleShot(400, this, [this, path] {
			if (QFileInfo::exists(path)) {
				loadReport(path);
			}
		});
	});
}

CoverageView::~CoverageView()
{
	if (m_process) {
		m_process->disconnect(this);
		m_process->kill();
		m_process->waitForFinished(2000);
	}
}

void CoverageView::applyFilter()
{
	const QString text = m_filter->text();
	for (int i = 0; i < m_table->topLevelItemCount(); ++i) {
		QTreeWidgetItem *item = m_table->topLevelItem(i);
		item->setHidden(!item->text(ColFile).contains(text, Qt::CaseInsensitive));
	}
}

bool CoverageView::showInEditors() const
{
	return m_show->isChecked() && !m_coverage.files.isEmpty();
}

void CoverageView::setShowInEditors(bool show)
{
	m_show->setChecked(show);
}

void CoverageView::setMessage(const QString &text, bool error)
{
	m_summary->setText(text);
	m_summary->setStyleSheet(error ? QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("error").name()) : QString());
}

bool CoverageView::loadReport(const QString &path)
{
	Coverage loaded;
	QString error;
	if (!Coverage::load(path, m_root, &loaded, &error)) {
		setMessage(error, true);
		return false;
	}
	m_coverage = loaded;
	if (!m_watcher.files().contains(path)) {
		if (!m_watcher.files().isEmpty()) {
			m_watcher.removePaths(m_watcher.files());
		}
		if (!m_dir || !path.startsWith(m_dir->path())) {
			m_watcher.addPath(path); // RYTE's own runs make a new report each time
		}
	}
	fill();
	m_tabs->setCurrentWidget(m_table);
	emit coverageChanged();
	return true;
}

void CoverageView::fill()
{
	m_table->setSortingEnabled(false);
	m_table->clear();
	const Theme &theme = RYTE_THEME.theme();
	QList<QTreeWidgetItem *> items;
	int missing = 0;
	for (const FileCoverage &f : m_coverage.files) {
		auto *item = new CoverageItem;
		const QString shown = !m_root.isEmpty() && f.path.startsWith(m_root + QLatin1Char('/')) ? QDir(m_root).relativeFilePath(f.path) : f.path;
		item->setText(ColFile, shown);
		item->setToolTip(ColFile, f.found ? f.path : tr("%1 (not found on this computer)").arg(f.path));
		item->setData(ColFile, Qt::UserRole, f.path);
		const int covered = f.covered();
		const int total = f.total();
		const double pct = total > 0 ? 100.0 * covered / total : 0;
		item->setText(ColPercent, percentText(covered, total));
		item->setData(ColPercent, Qt::UserRole, pct);
		item->setForeground(ColPercent, theme.color(pct >= 80 ? "success" : pct >= 50 ? "warning" : "error"));
		item->setText(ColCovered, QString::number(covered));
		item->setData(ColCovered, Qt::UserRole, covered);
		item->setText(ColLines, QString::number(total));
		item->setData(ColLines, Qt::UserRole, total);
		for (int c : { ColPercent, ColCovered, ColLines }) {
			item->setTextAlignment(c, Qt::AlignRight | Qt::AlignVCenter);
		}
		if (!f.found) {
			item->setForeground(ColFile, theme.color("textMuted"));
			++missing;
		}
		items.append(item);
	}
	m_table->addTopLevelItems(items);
	m_table->setSortingEnabled(true);
	m_table->sortByColumn(ColFile, Qt::AscendingOrder);
	for (int c = ColPercent; c <= ColLines; ++c) {
		m_table->resizeColumnToContents(c);
	}
	int covered = 0;
	int total = 0;
	m_coverage.totals(&covered, &total);
	QString text = tr("%1 of %2 lines covered (%3) in %n file(s)", nullptr, int(m_coverage.files.size()))
					   .arg(covered).arg(total).arg(percentText(covered, total));
	if (missing > 0) {
		text += QStringLiteral(" · ") + tr("%n file(s) not found here", nullptr, missing);
	}
	if (!m_dir || !m_coverage.report.startsWith(m_dir->path())) {
		text += QStringLiteral(" · ") + QDir::toNativeSeparators(m_coverage.report);
	}
	setMessage(text, false);
	applyFilter();
}

void CoverageView::runPython(const QString &python, const QProcessEnvironment &env, const QString &mode, const QString &target, const QStringList &args, const QString &root)
{
	if (m_process) {
		return;
	}
	m_dir = std::make_unique<QTemporaryDir>();
	QFile tracer(m_dir->filePath(QStringLiteral("ryte_coverage.py")));
	if (!m_dir->isValid() || !tracer.open(QIODevice::WriteOnly) || tracer.write(Coverage::pythonTracer()) < 0) {
		setMessage(tr("Could not write the tracer to a temporary folder."), true);
		return;
	}
	tracer.close();
	const QString report = m_dir->filePath(QStringLiteral("coverage.info"));
	m_output->clear();
	m_tabs->setCurrentWidget(m_output);
	setMessage(tr("Running…"), false);
	m_process = new QProcess(this);
	m_process->setProcessEnvironment(env);
	if (m_root.isEmpty()) {
		m_root = root; // no folder open: the script's folder
	}
	m_process->setWorkingDirectory(root);
	m_process->setProcessChannelMode(QProcess::MergedChannels);
	connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
		m_output->moveCursor(QTextCursor::End);
		m_output->insertPlainText(QString::fromUtf8(m_process->readAllStandardOutput()));
	});
	const auto done = [this, report] {
		QProcess *p = m_process;
		m_process = nullptr;
		p->deleteLater();
		if (p->error() == QProcess::FailedToStart) {
			setMessage(tr("Python could not be started: %1").arg(p->errorString()), true);
		} else if (!QFileInfo::exists(report)) {
			setMessage(tr("The run ended without a report (exit code %1).").arg(p->exitCode()), true);
		} else {
			loadReport(report);
		}
	};
	connect(m_process, &QProcess::finished, this, done);
	connect(m_process, &QProcess::errorOccurred, this, [done](QProcess::ProcessError e) {
		if (e == QProcess::FailedToStart) {
			done();
		}
	});
	m_process->start(python, QStringList { QStringLiteral("-u"), tracer.fileName(), report, root, mode, target } + args);
}
