#include "data/HexEditor.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollBar>
#include <QSplitter>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cstring>

namespace {

QByteArray parseHex(const QString &text, bool *ok)
{
	QString digits = text;
	digits.remove(QRegularExpression(QStringLiteral("0x|[\\s,]"), QRegularExpression::CaseInsensitiveOption));
	*ok = !digits.isEmpty() && digits.size() % 2 == 0 && QRegularExpression(QStringLiteral("^[0-9A-Fa-f]+$")).match(digits).hasMatch();
	return *ok ? QByteArray::fromHex(digits.toLatin1()) : QByteArray();
}

} // namespace

// ---------------------------------------------------------------------------
// HexView
// ---------------------------------------------------------------------------

HexView::HexView(QWidget *parent)
	: QAbstractScrollArea(parent)
{
	QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
	const QString family = Settings::stringValue("editor.fontFamily");
	if (!family.isEmpty()) {
		f.setFamily(family);
	}
	f.setPixelSize(qMax(10, RYTE_THEME.theme().editorFontSize));
	setFont(f);
	viewport()->setCursor(Qt::IBeamCursor);
	setFocusPolicy(Qt::StrongFocus);
}

int HexView::rowHeight() const
{
	return fontMetrics().height() + 4;
}

qreal HexView::charWidth() const
{
	return QFontMetricsF(font()).horizontalAdvance(QLatin1Char('0'));
}

qreal HexView::hexLeft() const
{
	return 12 + charWidth() * 10;
}

qreal HexView::textLeft() const
{
	return hexLeft() + charWidth() * (m_perRow * 3 + m_perRow / 8) + charWidth() * 2;
}

void HexView::setBytes(const QByteArray &bytes)
{
	m_bytes = bytes;
	m_saved = bytes;
	m_undo.clear();
	m_redo.clear();
	m_savedChanges = false;
	m_cursor = m_anchor = 0;
	updateScrollBars();
	viewport()->update();
	emit cursorMoved();
}

void HexView::setBytesPerRow(int count)
{
	m_perRow = qBound(4, count, 64);
	updateScrollBars();
	ensureVisible();
	viewport()->update();
}

void HexView::markSaved()
{
	m_saved = m_bytes;
	m_undo.clear();
	m_redo.clear();
	m_savedChanges = false;
	viewport()->update();
}

QByteArray HexView::selectedBytes() const
{
	return m_bytes.mid(selectionStart(), selectionEnd() - selectionStart());
}

void HexView::setCursor(qint64 offset, bool select)
{
	m_cursor = qBound<qint64>(0, offset, qMax<qint64>(0, m_bytes.size() - 1));
	if (!select) {
		m_anchor = m_cursor;
	}
	m_lowNibble = false;
	ensureVisible();
	viewport()->update();
	emit cursorMoved();
}

void HexView::writeBytes(qint64 offset, const QByteArray &bytes)
{
	if (m_readOnly || offset < 0 || offset >= m_bytes.size() || bytes.isEmpty()) {
		return;
	}
	const QByteArray fitted = bytes.left(m_bytes.size() - offset);
	m_undo << Change { offset, m_bytes.mid(offset, fitted.size()), fitted };
	m_redo.clear();
	m_bytes.replace(offset, fitted.size(), fitted);
	viewport()->update();
	emit edited();
	emit cursorMoved();
}

void HexView::undo()
{
	if (m_undo.isEmpty()) {
		return;
	}
	const Change c = m_undo.takeLast();
	m_bytes.replace(c.offset, c.before.size(), c.before);
	m_redo << c;
	setCursor(c.offset);
	emit edited();
}

void HexView::redo()
{
	if (m_redo.isEmpty()) {
		return;
	}
	const Change c = m_redo.takeLast();
	m_bytes.replace(c.offset, c.after.size(), c.after);
	m_undo << c;
	setCursor(c.offset);
	emit edited();
}

