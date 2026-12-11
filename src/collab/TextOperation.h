#pragma once

#include <QJsonArray>
#include <QList>
#include <QString>

#include <optional>
#include <utility>

// An edit to a whole text as a walk over it: keep n characters, insert a string, delete n
// characters (the operational-transformation model of ot.js / Google Wave). Two edits made at
// the same time to the same text can be transformed so that applying them in either order gives
// the same result; that is what keeps every copy of a shared document identical.
// Lengths count UTF-16 code units, like QString and QTextDocument positions.
class TextOperation
{
public:
	struct Part {
		enum Kind { Retain, Insert, Delete } kind;
		int count = 0;   // Retain / Delete
		QString text;    // Insert
		bool operator==(const Part &o) const { return kind == o.kind && count == o.count && text == o.text; }
	};

	TextOperation &retain(int n);
	TextOperation &insert(const QString &s);
	TextOperation &remove(int n);

	int baseLength() const { return m_base; }
	int targetLength() const { return m_target; }
	bool isNoop() const;
	const QList<Part> &parts() const { return m_parts; }
	bool operator==(const TextOperation &o) const { return m_parts == o.m_parts && m_base == o.m_base; }

	// nullopt when the text's length doesn't match baseLength().
	std::optional<QString> apply(const QString &text) const;
	// a then b as one operation; nullopt when a's result isn't b's base.
	static std::optional<TextOperation> compose(const TextOperation &a, const TextOperation &b);
	// (a', b') with b'(a(s)) == a'(b(s)); nullopt when a and b don't share a base.
	// Two inserts at the same spot: a's goes first. Both the client and the server pass the
	// client's operation as a, so every copy breaks the tie the same way.
	static std::optional<std::pair<TextOperation, TextOperation>> transform(const TextOperation &a, const TextOperation &b);
	// Where a position (a cursor) ends up after the operation.
	int transformIndex(int index) const;

	// [n, "text", -n, …]: retain, insert, delete.
	QJsonArray toJson() const;
	static std::optional<TextOperation> fromJson(const QJsonArray &array);

private:
	QList<Part> m_parts;
	int m_base = 0;
	int m_target = 0;
};

// One copy of a shared document that is not the authoritative one: its own edits go to the
// server one at a time (waiting for each acknowledgement, the rest buffered), and the server's
// edits are transformed past the ones still in flight.
class OtClient
{
public:
	explicit OtClient(int revision = 0) : m_revision(revision) { }
	int revision() const { return m_revision; }
	bool hasPending() const { return m_outstanding.has_value(); }
	// A local edit; returns the operation to send now (with revision()), if any.
	std::optional<TextOperation> local(const TextOperation &op);
	// The server confirmed the operation in flight; returns the next one to send, if any.
	std::optional<TextOperation> ack();
	// An operation from the server (someone else's); returns what to apply to the local text.
	std::optional<TextOperation> remote(const TextOperation &op);
	// Transforms a remote cursor position past the local edits the server hasn't seen.
	int transformIndex(int index) const;

private:
	int m_revision;
	std::optional<TextOperation> m_outstanding;
	std::optional<TextOperation> m_buffer;
};
