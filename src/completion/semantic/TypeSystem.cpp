#include "completion/semantic/TypeSystem.h"

#include <QRegularExpression>

namespace Completion::TypeSystem {

QString normalize(const QString &type)
{
	QString t = type.simplified();
	static const QRegularExpression qualifiers(QStringLiteral("\\b(const|volatile|static|mutable|constexpr|inline|final|readonly|mut|dyn|impl|struct|class|enum|typename)\\b"));
	t.remove(qualifiers);
	t.remove(QLatin1Char('&'));
	t = t.simplified();
	t.replace(QStringLiteral(" <"), QStringLiteral("<"));
	t.replace(QStringLiteral("< "), QStringLiteral("<"));
	t.replace(QStringLiteral(" >"), QStringLiteral(">"));
	t.replace(QStringLiteral(" *"), QStringLiteral("*"));
	return t.trimmed();
}

QString baseName(const QString &type)
{
	QString t = normalize(type);
	while (t.endsWith(QLatin1Char('*')) || t.endsWith(QLatin1Char('?'))) {
		t.chop(1);
	}
	const qsizetype bracket = t.indexOf(QRegularExpression(QStringLiteral("[<\\[]")));
	if (bracket > 0) {
		t = t.left(bracket);
	}
	if (t.endsWith(QLatin1String("[]"))) {
		t.chop(2);
	}
	const qsizetype scope = qMax(t.lastIndexOf(QLatin1String("::")), t.lastIndexOf(QLatin1Char('.')));
	if (scope >= 0) {
		t = t.mid(scope + (t.at(scope) == QLatin1Char(':') ? 2 : 1));
	}
	return t.trimmed();
}

QStringList arguments(const QString &type)
{
	const QString t = normalize(type);
	qsizetype open = t.indexOf(QLatin1Char('<'));
	QChar close = QLatin1Char('>');
	if (open < 0) {
		open = t.indexOf(QLatin1Char('['));
		close = QLatin1Char(']');
	}
	if (open < 0) {
		return {};
	}
	QStringList out;
	int depth = 0;
	QString current;
	for (qsizetype i = open + 1; i < t.size(); ++i) {
		const QChar c = t.at(i);
		if (c == QLatin1Char('<') || c == QLatin1Char('[') || c == QLatin1Char('(')) {
			++depth;
		} else if (c == QLatin1Char('>') || c == QLatin1Char(']') || c == QLatin1Char(')')) {
			if (depth == 0 && c == close) {
				break;
			}
			--depth;
		} else if (c == QLatin1Char(',') && depth == 0) {
			out << current.trimmed();
			current.clear();
			continue;
		}
		current += c;
	}
	if (!current.trimmed().isEmpty()) {
		out << current.trimmed();
	}
	return out;
}

bool isPointer(const QString &type)
{
	const QString t = normalize(type);
	return t.endsWith(QLatin1Char('*')) || baseName(t).contains(QLatin1String("ptr"), Qt::CaseInsensitive);
}

namespace {

const QStringList &sequenceNames()
{
	static const QStringList names { QStringLiteral("vector"), QStringLiteral("list"), QStringLiteral("deque"), QStringLiteral("set"),
		QStringLiteral("unordered_set"), QStringLiteral("multiset"), QStringLiteral("array"), QStringLiteral("span"), QStringLiteral("QList"),
		QStringLiteral("QVector"), QStringLiteral("QSet"), QStringLiteral("QStringList"), QStringLiteral("List"), QStringLiteral("ArrayList"),
		QStringLiteral("LinkedList"), QStringLiteral("Set"), QStringLiteral("HashSet"), QStringLiteral("TreeSet"), QStringLiteral("Collection"),
		QStringLiteral("Iterable"), QStringLiteral("IEnumerable"), QStringLiteral("IList"), QStringLiteral("ICollection"), QStringLiteral("Array"),
		QStringLiteral("ReadonlyArray"), QStringLiteral("Vec"), QStringLiteral("VecDeque"), QStringLiteral("HashSet"), QStringLiteral("BTreeSet"),
		QStringLiteral("tuple"), QStringLiteral("Sequence"), QStringLiteral("Iterator"), QStringLiteral("MutableList"), QStringLiteral("frozenset") };
	return names;
}

const QStringList &mapNames()
{
	static const QStringList names { QStringLiteral("map"), QStringLiteral("unordered_map"), QStringLiteral("multimap"), QStringLiteral("QMap"),
		QStringLiteral("QHash"), QStringLiteral("Map"), QStringLiteral("HashMap"), QStringLiteral("TreeMap"), QStringLiteral("Dictionary"),
		QStringLiteral("IDictionary"), QStringLiteral("dict"), QStringLiteral("Dict"), QStringLiteral("Mapping"), QStringLiteral("BTreeMap"),
		QStringLiteral("Record"), QStringLiteral("MutableMap") };
	return names;
}

} // namespace

QString elementType(const QString &type, const LanguageRules &rules)
{
	const QString t = normalize(type);
	if (t.isEmpty()) {
		return QString();
	}
	if (t.endsWith(QLatin1String("[]"))) {
		return t.left(t.size() - 2).trimmed();
	}
	if (rules.family == Family::Go && t.startsWith(QLatin1String("[]"))) {
		return t.mid(2);
	}
	if (rules.family == Family::Rust && t.startsWith(QLatin1Char('[')) && t.contains(QLatin1Char(';'))) {
		return t.mid(1).section(QLatin1Char(';'), 0, 0).trimmed();
	}
	const QString base = baseName(t);
	if (base == QLatin1String("QStringList")) {
		return QStringLiteral("QString");
	}
	if (base == QLatin1String("string") || base == QLatin1String("String") || base == QLatin1String("QString") || base == QLatin1String("str")) {
		return rules.family == Family::Python || rules.family == Family::Script ? QStringLiteral("str") : QStringLiteral("char");
	}
	const QStringList args = arguments(t);
	if (mapNames().contains(base)) {
		if (rules.family == Family::Python) {
			return args.value(0); // iterating a dict yields keys
		}
		if (args.size() == 2) {
			if (rules.family == Family::Rust) {
				return QStringLiteral("(%1, %2)").arg(args.at(0), args.at(1));
			}
			if (base.startsWith(QLatin1Char('Q'))) {
				return args.at(1); // Qt containers iterate values
			}
			return QStringLiteral("pair<%1, %2>").arg(args.at(0), args.at(1));
		}
		return QString();
	}
	if (sequenceNames().contains(base) || base.endsWith(QLatin1String("List")) || base.endsWith(QLatin1String("Set"))) {
		return args.value(0);
	}
	return QString();
}

bool isContainer(const QString &type, const LanguageRules &rules)
{
	if (isString(type)) {
		return false;
	}
	const QString base = baseName(type);
	return !elementType(type, rules).isEmpty() || sequenceNames().contains(base) || mapNames().contains(base);
}

bool isString(const QString &type)
{
	static const QStringList names { QStringLiteral("string"), QStringLiteral("String"), QStringLiteral("QString"), QStringLiteral("str"),
		QStringLiteral("wstring"), QStringLiteral("string_view"), QStringLiteral("QStringView"), QStringLiteral("&str") };
	const QString t = normalize(type);
	return names.contains(baseName(t)) || t == QLatin1String("char*") || t == QLatin1String("const char*");
}

bool isBoolean(const QString &type)
{
	const QString b = baseName(type);
	return b == QLatin1String("bool") || b == QLatin1String("boolean") || b == QLatin1String("Boolean") || b == QLatin1String("BOOL");
}

bool isNumeric(const QString &type)
{
	static const QRegularExpression numeric(QStringLiteral("^(u?int\\d*_t|u?int|unsigned|signed|short|long|float|double|size_t|ssize_t|qint\\d+|quint\\d+|"
														   "qreal|qsizetype|number|Number|i\\d+|u\\d+|f\\d+|isize|usize|byte|rune|decimal|Int|Long|Float|Double)$"));
	return numeric.match(baseName(normalize(type).remove(QRegularExpression(QStringLiteral("\\b(unsigned|long|short)\\s+"))))).hasMatch();
}

int compatibility(const QString &expected, const QString &actual)
{
	if (expected.isEmpty() || actual.isEmpty()) {
		return 1;
	}
	const QString e = normalize(expected);
	const QString a = normalize(actual);
	if (e == a || baseName(e) == baseName(a)) {
		return 3;
	}
	if (e == QLatin1String("auto") || e == QLatin1String("var") || e == QLatin1String("any") || e == QLatin1String("object") || e == QLatin1String("Object")) {
		return 2;
	}
	if ((isNumeric(e) && isNumeric(a)) || (isString(e) && isString(a))) {
		return 2;
	}
	if (isBoolean(e) && (isNumeric(a) || isPointer(a))) {
		return 2;
	}
	return 0;
}

QString literalType(const QString &expression, const LanguageRules &rules)
{
	const QString e = expression.trimmed();
	if (e.isEmpty()) {
		return QString();
	}
	const bool py = rules.family == Family::Python;
	const bool script = rules.family == Family::Script;
	if (e.startsWith(QLatin1Char('"')) || e.startsWith(QLatin1Char('\'')) || e.startsWith(QLatin1Char('`')) || e.startsWith(QLatin1String("f\""))
		|| e.startsWith(QLatin1String("f'"))) {
		if (py) {
			return QStringLiteral("str");
		}
		if (script) {
			return QStringLiteral("string");
		}
		if (rules.family == Family::Rust) {
			return QStringLiteral("&str");
		}
		if (rules.family == Family::Go) {
			return QStringLiteral("string");
		}
		return rules.id == QLatin1String("c") ? QStringLiteral("const char*") : rules.id == QLatin1String("cpp") ? QStringLiteral("const char*") : QStringLiteral("String");
	}
	static const QRegularExpression integer(QStringLiteral("^-?(0x[0-9a-fA-F_]+|\\d[\\d_']*)(u|l|ul|ll|ull|i32|i64|u32|u64|usize)?$"), QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression real(QStringLiteral("^-?\\d[\\d_]*\\.\\d*([eE][-+]?\\d+)?f?$"));
	if (integer.match(e).hasMatch()) {
		return py ? QStringLiteral("int") : script ? QStringLiteral("number") : rules.family == Family::Rust ? QStringLiteral("i32") : QStringLiteral("int");
	}
	if (real.match(e).hasMatch()) {
		return py ? QStringLiteral("float") : script ? QStringLiteral("number") : rules.family == Family::Rust ? QStringLiteral("f64")
			: e.endsWith(QLatin1Char('f'))																	   ? QStringLiteral("float")
																											   : QStringLiteral("double");
	}
	if (e == QLatin1String("true") || e == QLatin1String("false") || e == QLatin1String("True") || e == QLatin1String("False")) {
		return py ? QStringLiteral("bool") : script ? QStringLiteral("boolean") : QStringLiteral("bool");
	}
	if (e.startsWith(QLatin1Char('[')) && (py || script)) {
		return py ? QStringLiteral("list") : QStringLiteral("Array");
	}
	if (e.startsWith(QLatin1Char('{')) && (py || script)) {
		return py ? QStringLiteral("dict") : QStringLiteral("object");
	}
	static const QRegularExpression makeSmart(QStringLiteral("^(?:std::)?make_(unique|shared)<([^>]+)>"));
	QRegularExpressionMatch m = makeSmart.match(e);
	if (m.hasMatch()) {
		return QStringLiteral("std::%1_ptr<%2>").arg(m.captured(1), m.captured(2));
	}
	static const QRegularExpression newCall(QStringLiteral("^new\\s+([\\w:.<>]+)"));
	m = newCall.match(e);
	if (m.hasMatch()) {
		return rules.hasPointers && rules.id != QLatin1String("php") ? m.captured(1) + QLatin1Char('*') : m.captured(1);
	}
	// Constructor-like calls: Capitalized(…) / Capitalized{…} / Type::new(…) / Type::create(…).
	static const QRegularExpression ctor(QStringLiteral("^([A-Z][\\w]*(?:<[^()]*>)?)\\s*(?:\\(|\\{|::new\\b|::default\\b|::from\\b)"));
	m = ctor.match(e);
	if (m.hasMatch()) {
		return m.captured(1);
	}
	static const QRegularExpression vecMacro(QStringLiteral("^vec!\\s*\\["));
	if (rules.family == Family::Rust && vecMacro.match(e).hasMatch()) {
		return QStringLiteral("Vec<_>");
	}
	if (rules.family == Family::Go) {
		static const QRegularExpression composite(QStringLiteral("^(\\[\\][\\w.*]+|map\\[[^\\]]+\\][\\w.*]+|&?[A-Z]\\w*)\\s*\\{"));
		m = composite.match(e);
		if (m.hasMatch()) {
			return m.captured(1);
		}
		static const QRegularExpression make(QStringLiteral("^make\\(\\s*([^,)]+)"));
		m = make.match(e);
		if (m.hasMatch()) {
			return m.captured(1).trimmed();
		}
	}
	return QString();
}

QString defaultValue(const QString &type, const LanguageRules &rules)
{
	const QString t = normalize(type);
	if (t.isEmpty() || t == QLatin1String("void") || t == QLatin1String("None") || t == QLatin1String("()") || t == QLatin1String("Unit")) {
		return QString();
	}
	if (isBoolean(t)) {
		return rules.family == Family::Python ? QStringLiteral("False") : QStringLiteral("false");
	}
	if (isNumeric(t)) {
		return QStringLiteral("0");
	}
	if (isPointer(t)) {
		return rules.nullLiteral;
	}
	if (isString(t)) {
		if (rules.family == Family::Rust) {
			return baseName(t) == QLatin1String("String") ? QStringLiteral("String::new()") : QStringLiteral("\"\"");
		}
		return QStringLiteral("\"\"");
	}
	const QString base = baseName(t);
	if (rules.family == Family::Rust) {
		if (base == QLatin1String("Option")) {
			return QStringLiteral("None");
		}
		if (base == QLatin1String("Vec")) {
			return QStringLiteral("Vec::new()");
		}
		return QString(); // Result<…> etc. need a real value
	}
	if (rules.family == Family::Go) {
		return t.startsWith(QLatin1Char('*')) || t.startsWith(QLatin1String("[]")) || t.startsWith(QLatin1String("map")) || t == QLatin1String("error")
			? QStringLiteral("nil")
			: QString();
	}
	if (rules.family == Family::Python) {
		return base == QLatin1String("list") || base == QLatin1String("List") ? QStringLiteral("[]")
			: base == QLatin1String("dict") || base == QLatin1String("Dict") ? QStringLiteral("{}")
																			   : QStringLiteral("None");
	}
	if (rules.family == Family::Script) {
		return base == QLatin1String("Array") ? QStringLiteral("[]") : QStringLiteral("null");
	}
	if (rules.family == Family::CLike && (rules.id == QLatin1String("cpp") || rules.id.startsWith(QLatin1String("objective")))) {
		return QStringLiteral("{}"); // value-initialized object
	}
	return rules.nullLiteral;
}

} // namespace Completion::TypeSystem