void HexView::updateScrollBars()
{
	const qint64 rows = (m_bytes.size() + m_perRow - 1) / m_perRow;
	const int visible = qMax(1, viewport()->height() / rowHeight());
	verticalScrollBar()->setRange(0, int(qMax<qint64>(0, rows - visible + 1)));
	verticalScrollBar()->setPageStep(visible);
	horizontalScrollBar()->setRange(0, qMax(0, int(textLeft() + charWidth() * m_perRow + 12) - viewport()->width()));
}

void HexView::ensureVisible()
{
	const qint64 row = m_cursor / m_perRow;
	const int visible = qMax(1, viewport()->height() / rowHeight());
	if (row < verticalScrollBar()->value()) {
		verticalScrollBar()->setValue(int(row));
	} else if (row >= verticalScrollBar()->value() + visible - 1) {
		verticalScrollBar()->setValue(int(row - visible + 2));
	}
}

qint64 HexView::offsetAt(const QPoint &pos, bool *textColumn) const
{
	const qreal x = pos.x() + horizontalScrollBar()->value();
	const qint64 row = verticalScrollBar()->value() + pos.y() / rowHeight();
	int column = 0;
	if (x >= textLeft() - charWidth()) {
		*textColumn = true;
		column = int((x - textLeft()) / charWidth());
	} else {
		*textColumn = false;
		// Each byte takes three characters, with an extra space after every eighth.
		qreal rel = (x - hexLeft()) / charWidth();
		column = int(rel / 3);
		column = int((rel - column / 8) / 3);
	}
	column = qBound(0, column, m_perRow - 1);
	return qBound<qint64>(0, row * m_perRow + column, qMax<qint64>(0, m_bytes.size() - 1));
}

void HexView::paintEvent(QPaintEvent *)
{
	QPainter p(viewport());
	const Theme &t = RYTE_THEME.theme();
	p.fillRect(viewport()->rect(), t.color("editorBackground"));
	p.translate(-horizontalScrollBar()->value(), 0);
	const int h = rowHeight();
	const qreal cw = charWidth();
	const QFontMetrics fm(font());
	const qint64 firstRow = verticalScrollBar()->value();
	const int rows = viewport()->height() / h + 1;
	const QColor text = t.color("editorText");
	const QColor muted = t.color("editorLineNumber");
	const QColor changed = t.color("warning");
	QColor selection = t.color("editorSelection");
	QColor cursorBg = t.color("accent");
	cursorBg.setAlpha(hasFocus() ? 120 : 60);
	QColor otherCursor = cursorBg;
	otherCursor.setAlpha(45);
	const qint64 selA = selectionStart();
	const qint64 selB = selectionEnd();
	const bool hasSelection = m_anchor != m_cursor;
	for (int r = 0; r < rows; ++r) {
		const qint64 row = firstRow + r;
		const qint64 start = row * m_perRow;
		if (start >= m_bytes.size() && !(start == 0 && m_bytes.isEmpty())) {
			break;
		}
		const int y = r * h;
		const int baseline = y + (h + fm.ascent() - fm.descent()) / 2;
		p.setPen(muted);
		p.drawText(QPointF(12, baseline), QStringLiteral("%1").arg(start, 8, 16, QLatin1Char('0')).toUpper());
		for (int c = 0; c < m_perRow; ++c) {
			const qint64 offset = start + c;
			if (offset >= m_bytes.size()) {
				break;
			}
			const uchar byte = uchar(m_bytes.at(offset));
			const qreal hx = hexLeft() + cw * (c * 3 + c / 8);
			const qreal tx = textLeft() + cw * c;
			const bool selected = hasSelection && offset >= selA && offset < selB;
			if (selected) {
				p.fillRect(QRectF(hx - cw * 0.25, y + 1, cw * 2.5, h - 2), selection);
				p.fillRect(QRectF(tx, y + 1, cw, h - 2), selection);
			}
			if (offset == m_cursor) {
				p.fillRect(QRectF(hx - cw * 0.25, y + 1, cw * 2.5, h - 2), m_textColumn ? otherCursor : cursorBg);
				p.fillRect(QRectF(tx, y + 1, cw, h - 2), m_textColumn ? cursorBg : otherCursor);
				if (!m_textColumn && m_lowNibble) {
					p.fillRect(QRectF(hx + cw, y + h - 3, cw, 2), t.color("accent"));
				}
			}
			const bool isChanged = offset < m_saved.size() && m_saved.at(offset) != m_bytes.at(offset);
			p.setPen(isChanged ? changed : byte == 0 ? muted : text);
			p.drawText(QPointF(hx, baseline), QStringLiteral("%1").arg(byte, 2, 16, QLatin1Char('0')).toUpper());
			const QChar ch = byte >= 32 && byte < 127 ? QChar(byte) : QLatin1Char('.');
			p.setPen(isChanged ? changed : (byte >= 32 && byte < 127) ? text : muted);
			p.drawText(QPointF(tx, baseline), QString(ch));
		}
	}
	// Column separators.
	QColor line = muted;
	line.setAlpha(60);
	p.setPen(line);
	p.drawLine(QPointF(hexLeft() - cw, 0), QPointF(hexLeft() - cw, viewport()->height()));
	p.drawLine(QPointF(textLeft() - cw, 0), QPointF(textLeft() - cw, viewport()->height()));
}

