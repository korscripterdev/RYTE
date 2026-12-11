#include "collab/TextOperation.h"

#include <QJsonValue>

TextOperation &TextOperation::retain(int n)
{
	if (n <= 0) {
		return *this;
	}
	m_base += n;
	m_target += n;
	if (!m_parts.isEmpty() && m_parts.last().kind == Part::Retain) {
		m_parts.last().count += n;
	} else {
		m_parts.append({ Part::Retain, n, {} });
	}
	return *this;
}

TextOperation &TextOperation::insert(const QString &s)
{
	if (s.isEmpty()) {
		return *this;
	}
	m_target += int(s.size());
	// Inserts go before deletes at the same spot, so equal edits always look the same.
	if (!m_parts.isEmpty() && m_parts.last().kind == Part::Insert) {
		m_parts.last().text += s;
	} else if (!m_parts.isEmpty() && m_parts.last().kind == Part::Delete) {
		if (m_parts.size() >= 2 && m_parts.at(m_parts.size() - 2).kind == Part::Insert) {
			m_parts[m_parts.size() - 2].text += s;
		} else {
			m_parts.insert(m_parts.size() - 1, { Part::Insert, 0, s });
		}
	} else {
		m_parts.append({ Part::Insert, 0, s });
	}
	return *this;
}

TextOperation &TextOperation::remove(int n)
{
	if (n <= 0) {
		return *this;
	}
	m_base += n;
	if (!m_parts.isEmpty() && m_parts.last().kind == Part::Delete) {
		m_parts.last().count += n;
	} else {
		m_parts.append({ Part::Delete, n, {} });
	}
	return *this;
}

bool TextOperation::isNoop() const
{
	return m_parts.isEmpty() || (m_parts.size() == 1 && m_parts.first().kind == Part::Retain);
}

std::optional<QString> TextOperation::apply(const QString &text) const
{
	if (text.size() != m_base) {
		return std::nullopt;
	}
	QString out;
	out.reserve(m_target);
	int at = 0;
	for (const Part &p : m_parts) {
		switch (p.kind) {
		case Part::Retain:
			out += QStringView(text).mid(at, p.count);
			at += p.count;
			break;
		case Part::Insert:
			out += p.text;
			break;
		case Part::Delete:
			at += p.count;
			break;
		}
	}
	return out;
}

namespace {

// Walks an operation part by part, splitting parts as the other side needs.
struct Cursor {
	const QList<TextOperation::Part> &parts;
	int index = 0;
	std::optional<TextOperation::Part> current;
	explicit Cursor(const QList<TextOperation::Part> &p) : parts(p) { next(); }
	void next() { current = index < parts.size() ? std::optional(parts.at(index++)) : std::nullopt; }
	int length() const { return current->kind == TextOperation::Part::Insert ? int(current->text.size()) : current->count; }
	// Takes n units off the front of the current part.
	void consume(int n)
	{
		if (n >= length()) {
			next();
		} else if (current->kind == TextOperation::Part::Insert) {
			current->text = current->text.mid(n);
		} else {
			current->count -= n;
		}
	}
};

} // namespace

std::optional<TextOperation> TextOperation::compose(const TextOperation &a, const TextOperation &b)
{
	if (a.targetLength() != b.baseLength()) {
		return std::nullopt;
	}
	TextOperation out;
	Cursor x(a.m_parts), y(b.m_parts);
	while (x.current || y.current) {
		if (x.current && x.current->kind == Part::Delete) {
			out.remove(x.current->count);
			x.next();
			continue;
		}
		if (y.current && y.current->kind == Part::Insert) {
			out.insert(y.current->text);
			y.next();
			continue;
		}
		if (!x.current || !y.current) {
			return std::nullopt; // lengths don't line up
		}
		const int n = qMin(x.length(), y.length());
		if (x.current->kind == Part::Retain && y.current->kind == Part::Retain) {
			out.retain(n);
		} else if (x.current->kind == Part::Insert && y.current->kind == Part::Retain) {
			out.insert(x.current->text.left(n));
		} else if (x.current->kind == Part::Retain && y.current->kind == Part::Delete) {
			out.remove(n);
		}
		// insert then delete: nothing remains
		x.consume(n);
		y.consume(n);
	}
	return out;
}

