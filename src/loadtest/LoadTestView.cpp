#include "loadtest/LoadTestView.h"

#include "theme/ThemeManager.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QUrl>
#include <QVBoxLayout>

namespace LoadTest {

// Requests per second (accent) and errors per second (red) over the run.
class Chart : public QWidget
{
public:
	using QWidget::QWidget;
	QList<Second> seconds;
	int planned = 30;

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		const auto &t = RYTE_THEME.theme();
		const QRectF area = QRectF(rect()).adjusted(44, 10, -10, -22);
		p.setPen(QPen(t.color("border"), 1));
		p.drawRect(area);
		int top = 1;
		for (const Second &s : std::as_const(seconds)) {
			top = qMax(top, s.requests);
		}
		top = int(top * 1.15) + 1;
		p.setPen(t.color("textMuted"));
		const QFontMetrics fm = p.fontMetrics();
		for (int k = 0; k <= 4; ++k) {
			const double y = area.bottom() - area.height() * k / 4.0;
			p.drawText(QRectF(0, y - fm.height() / 2.0, 40, fm.height()), Qt::AlignRight | Qt::AlignVCenter, QString::number(top * k / 4));
			p.setPen(QPen(t.color("border"), 1, Qt::DotLine));
			p.drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
			p.setPen(t.color("textMuted"));
		}
		p.drawText(QRectF(area.left(), area.bottom() + 4, area.width(), fm.height()), Qt::AlignLeft, QCoreApplication::translate("LoadTestView", "Requests per second"));
		p.drawText(QRectF(area.left(), area.bottom() + 4, area.width(), fm.height()), Qt::AlignRight, QStringLiteral("%1 s").arg(planned));
		auto plot = [&](const QColor &color, auto value) {
			QPainterPath path;
			for (int i = 0; i < seconds.size(); ++i) {
				const QPointF pt(area.left() + area.width() * (i + 1) / qMax(1, planned), area.bottom() - area.height() * value(seconds.at(i)) / top);
				if (i == 0) {
					path.moveTo(QPointF(area.left(), pt.y()));
				}
				path.lineTo(pt);
			}
			p.setPen(QPen(color, 2));
			p.setBrush(Qt::NoBrush);
			p.drawPath(path);
		};
		plot(t.color("accent"), [](const Second &s) { return double(s.requests); });
		plot(t.color("error"), [](const Second &s) { return double(s.errors); });
	}
};

} // namespace LoadTest

LoadTestView::LoadTestView(QWidget *parent)
	: EditorTab(parent)
	, m_runner(new LoadTest::Runner(this))
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 4);
	auto *row = new QHBoxLayout;
	m_method = new QComboBox(this);
	m_method->setEditable(true);
	m_method->addItems({ QStringLiteral("GET"), QStringLiteral("POST"), QStringLiteral("PUT"), QStringLiteral("PATCH"), QStringLiteral("DELETE") });
	m_url = new QLineEdit(this);
	m_url->setPlaceholderText(QStringLiteral("http://localhost:8080/api/health"));
	m_start = new QPushButton(RYTE_THEME.icon(QStringLiteral("play")), tr("Start"), this);
	row->addWidget(m_method);
	row->addWidget(m_url, 1);
	row->addWidget(m_start);
	layout->addLayout(row);

	auto *form = new QFormLayout;
	m_users = new QSpinBox(this);
	m_users->setRange(1, 200);
	m_users->setValue(10);
	m_users->setToolTip(tr("Users send at the same time; each sends the next request when its answer arrives"));
	m_seconds = new QSpinBox(this);
	m_seconds->setRange(1, 600);
	m_seconds->setValue(30);
	m_seconds->setSuffix(tr(" s"));
	m_headers = new QPlainTextEdit(this);
	m_headers->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
	m_headers->setPlaceholderText(QStringLiteral("Authorization: Bearer …"));
	m_headers->setMaximumHeight(60);
	m_body = new QPlainTextEdit(this);
	m_body->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
	m_body->setMaximumHeight(80);
	form->addRow(tr("Concurrent users"), m_users);
	form->addRow(tr("Duration"), m_seconds);
	form->addRow(tr("Headers"), m_headers);
	form->addRow(tr("Body"), m_body);
	layout->addLayout(form);

	m_live = new QLabel(this);
	layout->addWidget(m_live);
	m_chart = new LoadTest::Chart(this);
	m_chart->setMinimumHeight(220);
	layout->addWidget(m_chart, 1);
	m_result = new QLabel(this);
	m_result->setTextInteractionFlags(Qt::TextSelectableByMouse);
	m_result->setWordWrap(true);
	layout->addWidget(m_result);
	auto *note = new QLabel(tr("Only test servers you run or have permission to test. A load test against someone else's server can look like an attack."), this);
	note->setWordWrap(true);
	note->setStyleSheet(QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("textMuted").name()));
	layout->addWidget(note);

	connect(m_start, &QPushButton::clicked, this, &LoadTestView::startOrStop);
	connect(m_runner, &LoadTest::Runner::second, this, &LoadTestView::second);
	connect(m_runner, &LoadTest::Runner::finished, this, &LoadTestView::finished);
}