void HexView::keyPressEvent(QKeyEvent *event)
{
	const bool shift = event->modifiers() & Qt::ShiftModifier;
	const qint64 page = qint64(qMax(1, viewport()->height() / rowHeight() - 1)) * m_perRow;
	if (event->matches(QKeySequence::Undo)) {
		undo();
		return;
	}
	if (event->matches(QKeySequence::Redo)) {
		redo();
		return;
	}
	if (event->matches(QKeySequence::SelectAll)) {
		m_anchor = 0;
		m_cursor = qMax<qint64>(0, m_bytes.size() - 1);
		viewport()->update();
		emit cursorMoved();
		return;
	}
	if (event->matches(QKeySequence::Copy)) {
		const QByteArray sel = selectedBytes();
		QApplication::clipboard()->setText(m_textColumn ? QString::fromLatin1(sel) : QString::fromLatin1(sel.toHex(' ')).toUpper());
		return;
	}
	if (event->matches(QKeySequence::Paste)) {
		const QString clip = QApplication::clipboard()->text();
		bool ok = false;
		QByteArray data = m_textColumn ? clip.toUtf8() : parseHex(clip, &ok);
		if (!m_textColumn && !ok) {
			data = clip.toUtf8();
		}
		writeBytes(selectionStart(), data);
		setCursor(selectionStart() + data.size());
		return;
	}
	switch (event->key()) {
	case Qt::Key_Left: setCursor(m_cursor - 1, shift); return;
	case Qt::Key_Right: setCursor(m_cursor + 1, shift); return;
	case Qt::Key_Up: setCursor(m_cursor - m_perRow, shift); return;
	case Qt::Key_Down: setCursor(m_cursor + m_perRow, shift); return;
	case Qt::Key_PageUp: setCursor(m_cursor - page, shift); return;
	case Qt::Key_PageDown: setCursor(m_cursor + page, shift); return;
	case Qt::Key_Home:
		setCursor(event->modifiers() & Qt::ControlModifier ? 0 : m_cursor - m_cursor % m_perRow, shift);
		return;
	case Qt::Key_End:
		setCursor(event->modifiers() & Qt::ControlModifier ? m_bytes.size() - 1 : m_cursor - m_cursor % m_perRow + m_perRow - 1, shift);
		return;
	case Qt::Key_Tab:
	case Qt::Key_Backtab:
		m_textColumn = !m_textColumn;
		m_lowNibble = false;
		viewport()->update();
		return;
	default:
		break;
	}
	const QString typed = event->text();
	if (typed.size() == 1 && !(event->modifiers() & (Qt::ControlModifier | Qt::MetaModifier)) && !m_bytes.isEmpty()) {
		const QChar ch = typed.at(0);
		if (m_textColumn && ch.unicode() >= 32 && ch.unicode() < 127) {
			writeBytes(m_cursor, QByteArray(1, char(ch.unicode())));
			setCursor(m_cursor + 1);
			return;
		}
		const int digit = QStringLiteral("0123456789abcdef").indexOf(ch.toLower());
		if (!m_textColumn && digit >= 0) {
			uchar byte = uchar(m_bytes.at(m_cursor));
			byte = m_lowNibble ? uchar((byte & 0xF0) | digit) : uchar((byte & 0x0F) | (digit << 4));
			writeBytes(m_cursor, QByteArray(1, char(byte)));
			if (m_lowNibble) {
				setCursor(m_cursor + 1);
			} else {
				m_lowNibble = true;
				viewport()->update();
			}
			return;
		}
	}
	QAbstractScrollArea::keyPressEvent(event);
}

