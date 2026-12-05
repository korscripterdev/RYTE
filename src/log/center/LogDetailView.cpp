#include "log/center/LogDetailView.h"

#include "log/center/LogStyle.h"
#include "theme/ThemeManager.h"

#include <QCoreApplication>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QRegularExpression>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

QString highlighted(const QString &text, const QList<std::pair<int, int>> &spans)
{
	if (spans.isEmpty()) return text.toHtmlEscaped();
	const QColor mark = RYTE_THEME.theme().color(QStringLiteral("editorFindMatch"));
	QString out;
	int at = 0;
	for (const auto &s : spans) {
		if (s.first < at) continue;
		out += text.mid(at, s.first - at).toHtmlEscaped();
		out += QStringLiteral("<span style=\"background:%1\">").arg(mark.name()) + text.mid(s.first, s.second).toHtmlEscaped() + QStringLiteral("</span>");
		at = s.first + s.second;
	}
	return out + text.mid(at).toHtmlEscaped();
}

// "editor/EditorTab.cpp:120" or "foo (editor/EditorTab.cpp:120)" in a frame.
bool frameSource(const QString &frame, QString *file, int *line)
{
	static const QRegularExpression re(QStringLiteral(R"(([\w./\\-]+\.\w+):(\d+))"));
	const auto m = re.match(frame);
	if (!m.hasMatch()) return false;
	*file = m.captured(1);
	*line = m.captured(2).toInt();
	return true;
}

} // namespace

LogDetailView::LogDetailView(QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	m_tabs = new QTabWidget(this);
	m_tabs->setDocumentMode(true);
	layout->addWidget(m_tabs);

	m_summary = new QTextBrowser(this);
	m_summary->setOpenLinks(false);
	m_summary->setFrameShape(QFrame::NoFrame);
	connect(m_summary, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
		if (url.scheme() == QLatin1String("source")) emit openSource(m_event.file, m_event.line);
		if (url.scheme() == QLatin1String("event")) emit selectEvent(url.path().toULongLong());
	});
	m_tabs->addTab(m_summary, tr("Details"));

	m_data = new QTreeWidget(this);
	m_data->setHeaderLabels({ tr("Field"), tr("Value") });
	m_data->header()->setStretchLastSection(true);
	m_data->setFrameShape(QFrame::NoFrame);
	m_tabs->addTab(m_data, tr("Data"));

	m_stack = new QListWidget(this);
	m_stack->setFrameShape(QFrame::NoFrame);
	connect(m_stack, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
		QString file;
		int line = 0;
		if (frameSource(item->text(), &file, &line)) emit openSource(file, line);
	});
	m_tabs->addTab(m_stack, tr("Stack Trace"));

	m_related = new QListWidget(this);
	m_related->setFrameShape(QFrame::NoFrame);
	connect(m_related, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) { emit selectEvent(item->data(Qt::UserRole).toULongLong()); });
	m_tabs->addTab(m_related, tr("Related"));

	auto *compare = new QWidget(this);
	auto *cl = new QVBoxLayout(compare);
	cl->setContentsMargins(0, 4, 0, 0);
	m_compareNote = new QLabel(compare);
	m_compareNote->setObjectName(QStringLiteral("Muted"));
	m_compareNote->setWordWrap(true);
	cl->addWidget(m_compareNote);
	m_compare = new QTreeWidget(compare);
	m_compare->setHeaderLabels({ tr("Field"), tr("Private Log"), tr("General Log") });
	m_compare->setRootIsDecorated(false);
	m_compare->setFrameShape(QFrame::NoFrame);
	cl->addWidget(m_compare, 1);
	m_tabs->addTab(compare, tr("Private ↔ General"));
	clear();
}

void LogDetailView::clear()
{
	m_event = Log::Event();
	m_summary->setHtml(QStringLiteral("<p style=\"color:%1\">%2</p>").arg(RYTE_THEME.theme().color(QStringLiteral("textMuted")).name(), tr("Select an event to see it here.").toHtmlEscaped()));
	m_data->clear();
	m_stack->clear();
	m_related->clear();
	m_compare->clear();
	m_compareNote->clear();
}

