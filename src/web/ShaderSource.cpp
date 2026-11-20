#include "web/ShaderSource.h"

#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

namespace ShaderSource {

namespace {

const QSet<QString> &glslSuffixes()
{
	static const QSet<QString> s { QStringLiteral("frag"), QStringLiteral("fs"), QStringLiteral("glsl"), QStringLiteral("fsh"), QStringLiteral("shadertoy") };
	return s;
}

const QSet<QString> &hlslSuffixes()
{
	static const QSet<QString> s { QStringLiteral("hlsl"), QStringLiteral("fx"), QStringLiteral("hlsli"), QStringLiteral("cginc"), QStringLiteral("usf") };
	return s;
}

// Aliases the prelude maps onto its own inputs, so code written for other tools runs unchanged.
const char *const kAliases =
	"#define uTime iTime\n#define u_time iTime\n#define uResolution iResolution.xy\n#define u_resolution iResolution.xy\n"
	"#define uTexture iChannel0\n#define u_texture iChannel0\n#define uMouse iMouse\n#define u_mouse iMouse.xy\n"
	"#define texture2D texture\n#define v_uv vUv\n#define vTexCoord vUv\n#define v_texcoord vUv\n#define v_normal vNormal\n"
	"#define vPosition vWorldPos\n#define gl_FragColor ryte_FragColor\n";

int closingBrace(const QString &s, int open)
{
	int depth = 0;
	for (int i = open; i < s.size(); ++i) {
		if (s.at(i) == QLatin1Char('{')) {
			++depth;
		} else if (s.at(i) == QLatin1Char('}') && --depth == 0) {
			return i;
		}
	}
	return -1;
}

// Removes the function `name` (signature and body).
QString removeFunction(QString s, const QString &name)
{
	const QRegularExpression sig(QStringLiteral("(^|\\n)[^\\n;{}]*\\b%1\\s*\\(").arg(QRegularExpression::escape(name)));
	const QRegularExpressionMatch m = sig.match(s);
	if (!m.hasMatch()) {
		return s;
	}
	const int open = int(s.indexOf(QLatin1Char('{'), m.capturedEnd()));
	const int close = open < 0 ? -1 : closingBrace(s, open);
	if (close < 0) {
		return s;
	}
	const int start = int(m.capturedStart()) + (m.captured(1).isEmpty() ? 0 : 1); // keep the newline before it
	return s.remove(start, close + 1 - start);
}

int vectorSize(const QString &type)
{
	if (type == QLatin1String("float") || type == QLatin1String("int")) {
		return 1;
	}
	static const QRegularExpression vec(QStringLiteral("^[iub]?vec([234])$"));
	const QRegularExpressionMatch m = vec.match(type);
	return m.hasMatch() ? m.captured(1).toInt() : 0;
}

// `source` (a vecN expression of size `from`) shaped as `type`.
QString fit(const QString &source, int from, const QString &type)
{
	const int to = vectorSize(type);
	if (to == 0 || to == from) {
		return to == 0 ? QString() : source;
	}
	if (to < from) {
		return QStringLiteral("%1.%2").arg(source, QStringLiteral("xyzw").left(to));
	}
	QString pad;
	for (int i = from; i < to; ++i) {
		pad += i == 3 ? QStringLiteral(", 1.0") : QStringLiteral(", 0.0");
	}
	return QStringLiteral("%1(%2%3)").arg(to == 1 ? QStringLiteral("float") : QStringLiteral("vec%1").arg(to), source, pad);
}

// What the preview has for a fragment input of this name, or nothing.
QString inputFor(const QString &name, const QString &type)
{
	const QString n = name.toLower();
	if (n.contains(QLatin1String("uv")) || n.contains(QLatin1String("texcoord")) || n.contains(QLatin1String("tex"))) {
		return fit(QStringLiteral("vUv"), 2, type);
	}
	if (n.contains(QLatin1String("normal"))) {
		return fit(QStringLiteral("vNormal"), 3, type);
	}
	if (n.contains(QLatin1String("world")) || n == QLatin1String("wpos")) {
		return fit(QStringLiteral("vWorldPos"), 3, type);
	}
	if (n.contains(QLatin1String("vertex")) || n.contains(QLatin1String("pos")) || n == QLatin1String("sv_position")) {
		return fit(QStringLiteral("gl_FragCoord"), 4, type);
	}
	if (n.contains(QLatin1String("color")) || n == QLatin1String("col")) {
		return fit(QStringLiteral("vec4(1.0)"), 4, type);
	}
	return QString();
}

QString hlslToGlsl(QString s)
{
	static const QList<QPair<QRegularExpression, QString>> rules = [] {
		QList<QPair<QRegularExpression, QString>> r;
		const auto add = [&](const char *from, const char *to) { r << qMakePair(QRegularExpression(QString::fromLatin1(from)), QString::fromLatin1(to)); };
		// HLSL names that are reserved words in GLSL.
		add("\\b(input|output|sample|filter|common|partition|active|superp|packed|union|enum|goto|inline|noinline|external|interface|smooth|flat|centroid|patch|resource|buffer|row_major)\\b",
			"ryte_\\1");
		add("\\b(?:float|half|fixed|min16float)([234])x\\1\\b", "mat\\1");
		add("\\b(?:float|half|fixed|min16float)([234])\\b", "vec\\1");
		add("\\b(?:half|fixed|min16float)\\b", "float");
		add("\\bint([234])\\b", "ivec\\1");
		add("\\buint([234])\\b", "uvec\\1");
		add("\\bbool([234])\\b", "bvec\\1");
		add("\\blerp\\s*\\(", "mix(");
		add("\\bfrac\\s*\\(", "fract(");
		add("\\bsaturate\\s*\\(", "ryte_saturate(");
		add("\\batan2\\s*\\(", "atan(");
		add("\\bfmod\\s*\\(", "mod(");
		add("\\bddx\\s*\\(", "dFdx(");
		add("\\bddy\\s*\\(", "dFdy(");
		add("\\brsqrt\\s*\\(", "inversesqrt(");
		add("\\bclip\\s*\\(", "ryte_clip(");
		add("\\bstatic\\s+const\\b", "const");
		add("\\bstatic\\b", "");
		add("\\b(\\d+\\.\\d*|\\.\\d+)[fFhH]\\b", "\\1");
		// Semantics after parameters, fields and functions.
		add("\\s*:\\s*(?:SV_\\w+|COLOR\\d*|TEXCOORD\\d+|POSITION\\d*|NORMAL\\d*|TANGENT\\d*|VPOS|VFACE|BINORMAL\\d*)\\b", "");
		return r;
	}();
	for (const auto &rule : rules) {
		s.replace(rule.first, rule.second);
	}
	// mul(a, b) → (a * b), with nested parentheses in the arguments.
	static const QRegularExpression mul(QStringLiteral("\\bmul\\s*\\("));
	for (QRegularExpressionMatch m = mul.match(s); m.hasMatch(); m = mul.match(s)) {
		int depth = 1;
		int comma = -1;
		int i = int(m.capturedEnd());
		for (; i < s.size() && depth > 0; ++i) {
			const QChar c = s.at(i);
			depth += c == QLatin1Char('(') ? 1 : c == QLatin1Char(')') ? -1 : 0;
			if (c == QLatin1Char(',') && depth == 1 && comma < 0) {
				comma = i;
			}
		}
		if (depth != 0 || comma < 0) {
			break;
		}
		const QString a = s.mid(m.capturedEnd(), comma - m.capturedEnd()).trimmed();
		const QString b = s.mid(comma + 1, i - 1 - comma - 1).trimmed();
		s.replace(m.capturedStart(), i - m.capturedStart(), QStringLiteral("((%1) * (%2))").arg(a, b));
	}
	return s;
}

const char *const kHlslHelpers =
	"float ryte_saturate(float x) { return clamp(x, 0.0, 1.0); }\n"
	"vec2 ryte_saturate(vec2 x) { return clamp(x, 0.0, 1.0); }\n"
	"vec3 ryte_saturate(vec3 x) { return clamp(x, 0.0, 1.0); }\n"
	"vec4 ryte_saturate(vec4 x) { return clamp(x, 0.0, 1.0); }\n"
	"void ryte_clip(float x) { if (x < 0.0) discard; }\n"
	"void ryte_clip(vec2 x) { if (any(lessThan(x, vec2(0.0)))) discard; }\n"
	"void ryte_clip(vec3 x) { if (any(lessThan(x, vec3(0.0)))) discard; }\n"
	"void ryte_clip(vec4 x) { if (any(lessThan(x, vec4(0.0)))) discard; }\n"
	"#define _Time vec4(iTime / 20.0, iTime, iTime * 2.0, iTime * 3.0)\n"
	"#define _SinTime vec4(sin(iTime / 8.0), sin(iTime / 4.0), sin(iTime / 2.0), sin(iTime))\n"
	"#define _CosTime vec4(cos(iTime / 8.0), cos(iTime / 4.0), cos(iTime / 2.0), cos(iTime))\n"
	"#define _ScreenParams vec4(iResolution.xy, 1.0 + 1.0 / iResolution.xy)\n"
	"#define _WorldSpaceLightPos0 vec4(uLightDir, 0.0)\n"
	"#define _LightColor0 vec4(1.0)\n"
	"#define _WorldSpaceCameraPos uCameraPos\n";

} // namespace

Kind kindFor(const QString &path, const QString &source)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	if (suffix == QLatin1String("shader") || source.contains(QLatin1String("CGPROGRAM")) || source.contains(QLatin1String("HLSLPROGRAM"))) {
		return Kind::ShaderLab;
	}
	return hlslSuffixes().contains(suffix) ? Kind::Hlsl : Kind::Glsl;
}

