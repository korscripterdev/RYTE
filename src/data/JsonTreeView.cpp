#include "data/JsonTreeView.h"

#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QClipboard>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QRegularExpression>
#include <QTextDocument>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <functional>

namespace {

constexpr int kPathRole = Qt::UserRole;      // "$.a[0].b"
constexpr int kDummyRole = Qt::UserRole + 2; // placeholder child until the item is expanded

struct Parser
{
	const QString &s;
	int i = 0;
	int line = 0;
	QString error;

	explicit Parser(const QString &text) : s(text) { }

	void skip()
	{
		while (i < s.size()) {
			const QChar c = s.at(i);
			if (c == QLatin1Char('\n')) {
				++line;
				++i;
			} else if (c.isSpace()) {
				++i;
			} else if (c == QLatin1Char('/') && i + 1 < s.size() && s.at(i + 1) == QLatin1Char('/')) {
				while (i < s.size() && s.at(i) != QLatin1Char('\n')) {
					++i;
				}
			} else if (c == QLatin1Char('/') && i + 1 < s.size() && s.at(i + 1) == QLatin1Char('*')) {
				i += 2;
				while (i + 1 < s.size() && !(s.at(i) == QLatin1Char('*') && s.at(i + 1) == QLatin1Char('/'))) {
					line += s.at(i) == QLatin1Char('\n');
					++i;
				}
				i += 2;
			} else {
				return;
			}
		}
	}

	bool string(QString *out)
	{
		++i; // opening quote
		QString v;
		while (i < s.size()) {
			const QChar c = s.at(i);
			if (c == QLatin1Char('"')) {
				++i;
				*out = v;
				return true;
			}
			if (c == QLatin1Char('\\') && i + 1 < s.size()) {
				const QChar e = s.at(i + 1);
				i += 2;
				switch (e.unicode()) {
				case 'n': v += QLatin1Char('\n'); break;
				case 't': v += QLatin1Char('\t'); break;
				case 'r': v += QLatin1Char('\r'); break;
				case 'b': v += QLatin1Char('\b'); break;
				case 'f': v += QLatin1Char('\f'); break;
				case 'u':
					v += QChar(char16_t(s.mid(i, 4).toUShort(nullptr, 16)));
					i += 4;
					break;
				default: v += e; break;
				}
				continue;
			}
			if (c == QLatin1Char('\n')) {
				error = QCoreApplication::translate("JsonTreeView", "A string is not closed before the end of the line");
				return false;
			}
			v += c;
			++i;
		}
		error = QCoreApplication::translate("JsonTreeView", "A string is not closed");
		return false;
	}

