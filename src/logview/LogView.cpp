#include "logview/LogView.h"

#include "logview/LogFilter.h"
#include "theme/ThemeManager.h"
#include "ui/EmptyState.h"

#include <QAbstractListModel>
#include <QCheckBox>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QTimer>
#include <QVBoxLayout>

// The kept lines only, by index into the file's lines: millions of rows stay cheap.
class LogLinesModel : public QAbstractListModel
{
public:
	using QAbstractListModel::QAbstractListModel;
	void set(const QStringList *lines, QList<int> rows)
	{
		beginResetModel();
		m_lines = lines;
		m_rows = std::move(rows);
		endResetModel();
	}
	int lineAt(int row) const { return m_rows.value(row, -1); }
	int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
	QVariant data(const QModelIndex &index, int role) const override
	{
		if (!m_lines || !index.isValid()) return {};
		const int line = m_rows.at(index.row());
		if (role == Qt::DisplayRole) return QStringLiteral("%1  %2").arg(line + 1, 6).arg(m_lines->at(line).left(2000));
		if (role == Qt::ForegroundRole) {
			const LogFilter::Level l = LogFilter::level(m_lines->at(line));
			if (l != LogFilter::Level::None) return RYTE_THEME.theme().color(l == LogFilter::Level::Error ? "error" : "warning");
		}
		return {};
	}

private:
	const QStringList *m_lines = nullptr;
	QList<int> m_rows;
};

LogView::LogView(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
	, m_model(new LogLinesModel(this))
	, m_timer(new QTimer(this))
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 4);
	auto *row = new QHBoxLayout;
	m_show = new QLineEdit(this);
	m_show->setPlaceholderText(tr("Show lines with (comma-separated)"));
	m_show->setClearButtonEnabled(true);
	m_hide = new QLineEdit(this);
	m_hide->setPlaceholderText(tr("Hide lines with"));
	m_hide->setClearButtonEnabled(true);
	m_problems = new QCheckBox(tr("Errors and warnings only"), this);
	row->addWidget(m_show, 2);
	row->addWidget(m_hide, 1);
	row->addWidget(m_problems);
	layout->addLayout(row);
	m_list = new QListView(this);
	m_list->setUniformItemSizes(true);
	m_list->setModel(m_model);
	m_list->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
	m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
	layout->addWidget(m_list, 1);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	m_status->setWordWrap(true);
	layout->addWidget(m_status);
	new EmptyState(m_list, m_status, QStringLiteral("search"));

	m_timer->setSingleShot(true);
	m_timer->setInterval(150);
	connect(m_timer, &QTimer::timeout, this, &LogView::refilter);
	connect(m_show, &QLineEdit::textChanged, m_timer, qOverload<>(&QTimer::start));
	connect(m_hide, &QLineEdit::textChanged, m_timer, qOverload<>(&QTimer::start));
	connect(m_problems, &QCheckBox::toggled, this, &LogView::refilter);
	connect(m_list, &QListView::doubleClicked, this, [this](const QModelIndex &index) { emit openLocation(m_path, m_model->lineAt(index.row()) + 1); });
	reload();
}

QString LogView::title() const
{
	return tr("Log: %1").arg(QFileInfo(m_path).fileName());
}

void LogView::reload()
{
	m_lines.clear();
	QFile f(m_path);
	if (f.open(QIODevice::ReadOnly)) {
		// Split by hand: one pass, and \r\n endings lose their \r.
		const QString text = QString::fromUtf8(f.readAll());
		m_lines = text.split(QLatin1Char('\n'));
		if (!m_lines.isEmpty() && m_lines.last().isEmpty()) m_lines.removeLast();
		for (QString &l : m_lines) {
			if (l.endsWith(QLatin1Char('\r'))) l.chop(1);
		}
	} else {
		m_status->setText(tr("Could not open %1: %2").arg(m_path, f.errorString()));
	}
	refilter();
}

void LogView::refilter()
{
	m_model->set(&m_lines, LogFilter::filter(m_lines, m_show->text(), m_hide->text(), m_problems->isChecked()));
	m_status->setText(m_lines.isEmpty() ? tr("The file is empty.")
		: tr("%1 of %n line(s) shown", nullptr, int(m_lines.size())).arg(m_model->rowCount()));
}