bool isShaderFile(const QString &path)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	return glslSuffixes().contains(suffix) || hlslSuffixes().contains(suffix) || suffix == QLatin1String("shader");
}

QStringList preludeNames()
{
	return { QStringLiteral("vUv"), QStringLiteral("vNormal"), QStringLiteral("vWorldPos"), QStringLiteral("iTime"), QStringLiteral("iResolution"),
		QStringLiteral("iMouse"), QStringLiteral("iChannel0"), QStringLiteral("uLightDir"), QStringLiteral("uCameraPos"), QStringLiteral("fragColor"),
		QStringLiteral("uTime"), QStringLiteral("u_time"), QStringLiteral("uResolution"), QStringLiteral("u_resolution"), QStringLiteral("uTexture"),
		QStringLiteral("u_texture"), QStringLiteral("uMouse"), QStringLiteral("u_mouse"), QStringLiteral("v_uv"), QStringLiteral("vTexCoord"),
		QStringLiteral("v_texcoord"), QStringLiteral("v_normal"), QStringLiteral("vPosition") };
}

QString prelude()
{
	return QStringLiteral("#version 300 es\nprecision highp float;\nprecision highp int;\n"
						  "in vec2 vUv;\nin vec3 vNormal;\nin vec3 vWorldPos;\n"
						  "uniform float iTime;\nuniform vec3 iResolution;\nuniform vec4 iMouse;\nuniform sampler2D iChannel0;\n"
						  "uniform vec3 uLightDir;\nuniform vec3 uCameraPos;\nout vec4 fragColor;\nvec4 ryte_FragColor;\n")
		+ QLatin1String(kAliases);
}