	bool value(JsonNode *node)
	{
		skip();
		if (i >= s.size()) {
			error = QCoreApplication::translate("JsonTreeView", "The text ends where a value should be");
			return false;
		}
		node->start = i;
		node->line = line;
		const QChar c = s.at(i);
		if (c == QLatin1Char('{') || c == QLatin1Char('[')) {
			const bool object = c == QLatin1Char('{');
			node->type = object ? JsonNode::Object : JsonNode::Array;
			const QChar close = object ? QLatin1Char('}') : QLatin1Char(']');
			++i;
			for (;;) {
				skip();
				if (i < s.size() && s.at(i) == close) {
					++i;
					break;
				}
				JsonNode child;
				if (object) {
					if (i >= s.size() || s.at(i) != QLatin1Char('"')) {
						error = QCoreApplication::translate("JsonTreeView", "A member name in quotes is expected");
						return false;
					}
					if (!string(&child.key)) {
						return false;
					}
					skip();
					if (i >= s.size() || s.at(i) != QLatin1Char(':')) {
						error = QCoreApplication::translate("JsonTreeView", "':' is expected after a member name");
						return false;
					}
					++i;
				} else {
					child.key = QString::number(node->children.size());
				}
				if (!value(&child)) {
					return false;
				}
				node->children << child;
				skip();
				if (i < s.size() && s.at(i) == QLatin1Char(',')) {
					++i;
					continue; // a trailing comma before the closer is fine
				}
				if (i < s.size() && s.at(i) == close) {
					++i;
					break;
				}
				error = QCoreApplication::translate("JsonTreeView", "',' or '%1' is expected").arg(close);
				return false;
			}
			node->end = i;
			return true;
		}
		if (c == QLatin1Char('"')) {
			node->type = JsonNode::String;
			if (!string(&node->scalar)) {
				return false;
			}
			node->end = i;
			return true;
		}
		static const QRegularExpression literal(QStringLiteral("\\G(-?(?:0|[1-9]\\d*)(?:\\.\\d+)?(?:[eE][-+]?\\d+)?|true|false|null)"));
		const QRegularExpressionMatch m = literal.match(s, i);
		if (!m.hasMatch()) {
			error = QCoreApplication::translate("JsonTreeView", "Unexpected character '%1'").arg(c);
			return false;
		}
		node->scalar = m.captured(1);
		node->type = node->scalar == QLatin1String("null") ? JsonNode::Null
			: (node->scalar == QLatin1String("true") || node->scalar == QLatin1String("false")) ? JsonNode::Bool : JsonNode::Number;
		i += int(m.capturedLength(1));
		node->end = i;
		return true;
	}
};

QString childPath(const QString &parent, const JsonNode &parentNode, const JsonNode &child)
{
	if (parentNode.type == JsonNode::Array) {
		return parent + QStringLiteral("[%1]").arg(child.key);
	}
	static const QRegularExpression plain(QStringLiteral("^[A-Za-z_$][A-Za-z0-9_$]*$"));
	if (plain.match(child.key).hasMatch()) {
		return parent + QLatin1Char('.') + child.key;
	}
	return parent + QStringLiteral("['%1']").arg(QString(child.key).replace(QLatin1Char('\''), QStringLiteral("\\'")));
}

QString typeName(const JsonNode &n)
{
	switch (n.type) {
	case JsonNode::Object: return QStringLiteral("object");
	case JsonNode::Array: return QStringLiteral("array");
	case JsonNode::String: return QStringLiteral("string");
	case JsonNode::Number: return QStringLiteral("number");
	case JsonNode::Bool: return QStringLiteral("boolean");
	case JsonNode::Null: return QStringLiteral("null");
	}
	return QString();
}

QString jsonQuoted(const QString &text)
{
	const QJsonDocument doc(QJsonArray { text });
	QString json = QString::fromUtf8(doc.toJson(QJsonDocument::Compact));
	return json.mid(1, json.size() - 2); // the string out of ["…"]
}

} // namespace

bool JsonNode::parse(const QString &text, JsonNode *root, QString *error, int *errorPosition)
{
	Parser p(text);
	*root = JsonNode();
	root->key = QStringLiteral("$");
	if (!p.value(root)) {
		*error = p.error;
		*errorPosition = p.i;
		return false;
	}
	p.skip();
	if (p.i < text.size()) {
		*error = QCoreApplication::translate("JsonTreeView", "There is more text after the JSON value");
		*errorPosition = p.i;
		return false;
	}
	return true;
}

