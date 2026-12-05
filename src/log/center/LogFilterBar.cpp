#include "log/center/LogFilterBar.h"

#include "log/center/LogStyle.h"
#include "theme/ThemeManager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTimeEdit>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QTimer>
#include <QToolButton>

LogFilterBar::LogFilterBar(QWidget *parent)
	: QWidget(parent)
	, m_timer(new QTimer(this))
{
	m_timer->setSingleShot(true);
	m_timer->setInterval(250);
	connect(m_timer, &QTimer::timeout, this, &LogFilterBar::changed);

	auto *row = new QHBoxLayout(this);
	row->setContentsMargins(0, 0, 0, 0);
	row->setSpacing(6);

	m_levelButton = new QToolButton(this);
	m_levelButton->setText(tr("Levels"));
	m_levelButton->setPopupMode(QToolButton::InstantPopup);
	m_levelMenu = new QMenu(m_levelButton);
	for (int i = 0; i < Log::kLevelCount; ++i) {
		QAction *a = m_levelMenu->addAction(LogStyle::levelIcon(Log::Level(i)), QCoreApplication::translate("Log", Log::levelTitle(Log::Level(i))));
		a->setCheckable(true);
		a->setChecked(true);
		a->setData(i);
		connect(a, &QAction::toggled, this, [this, i](bool on) {
			m_levels = on ? (m_levels | (1u << i)) : (m_levels & ~(1u << i));
			schedule();
		});
	}
	m_levelMenu->addSeparator();
	QAction *warningsUp = m_levelMenu->addAction(tr("Warnings and Worse"));
	connect(warningsUp, &QAction::triggered, this, [this] { setMinimumLevel(Log::Level::Warning); });
	QAction *allLevels = m_levelMenu->addAction(tr("All Levels"));
	connect(allLevels, &QAction::triggered, this, [this] { setLevels((1u << Log::kLevelCount) - 1); });
	m_levelButton->setMenu(m_levelMenu);
	row->addWidget(m_levelButton);

	m_categoryButton = new QToolButton(this);
	m_categoryButton->setPopupMode(QToolButton::InstantPopup);
	m_categoryMenu = new QMenu(m_categoryButton);
	m_categoryButton->setMenu(m_categoryMenu);
	row->addWidget(m_categoryButton);
	updateCategoryButton();

	m_studio = new QComboBox(this);
	m_studio->setToolTip(tr("Studio"));
	m_studio->addItem(tr("All Studios"), QString());
	connect(m_studio, &QComboBox::currentIndexChanged, this, &LogFilterBar::schedule);
	row->addWidget(m_studio);
	m_project = new QComboBox(this);
	m_project->setToolTip(tr("Project"));
	m_project->addItem(tr("All Projects"), QString());
	m_project->setMaximumWidth(180);
	connect(m_project, &QComboBox::currentIndexChanged, this, &LogFilterBar::schedule);
	row->addWidget(m_project);

	m_useTime = new QCheckBox(tr("From"), this);
	m_from = new QDateTimeEdit(QDateTime::currentDateTime().addSecs(-3600), this);
	m_to = new QDateTimeEdit(QDateTime::currentDateTime().addSecs(3600), this);
	for (QDateTimeEdit *e : { m_from, m_to }) {
		e->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
		e->setCalendarPopup(true);
		e->setEnabled(false);
		connect(e, &QDateTimeEdit::dateTimeChanged, this, &LogFilterBar::schedule);
	}
	connect(m_useTime, &QCheckBox::toggled, this, [this](bool on) {
		m_from->setEnabled(on);
		m_to->setEnabled(on);
		schedule();
	});
	row->addWidget(m_useTime);
	row->addWidget(m_from);
	row->addWidget(new QLabel(tr("to"), this));
	row->addWidget(m_to);

	m_search = new QLineEdit(this);
	m_search->setPlaceholderText(tr("Search messages, data, stack traces…"));
	m_search->setClearButtonEnabled(true);
	m_search->addAction(RYTE_THEME.icon(QStringLiteral("search")), QLineEdit::LeadingPosition);
	connect(m_search, &QLineEdit::textChanged, this, &LogFilterBar::schedule);
	row->addWidget(m_search, 1);
	const auto toggle = [&](const QString &text, const QString &tip) {
		auto *b = new QToolButton(this);
		b->setText(text);
		b->setToolTip(tip);
		b->setCheckable(true);
		connect(b, &QToolButton::toggled, this, &LogFilterBar::schedule);
		row->addWidget(b);
		return b;
	};
	m_regex = toggle(QStringLiteral(".*"), tr("Regular Expression"));
	m_case = toggle(QStringLiteral("Aa"), tr("Match Case"));
	m_bookmarked = toggle(QString(), tr("Bookmarked Only"));
	m_bookmarked->setIcon(LogStyle::bookmarkIcon());
}

void LogFilterBar::schedule()
{
	m_timer->start();
}