void HexView::mousePressEvent(QMouseEvent *event)
{
	bool textColumn = false;
	const qint64 offset = offsetAt(event->position().toPoint(), &textColumn);
	m_textColumn = textColumn;
	setCursor(offset, event->modifiers() & Qt::ShiftModifier);
}

void HexView::mouseMoveEvent(QMouseEvent *event)
{
	if (event->buttons() & Qt::LeftButton) {
		bool textColumn = false;
		setCursor(offsetAt(event->position().toPoint(), &textColumn), true);
	}
}

void HexView::resizeEvent(QResizeEvent *event)
{
	QAbstractScrollArea::resizeEvent(event);
	updateScrollBars();
}

void HexView::focusInEvent(QFocusEvent *event)
{
	QAbstractScrollArea::focusInEvent(event);
	viewport()->update();
}

void HexView::focusOutEvent(QFocusEvent *event)
{
	QAbstractScrollArea::focusOutEvent(event);
	viewport()->update();
}

// ---------------------------------------------------------------------------
// HexEditor
// ---------------------------------------------------------------------------

HexEditor::HexEditor(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
{
	setProperty("ryteStudio", QStringLiteral("hack")); // opens in Hackable Studio
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 4);
	layout->setSpacing(6);
	auto *bar = new QHBoxLayout;
	m_find = new QLineEdit(this);
	m_find->setPlaceholderText(tr("Find (Enter: next, Shift+Enter: previous)"));
	m_find->setClearButtonEnabled(true);
	m_findMode = new QComboBox(this);
	m_findMode->addItem(tr("Hex"));
	m_findMode->addItem(tr("Text"));
	auto *go = new QToolButton(this);
	go->setText(tr("Go to Offset…"));
	m_width = new QComboBox(this);
	for (const int n : { 8, 16, 24, 32 }) {
		m_width->addItem(tr("%1 bytes per row").arg(n), n);
	}
	m_width->setCurrentIndex(1);
	m_bigEndian = new QCheckBox(tr("Big endian"), this);
	bar->addWidget(m_find, 1);
	bar->addWidget(m_findMode);
	bar->addWidget(go);
	bar->addWidget(m_width);
	bar->addWidget(m_bigEndian);
	layout->addLayout(bar);

	auto *split = new QSplitter(Qt::Horizontal, this);
	m_view = new HexView(split);
	m_inspector = new QTreeWidget(split);
	m_inspector->setObjectName(QStringLiteral("Table"));
	m_inspector->setColumnCount(2);
	m_inspector->setHeaderLabels({ tr("Type"), tr("Value at the cursor") });
	m_inspector->setRootIsDecorated(false);
	m_inspector->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
	split->addWidget(m_view);
	split->addWidget(m_inspector);
	split->setStretchFactor(0, 3);
	split->setStretchFactor(1, 1);
	layout->addWidget(split, 1);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	layout->addWidget(m_status);

	setFocusProxy(m_view);
	connect(m_view, &HexView::cursorMoved, this, &HexEditor::updateInspector);
	connect(m_view, &HexView::edited, this, [this] {
		if (isModified() != m_wasModified) {
			m_wasModified = isModified();
			emit modificationChanged(m_wasModified);
			emit titleChanged();
		}
	});
	connect(m_bigEndian, &QCheckBox::toggled, this, &HexEditor::updateInspector);
	connect(m_width, &QComboBox::currentIndexChanged, this, [this] { m_view->setBytesPerRow(m_width->currentData().toInt()); });
	connect(go, &QToolButton::clicked, this, &HexEditor::goToOffset);
	connect(m_find, &QLineEdit::returnPressed, this, [this] { find(QApplication::keyboardModifiers() & Qt::ShiftModifier); });
	connect(m_inspector, &QTreeWidget::itemDoubleClicked, this, [](QTreeWidgetItem *item) {
		QApplication::clipboard()->setText(item->text(1));
	});
	reload();
}