JsonTreeView::JsonTreeView(CodeEditorTab *source, QWidget *parent)
	: EditorTab(parent)
	, m_source(source)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 4);
	layout->setSpacing(6);
	auto *bar = new QHBoxLayout;
	m_search = new QLineEdit(this);
	m_search->setPlaceholderText(tr("Find keys and values (Enter: next, Shift+Enter: previous)"));
	m_search->setClearButtonEnabled(true);
	auto *expand = new QToolButton(this);
	expand->setText(tr("Expand All"));
	auto *collapse = new QToolButton(this);
	collapse->setText(tr("Collapse All"));
	bar->addWidget(m_search, 1);
	bar->addWidget(expand);
	bar->addWidget(collapse);
	layout->addLayout(bar);

	m_tree = new QTreeWidget(this);
	m_tree->setColumnCount(3);
	m_tree->setHeaderLabels({ tr("Key"), tr("Value"), tr("Type") });
	m_tree->header()->setSectionResizeMode(0, QHeaderView::Interactive);
	m_tree->header()->resizeSection(0, 260);
	m_tree->header()->resizeSection(1, 360);
	m_tree->setUniformRowHeights(true);
	m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
	layout->addWidget(m_tree, 1);
	m_info = new QLabel(this);
	m_info->setObjectName(QStringLiteral("Muted"));
	m_info->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(m_info);

	connect(m_tree, &QTreeWidget::itemExpanded, this, &JsonTreeView::addChildren);
	connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
		if (item && m_valid) {
			m_info->setText(item->data(0, kPathRole).toString());
		}
	});
	connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item, int column) {
		if (column == 1) {
			editValue(item);
		}
	});
	connect(m_search, &QLineEdit::textChanged, this, [this] {
		m_matches.clear();
		m_matchIndex = -1;
	});
	connect(m_search, &QLineEdit::returnPressed, this, [this] { findNext(QApplication::keyboardModifiers() & Qt::ShiftModifier); });
	connect(expand, &QToolButton::clicked, this, [this] {
		// Every level, but not huge documents (lazy items fill as they open).
		if (m_tree->topLevelItemCount() > 0) {
			int budget = 20000;
			QList<QTreeWidgetItem *> queue { m_tree->topLevelItem(0) };
			while (!queue.isEmpty() && budget-- > 0) {
				QTreeWidgetItem *item = queue.takeFirst();
				item->setExpanded(true);
				for (int i = 0; i < item->childCount(); ++i) {
					queue << item->child(i);
				}
			}
		}
	});
	connect(collapse, &QToolButton::clicked, this, [this] {
		m_tree->collapseAll();
		if (m_tree->topLevelItemCount() > 0) {
			m_tree->topLevelItem(0)->setExpanded(true);
		}
	});
	connect(m_tree, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		QTreeWidgetItem *item = m_tree->itemAt(pos);
		if (!item || !m_valid) {
			return;
		}
		const JsonNode *node = nodeAt(item->data(0, kPathRole).toString());
		if (!node) {
			return;
		}
		const JsonNode n = *node;
		const QString path = item->data(0, kPathRole).toString();
		QMenu menu(this);
		menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy Path"), this, [path] { QApplication::clipboard()->setText(path); });
		menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy Value"), this, [this, n] {
			QApplication::clipboard()->setText(n.type == JsonNode::String ? n.scalar : m_source ? m_source->editor()->toPlainText().mid(n.start, n.end - n.start) : QString());
		});
		menu.addAction(tr("Copy Key"), this, [n] { QApplication::clipboard()->setText(n.key); });
		if (n.type != JsonNode::Object && n.type != JsonNode::Array) {
			menu.addAction(tr("Edit Value…"), this, [this, item] { editValue(item); });
		}
		menu.addAction(RYTE_THEME.icon(QStringLiteral("file-code")), tr("Show in the Source"), this, [this, n] {
			if (m_source) {
				emit showLineRequested(m_source, n.line);
			}
		});
		menu.exec(m_tree->viewport()->mapToGlobal(pos));
	});

	m_timer.setSingleShot(true);
	m_timer.setInterval(350);
	connect(&m_timer, &QTimer::timeout, this, &JsonTreeView::reparse);
	connect(source->editor()->document(), &QTextDocument::contentsChanged, this, [this] {
		if (!m_editing) {
			m_timer.start();
		}
	});
	reparse();
}

QString JsonTreeView::title() const
{
	return tr("Tree %1").arg(m_source ? QFileInfo(m_source->filePath()).fileName() : QString());
}

QString JsonTreeView::valueText(const JsonNode &node) const
{
	switch (node.type) {
	case JsonNode::Object:
		return tr("{%n member(s)}", nullptr, int(node.children.size()));
	case JsonNode::Array:
		return tr("[%n item(s)]", nullptr, int(node.children.size()));
	case JsonNode::String:
		return QLatin1Char('"') + QString(node.scalar).replace(QLatin1Char('\n'), QStringLiteral("\\n")).left(500) + QLatin1Char('"');
	default:
		return node.scalar;
	}
}

