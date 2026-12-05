#include "log/center/LogStatsView.h"

#include "log/center/LogStyle.h"
#include "theme/ThemeManager.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>

#include <algorithm>

namespace {

QList<std::pair<QString, int>> top(const QHash<QString, int> &counts, int n)
{
	QList<std::pair<QString, int>> list;
	for (auto it = counts.cbegin(); it != counts.cend(); ++it) list.append({ it.key(), it.value() });
	std::sort(list.begin(), list.end(), [](const auto &a, const auto &b) { return a.second > b.second || (a.second == b.second && a.first < b.first); });
	return list.mid(0, n);
}

} // namespace

LogStatsView::LogStatsView(QWidget *parent)
	: QWidget(parent)
{
	setMinimumHeight(180);
	setCursor(Qt::PointingHandCursor);
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, qOverload<>(&QWidget::update));
}

void LogStatsView::setStatistics(const Log::Statistics &stats)
{
	m_stats = stats;
	m_busy = false;
	update();
}

void LogStatsView::setBusy(bool busy)
{
	m_busy = busy;
	update();
}

QString LogStatsView::text(const Log::Statistics &s)
{
	const QLocale locale;
	QString out = QCoreApplication::translate("LogStatsView", "%1 events").arg(locale.toString(s.total)) + QLatin1Char('\n');
	if (s.firstMs) {
		out += QStringLiteral("%1 – %2\n").arg(QDateTime::fromMSecsSinceEpoch(s.firstMs).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
			QDateTime::fromMSecsSinceEpoch(s.lastMs).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
	}
	for (int i = 0; i < Log::kLevelCount; ++i) {
		if (s.byLevel[i]) out += QStringLiteral("  %1: %2\n").arg(QCoreApplication::translate("Log", Log::levelTitle(Log::Level(i))), locale.toString(s.byLevel[i]));
	}
	out += QCoreApplication::translate("LogStatsView", "Categories") + QLatin1Char('\n');
	for (const auto &c : top(s.byCategory, 12)) out += QStringLiteral("  %1: %2\n").arg(c.first, locale.toString(c.second));
	const auto modules = top(s.byModule, 8);
	if (!modules.isEmpty()) {
		out += QCoreApplication::translate("LogStatsView", "Warnings and worse by module") + QLatin1Char('\n');
		for (const auto &m : modules) out += QStringLiteral("  %1: %2\n").arg(m.first, locale.toString(m.second));
	}
	return out;
}

void LogStatsView::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	const Theme &t = RYTE_THEME.theme();
	const QColor text = t.color(QStringLiteral("text")), muted = t.color(QStringLiteral("textMuted")), border = t.color(QStringLiteral("border"));
	const QColor accent = t.color(QStringLiteral("accent")), errorColor = t.color(QStringLiteral("error"));
	p.fillRect(rect(), t.color(QStringLiteral("background")));
	m_hits.clear();
	const QFontMetrics fm = fontMetrics();
	const int pad = 10, lh = fm.height();
	if (m_busy || m_stats.total == 0) {
		p.setPen(muted);
		p.drawText(rect(), Qt::AlignCenter, m_busy ? tr("Counting…") : tr("No events to count."));
		return;
	}
	const QLocale locale;
	// Column 1: levels as bars.
	const int colW = qMax(180, width() / 4);
	int y = pad;
	p.setPen(text);
	p.drawText(pad, y + fm.ascent(), tr("%1 events").arg(locale.toString(m_stats.total)));
	y += lh + 6;
	int maxLevel = 1;
	for (int i = 0; i < Log::kLevelCount; ++i) maxLevel = qMax(maxLevel, m_stats.byLevel[i]);
	for (int i = 0; i < Log::kLevelCount; ++i) {
		if (!m_stats.byLevel[i]) continue;
		const QString label = QCoreApplication::translate("Log", Log::levelTitle(Log::Level(i)));
		const int labelW = 70, barMax = colW - labelW - 60;
		p.setPen(muted);
		p.drawText(QRect(pad, y, labelW, lh), Qt::AlignVCenter | Qt::AlignLeft, label);
		const int w = qMax(2, int(double(m_stats.byLevel[i]) / maxLevel * barMax));
		const QRect bar(pad + labelW, y + 3, w, lh - 6);
		p.setPen(Qt::NoPen);
		p.setBrush(LogStyle::levelColor(Log::Level(i)));
		p.drawRoundedRect(bar, 2, 2);
		p.setPen(text);
		p.drawText(QRect(bar.right() + 6, y, 60, lh), Qt::AlignVCenter, locale.toString(m_stats.byLevel[i]));
		m_hits.append({ QRect(pad, y, colW - pad, lh), 0, i });
		y += lh;
	}
	// Column 2: busiest categories.
	int x = pad + colW + pad;
	y = pad;
	p.setPen(text);
	p.drawText(x, y + fm.ascent(), tr("Categories"));
	y += lh + 6;
	const auto cats = top(m_stats.byCategory, qMax(3, (height() - y - pad) / lh));
	const int maxCat = cats.isEmpty() ? 1 : cats.first().second;
	for (const auto &c : cats) {
		const int labelW = 110, barMax = colW - labelW - 60;
		p.setPen(muted);
		p.drawText(QRect(x, y, labelW, lh), Qt::AlignVCenter, fm.elidedText(c.first, Qt::ElideRight, labelW - 4));
		const int w = qMax(2, int(double(c.second) / maxCat * barMax));
		p.setPen(Qt::NoPen);
		p.setBrush(accent);
		p.drawRoundedRect(QRect(x + labelW, y + 3, w, lh - 6), 2, 2);
		p.setPen(text);
		p.drawText(QRect(x + labelW + w + 6, y, 60, lh), Qt::AlignVCenter, locale.toString(c.second));
		m_hits.append({ QRect(x, y, colW, lh), 1, c.first });
		y += lh;
	}
	// Column 3: events per minute (errors on top), and the modules with most warnings below.
	x += colW + pad;
	const int chartW = width() - x - pad;
	if (chartW < 120 || m_stats.perMinute.isEmpty()) return;
	y = pad;
	p.setPen(text);
	p.drawText(x, y + fm.ascent(), tr("Events per minute"));
	y += lh + 6;
	const int chartH = qMax(60, height() / 2 - y);
	const QRect chart(x, y, chartW, chartH);
	p.setPen(border);
	p.drawLine(chart.bottomLeft(), chart.bottomRight());
	const qint64 first = m_stats.perMinute.first().first, last = m_stats.perMinute.last().first;
	const qint64 span = qMax<qint64>(60000, last - first + 60000);
	int maxPer = 1;
	for (const auto &m : m_stats.perMinute) maxPer = qMax(maxPer, m.second);
	QHash<qint64, int> errors;
	for (const auto &m : m_stats.errorsPerMinute) errors.insert(m.first, m.second);
	const double perMs = double(chartW) / double(span);
	const int barW = qMax(1, int(60000 * perMs) - 1);
	for (const auto &m : m_stats.perMinute) {
		const int bx = chart.left() + int(double(m.first - first) * perMs);
		const int h = qMax(1, int(double(m.second) / maxPer * chartH));
		p.fillRect(QRect(bx, chart.bottom() - h, barW, h), accent);
		const int eh = int(double(errors.value(m.first)) / maxPer * chartH);
		if (eh > 0) p.fillRect(QRect(bx, chart.bottom() - eh, barW, eh), errorColor);
		m_hits.append({ QRect(bx, chart.top(), qMax(barW, 3), chartH), 2, m.first });
	}
	p.setPen(muted);
	p.drawText(QRect(x, chart.bottom() + 2, chartW, lh), Qt::AlignLeft, QDateTime::fromMSecsSinceEpoch(first).toString(QStringLiteral("HH:mm")));
	p.drawText(QRect(x, chart.bottom() + 2, chartW, lh), Qt::AlignRight, QDateTime::fromMSecsSinceEpoch(last).toString(QStringLiteral("HH:mm")));
	y = chart.bottom() + lh + 8;
	const auto modules = top(m_stats.byModule, qMax(1, (height() - y - pad) / lh - 1));
	if (modules.isEmpty()) return;
	p.setPen(text);
	p.drawText(x, y + fm.ascent(), tr("Warnings and worse by module"));
	y += lh;
	for (const auto &m : modules) {
		p.setPen(muted);
		p.drawText(QRect(x, y, chartW, lh), Qt::AlignVCenter, QStringLiteral("%1  %2").arg(fm.elidedText(m.first, Qt::ElideRight, 160), locale.toString(m.second)));
		y += lh;
	}
}

void LogStatsView::mousePressEvent(QMouseEvent *event)
{
	for (const Hit &h : std::as_const(m_hits)) {
		if (!h.rect.contains(event->position().toPoint())) continue;
		if (h.kind == 0) emit levelClicked(Log::Level(h.value.toInt()));
		if (h.kind == 1) emit categoryClicked(h.value.toString());
		if (h.kind == 2) emit minuteClicked(h.value.toLongLong(), h.value.toLongLong() + 59999);
		return;
	}
}