void LoadTestView::startOrStop()
{
	if (m_runner->running()) {
		m_runner->stop();
		return;
	}
	const QUrl url(m_url->text().trimmed());
	if (!url.isValid() || (url.scheme() != QLatin1String("http") && url.scheme() != QLatin1String("https")) || url.host().isEmpty()) {
		m_live->setText(tr("Enter a full URL, with http:// or https://"));
		return;
	}
	const QHostAddress address(url.host());
	const bool local = url.host() == QLatin1String("localhost") || url.host().endsWith(QLatin1String(".localhost")) || url.host().endsWith(QLatin1String(".test"))
		|| (!address.isNull() && (address.isLoopback() || address.isPrivateUse() || address.isLinkLocal()));
	if (!local && QMessageBox::question(this, tr("Load Test"),
					  tr("%1 is not on this computer or your local network. Send up to %2 requests at a time to it for %3 seconds?\n\nOnly do this for servers you run or may test.")
						  .arg(url.host())
						  .arg(m_users->value())
						  .arg(m_seconds->value()))
			!= QMessageBox::Yes) {
		return;
	}
	LoadTest::Config c;
	c.method = m_method->currentText().trimmed().toUpper();
	c.url = url.toString();
	c.users = m_users->value();
	c.seconds = m_seconds->value();
	c.body = m_body->toPlainText().toUtf8();
	for (const QString &line : m_headers->toPlainText().split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
		const int colon = line.indexOf(QLatin1Char(':'));
		if (colon > 0) {
			c.headers.append({ line.left(colon).trimmed().toUtf8(), line.mid(colon + 1).trimmed().toUtf8() });
		}
	}
	m_total = m_errors = 0;
	m_chart->seconds.clear();
	m_chart->planned = c.seconds;
	m_chart->update();
	m_result->clear();
	m_live->setText(tr("Starting…"));
	m_start->setText(tr("Stop"));
	m_start->setIcon(RYTE_THEME.icon(QStringLiteral("stop")));
	m_runner->start(c);
}

void LoadTestView::second(const LoadTest::Second &s, int elapsed)
{
	m_total += s.requests;
	m_errors += s.errors;
	m_chart->seconds << s;
	m_chart->update();
	m_live->setText(tr("%1 s · %2 requests/s · %3 ms average · %4 requests · %5 errors").arg(elapsed).arg(s.requests).arg(qRound(s.meanMs)).arg(m_total).arg(m_errors));
}

void LoadTestView::finished(const LoadTest::Summary &s)
{
	m_start->setText(tr("Start"));
	m_start->setIcon(RYTE_THEME.icon(QStringLiteral("play")));
	QStringList codes;
	QList<int> keys = s.statuses.keys();
	std::sort(keys.begin(), keys.end());
	for (int k : keys) {
		codes << QStringLiteral("%1 × %2").arg(k == 0 ? tr("no answer") : QString::number(k)).arg(s.statuses.value(k));
	}
	m_result->setText(tr("%1 requests in %2 s (%3 per second), %4 errors (%5%).\nResponse time: median %6 ms, 90% %7 ms, 99% %8 ms, slowest %9 ms.")
						  .arg(s.requests)
						  .arg(s.seconds, 0, 'f', 1)
						  .arg(s.seconds > 0 ? s.requests / s.seconds : 0, 0, 'f', 1)
						  .arg(s.errors)
						  .arg(s.requests ? 100.0 * s.errors / s.requests : 0, 0, 'f', 1)
						  .arg(qRound(s.p50))
						  .arg(qRound(s.p90))
						  .arg(qRound(s.p99))
						  .arg(qRound(s.max))
		+ QLatin1Char('\n') + tr("Status codes: %1").arg(codes.join(QStringLiteral(", ")))
		+ (s.firstError.isEmpty() ? QString() : QLatin1Char('\n') + tr("First error: %1").arg(s.firstError)));
}