std::optional<std::pair<TextOperation, TextOperation>> TextOperation::transform(const TextOperation &a, const TextOperation &b)
{
	if (a.baseLength() != b.baseLength()) {
		return std::nullopt;
	}
	TextOperation a2, b2;
	Cursor x(a.m_parts), y(b.m_parts);
	while (x.current || y.current) {
		if (x.current && x.current->kind == Part::Insert) {
			a2.insert(x.current->text);
			b2.retain(int(x.current->text.size()));
			x.next();
			continue;
		}
		if (y.current && y.current->kind == Part::Insert) {
			a2.retain(int(y.current->text.size()));
			b2.insert(y.current->text);
			y.next();
			continue;
		}
		if (!x.current || !y.current) {
			return std::nullopt;
		}
		const int n = qMin(x.length(), y.length());
		const Part::Kind kx = x.current->kind, ky = y.current->kind;
		if (kx == Part::Retain && ky == Part::Retain) {
			a2.retain(n);
			b2.retain(n);
		} else if (kx == Part::Delete && ky == Part::Retain) {
			a2.remove(n);
		} else if (kx == Part::Retain && ky == Part::Delete) {
			b2.remove(n);
		}
		// both delete the same text: neither has to
		x.consume(n);
		y.consume(n);
	}
	return std::make_pair(a2, b2);
}

int TextOperation::transformIndex(int index) const
{
	int at = 0; // position in the base text
	int shift = 0;
	for (const Part &p : m_parts) {
		if (at > index) {
			break;
		}
		switch (p.kind) {
		case Part::Retain:
			at += p.count;
			break;
		case Part::Insert:
			shift += int(p.text.size()); // text inserted at or before the position pushes it on
			break;
		case Part::Delete:
			shift -= qMin(p.count, index - at);
			at += p.count;
			break;
		}
	}
	return index + shift;
}

QJsonArray TextOperation::toJson() const
{
	QJsonArray out;
	for (const Part &p : m_parts) {
		switch (p.kind) {
		case Part::Retain:
			out.append(p.count);
			break;
		case Part::Insert:
			out.append(p.text);
			break;
		case Part::Delete:
			out.append(-p.count);
			break;
		}
	}
	return out;
}

std::optional<TextOperation> TextOperation::fromJson(const QJsonArray &array)
{
	TextOperation op;
	for (const QJsonValue &v : array) {
		if (v.isString()) {
			op.insert(v.toString());
		} else if (v.isDouble() && v.toDouble() == double(v.toInt()) && v.toInt() != 0) {
			const int n = v.toInt();
			n > 0 ? op.retain(n) : op.remove(-n);
		} else {
			return std::nullopt;
		}
	}
	return op;
}

std::optional<TextOperation> OtClient::local(const TextOperation &op)
{
	if (!m_outstanding) {
		m_outstanding = op;
		return op;
	}
	if (!m_buffer) {
		m_buffer = op;
	} else if (auto composed = TextOperation::compose(*m_buffer, op)) {
		m_buffer = *composed;
	}
	return std::nullopt;
}

std::optional<TextOperation> OtClient::ack()
{
	++m_revision;
	m_outstanding = m_buffer;
	m_buffer.reset();
	return m_outstanding;
}

std::optional<TextOperation> OtClient::remote(const TextOperation &op)
{
	++m_revision;
	TextOperation incoming = op;
	if (m_outstanding) {
		auto t = TextOperation::transform(*m_outstanding, incoming);
		if (!t) {
			return std::nullopt;
		}
		m_outstanding = t->first;
		incoming = t->second;
	}
	if (m_buffer) {
		auto t = TextOperation::transform(*m_buffer, incoming);
		if (!t) {
			return std::nullopt;
		}
		m_buffer = t->first;
		incoming = t->second;
	}
	return incoming;
}

int OtClient::transformIndex(int index) const
{
	if (m_outstanding) {
		index = m_outstanding->transformIndex(index);
	}
	if (m_buffer) {
		index = m_buffer->transformIndex(index);
	}
	return index;
}