void JsonTreeView::fill(QTreeWidgetItem *item, const JsonNode &node, const QString &path)
{
	const Theme &t = RYTE_THEME.theme();
	item->setText(0, node.key);
	item->setText(1, valueText(node));
	item->setText(2, typeName(node));
	item->setData(0, kPathRole, path);
	const char *color = node.type == JsonNode::String ? "syntaxString" : node.type == JsonNode::Number ? "syntaxNumber"
		: (node.type == JsonNode::Bool || node.type == JsonNode::Null) ? "syntaxKeyword" : "textMuted";
	item->setForeground(1, t.color(QString::fromLatin1(color)));
	item->setForeground(2, t.color("textMuted"));
	if (!node.children.isEmpty()) {
		auto *dummy = new QTreeWidgetItem(item);
		dummy->setData(0, kDummyRole, true);
	}
}

const JsonNode *JsonTreeView::nodeAt(const QString &path) const
{
	// Paths are made by childPath(), so walking the same steps finds the node again.
	if (path == QLatin1String("$")) {
		return &m_root;
	}
	const JsonNode *node = &m_root;
	QString walked = QStringLiteral("$");
	while (walked != path) {
		const JsonNode *next = nullptr;
		for (const JsonNode &child : node->children) {
			const QString p = childPath(walked, *node, child);
			if (path == p || path.startsWith(p + QLatin1Char('.')) || path.startsWith(p + QLatin1Char('['))) {
				next = &child;
				walked = p;
				break;
			}
		}
		if (!next) {
			return nullptr;
		}
		node = next;
	}
	return node;
}

void JsonTreeView::addChildren(QTreeWidgetItem *item)
{
	if (item->childCount() != 1 || !item->child(0)->data(0, kDummyRole).toBool()) {
		return;
	}
	delete item->takeChild(0);
	const QString path = item->data(0, kPathRole).toString();
	const JsonNode *node = nodeAt(path);
	if (!node) {
		return;
	}
	QList<QTreeWidgetItem *> items;
	for (const JsonNode &child : node->children) {
		auto *c = new QTreeWidgetItem;
		fill(c, child, childPath(path, *node, child));
		items << c;
	}
	item->addChildren(items);
}

void JsonTreeView::reparse()
{
	if (!m_source) {
		return;
	}
	// Remember what was open, to open it again.
	QStringList expanded;
	QString current = m_tree->currentItem() ? m_tree->currentItem()->data(0, kPathRole).toString() : QString();
	for (QTreeWidgetItemIterator it(m_tree); *it; ++it) {
		if ((*it)->isExpanded()) {
			expanded << (*it)->data(0, kPathRole).toString();
		}
	}
	const QString text = m_source->editor()->toPlainText();
	QString error;
	int position = 0;
	JsonNode root;
	if (!JsonNode::parse(text, &root, &error, &position)) {
		// Keep showing the last good tree while the text is being edited.
		const int line = int(text.left(position).count(QLatin1Char('\n'))) + 1;
		m_info->setText(tr("Not valid JSON at line %1: %2. The tree shows the last valid version.").arg(line).arg(error));
		m_info->setStyleSheet(QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("warning").name()));
		m_valid = false; // positions no longer match the text: no edits until it parses again
		return;
	}
	m_info->setStyleSheet(QString());
	m_valid = true;
	m_root = root;
	m_info->setText(tr("%1 · %2").arg(typeName(m_root), valueText(m_root)));
	m_tree->clear();
	auto *top = new QTreeWidgetItem(m_tree);
	fill(top, m_root, QStringLiteral("$"));
	top->setText(0, QStringLiteral("$"));
	top->setExpanded(true);
	if (expanded.isEmpty()) {
		// First look: two levels open when they're small.
		for (int i = 0; i < top->childCount() && i < 50; ++i) {
			if (top->childCount() <= 30) {
				top->child(i)->setExpanded(true);
			}
		}
	}
	for (const QString &path : std::as_const(expanded)) {
		reveal(path);
		for (QTreeWidgetItemIterator it(m_tree); *it; ++it) {
			if ((*it)->data(0, kPathRole).toString() == path) {
				(*it)->setExpanded(true);
				break;
			}
		}
	}
	if (!current.isEmpty()) {
		reveal(current);
	}
}

