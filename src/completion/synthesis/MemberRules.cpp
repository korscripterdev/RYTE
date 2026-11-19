// Class member rules: getters and setters for fields, constructors that take every field,
// definitions of declared-but-missing methods (C++), and constructor field assignments.
#include "completion/semantic/TypeSystem.h"
#include "completion/synthesis/Synthesis.h"

#include <QRegularExpression>
#include <QSet>

namespace Completion {

namespace {

QList<const Symbol *> fieldsOf(const SynthesisInput &in, const QString &className)
{
	QList<const Symbol *> out;
	for (const Symbol *s : in.model.membersOf(className)) {
		if ((s->kind == SymbolKind::Field || s->kind == SymbolKind::Property) && !s->isStatic && !s->type.startsWith(QLatin1Char('@'))) {
			out << s;
		}
	}
	return out;
}

bool hasMember(const SynthesisInput &in, const QString &className, const QString &name)
{
	for (const Symbol *s : in.model.membersOf(className)) {
		if (s->name == name) {
			return true;
		}
	}
	return false;
}

Candidate member(const SynthesisInput &in, const QString &rule, const QString &label, const QString &text, double confidence)
{
	Candidate c;
	c.origin = Origin::Synthesis;
	c.rule = rule;
	c.kind = SymbolKind::Method;
	c.label = label;
	c.insertText = text;
	c.replaceBefore = int(in.context.prefix.size());
	c.confidence = confidence;
	return c;
}

// Parameter text without default values: "int x = 0" → "int x".
QString withoutDefault(const QString &param)
{
	return param.section(QLatin1Char('='), 0, 0).trimmed();
}

void accessorRule(const SynthesisInput &in, QList<Candidate> *out)
{
	const CursorContext &c = in.context;
	if (c.place != CursorContext::ClassBody || c.className.isEmpty() || c.prefix.size() < 2) {
		return;
	}
	const QString p = c.prefix.toLower();
	const bool wantGet = QStringLiteral("get").startsWith(p.left(3)) || p.startsWith(QLatin1String("get"));
	const bool wantSet = QStringLiteral("set").startsWith(p.left(3)) || p.startsWith(QLatin1String("set"));
	const bool javaStyle = in.rules.id == QLatin1String("java") || in.rules.id == QLatin1String("php") || in.rules.id == QLatin1String("csharp")
		|| in.model.find(QStringLiteral("get")) != nullptr;
	const QString unit = in.request.indentUnit;
	const QString ind = c.indent;
	for (const Symbol *f : fieldsOf(in, c.className)) {
		const QString bare = Template::bareName(f->name);
		const QString cap = Template::capitalized(bare);
		const QString type = f->type.trimmed();
		if (type.isEmpty() && in.rules.typeBeforeName) {
			continue;
		}
		const bool cpp = in.rules.id == QLatin1String("cpp");
		const QString getName = cpp && !javaStyle ? bare : (TypeSystem::isBoolean(type) && in.rules.id == QLatin1String("java") ? QStringLiteral("is") : QStringLiteral("get")) + cap;
		const QString setName = QStringLiteral("set") + cap;
		const QString self = in.rules.family == Family::Python ? QStringLiteral("self.") : in.rules.family == Family::Script || in.rules.id == QLatin1String("java") ? QStringLiteral("this.") : QString();
		if (wantGet && !hasMember(in, c.className, getName) && getName.toLower().startsWith(p)) {
			QString text;
			if (cpp) {
				const QString ret = TypeSystem::isNumeric(type) || TypeSystem::isBoolean(type) || TypeSystem::isPointer(type) ? type : QStringLiteral("const %1 &").arg(type);
				text = QStringLiteral("%1%2%3() const { return %4; }").arg(ret, ret.endsWith(QLatin1Char('&')) ? QString() : QStringLiteral(" "), getName, f->name);
			} else if (in.rules.id == QLatin1String("java")) {
				text = QStringLiteral("public %1 %2() {\n%3%4return %5;\n%3}").arg(type, getName, ind, unit, f->name);
			} else if (in.rules.family == Family::Script) {
				text = QStringLiteral("get%1() {\n%2%3return this.%4;\n%2}").arg(cap, ind, unit, f->name);
			} else if (in.rules.family == Family::Python) {
				text = QStringLiteral("def get_%1(self):\n%2%3return self.%4").arg(bare, ind, unit, f->name);
			} else {
				continue;
			}
			Candidate cand = member(in, QStringLiteral("getter"), getName, text, 0.55);
			cand.detail = type;
			*out << cand;
		}
		if (wantSet && !f->isConst && !hasMember(in, c.className, setName) && setName.toLower().startsWith(p)) {
			QString text;
			if (cpp) {
				const QString arg = TypeSystem::isNumeric(type) || TypeSystem::isBoolean(type) || TypeSystem::isPointer(type) ? type + QLatin1Char(' ') : QStringLiteral("const %1 &").arg(type);
				text = QStringLiteral("void %1(%2%3) { %4 = %3; }").arg(setName, arg, bare == f->name ? bare + QStringLiteral("Value") : bare, f->name);
			} else if (in.rules.id == QLatin1String("java")) {
				text = QStringLiteral("public void %1(%2 %3) {\n%4%5this.%6 = %3;\n%4}").arg(setName, type, bare, ind, unit, f->name);
			} else if (in.rules.family == Family::Script) {
				const QString typed = in.rules.id.startsWith(QLatin1String("typescript")) && !type.isEmpty() ? QStringLiteral(": ") + type : QString();
				text = QStringLiteral("set%1(%2%3) {\n%4%5this.%6 = %2;\n%4}").arg(cap, bare, typed, ind, unit, f->name);
			} else if (in.rules.family == Family::Python) {
				text = QStringLiteral("def set_%1(self, %1):\n%2%3self.%4 = %1").arg(bare, ind, unit, f->name);
			} else {
				continue;
			}
			Q_UNUSED(self)
			Candidate cand = member(in, QStringLiteral("setter"), setName, text, 0.55);
			cand.detail = type;
			*out << cand;
		}
	}
}

void constructorRule(const SynthesisInput &in, QList<Candidate> *out)
{
	const CursorContext &c = in.context;
	if (c.place != CursorContext::ClassBody || c.className.isEmpty() || c.prefix.size() < 2) {
		return;
	}
	const bool cpp = in.rules.id == QLatin1String("cpp");
	const bool java = in.rules.id == QLatin1String("java") || in.rules.id == QLatin1String("csharp");
	const bool script = in.rules.family == Family::Script;
	const QString keyword = cpp || java ? c.className : script ? QStringLiteral("constructor") : QString();
	if (keyword.isEmpty() || !keyword.startsWith(c.prefix) || hasMember(in, c.className, keyword)) {
		return;
	}
	const QList<const Symbol *> fields = fieldsOf(in, c.className);
	if (fields.isEmpty() || fields.size() > 12) {
		return;
	}
	QStringList params;
	QStringList body;
	QStringList inits;
	for (const Symbol *f : fields) {
		const QString bare = Template::bareName(f->name);
		if (cpp) {
			const QString t = TypeSystem::isNumeric(f->type) || TypeSystem::isBoolean(f->type) || TypeSystem::isPointer(f->type) ? f->type + QLatin1Char(' ') : QStringLiteral("const %1 &").arg(f->type);
			params << t + bare;
			inits << QStringLiteral("%1(%2)").arg(f->name, bare);
		} else if (java) {
			params << f->type + QLatin1Char(' ') + bare;
			body << QStringLiteral("this.%1 = %2;").arg(f->name, bare);
		} else {
			const bool ts = in.rules.id.startsWith(QLatin1String("typescript"));
			params << bare + (ts && !f->type.isEmpty() ? QStringLiteral(": ") + f->type : QString());
			body << QStringLiteral("this.%1 = %2;").arg(f->name, bare);
		}
	}
	const QString ind = c.indent;
	const QString unit = in.request.indentUnit;
	QString text;
	if (cpp) {
		text = QStringLiteral("%1(%2)\n%3%4: %5\n%3{\n%3}").arg(c.className, params.join(QStringLiteral(", ")), ind, unit, inits.join(QStringLiteral("\n") + ind + unit + QStringLiteral(", ")));
		if (fields.size() == 1) {
			text.prepend(QStringLiteral("explicit "));
		}
	} else {
		const QString head = (java ? QStringLiteral("public %1(%2)") : QStringLiteral("%1(%2)")).arg(keyword, params.join(QStringLiteral(", ")));
		text = Template::block(in.rules, head, body, ind, unit);
	}
	Candidate cand = member(in, QStringLiteral("constructor"), keyword + QStringLiteral("(…)"), text, 0.5);
	cand.kind = SymbolKind::Constructor;
	cand.detail = params.join(QStringLiteral(", "));
	*out << cand;
}

// C++: "Class::" at file level in a source file → definitions of methods declared in the header
// (project index) that this file does not define yet.
void missingImplementationRule(const SynthesisInput &in, QList<Candidate> *out)
{
	const CursorContext &c = in.context;
	if (in.rules.id != QLatin1String("cpp") || c.function >= 0 || in.model.scopes.at(c.scope).kind == Scope::Class) {
		return;
	}
	// "Foo::|" or "Foo::ba|" at the start of a line, or a class name prefix at line start.
	static const QRegularExpression qualified(QStringLiteral("^\\s*(?:[\\w:<>*& ]+\\s+)?([A-Z]\\w*)::$"));
	const QString before = c.linePrefix.left(c.linePrefix.size() - c.prefix.size());
	const QRegularExpressionMatch m = qualified.match(before);
	if (!m.hasMatch()) {
		return;
	}
	const QString cls = m.captured(1);
	QSet<QString> defined;
	for (int i = 0; i < in.model.symbols.size(); ++i) {
		const Symbol &s = in.model.symbols.at(i);
		if (s.container == cls && isCallable(s.kind)) {
			// Defined when the next scope after the declaration is a function body.
			defined.insert(s.name + QLatin1Char('/') + QString::number(s.params.size()));
		}
	}
	const QList<Symbol> members = in.types.membersOf(cls, 400);
	const QString unit = in.request.indentUnit;
	int count = 0;
	for (const Symbol &s : members) {
		if (!isCallable(s.kind) || s.file.isEmpty() || defined.contains(s.name + QLatin1Char('/') + QString::number(s.params.size()))
			|| !s.name.startsWith(c.prefix) || s.signature.contains(QRegularExpression(QStringLiteral("=\\s*(0|default|delete)\\s*;?$")))) {
			continue;
		}
		if (s.signature.contains(QLatin1Char('{'))) {
			continue; // defined inline in the header
		}
		QStringList params;
		for (const QString &p : s.params) {
			params << withoutDefault(p);
		}
		QString ret = s.type.trimmed();
		ret.remove(QRegularExpression(QStringLiteral("\\b(virtual|static|inline|explicit|Q_INVOKABLE)\\b")));
		ret = ret.simplified();
		const bool ctor = s.kind == SymbolKind::Constructor || s.name == cls;
		const bool dtor = s.name.startsWith(QLatin1Char('~'));
		QString head = (ctor || dtor || ret.isEmpty() ? QString() : ret + (ret.endsWith(QLatin1Char('*')) || ret.endsWith(QLatin1Char('&')) ? QString() : QStringLiteral(" ")));
		const QString name = s.name + QStringLiteral("(") + params.join(QStringLiteral(", ")) + QStringLiteral(")") + (s.isConst ? QStringLiteral(" const") : QString());
		// The return type is already typed before "Class::" when the line has it.
		const bool typedReturn = before.trimmed().size() > cls.size() + 2;
		const QString value = TypeSystem::defaultValue(ret, in.rules);
		const QString body = ctor || dtor || value.isEmpty() || ret == QLatin1String("void") ? QString() : unit + QStringLiteral("return ") + value + QStringLiteral(";");
		const QString rest = name + QStringLiteral("\n{\n") + (body.isEmpty() ? unit : body) + QStringLiteral("\n}");
		Candidate cand = member(in, QStringLiteral("implementMethod"), s.name + QStringLiteral("(…)"), rest, 0.6);
		if (!typedReturn && !head.isEmpty()) {
			// The return type goes before "Class::": replace the whole "Class::prefix" typed so far.
			cand.insertText = head + cls + QStringLiteral("::") + rest;
			cand.replaceBefore = int(c.linePrefix.size() - c.indent.size());
		}
		cand.detail = head + cls + QStringLiteral("::") + name;
		cand.documentation = s.doc;
		*out << cand;
		if (++count >= 12) {
			break;
		}
	}
}

// Constructor bodies: the next "this.x = x" / "self.x = x" / "m_x = x" for a parameter not
// assigned yet.
void assignParameterRule(const SynthesisInput &in, QList<Candidate> *out)
{
	const CursorContext &c = in.context;
	if (in.request.mode != Mode::Inline || c.function < 0 || !c.atLineStart || !c.lineSuffix.trimmed().isEmpty()) {
		return;
	}
	const Scope &fn = in.model.scopes.at(c.function);
	const bool ctor = fn.name == QLatin1String("__init__") || fn.name == QLatin1String("constructor") || (!fn.owner.isEmpty() && fn.name == fn.owner)
		|| (!c.className.isEmpty() && fn.name == c.className);
	if (!ctor) {
		return;
	}
	const QString fnText = in.request.text.mid(fn.start, in.request.position - fn.start);
	for (int i = 0; i < in.model.symbols.size(); ++i) {
		const Symbol &p = in.model.symbols.at(i);
		if (p.kind != SymbolKind::Parameter || in.model.symbolScope.at(i) != c.function || p.name == QLatin1String("self")) {
			continue;
		}
		QString target;
		if (in.rules.family == Family::Python) {
			target = QStringLiteral("self.") + p.name;
		} else if (in.rules.family == Family::Script || in.rules.id == QLatin1String("java") || in.rules.id == QLatin1String("csharp")) {
			target = QStringLiteral("this.") + p.name;
		} else {
			const QString prefix = Template::memberPrefix(in.model);
			target = hasMember(in, c.className, prefix + p.name) ? prefix + p.name : hasMember(in, c.className, p.name) ? QStringLiteral("this->") + p.name : QString();
		}
		if (target.isEmpty() || fnText.contains(QRegularExpression(QStringLiteral("%1\\s*=").arg(QRegularExpression::escape(target))))) {
			continue;
		}
		const QString text = target + QStringLiteral(" = ") + p.name + Template::statementEnd(in.rules);
		if (!text.startsWith(c.prefix)) {
			continue;
		}
		Candidate cand;
		cand.origin = Origin::Synthesis;
		cand.rule = QStringLiteral("assignParameter");
		cand.label = text;
		cand.insertText = text;
		cand.replaceBefore = int(c.prefix.size());
		cand.confidence = 0.8;
		*out << cand;
		return; // in parameter order: only the next one
	}
}

} // namespace

void addMemberRules(QList<QPair<QString, SynthesisRule>> *rules)
{
	*rules << qMakePair(QStringLiteral("accessor"), SynthesisRule(accessorRule)) << qMakePair(QStringLiteral("constructor"), SynthesisRule(constructorRule))
		   << qMakePair(QStringLiteral("implementMethod"), SynthesisRule(missingImplementationRule))
		   << qMakePair(QStringLiteral("assignParameter"), SynthesisRule(assignParameterRule));
}

} // namespace Completion