Result toWebGl(const QString &input, Kind kind)
{
	Result r;
	QString s = input;
	s.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
	QHash<QString, QString> defaults; // ShaderLab properties: name → GLSL value

	if (kind == Kind::ShaderLab) {
		static const QRegularExpression prop(
			QStringLiteral("(\\w+)\\s*\\(\\s*\"[^\"]*\"\\s*,\\s*(Color|Vector|Float|Int|Integer|Range\\s*\\([^)]*\\)|2D|Cube|3D)\\s*\\)\\s*=\\s*([^\\n{]+)"));
		for (auto it = prop.globalMatch(s); it.hasNext();) {
			const QRegularExpressionMatch m = it.next();
			const QString type = m.captured(2);
			QString value = m.captured(3).trimmed();
			if (type == QLatin1String("Color") || type == QLatin1String("Vector")) {
				defaults.insert(m.captured(1), QStringLiteral("vec4") + value.section(QLatin1Char(')'), 0, 0) + QLatin1Char(')'));
			} else if (!type.endsWith(QLatin1String("D")) && type != QLatin1String("Cube")) {
				value = value.section(QRegularExpression(QStringLiteral("\\s")), 0, 0);
				defaults.insert(m.captured(1), value.contains(QLatin1Char('.')) ? value : value + QStringLiteral(".0"));
			}
		}
		// The first program with a fragment function.
		static const QRegularExpression program(QStringLiteral("(?:CGPROGRAM|HLSLPROGRAM)([\\s\\S]*?)(?:ENDCG|ENDHLSL)"));
		QString found;
		for (auto it = program.globalMatch(s); it.hasNext();) {
			const QString body = it.next().captured(1);
			if (body.contains(QLatin1String("#pragma fragment"))) {
				found = body;
				break;
			}
		}
		if (found.isEmpty()) {
			r.error = QStringLiteral("No CGPROGRAM / HLSLPROGRAM block with #pragma fragment was found.");
			return r;
		}
		// CGINCLUDE blocks hold shared structs and functions.
		static const QRegularExpression include(QStringLiteral("CGINCLUDE([\\s\\S]*?)ENDCG"));
		const QRegularExpressionMatch inc = include.match(s);
		s = (inc.hasMatch() ? inc.captured(1) + QLatin1Char('\n') : QString()) + found;
	}

	if (kind == Kind::Glsl) {
		const QStringList provided = preludeNames();
		const QSet<QString> names(provided.cbegin(), provided.cend());
		static const QRegularExpression declaration(QStringLiteral("^\\s*(?:uniform|varying|attribute|in)\\s+(?:(?:lowp|mediump|highp)\\s+)?\\w+\\s+(\\w+)\\s*(?:\\[[^\\]]*\\])?\\s*;"));
		static const QRegularExpression outDecl(QStringLiteral("^\\s*(?:layout\\s*\\([^)]*\\)\\s*)?out\\s+(?:(?:lowp|mediump|highp)\\s+)?vec4\\s+(\\w+)\\s*;"));
		QString outName;
		QStringList kept;
		int dropped = 0;
		for (const QString &line : s.split(QLatin1Char('\n'))) {
			const QString t = line.trimmed();
			if (t.startsWith(QLatin1String("#version")) || t.startsWith(QLatin1String("precision ")) || t.startsWith(QLatin1String("#extension"))) {
				kept << QString(); // keeps line numbers
				continue;
			}
			const QRegularExpressionMatch d = declaration.match(line);
			if (d.hasMatch() && names.contains(d.captured(1))) {
				kept << QString();
				++dropped;
				continue;
			}
			const QRegularExpressionMatch o = outDecl.match(line);
			if (o.hasMatch()) {
				outName = o.captured(1);
				kept << (outName == QLatin1String("fragColor") ? QString() : QStringLiteral("vec4 %1;").arg(outName));
				continue;
			}
			kept << line;
		}
		s = kept.join(QLatin1Char('\n'));
		static const QRegularExpression mainImage(QStringLiteral("\\bvoid\\s+mainImage\\s*\\("));
		static const QRegularExpression mainFn(QStringLiteral("\\bvoid\\s+main\\s*\\(\\s*(?:void)?\\s*\\)"));
		if (mainFn.match(s).hasMatch()) {
			s.replace(mainFn, QStringLiteral("void ryte_user_main()"));
			s += QStringLiteral("\nvoid main() {\n\tryte_FragColor = vec4(0.0);\n\tryte_user_main();\n\tfragColor = %1;\n}\n")
					 .arg(outName.isEmpty() ? QStringLiteral("ryte_FragColor") : outName);
		} else if (mainImage.match(s).hasMatch()) {
			s += QStringLiteral("\nvoid main() {\n\tvec4 c = vec4(0.0, 0.0, 0.0, 1.0);\n\tmainImage(c, vUv * iResolution.xy);\n\tfragColor = c;\n}\n");
			r.note = QStringLiteral("Shadertoy style: fragCoord is the surface's UV × resolution.");
		} else {
			r.error = QStringLiteral("No void main() or mainImage() was found.");
			return r;
		}
		if (dropped > 0 && r.note.isEmpty()) {
			r.note = QStringLiteral("Inputs and uniforms the preview provides (time, resolution, texture, UV, normal) were connected.");
		}
		r.code = s;
		return r;
	}

	// HLSL and ShaderLab programs.
	static const QRegularExpression fragPragma(QStringLiteral("#pragma\\s+fragment\\s+(\\w+)"));
	static const QRegularExpression vertPragma(QStringLiteral("#pragma\\s+vertex\\s+(\\w+)"));
	QString fragName = fragPragma.match(s).captured(1);
	const QString vertName = vertPragma.match(s).captured(1);
	if (fragName.isEmpty()) {
		static const QRegularExpression byTarget(QStringLiteral("\\b(\\w+)\\s*\\([^)]*\\)\\s*:\\s*(?:SV_Target\\d*|COLOR\\d*)"), QRegularExpression::CaseInsensitiveOption);
		fragName = byTarget.match(s).captured(1);
	}
	if (fragName.isEmpty()) {
		for (const char *guess : { "frag", "PSMain", "ps_main", "PS", "ps", "main", "pixel" }) {
			if (QRegularExpression(QStringLiteral("\\b%1\\s*\\(").arg(QLatin1String(guess))).match(s).hasMatch()) {
				fragName = QLatin1String(guess);
				break;
			}
		}
	}
	if (fragName.isEmpty()) {
		r.error = QStringLiteral("No fragment (pixel) shader function was found.");
		return r;
	}
	for (const QString &v : { vertName, QStringLiteral("vert"), QStringLiteral("VSMain"), QStringLiteral("vs_main"), QStringLiteral("VS") }) {
		if (!v.isEmpty() && v != fragName) {
			s = removeFunction(s, v);
		}
	}
	// Engine-only lines: includes, pragmas, Unity macros and resource declarations.
	QStringList textures;
	static const QRegularExpression textureDecl(QStringLiteral("^\\s*(?:uniform\\s+)?(?:sampler2D|Texture2D(?:<[^>]*>)?|TEXTURE2D|sampler|SamplerState)\\s*\\(?\\s*(\\w+)"));
	QStringList kept;
	for (const QString &line : s.split(QLatin1Char('\n'))) {
		const QString t = line.trimmed();
		const QRegularExpressionMatch tex = textureDecl.match(line);
		if (tex.hasMatch()) {
			textures << tex.captured(1);
			kept << QString();
		} else if (t.startsWith(QLatin1Char('#')) || t.contains(QLatin1String("UNITY_")) || t.startsWith(QLatin1String("CBUFFER_"))
			|| t.startsWith(QLatin1String("SAMPLER("))) {
			kept << QString();
		} else {
			kept << line;
		}
	}
	s = kept.join(QLatin1Char('\n'));
	// Texture reads all use the preview's texture.
	s.replace(QRegularExpression(QStringLiteral("\\b(?:tex2D|SAMPLE_TEXTURE2D)\\s*\\(\\s*\\w+\\s*,(?:\\s*\\w+\\s*,)?")), QStringLiteral("texture(iChannel0,"));
	s.replace(QRegularExpression(QStringLiteral("\\b\\w+\\.Sample\\s*\\(\\s*\\w+\\s*,")), QStringLiteral("texture(iChannel0,"));
	s.replace(QRegularExpression(QStringLiteral("\\bTRANSFORM_TEX\\s*\\(\\s*([^,]+?)\\s*,\\s*\\w+\\s*\\)")), QStringLiteral("\\1"));
	s = hlslToGlsl(s);
	// Material properties: the declared defaults instead of zero; texture tiling as 1:1.
	static const QRegularExpression globalVar(QStringLiteral("^(\\s*)(?:uniform\\s+)?(vec[234]|float|int)\\s+(\\w+)\\s*;"), QRegularExpression::MultilineOption);
	QString withValues;
	int last = 0;
	for (auto it = globalVar.globalMatch(s); it.hasNext();) {
		const QRegularExpressionMatch m = it.next();
		const QString name = m.captured(3);
		QString value = defaults.value(name);
		if (name.endsWith(QLatin1String("_ST"))) {
			value = QStringLiteral("vec4(1.0, 1.0, 0.0, 0.0)");
		}
		if (value.isEmpty()) {
			continue;
		}
		if (m.captured(2) == QLatin1String("float") && value.startsWith(QLatin1String("vec4"))) {
			value += QStringLiteral(".x");
		} else if (m.captured(2) != QLatin1String("float") && m.captured(2) != QLatin1String("vec4") && value.startsWith(QLatin1String("vec4"))) {
			value = fit(value, 4, m.captured(2));
		}
		withValues += s.mid(last, m.capturedStart() - last) + QStringLiteral("%1%2 %3 = %4;").arg(m.captured(1), m.captured(2), name, value);
		last = int(m.capturedEnd());
	}
	s = withValues + s.mid(last);

	// Call the fragment function with what the preview has for its parameters.
	const QRegularExpression signature(QStringLiteral("\\b(\\w+)\\s+%1\\s*\\(([^)]*)\\)").arg(QRegularExpression::escape(fragName)));
	const QRegularExpressionMatch sig = signature.match(s);
	if (!sig.hasMatch()) {
		r.error = QStringLiteral("The fragment function %1 could not be read.").arg(fragName);
		return r;
	}
	QStringList setup;
	QStringList args;
	const QStringList params = sig.captured(2).split(QLatin1Char(','), Qt::SkipEmptyParts);
	for (int p = 0; p < params.size(); ++p) {
		const QStringList words = params.at(p).simplified().remove(QRegularExpression(QStringLiteral("\\b(?:in|inout|out|uniform)\\b"))).simplified().split(QLatin1Char(' '));
		if (words.size() < 2) {
			continue;
		}
		const QString type = words.at(words.size() - 2);
		const QString name = words.last();
		const QString direct = inputFor(name, type);
		if (!direct.isEmpty() || vectorSize(type) > 0) {
			args << (direct.isEmpty() ? QStringLiteral("%1(0.0)").arg(type) : direct);
			continue;
		}
		// A struct: fill the fields the preview knows.
		const QRegularExpression structDef(QStringLiteral("\\bstruct\\s+%1\\s*\\{([^}]*)\\}").arg(QRegularExpression::escape(type)));
		const QString var = QStringLiteral("ryte_in%1").arg(p);
		setup << QStringLiteral("\t%1 %2;").arg(type, var);
		for (const QString &field : structDef.match(s).captured(1).split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
			const QStringList f = field.simplified().split(QLatin1Char(' '));
			if (f.size() >= 2) {
				const QString value = inputFor(f.last(), f.at(f.size() - 2));
				if (!value.isEmpty()) {
					setup << QStringLiteral("\t%1.%2 = %3;").arg(var, f.last(), value);
				}
			}
		}
		args << var;
	}
	const QString result = QStringLiteral("%1(%2)").arg(fragName, args.join(QStringLiteral(", ")));
	const int size = vectorSize(sig.captured(1));
	r.code = QLatin1String(kHlslHelpers) + s + QStringLiteral("\nvoid main() {\n%1\n\tfragColor = %2;\n}\n")
			.arg(setup.join(QLatin1Char('\n')), size == 4 ? result : size == 3 ? QStringLiteral("vec4(%1, 1.0)").arg(result) : QStringLiteral("vec4(vec3(%1), 1.0)").arg(result));
	r.note = QStringLiteral("%1 translated to GLSL: the fragment function %2 runs with the preview's UV, normal, time and texture; engine include files are not available.")
				 .arg(kind == Kind::ShaderLab ? QStringLiteral("ShaderLab") : QStringLiteral("HLSL"), fragName);
	return r;
}