QString HexEditor::title() const
{
	return QFileInfo(m_path).fileName() + QStringLiteral(" [hex]") + (isModified() ? QStringLiteral(" ●") : QString());
}

bool HexEditor::isModified() const
{
	return m_view->isModified();
}

void HexEditor::reload()
{
	QFile f(m_path);
	const qint64 limit = 512LL * 1024 * 1024;
	if (QFileInfo(m_path).size() > limit) {
		m_status->setText(tr("The file is larger than 512 MB; only its start is shown and it can't be saved."));
		if (f.open(QIODevice::ReadOnly)) {
			m_view->setBytes(f.read(limit));
		}
		m_view->setReadOnly(true);
		return;
	}
	if (!f.open(QIODevice::ReadOnly)) {
		m_status->setText(tr("Could not read %1").arg(m_path));
		return;
	}
	m_view->setBytes(f.readAll());
	m_view->setReadOnly(!QFileInfo(m_path).isWritable());
	m_wasModified = false;
	emit modificationChanged(false);
	emit titleChanged();
}

bool HexEditor::save()
{
	return saveAs(m_path);
}

bool HexEditor::saveAs(const QString &path)
{
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(m_view->bytes()) != m_view->bytes().size() || !f.commit()) {
		QMessageBox::warning(this, tr("Save"), tr("Could not save %1").arg(path));
		return false;
	}
	m_path = path;
	m_view->markSaved();
	m_wasModified = false;
	emit modificationChanged(false);
	emit titleChanged();
	return true;
}

void HexEditor::showFind()
{
	m_find->setFocus();
	m_find->selectAll();
}

void HexEditor::goToOffset()
{
	bool ok = false;
	const QString text = QInputDialog::getText(this, tr("Go to Offset"), tr("Offset (decimal, or hex with 0x; +n / -n from the cursor)"),
		QLineEdit::Normal, QString(), &ok).trimmed();
	if (!ok || text.isEmpty()) {
		return;
	}
	const bool relative = text.startsWith(QLatin1Char('+')) || text.startsWith(QLatin1Char('-'));
	QString digits = relative ? text.mid(1) : text;
	bool parsed = false;
	qint64 value = digits.startsWith(QLatin1String("0x"), Qt::CaseInsensitive) ? digits.mid(2).toLongLong(&parsed, 16) : digits.toLongLong(&parsed, 10);
	if (!parsed) {
		value = digits.toLongLong(&parsed, 16); // plain hex like "1F00"
	}
	if (!parsed) {
		return;
	}
	if (relative) {
		value = m_view->cursor() + (text.startsWith(QLatin1Char('-')) ? -value : value);
	}
	m_view->setCursor(value);
	m_view->setFocus();
}