void LogFilterBar::updateCategoryButton()
{
	m_categoryButton->setText(m_categories.isEmpty() ? tr("All Categories")
		: m_categories.size() == 1				   ? *m_categories.cbegin()
												   : tr("%n Categories", nullptr, int(m_categories.size())));
	m_categoryMenu->clear();
	QAction *all = m_categoryMenu->addAction(tr("All Categories"));
	connect(all, &QAction::triggered, this, [this] { setCategories({}); });
	m_categoryMenu->addSeparator();
	for (const QString &c : std::as_const(m_knownCategories)) {
		QAction *a = m_categoryMenu->addAction(c);
		a->setCheckable(true);
		a->setChecked(m_categories.contains(c));
		connect(a, &QAction::toggled, this, [this, c](bool on) {
			if (on) {
				m_categories.insert(c);
			} else {
				m_categories.remove(c);
			}
			m_categoryButton->setText(m_categories.isEmpty() ? tr("All Categories")
				: m_categories.size() == 1				   ? *m_categories.cbegin()
														   : tr("%n Categories", nullptr, int(m_categories.size())));
			schedule();
		});
	}
}

void LogFilterBar::setKnown(const QStringList &categories, const QStringList &studios, const QStringList &projects)
{
	QStringList cats = categories;
	for (const QString &c : std::as_const(m_categories)) {
		if (!cats.contains(c)) cats << c;
	}
	cats.sort(Qt::CaseInsensitive);
	if (cats != m_knownCategories) {
		m_knownCategories = cats;
		updateCategoryButton();
	}
	const auto fill = [](QComboBox *box, const QStringList &values) {
		const QString current = box->currentData().toString();
		QStringList have;
		for (int i = 1; i < box->count(); ++i) have << box->itemData(i).toString();
		if (have == values) return;
		const QSignalBlocker block(box);
		while (box->count() > 1) box->removeItem(1);
		for (const QString &v : values) box->addItem(v, v);
		box->setCurrentIndex(qMax(0, box->findData(current)));
	};
	fill(m_studio, studios);
	fill(m_project, projects);
}

Log::Query LogFilterBar::query() const
{
	Log::Query q;
	q.levels = m_levels;
	q.categories = m_categories;
	if (!m_studio->currentData().toString().isEmpty()) q.studios = { m_studio->currentData().toString() };
	if (!m_project->currentData().toString().isEmpty()) q.projects = { m_project->currentData().toString() };
	if (m_useTime->isChecked()) {
		q.fromMs = m_from->dateTime().toMSecsSinceEpoch();
		q.toMs = m_to->dateTime().toMSecsSinceEpoch();
	}
	q.text = m_search->text();
	q.regex = m_regex->isChecked();
	q.caseSensitive = m_case->isChecked();
	q.bookmarkedOnly = m_bookmarked->isChecked();
	const_cast<LogFilterBar *>(this)->m_error = q.compile();
	return q;
}

void LogFilterBar::setSearch(const QString &text, bool regex, bool caseSensitive)
{
	m_regex->setChecked(regex);
	m_case->setChecked(caseSensitive);
	m_search->setText(text);
	schedule();
}

void LogFilterBar::setLevels(quint32 mask)
{
	m_levels = mask;
	for (QAction *a : m_levelMenu->actions()) {
		if (!a->isCheckable()) continue;
		const QSignalBlocker block(a);
		a->setChecked(mask & (1u << a->data().toInt()));
	}
	schedule();
}

void LogFilterBar::setMinimumLevel(Log::Level level)
{
	quint32 mask = 0;
	for (int i = int(level); i < Log::kLevelCount; ++i) mask |= 1u << i;
	setLevels(mask);
}

void LogFilterBar::setCategories(const QStringList &categories)
{
	m_categories = QSet<QString>(categories.begin(), categories.end());
	QStringList known = m_knownCategories;
	for (const QString &c : categories) {
		if (!known.contains(c)) known << c;
	}
	m_knownCategories = known;
	updateCategoryButton();
	schedule();
}

void LogFilterBar::setTimeRange(qint64 fromMs, qint64 toMs)
{
	m_useTime->setChecked(fromMs || toMs);
	if (fromMs) m_from->setDateTime(QDateTime::fromMSecsSinceEpoch(fromMs));
	if (toMs) m_to->setDateTime(QDateTime::fromMSecsSinceEpoch(toMs));
	schedule();
}

void LogFilterBar::setBookmarkedOnly(bool on)
{
	m_bookmarked->setChecked(on);
}

void LogFilterBar::reset()
{
	setLevels((1u << Log::kLevelCount) - 1);
	m_categories.clear();
	updateCategoryButton();
	m_studio->setCurrentIndex(0);
	m_project->setCurrentIndex(0);
	m_useTime->setChecked(false);
	m_search->clear();
	m_regex->setChecked(false);
	m_case->setChecked(false);
	m_bookmarked->setChecked(false);
	schedule();
}

void LogFilterBar::focusSearch()
{
	m_search->setFocus();
	m_search->selectAll();
}

bool LogFilterBar::isPending() const
{
	return m_timer->isActive();
}