QString fragmentShader(const QString &source, const QString &path, QString *note, QString *error)
{
	const Result r = toWebGl(source, kindFor(path, source));
	*note = r.note;
	*error = r.error;
	if (!r.error.isEmpty()) {
		return QString();
	}
	// The translated main() becomes ryte_entry(); the real main can light the result.
	QString code = r.code;
	const qsizetype at = code.lastIndexOf(QLatin1String("void main()"));
	code.replace(at, 11, QStringLiteral("void ryte_entry()"));
	return prelude() + QStringLiteral("uniform float uPreviewLight;\n#line 1\n") + code
		+ QStringLiteral("\nvoid main() {\n"
						 "\tryte_entry();\n"
						 "\tif (uPreviewLight > 0.5) {\n"
						 "\t\tvec3 n = normalize(vNormal);\n"
						 "\t\tvec3 l = normalize(uLightDir);\n"
						 "\t\tvec3 v = normalize(uCameraPos - vWorldPos);\n"
						 "\t\tfloat diffuse = max(dot(n, l), 0.0);\n"
						 "\t\tfloat specular = pow(max(dot(reflect(-l, n), v), 0.0), 32.0);\n"
						 "\t\tfragColor.rgb = fragColor.rgb * (0.25 + 0.75 * diffuse) + vec3(0.35 * specular);\n"
						 "\t}\n"
						 "}\n");
}

} // namespace ShaderSource
