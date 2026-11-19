#include "editor/SuggestWidget.h"

#include "editor/Fuzzy.h"
#include "theme/ThemeManager.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QHash>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QTextDocument>
#include <QWheelEvent>

#include <algorithm>

namespace {

// Recently accepted suggestions (shared by every editor in the session).
QHash<QString, qint64> &recentLabels()
{
	static QHash<QString, qint64> labels;
	return labels;
}

QHash<QString, QString> &recentByPrefix()
{
	static QHash<QString, QString> map;
	return map;
}

qint64 &recentCounter()
{
	static qint64 counter = 0;
	return counter;
}

struct KindStyle
{
	const char *letter;
	const char *color;
};

// LSP CompletionItemKind -> glyph and theme color.
KindStyle kindStyle(int kind)
{
	switch (kind) {
	case 1: return { "t", "textMuted" };          // Text
	case 2: return { "m", "syntaxFunction" };     // Method
	case 3: return { "f", "syntaxFunction" };     // Function
	case 4: return { "c", "syntaxFunction" };     // Constructor
	case 5: return { "F", "info" };               // Field
	case 6: return { "v", "info" };               // Variable
	case 7: return { "C", "syntaxType" };         // Class
	case 8: return { "I", "syntaxType" };         // Interface
	case 9: return { "M", "syntaxPreprocessor" }; // Module
	case 10: return { "p", "info" };              // Property
	case 11: return { "u", "syntaxNumber" };      // Unit
	case 12: return { "V", "syntaxNumber" };      // Value
	case 13: return { "E", "syntaxType" };        // Enum
	case 14: return { "k", "syntaxKeyword" };     // Keyword
	case 15: return { "s", "syntaxString" };      // Snippet
	case 16: return { "#", "syntaxConstant" };    // Color
	case 17: return { "d", "icon" };              // File
	case 18: return { "r", "icon" };              // Reference
	case 19: return { "D", "icon" };              // Folder
	case 20: return { "e", "syntaxConstant" };    // EnumMember
	case 21: return { "K", "syntaxConstant" };    // Constant
	case 22: return { "S", "syntaxType" };        // Struct
	case 23: return { "!", "warning" };           // Event
	case 24: return { "o", "syntaxOperator" };    // Operator
	case 25: return { "T", "syntaxType" };        // TypeParameter
	default: return { "a", "textMuted" };
	}
}

} // namespace

