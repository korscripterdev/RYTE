// Members of common standard library types, so "items." completes without a project index or a
// language server. Each entry is "name:type" for fields or "name(params):type" for methods; "T" is
// the element type, "@self" the receiver's own type.
#include "completion/semantic/TypeResolver.h"

#include <QHash>

namespace Completion {

namespace {

using Table = QHash<QString, QStringList>;

Table cppTable()
{
	const QStringList sequence { QStringLiteral("size():size_t"), QStringLiteral("empty():bool"), QStringLiteral("clear():void"),
		QStringLiteral("push_back(const T &value):void"), QStringLiteral("emplace_back(Args &&...args):T"), QStringLiteral("pop_back():void"),
		QStringLiteral("front():T"), QStringLiteral("back():T"), QStringLiteral("at(size_t index):T"), QStringLiteral("begin():iterator"),
		QStringLiteral("end():iterator"), QStringLiteral("insert(iterator pos, const T &value):iterator"), QStringLiteral("erase(iterator pos):iterator"),
		QStringLiteral("reserve(size_t n):void"), QStringLiteral("resize(size_t n):void"), QStringLiteral("data():T *") };
	const QStringList map { QStringLiteral("size():size_t"), QStringLiteral("empty():bool"), QStringLiteral("clear():void"),
		QStringLiteral("find(const Key &key):iterator"), QStringLiteral("count(const Key &key):size_t"), QStringLiteral("contains(const Key &key):bool"),
		QStringLiteral("insert(const value_type &value):pair"), QStringLiteral("emplace(Args &&...args):pair"), QStringLiteral("erase(const Key &key):size_t"),
		QStringLiteral("at(const Key &key):T"), QStringLiteral("begin():iterator"), QStringLiteral("end():iterator") };
	const QStringList string { QStringLiteral("size():size_t"), QStringLiteral("length():size_t"), QStringLiteral("empty():bool"),
		QStringLiteral("c_str():const char *"), QStringLiteral("substr(size_t pos, size_t count):string"), QStringLiteral("find(const string &s):size_t"),
		QStringLiteral("append(const string &s):string"), QStringLiteral("push_back(char c):void"), QStringLiteral("clear():void"),
		QStringLiteral("starts_with(const string &s):bool"), QStringLiteral("ends_with(const string &s):bool"), QStringLiteral("data():char *") };
	const QStringList qlist { QStringLiteral("size():qsizetype"), QStringLiteral("isEmpty():bool"), QStringLiteral("count():qsizetype"),
		QStringLiteral("append(const T &value):void"), QStringLiteral("prepend(const T &value):void"), QStringLiteral("at(qsizetype i):T"),
		QStringLiteral("first():T"), QStringLiteral("last():T"), QStringLiteral("contains(const T &value):bool"), QStringLiteral("indexOf(const T &value):qsizetype"),
		QStringLiteral("removeAt(qsizetype i):void"), QStringLiteral("takeFirst():T"), QStringLiteral("takeLast():T"), QStringLiteral("clear():void"),
		QStringLiteral("value(qsizetype i):T"), QStringLiteral("mid(qsizetype pos, qsizetype length):@self") };
	const QStringList qstring { QStringLiteral("size():qsizetype"), QStringLiteral("isEmpty():bool"), QStringLiteral("trimmed():QString"),
		QStringLiteral("toLower():QString"), QStringLiteral("toUpper():QString"), QStringLiteral("split(QChar sep):QStringList"),
		QStringLiteral("contains(const QString &s):bool"), QStringLiteral("startsWith(const QString &s):bool"), QStringLiteral("endsWith(const QString &s):bool"),
		QStringLiteral("mid(qsizetype pos, qsizetype n):QString"), QStringLiteral("left(qsizetype n):QString"), QStringLiteral("right(qsizetype n):QString"),
		QStringLiteral("arg(const QString &a):QString"), QStringLiteral("toInt(bool *ok):int"), QStringLiteral("indexOf(const QString &s):qsizetype"),
		QStringLiteral("replace(const QString &before, const QString &after):QString"), QStringLiteral("toUtf8():QByteArray") };
	Table t;
	for (const char *n : { "vector", "deque", "list", "array", "span" }) {
		t.insert(QString::fromLatin1(n), sequence);
	}
	for (const char *n : { "map", "unordered_map", "set", "unordered_set", "multimap" }) {
		t.insert(QString::fromLatin1(n), map);
	}
	t.insert(QStringLiteral("string"), string);
	t.insert(QStringLiteral("string_view"), string);
	t.insert(QStringLiteral("QList"), qlist);
	t.insert(QStringLiteral("QVector"), qlist);
	t.insert(QStringLiteral("QStringList"), qlist + QStringList { QStringLiteral("join(const QString &sep):QString") });
	t.insert(QStringLiteral("QString"), qstring);
	t.insert(QStringLiteral("unique_ptr"), { QStringLiteral("get():T *"), QStringLiteral("reset():void"), QStringLiteral("release():T *") });
	t.insert(QStringLiteral("shared_ptr"), { QStringLiteral("get():T *"), QStringLiteral("reset():void"), QStringLiteral("use_count():long") });
	t.insert(QStringLiteral("optional"), { QStringLiteral("has_value():bool"), QStringLiteral("value():T"), QStringLiteral("value_or(T fallback):T"),
										   QStringLiteral("reset():void") });
	t.insert(QStringLiteral("pair"), { QStringLiteral("first:T"), QStringLiteral("second:T") });
	return t;
}

Table pythonTable()
{
	Table t;
	t.insert(QStringLiteral("list"), { QStringLiteral("append(item):None"), QStringLiteral("extend(items):None"), QStringLiteral("insert(index, item):None"),
										 QStringLiteral("pop(index=-1):T"), QStringLiteral("remove(item):None"), QStringLiteral("index(item):int"),
										 QStringLiteral("count(item):int"), QStringLiteral("sort(key=None, reverse=False):None"), QStringLiteral("reverse():None"),
										 QStringLiteral("clear():None"), QStringLiteral("copy():@self") });
	t.insert(QStringLiteral("dict"), { QStringLiteral("get(key, default=None):T"), QStringLiteral("items():list"), QStringLiteral("keys():list"),
										 QStringLiteral("values():list"), QStringLiteral("pop(key, default=None):T"), QStringLiteral("setdefault(key, default=None):T"),
										 QStringLiteral("update(other):None"), QStringLiteral("clear():None"), QStringLiteral("copy():@self") });
	t.insert(QStringLiteral("set"), { QStringLiteral("add(item):None"), QStringLiteral("discard(item):None"), QStringLiteral("remove(item):None"),
										QStringLiteral("union(other):@self"), QStringLiteral("intersection(other):@self"), QStringLiteral("clear():None") });
	t.insert(QStringLiteral("str"), { QStringLiteral("strip():str"), QStringLiteral("lower():str"), QStringLiteral("upper():str"), QStringLiteral("split(sep=None):list[str]"),
										QStringLiteral("join(items):str"), QStringLiteral("replace(old, new):str"), QStringLiteral("startswith(prefix):bool"),
										QStringLiteral("endswith(suffix):bool"), QStringLiteral("find(sub):int"), QStringLiteral("format(*args, **kwargs):str"),
										QStringLiteral("encode(encoding='utf-8'):bytes"), QStringLiteral("splitlines():list[str]") });
	t.insert(QStringLiteral("List"), t.value(QStringLiteral("list")));
	t.insert(QStringLiteral("Dict"), t.value(QStringLiteral("dict")));
	return t;
}

Table scriptTable()
{
	Table t;
	t.insert(QStringLiteral("Array"), { QStringLiteral("length:number"), QStringLiteral("push(...items):number"), QStringLiteral("pop():T"), QStringLiteral("shift():T"),
										  QStringLiteral("map(callback):Array"), QStringLiteral("filter(callback):@self"), QStringLiteral("find(callback):T"),
										  QStringLiteral("forEach(callback):void"), QStringLiteral("reduce(callback, initial)"), QStringLiteral("includes(value):boolean"),
										  QStringLiteral("indexOf(value):number"), QStringLiteral("slice(start, end):@self"), QStringLiteral("splice(start, count):@self"),
										  QStringLiteral("join(separator):string"), QStringLiteral("some(callback):boolean"), QStringLiteral("every(callback):boolean"),
										  QStringLiteral("sort(compare):@self") });
	t.insert(QStringLiteral("string"), { QStringLiteral("length:number"), QStringLiteral("trim():string"), QStringLiteral("toLowerCase():string"),
										   QStringLiteral("toUpperCase():string"), QStringLiteral("split(separator):string[]"), QStringLiteral("includes(text):boolean"),
										   QStringLiteral("startsWith(text):boolean"), QStringLiteral("endsWith(text):boolean"), QStringLiteral("replace(pattern, value):string"),
										   QStringLiteral("slice(start, end):string"), QStringLiteral("indexOf(text):number"), QStringLiteral("padStart(length, fill):string") });
	t.insert(QStringLiteral("Map"), { QStringLiteral("size:number"), QStringLiteral("get(key):T"), QStringLiteral("set(key, value):@self"), QStringLiteral("has(key):boolean"),
										QStringLiteral("delete(key):boolean"), QStringLiteral("clear():void"), QStringLiteral("keys()"), QStringLiteral("values()"),
										QStringLiteral("entries()"), QStringLiteral("forEach(callback):void") });
	t.insert(QStringLiteral("Set"), { QStringLiteral("size:number"), QStringLiteral("add(value):@self"), QStringLiteral("has(value):boolean"),
										QStringLiteral("delete(value):boolean"), QStringLiteral("clear():void"), QStringLiteral("forEach(callback):void") });
	t.insert(QStringLiteral("Promise"), { QStringLiteral("then(onFulfilled):Promise"), QStringLiteral("catch(onRejected):Promise"), QStringLiteral("finally(callback):Promise") });
	return t;
}

Table rustTable()
{
	Table t;
	t.insert(QStringLiteral("Vec"), { QStringLiteral("len():usize"), QStringLiteral("is_empty():bool"), QStringLiteral("push(value: T)"), QStringLiteral("pop():Option<T>"),
										QStringLiteral("iter():Iter<T>"), QStringLiteral("iter_mut():IterMut<T>"), QStringLiteral("clear()"), QStringLiteral("contains(x: &T):bool"),
										QStringLiteral("insert(index: usize, element: T)"), QStringLiteral("remove(index: usize):T"), QStringLiteral("first():Option<T>"),
										QStringLiteral("last():Option<T>"), QStringLiteral("sort()"), QStringLiteral("extend(iter)"), QStringLiteral("retain(f)") });
	t.insert(QStringLiteral("String"), { QStringLiteral("len():usize"), QStringLiteral("is_empty():bool"), QStringLiteral("push_str(s: &str)"), QStringLiteral("push(c: char)"),
										   QStringLiteral("as_str():&str"), QStringLiteral("trim():&str"), QStringLiteral("to_lowercase():String"),
										   QStringLiteral("to_uppercase():String"), QStringLiteral("contains(pat):bool"), QStringLiteral("starts_with(pat):bool"),
										   QStringLiteral("split(pat)"), QStringLiteral("chars()"), QStringLiteral("clone():String") });
	t.insert(QStringLiteral("Option"), { QStringLiteral("is_some():bool"), QStringLiteral("is_none():bool"), QStringLiteral("unwrap():T"), QStringLiteral("expect(msg: &str):T"),
										   QStringLiteral("unwrap_or(default: T):T"), QStringLiteral("map(f)"), QStringLiteral("and_then(f)"), QStringLiteral("ok_or(err)"),
										   QStringLiteral("take():@self"), QStringLiteral("as_ref():@self") });
	t.insert(QStringLiteral("Result"), { QStringLiteral("is_ok():bool"), QStringLiteral("is_err():bool"), QStringLiteral("unwrap():T"), QStringLiteral("expect(msg: &str):T"),
										   QStringLiteral("unwrap_or(default: T):T"), QStringLiteral("map(f)"), QStringLiteral("map_err(f)"), QStringLiteral("ok()"),
										   QStringLiteral("and_then(f)") });
	t.insert(QStringLiteral("HashMap"), { QStringLiteral("len():usize"), QStringLiteral("is_empty():bool"), QStringLiteral("insert(k: K, v: V):Option<V>"),
											QStringLiteral("get(k: &K):Option<V>"), QStringLiteral("contains_key(k: &K):bool"), QStringLiteral("remove(k: &K):Option<V>"),
											QStringLiteral("entry(key: K)"), QStringLiteral("iter()"), QStringLiteral("keys()"), QStringLiteral("values()") });
	return t;
}

QList<Symbol> parse(const QStringList &entries, const QString &owner)
{
	QList<Symbol> out;
	for (const QString &e : entries) {
		Symbol s;
		const qsizetype paren = e.indexOf(QLatin1Char('('));
		const qsizetype close = e.lastIndexOf(QLatin1Char(')'));
		const qsizetype colon = e.indexOf(QLatin1Char(':'), close >= 0 ? close : 0);
		if (paren >= 0 && close > paren) {
			s.name = e.left(paren);
			s.kind = SymbolKind::Method;
			const QString params = e.mid(paren + 1, close - paren - 1);
			if (!params.isEmpty()) {
				s.params = params.split(QStringLiteral(", "));
			}
			s.signature = e.left(close + 1);
		} else {
			s.name = e.left(colon);
			s.kind = SymbolKind::Field;
			s.signature = s.name;
		}
		s.type = colon >= 0 ? e.mid(colon + 1) : QString();
		s.container = owner;
		out << s;
	}
	return out;
}

} // namespace

QList<Symbol> builtinMembers(const LanguageRules &rules, const QString &typeName)
{
	static const Table cpp = cppTable();
	static const Table python = pythonTable();
	static const Table script = scriptTable();
	static const Table rust = rustTable();
	const Table *table = nullptr;
	if (rules.id == QLatin1String("cpp") || rules.id == QLatin1String("objective-cpp")) {
		table = &cpp;
	} else if (rules.family == Family::Python) {
		table = &python;
	} else if (rules.family == Family::Script) {
		table = &script;
	} else if (rules.family == Family::Rust) {
		table = &rust;
	}
	if (!table) {
		return {};
	}
	QString key = typeName;
	if (rules.family == Family::Script && (key.endsWith(QLatin1String("[]")) || key == QLatin1String("any[]"))) {
		key = QStringLiteral("Array");
	}
	const auto it = table->constFind(key);
	return it == table->cend() ? QList<Symbol>() : parse(*it, typeName);
}

} // namespace Completion