void HexEditor::find(bool backwards)
{
	QByteArray needle;
	if (m_findMode->currentIndex() == 0) {
		bool ok = false;
		needle = parseHex(m_find->text(), &ok);
		if (!ok) {
			m_status->setText(tr("Type hex bytes like DE AD BE EF, or switch to Text"));
			return;
		}
	} else {
		needle = m_find->text().toUtf8();
	}
	if (needle.isEmpty()) {
		return;
	}
	const QByteArray &bytes = m_view->bytes();
	qint64 at = backwards ? bytes.lastIndexOf(needle, m_view->cursor() - 1) : bytes.indexOf(needle, m_view->cursor() + 1);
	if (at < 0) {
		at = backwards ? bytes.lastIndexOf(needle) : bytes.indexOf(needle); // wrap around
	}
	if (at < 0) {
		m_status->setText(tr("Not found"));
		return;
	}
	// Select the match: the anchor at its start, the cursor on its last byte.
	m_view->setCursor(at);
	m_view->setCursor(at + needle.size() - 1, true);
	m_status->setText(tr("Found at 0x%1 (%2)").arg(QString::number(at, 16).toUpper()).arg(at));
}

void HexEditor::updateInspector()
{
	const QByteArray &bytes = m_view->bytes();
	const qint64 at = m_view->cursor();
	const bool big = m_bigEndian->isChecked();
	m_inspector->clear();
	const auto add = [this](const QString &type, const QString &value) {
		auto *item = new QTreeWidgetItem(m_inspector);
		item->setText(0, type);
		item->setText(1, value);
	};
	const auto read = [&](int size, bool *ok) {
		QByteArray chunk = bytes.mid(at, size);
		*ok = chunk.size() == size;
		if (*ok && big) {
			std::reverse(chunk.begin(), chunk.end());
		}
		quint64 v = 0;
		std::memcpy(&v, chunk.constData(), size_t(qMin(int(chunk.size()), 8))); // little endian hosts
		return v;
	};
	bool ok = false;
	if (at < bytes.size()) {
		const uchar b = uchar(bytes.at(at));
		add(QStringLiteral("binary"), QStringLiteral("%1").arg(b, 8, 2, QLatin1Char('0')));
		add(QStringLiteral("uint8"), QString::number(b));
		add(QStringLiteral("int8"), QString::number(qint8(b)));
	}
	quint64 v = read(2, &ok);
	if (ok) {
		add(QStringLiteral("uint16"), QString::number(quint16(v)));
		add(QStringLiteral("int16"), QString::number(qint16(v)));
	}
	v = read(4, &ok);
	if (ok) {
		add(QStringLiteral("uint32"), QString::number(quint32(v)));
		add(QStringLiteral("int32"), QString::number(qint32(v)));
		float f = 0;
		const quint32 u = quint32(v);
		std::memcpy(&f, &u, 4);
		add(QStringLiteral("float32"), QString::number(f, 'g', 9));
	}
	v = read(8, &ok);
	if (ok) {
		add(QStringLiteral("uint64"), QString::number(v));
		add(QStringLiteral("int64"), QString::number(qint64(v)));
		double d = 0;
		std::memcpy(&d, &v, 8);
		add(QStringLiteral("float64"), QString::number(d, 'g', 17));
	}
	// The UTF-8 character that starts here.
	const QString utf8 = QString::fromUtf8(bytes.mid(at, 4)).left(1);
	if (!utf8.isEmpty() && utf8.at(0) != QChar::ReplacementCharacter && utf8.at(0).unicode() >= 32) {
		add(QStringLiteral("UTF-8"), QStringLiteral("%1  U+%2").arg(utf8, QStringLiteral("%1").arg(int(utf8.at(0).unicode()), 4, 16, QLatin1Char('0')).toUpper()));
	}
	const qint64 selected = m_view->selectionEnd() - m_view->selectionStart();
	m_status->setText(tr("Offset 0x%1 (%2)  ·  %3 bytes").arg(QString::number(at, 16).toUpper()).arg(at).arg(QLocale().toString(qint64(bytes.size())))
		+ (selected > 1 ? QStringLiteral("  ·  ") + tr("%1 selected").arg(selected) : QString())
		+ QStringLiteral("  ·  ") + tr("Tab switches between hex and text; double-click a value to copy it"));
}