SuggestWidget::SuggestWidget(QWidget *editor)
	: QWidget(editor, Qt::ToolTip | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
	, m_editor(editor)
	, m_doc(new QTextDocument(this))
{
	setAttribute(Qt::WA_TranslucentBackground);
	setAttribute(Qt::WA_ShowWithoutActivating);
	setFocusPolicy(Qt::NoFocus);
	setMouseTracking(true);
	m_doc->setDocumentMargin(0);
}

SuggestWidget::~SuggestWidget() = default;

void SuggestWidget::setOptions(int maxVisible, bool containsFilter, const QString &selectionMode, bool inlineDetails, bool showIcons)
{
	m_maxVisible = qBound(3, maxVisible, 40);
	m_contains = containsFilter;
	m_selectionMode = selectionMode;
	m_inlineDetails = inlineDetails;
	m_icons = showIcons;
}

void SuggestWidget::setEditorFont(const QFont &font)
{
	m_font = font;
}

void SuggestWidget::noteAccepted(const QString &label, const QString &prefix)
{
	recentLabels().insert(label, ++recentCounter());
	if (!prefix.isEmpty()) {
		recentByPrefix().insert(prefix, label);
	}
	if (recentLabels().size() > 400) {
		// Forget the oldest half.
		QList<qint64> ages = recentLabels().values();
		std::sort(ages.begin(), ages.end());
		const qint64 cut = ages.at(ages.size() / 2);
		for (auto it = recentLabels().begin(); it != recentLabels().end();) {
			it = it.value() < cut ? recentLabels().erase(it) : std::next(it);
		}
	}
}

void SuggestWidget::setEntries(const QList<Entry> &entries)
{
	m_all = entries;
	m_visible.clear();
	m_current = 0;
	m_top = 0;
}

int SuggestWidget::filter(const QString &prefix)
{
	m_prefix = prefix;
	m_visible.clear();
	for (int i = 0; i < m_all.size(); ++i) {
		Entry &e = m_all[i];
		const QString filterText = e.item.filterText.isEmpty() ? e.item.label : e.item.filterText;
		if (e.source == QLatin1String("word") && e.item.label == prefix) {
			continue; // the word being typed
		}
		Fuzzy::Match m = Fuzzy::match(prefix, filterText, m_contains);
		if (!m.ok && filterText != e.item.label) {
			m = Fuzzy::match(prefix, e.item.label, m_contains);
			m.positions.clear();
		} else if (filterText != e.item.label) {
			// Highlight in the label only when the filter text is the label's start.
			m.positions = e.item.label.startsWith(filterText) ? m.positions : QList<int>();
		}
		if (!m.ok) {
			continue;
		}
		e.score = m.score + e.boost;
		e.matches = m.positions;
		e.recent = recentLabels().contains(e.item.label);
		m_visible << i;
	}
	const auto group = [](const Entry &e) { return e.item.kind == 15 && e.source == QLatin1String("snippet") ? e.locality : 0; };
	std::stable_sort(m_visible.begin(), m_visible.end(), [&](int a, int b) {
		const Entry &x = m_all.at(a);
		const Entry &y = m_all.at(b);
		if (group(x) != group(y)) {
			return group(x) < group(y);
		}
		if (x.score != y.score) {
			return x.score > y.score;
		}
		if (!x.item.sortText.isEmpty() && !y.item.sortText.isEmpty() && x.item.sortText != y.item.sortText) {
			return x.item.sortText < y.item.sortText;
		}
		if (x.source == QLatin1String("word") && y.source == QLatin1String("word") && x.locality != y.locality) {
			return x.locality < y.locality;
		}
		if (x.item.label.size() != y.item.label.size()) {
			return x.item.label.size() < y.item.label.size();
		}
		return x.item.label.compare(y.item.label, Qt::CaseInsensitive) < 0;
	});

	// Which row starts selected.
	m_current = 0;
	const int scan = qMin(int(m_visible.size()), 60);
	for (int r = 0; r < scan; ++r) {
		if (m_all.at(m_visible.at(r)).item.preselect && m_all.at(m_visible.at(r)).score >= m_all.at(m_visible.first()).score - 2) {
			m_current = r;
			break;
		}
	}
	if (m_selectionMode == QLatin1String("recentlyUsedByPrefix") && recentByPrefix().contains(prefix)) {
		const QString label = recentByPrefix().value(prefix);
		for (int r = 0; r < scan; ++r) {
			if (m_all.at(m_visible.at(r)).item.label == label) {
				m_current = r;
				break;
			}
		}
	} else if (m_selectionMode != QLatin1String("first")) {
		qint64 newest = -1;
		for (int r = 0; r < scan; ++r) {
			const qint64 age = recentLabels().value(m_all.at(m_visible.at(r)).item.label, -1);
			if (age > newest) {
				newest = age;
				m_current = r;
			}
		}
	}
	m_top = 0;
	ensureVisible();
	if (isVisible()) {
		relayout();
		update();
	}
	emit currentChanged();
	return int(m_visible.size());
}

const SuggestWidget::Entry *SuggestWidget::current() const
{
	if (m_current < 0 || m_current >= m_visible.size()) {
		return nullptr;
	}
	return &m_all.at(m_visible.at(m_current));
}

void SuggestWidget::setCurrentRow(int row)
{
	if (m_visible.isEmpty()) {
		return;
	}
	row = qBound(0, row, int(m_visible.size()) - 1);
	if (row == m_current) {
		return;
	}
	m_current = row;
	ensureVisible();
	updateDetails();
	relayout();
	update();
	emit currentChanged();
}

void SuggestWidget::moveSelection(int delta)
{
	if (m_visible.isEmpty()) {
		return;
	}
	const int n = int(m_visible.size());
	setCurrentRow(((m_current + delta) % n + n) % n);
}

void SuggestWidget::movePage(int direction)
{
	setCurrentRow(m_current + direction * (m_maxVisible - 1));
}

void SuggestWidget::updateCurrent(const LspCompletionItem &resolved)
{
	if (const Entry *e = current()) {
		Entry &entry = m_all[m_visible.at(m_current)];
		Q_UNUSED(e)
		entry.item = resolved;
		updateDetails();
		relayout();
		update();
	}
}

void SuggestWidget::toggleDetails()
{
	m_detailsShown = !m_detailsShown;
	updateDetails();
	relayout();
	update();
}

int SuggestWidget::rowHeight() const
{
	return QFontMetrics(m_font).height() + 6;
}

int SuggestWidget::listWidth() const
{
	const QFontMetrics fm(m_font);
	int widest = 0;
	const int n = qMin(int(m_visible.size()), 200);
	for (int r = 0; r < n; ++r) {
		const Entry &e = m_all.at(m_visible.at(r));
		int w = fm.horizontalAdvance(e.item.label);
		if (!e.item.labelDetail.isEmpty()) {
			w += fm.horizontalAdvance(QLatin1Char(' ') + e.item.labelDetail);
		}
		widest = qMax(widest, w);
	}
	// Room for the icon, the detail of the focused row and the scroll bar.
	return qBound(260, widest + (m_icons ? 30 : 12) + 150, 640);
}

QRect SuggestWidget::listRect() const
{
	const int rows = qMin(int(m_visible.size()), m_maxVisible);
	return QRect(0, 0, m_listWidth, rows * rowHeight() + 8);
}

QRect SuggestWidget::detailsRect() const
{
	if (m_detailsWidth == 0) {
		return QRect();
	}
	const int height = qMax(listRect().height(), qMin(int(m_doc->size().height()) + 20, 360));
	return QRect(m_listWidth + 4, 0, m_detailsWidth, height);
}

void SuggestWidget::updateDetails()
{
	m_detailsWidth = 0;
	const Entry *e = current();
	if (!e || !m_detailsShown) {
		return;
	}
	QString markdown;
	const QString detail = e->item.detail.trimmed();
	// A short detail is already on the row; the pane is for signatures and documentation.
	if (e->item.documentation.trimmed().isEmpty() && e->source != QLatin1String("snippet") && detail.size() < 48 && !detail.contains(QLatin1Char('\n'))) {
		return;
	}
	if (!detail.isEmpty() && detail != e->item.label) {
		markdown += QStringLiteral("```\n") + detail + QStringLiteral("\n```\n\n");
	}
	if (e->source == QLatin1String("snippet")) {
		QString body = e->item.insertText;
		markdown += QStringLiteral("```\n") + body.replace(QLatin1Char('\t'), QStringLiteral("    ")) + QStringLiteral("\n```\n");
	}
	markdown += e->item.documentation.trimmed();
	if (markdown.trimmed().isEmpty()) {
		return;
	}
	const Theme &t = RYTE_THEME.theme();
	QFont ui = QApplication::font();
	m_doc->setDefaultFont(ui);
	m_doc->setDefaultStyleSheet(QStringLiteral("code, pre { font-family: '%1'; } a { color: %2; }").arg(m_font.family(), t.color("accent").name()));
	m_doc->setMarkdown(markdown);
	m_detailsWidth = 340;
	m_doc->setTextWidth(m_detailsWidth - 20);
}

void SuggestWidget::ensureVisible()
{
	if (m_current < m_top) {
		m_top = m_current;
	} else if (m_current >= m_top + m_maxVisible) {
		m_top = m_current - m_maxVisible + 1;
	}
	m_top = qBound(0, m_top, qMax(0, int(m_visible.size()) - m_maxVisible));
}

void SuggestWidget::popup(const QRect &globalCursorRect)
{
	m_anchor = globalCursorRect;
	updateDetails();
	relayout();
	if (!isVisible()) {
		show();
	}
	raise();
	update();
}

void SuggestWidget::relayout()
{
	m_listWidth = listWidth();
	const QRect list = listRect();
	const QRect details = detailsRect();
	const QSize size(details.isNull() ? list.width() : details.right() + 1, qMax(list.height(), details.height()));
	QScreen *screen = QGuiApplication::screenAt(m_anchor.center());
	const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 4000, 4000);
	QPoint pos(m_anchor.left(), m_anchor.bottom() + 2);
	if (pos.y() + size.height() > avail.bottom() && m_anchor.top() - size.height() - 2 > avail.top()) {
		pos.setY(m_anchor.top() - size.height() - 2);
	}
	if (pos.x() + size.width() > avail.right()) {
		pos.setX(qMax(avail.left(), avail.right() - size.width()));
	}
	setGeometry(QRect(pos, size));
}

