#include "reverse/MemoryScan.h"
#include <QtEndian>
#include <cmath>
#include <cstring>
#include <limits>

namespace MemoryScan {
namespace {
template<class T> QByteArray integer(T value)
{
	QByteArray out(sizeof(T), '\0'); qToLittleEndian(value, out.data()); return out;
}
template<class T, class Bits> QByteArray floating(T value)
{
	Bits bits; std::memcpy(&bits, &value, sizeof(T)); return integer(bits);
}
template<class T, class Bits> T floatingAt(const QByteArray &bytes)
{
	const Bits bits = qFromLittleEndian<Bits>(bytes.constData());
	T value; std::memcpy(&value, &bits, sizeof(T)); return value;
}
template<class T> bool compare(Compare how, T before, T after, T target)
{
	switch (how) {
	case Compare::Exact: return after == target;
	case Compare::Increased: return after > before;
	case Compare::Decreased: return after < before;
	case Compare::Changed: return after != before;
	case Compare::Unchanged: return after == before;
	}
	return false;
}
}
int size(Type type) { return type == Type::I64 || type == Type::F64 ? 8 : 4; }
QByteArray encode(Type type, double value)
{
	if (!std::isfinite(value)) return {};
	switch (type) {
	case Type::I32:
		if (value < std::numeric_limits<qint32>::min() || value > std::numeric_limits<qint32>::max() || std::trunc(value) != value) return {};
		return integer(qint32(value));
	case Type::I64:
		if (value < -std::ldexp(1.0,63) || value >= std::ldexp(1.0,63) || std::trunc(value) != value) return {};
		return integer(qint64(value));
	case Type::F32: return std::abs(value) <= std::numeric_limits<float>::max() ? floating<float,quint32>(float(value)) : QByteArray();
	case Type::F64: return floating<double,quint64>(value);
	}
	return {};
}
QByteArray parse(Type type, const QString &text)
{
	bool ok = false;
	if (type == Type::I32 || type == Type::I64) {
		const auto value = text.trimmed().toLongLong(&ok, 10);
		if (!ok) return {};
		if (type == Type::I64) return integer(value);
		if (value < std::numeric_limits<qint32>::min() || value > std::numeric_limits<qint32>::max()) return {};
		return integer(qint32(value));
	}
	const double value = text.trimmed().toDouble(&ok);
	return ok ? encode(type, value) : QByteArray();
}
double valueAt(const QByteArray &buf, int offset, Type type)
{
	if (offset < 0 || offset > buf.size() - size(type)) return 0;
	const auto bytes = buf.mid(offset, size(type));
	switch (type) {
	case Type::I32: return qFromLittleEndian<qint32>(bytes.constData());
	case Type::I64: return double(qFromLittleEndian<qint64>(bytes.constData()));
	case Type::F32: return floatingAt<float,quint32>(bytes);
	case Type::F64: return floatingAt<double,quint64>(bytes);
	}
	return 0;
}
QString format(Type type, const QByteArray &bytes)
{
	if (bytes.size() != size(type)) return {};
	if (type == Type::I32) return QString::number(qFromLittleEndian<qint32>(bytes.constData()));
	if (type == Type::I64) return QString::number(qFromLittleEndian<qint64>(bytes.constData()));
	return QString::number(valueAt(bytes, 0, type), 'g', type == Type::F32 ? 9 : 17);
}
QList<quint64> first(quint64 base, const QByteArray &buf, Type type, const QByteArray &target)
{
	QList<quint64> hits;
	const int n = size(type);
	if (target.size() != n) return hits;
	for (qsizetype off = (n - base % n) % n; off <= buf.size() - n; off += n) {
		if (quint64(off) > std::numeric_limits<quint64>::max() - base) break;
		const auto value = buf.mid(off, n);
		if (keep(Compare::Exact, type, value, value, target)) hits.append(base + quint64(off));
	}
	return hits;
}
QList<quint64> first(quint64 base, const QByteArray &buf, Type type, double target) { return first(base, buf, type, encode(type, target)); }
bool keep(Compare how, double oldValue, double newValue, double target) { return compare(how, oldValue, newValue, target); }
bool keep(Compare how, Type type, const QByteArray &before, const QByteArray &after, const QByteArray &target)
{
	if (before.size() != size(type) || after.size() != size(type) || (how == Compare::Exact && target.size() != size(type))) return false;
	const auto needle = target.size() == size(type) ? target : before;
	if (type == Type::I64) return compare(how, qFromLittleEndian<qint64>(before.constData()), qFromLittleEndian<qint64>(after.constData()), qFromLittleEndian<qint64>(needle.constData()));
	if (type == Type::I32) return compare(how, qFromLittleEndian<qint32>(before.constData()), qFromLittleEndian<qint32>(after.constData()), qFromLittleEndian<qint32>(needle.constData()));
	const double a = valueAt(before,0,type), b = valueAt(after,0,type);
	if (std::isnan(a) && std::isnan(b) && (how == Compare::Changed || how == Compare::Unchanged)) return how == Compare::Unchanged ? before == after : before != after;
	return compare(how, a, b, valueAt(needle,0,type));
}
}