void LogDetailView::display(const Log::Event &e, const QList<std::pair<int, int>> &highlights)
{
	m_event = e;
	const QString muted = RYTE_THEME.theme().color(QStringLiteral("textMuted")).name();
	QString html = QStringLiteral("<div style=\"font-size:larger\"><b style=\"color:%1\">%2</b> &nbsp;%3</div>")
					   .arg(LogStyle::levelColor(e.level).name(), QCoreApplication::translate("Log", Log::levelTitle(e.level)).toHtmlEscaped(), e.category.toHtmlEscaped());
	html += QStringLiteral("<p style=\"white-space:pre-wrap\">%1</p><table cellspacing=\"0\" cellpadding=\"2\">").arg(highlighted(e.message, highlights));
	const auto row = [&](const QString &label, const QString &value, const QString &link = QString()) {
		if (value.isEmpty()) return;
		const QString shown = link.isEmpty() ? value.toHtmlEscaped() : QStringLiteral("<a href=\"%1\">%2</a>").arg(link, value.toHtmlEscaped());
		html += QStringLiteral("<tr><td style=\"color:%1;padding-right:12px\">%2</td><td>%3</td></tr>").arg(muted, label.toHtmlEscaped(), shown);
	};
	row(tr("Event"), QStringLiteral("#") + QString::number(e.id));
	row(tr("Time"), e.timeText(QStringLiteral("iso")));
	row(tr("Since start"), QStringLiteral("%1 s").arg(double(e.monotonicNs) / 1e9, 0, 'f', 6));
	row(tr("Session"), e.session);
	row(tr("Module"), e.module);
	row(tr("Studio"), e.studio);
	row(tr("Project"), e.project);
	row(tr("Workspace"), e.workspace);
	row(tr("Process"), QString::number(e.pid));
	row(tr("Thread"), QString::number(e.thread) + (e.threadName.isEmpty() ? QString() : QStringLiteral(" (") + e.threadName + QLatin1Char(')')));
	if (!e.file.isEmpty()) row(tr("Source"), e.file + QLatin1Char(':') + QString::number(e.line), QStringLiteral("source:open"));
	row(tr("Function"), e.function);
	row(tr("Error code"), e.errorCode);
	row(tr("Trace"), e.traceId);
	row(tr("Span"), e.spanId);
	row(tr("Parent span"), e.parentSpanId);
	if (e.related) row(tr("Follows"), QStringLiteral("#") + QString::number(e.related), QStringLiteral("event:%1").arg(e.related));
	html += QStringLiteral("</table>");
	m_summary->setHtml(html);

	m_data->clear();
	for (auto it = e.data.begin(); it != e.data.end(); ++it) fillData(m_data->invisibleRootItem(), it.key(), it.value());
	m_data->expandToDepth(1);
	m_data->resizeColumnToContents(0);
	m_tabs->setTabText(1, e.data.isEmpty() ? tr("Data") : tr("Data (%1)").arg(e.data.size()));

	m_stack->clear();
	for (const QString &frame : e.stack) {
		auto *item = new QListWidgetItem(frame, m_stack);
		QString file;
		int line;
		if (frameSource(frame, &file, &line)) item->setToolTip(tr("Open %1 at line %2").arg(file).arg(line));
	}
	m_tabs->setTabText(2, e.stack.isEmpty() ? tr("Stack Trace") : tr("Stack Trace (%1)").arg(e.stack.size()));
}

void LogDetailView::fillData(QTreeWidgetItem *parent, const QString &key, const QJsonValue &value)
{
	auto *item = new QTreeWidgetItem(parent, { key });
	if (value.isObject()) {
		const QJsonObject o = value.toObject();
		item->setText(1, QStringLiteral("{%1}").arg(o.size()));
		for (auto it = o.begin(); it != o.end(); ++it) fillData(item, it.key(), it.value());
	} else if (value.isArray()) {
		const QJsonArray a = value.toArray();
		item->setText(1, QStringLiteral("[%1]").arg(a.size()));
		for (int i = 0; i < a.size(); ++i) fillData(item, QString::number(i), a.at(i));
	} else if (value.isString()) {
		item->setText(1, value.toString());
	} else if (value.isBool()) {
		item->setText(1, value.toBool() ? QStringLiteral("true") : QStringLiteral("false"));
	} else if (value.isNull()) {
		item->setText(1, QStringLiteral("null"));
	} else {
		item->setText(1, QString::number(value.toDouble(), 'g', 15));
	}
	item->setToolTip(1, item->text(1));
}

void LogDetailView::setRelated(const QList<Log::Event> &events)
{
	m_related->clear();
	for (const Log::Event &e : events) {
		if (e.id == m_event.id) continue;
		auto *item = new QListWidgetItem(LogStyle::levelIcon(e.level),
			QStringLiteral("#%1  %2  [%3]  %4").arg(e.id).arg(e.timeText(QStringLiteral("local")).mid(11), e.category, e.message.left(200)), m_related);
		item->setData(Qt::UserRole, QVariant::fromValue(e.id));
	}
	m_tabs->setTabText(3, m_related->count() ? tr("Related (%1)").arg(m_related->count()) : tr("Related"));
}

void LogDetailView::setCounterpart(const Log::Event *other, bool otherIsPrivate)
{
	m_compare->clear();
	if (!other) {
		m_compareNote->setText(tr("The same event in the other log isn't available (the private log is off, or this event isn't in it)."));
		return;
	}
	const Log::Event &priv = otherIsPrivate ? *other : m_event;
	const Log::Event &gen = otherIsPrivate ? m_event : *other;
	m_compareNote->setText(tr("Event #%1 in both logs. Marked rows are masked or removed in the general log.").arg(m_event.id));
	const QColor changed = RYTE_THEME.theme().color(QStringLiteral("warning"));
	const auto add = [&](const QString &field, const QString &a, const QString &b) {
		auto *item = new QTreeWidgetItem(m_compare, { field, a, b });
		item->setToolTip(1, a);
		item->setToolTip(2, b);
		if (a != b) {
			item->setForeground(0, changed);
			item->setForeground(2, changed);
		}
	};
	add(tr("Message"), priv.message, gen.message);
	add(tr("Project"), priv.project, gen.project);
	add(tr("Workspace"), priv.workspace, gen.workspace);
	add(tr("Module"), priv.module, gen.module);
	add(tr("Thread"), priv.threadName, gen.threadName);
	add(tr("Error code"), priv.errorCode, gen.errorCode);
	add(tr("Data"), QString::fromUtf8(QJsonDocument(priv.data).toJson(QJsonDocument::Compact)), QString::fromUtf8(QJsonDocument(gen.data).toJson(QJsonDocument::Compact)));
	add(tr("Stack Trace"), priv.stack.join(QStringLiteral(" | ")), gen.stack.join(QStringLiteral(" | ")));
	m_compare->resizeColumnToContents(0);
}

void LogDetailView::showCompare()
{
	m_tabs->setCurrentIndex(4);
}