void SuggestWidget::dismiss()
{
	hide();
	m_all.clear();
	m_visible.clear();
}

void SuggestWidget::paintEvent(QPaintEvent *)
{
	const Theme &t = RYTE_THEME.theme();
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	const qreal radius = qMin(t.radiusSmall + 2, 10);
	const auto panel = [&](const QRect &r) {
		QPainterPath path;
		path.addRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
		p.fillPath(path, t.color("elevated"));
		p.setPen(QPen(t.color("border"), t.borderWidth));
		p.drawPath(path);
	};
	const QRect list = listRect();
	panel(list);

	const QFontMetrics fm(m_font);
	QFont bold = m_font;
	bold.setBold(true);
	QFont strike = m_font;
	strike.setStrikeOut(true);
	const int h = rowHeight();
	const int rows = qMin(int(m_visible.size()) - m_top, m_maxVisible);
	const bool scrolling = m_visible.size() > m_maxVisible;
	const int right = list.right() - (scrolling ? 10 : 6);
	for (int r = 0; r < rows; ++r) {
		const int index = m_top + r;
		const Entry &e = m_all.at(m_visible.at(index));
		const QRect row(4, 4 + r * h, right - 4, h);
		const bool selected = index == m_current;
		if (selected) {
			QPainterPath path;
			path.addRoundedRect(QRectF(row), 4, 4);
			p.fillPath(path, t.color("selection"));
		}
		int x = row.left() + 6;
		if (m_icons) {
			const KindStyle style = kindStyle(e.item.kind);
			const QRectF box(x, row.center().y() - 7, 14, 14);
			QColor color = t.color(QString::fromLatin1(style.color));
			QColor fill = color;
			fill.setAlpha(46);
			QPainterPath path;
			path.addRoundedRect(box, 3, 3);
			p.fillPath(path, fill);
			QFont iconFont = m_font;
			iconFont.setPixelSize(10);
			iconFont.setBold(true);
			p.setFont(iconFont);
			p.setPen(color);
			p.drawText(box, Qt::AlignCenter, QString::fromLatin1(style.letter));
			x += 22;
		}
		// Label with the matched characters in bold accent.
		const QString &label = e.item.label;
		const int baseline = row.top() + (h - fm.height()) / 2 + fm.ascent();
		const QColor text = e.item.deprecated ? t.color("textMuted") : t.color("text");
		for (int i = 0; i < label.size(); ++i) {
			const bool hit = e.matches.contains(i);
			p.setFont(e.item.deprecated ? strike : (hit ? bold : m_font));
			p.setPen(hit ? t.color("accent") : text);
			const QString ch = label.mid(i, 1);
			p.drawText(x, baseline, ch);
			x += QFontMetrics(p.font()).horizontalAdvance(ch);
			if (x > right - 40) {
				break;
			}
		}
		p.setFont(m_font);
		p.setPen(t.color("textMuted"));
		if (!e.item.labelDetail.isEmpty() && x < right - 40) {
			const QString detail = fm.elidedText(QLatin1Char(' ') + e.item.labelDetail, Qt::ElideRight, right - 40 - x);
			p.drawText(x, baseline, detail);
			x += fm.horizontalAdvance(detail);
		}
		QString trailing = (selected || m_inlineDetails) ? e.item.detail.simplified() : QString();
		if (trailing.isEmpty() && selected && e.source == QLatin1String("snippet")) {
			trailing = e.item.labelDetail.isEmpty() ? QString() : QString();
		}
		if (!trailing.isEmpty() && x < right - 50) {
			const QString elided = fm.elidedText(trailing, Qt::ElideRight, qMin(220, right - 12 - x - 8));
			p.drawText(QRect(x + 8, row.top(), right - 8 - x - 8, h), Qt::AlignRight | Qt::AlignVCenter, elided);
		}
	}
	if (scrolling) {
		const int total = int(m_visible.size());
		const int track = list.height() - 12;
		const int thumb = qMax(16, track * m_maxVisible / total);
		const int y = 6 + (track - thumb) * m_top / qMax(1, total - m_maxVisible);
		QPainterPath path;
		path.addRoundedRect(QRectF(list.right() - 7, y, 4, thumb), 2, 2);
		p.fillPath(path, t.color("scrollbar"));
	}

	const QRect details = detailsRect();
	if (!details.isNull()) {
		panel(details);
		p.save();
		p.translate(details.left() + 10, details.top() + 10);
		const QRect clip(0, 0, details.width() - 20, details.height() - 20);
		p.setClipRect(clip);
		QAbstractTextDocumentLayout::PaintContext ctx;
		ctx.palette.setColor(QPalette::Text, t.color("text"));
		ctx.clip = clip;
		m_doc->documentLayout()->draw(&p, ctx);
		p.restore();
	}
}

void SuggestWidget::mousePressEvent(QMouseEvent *event)
{
	const QPoint pos = event->position().toPoint();
	if (!listRect().contains(pos)) {
		return;
	}
	const int row = m_top + (pos.y() - 4) / rowHeight();
	if (row >= 0 && row < m_visible.size()) {
		setCurrentRow(row);
	}
}

void SuggestWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
	mousePressEvent(event);
	if (listRect().contains(event->position().toPoint())) {
		emit accepted();
	}
}

void SuggestWidget::wheelEvent(QWheelEvent *event)
{
	const int steps = event->angleDelta().y() / 40;
	if (steps != 0) {
		m_top = qBound(0, m_top - steps, qMax(0, int(m_visible.size()) - m_maxVisible));
		update();
	}
	event->accept();
}