void JsonTreeView::reveal(const QString &path)
{
	QTreeWidgetItem *item = m_tree->topLevelItem(0);
	while (item && item->data(0, kPathRole).toString() != path) {
		item->setExpanded(true);
		addChildren(item);
		QTreeWidgetItem *next = nullptr;
		for (int i = 0; i < item->childCount(); ++i) {
			const QString p = item->child(i)->data(0, kPathRole).toString();
			if (p == path || path.startsWith(p + QLatin1Char('.')) || path.startsWith(p + QLatin1Char('['))) {
				next = item->child(i);
				break;
			}
		}
		item = next;
	}
	if (item) {
		m_tree->setCurrentItem(item);
		m_tree->scrollToItem(item, QAbstractItemView::PositionAtCenter);
	}
}

void JsonTreeView::findNext(bool backwards)
{
	const QString term = m_search->text().trimmed();
	if (term.isEmpty() || !m_valid) {
		return;
	}
	if (m_matches.isEmpty()) {
		// Every key and value that contains the text, in document order.
		std::function<void(const JsonNode &, const QString &)> walk = [&](const JsonNode &node, const QString &path) {
			if (m_matches.size() >= 5000) {
				return;
			}
			if (path != QLatin1String("$") && (node.key.contains(term, Qt::CaseInsensitive) || node.scalar.contains(term, Qt::CaseInsensitive))) {
				m_matches << path;
			}
			for (const JsonNode &child : node.children) {
				walk(child, childPath(path, node, child));
			}
		};
		walk(m_root, QStringLiteral("$"));
		m_matchIndex = backwards ? int(m_matches.size()) : -1;
	}
	if (m_matches.isEmpty()) {
		m_info->setText(tr("No key or value contains \"%1\"").arg(term));
		return;
	}
	m_matchIndex = (m_matchIndex + (backwards ? -1 : 1) + int(m_matches.size())) % int(m_matches.size());
	reveal(m_matches.at(m_matchIndex));
	m_info->setText(QStringLiteral("%1 / %2  ·  %3").arg(m_matchIndex + 1).arg(m_matches.size()).arg(m_matches.at(m_matchIndex)));
}

void JsonTreeView::editValue(QTreeWidgetItem *item)
{
	if (!m_source || m_source->editor()->isReadOnly() || !m_valid) {
		return;
	}
	const JsonNode *node = nodeAt(item->data(0, kPathRole).toString());
	if (!node || node->type == JsonNode::Object || node->type == JsonNode::Array) {
		return;
	}
	const JsonNode n = *node;
	bool ok = false;
	const QString initial = n.type == JsonNode::String ? n.scalar : n.scalar;
	const QString value = QInputDialog::getText(this, tr("Edit Value"),
		tr("New value for %1 (numbers, true, false and null stay as they are; anything else becomes a string)").arg(item->data(0, kPathRole).toString()),
		QLineEdit::Normal, initial, &ok);
	if (!ok) {
		return;
	}
	static const QRegularExpression literal(QStringLiteral("^(-?(?:0|[1-9]\\d*)(?:\\.\\d+)?(?:[eE][-+]?\\d+)?|true|false|null)$"));
	// A string stays a string even when it now looks like a number.
	const QString json = n.type != JsonNode::String && literal.match(value.trimmed()).hasMatch() ? value.trimmed() : jsonQuoted(value);
	QTextCursor c(m_source->editor()->document());
	m_editing = true;
	c.setPosition(n.start);
	c.setPosition(n.end, QTextCursor::KeepAnchor);
	c.insertText(json);
	m_editing = false;
	reparse();
}
