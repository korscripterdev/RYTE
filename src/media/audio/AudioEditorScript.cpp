// Audio editor › extensions and the AI (Scriptable, kind "audio").
#include "media/audio/AudioEditor.h"

#include "media/audio/AudioEditorParts.h"
#include "media/codec/AudioDecoder.h"
#include "media/codec/AudioEncoder.h"
#include "media/codec/MediaInfo.h"
#include "office/common/EditorKit.h"

#include <QJsonArray>

#include <cmath>

using namespace AudioDsp;
using namespace AudioParts;

QJsonObject AudioEditor::scriptState(const QJsonObject &) const
{
	const Range r = selection();
	const Stats s = analyze(m_buffer, r.length() > 0 ? r : Range { 0, m_buffer.frames() });
	QJsonArray markers;
	for (const auto &m : m_markers) markers.append(QJsonObject { { "frame", double(m.first) }, { "name", m.second } });
	return QJsonObject { { "kind", scriptKind() }, { "path", m_path }, { "rate", m_buffer.rate }, { "channels", m_buffer.channelCount() },
		{ "frames", double(m_buffer.frames()) }, { "seconds", m_buffer.seconds() }, { "selection", QJsonArray { double(r.from), double(r.to) } },
		{ "playhead", double(m_playhead) }, { "peakDb", std::isfinite(s.peakDb) ? s.peakDb : -999 }, { "lufs", std::isfinite(s.lufs) ? s.lufs : -999 },
		{ "markers", markers } };
}

// Operations (frames, or seconds with "from"/"to" as numbers below 0 meaning everything):
// { "op": "select", "from", "to" }, { "op": "gain", "db" }, { "op": "normalize", "db" }, { "op": "fadeIn" }, { "op": "fadeOut" },
// { "op": "reverse" }, { "op": "silence" }, { "op": "delete" }, { "op": "speed", "factor" }, { "op": "stretch", "factor" },
// { "op": "pitch", "semitones" }, { "op": "eq", "bands": [{ "type", "frequency", "gain", "q" }] }, { "op": "compress", "threshold", "ratio" },
// { "op": "reverb", "room", "wet" }, { "op": "samples", "channel", "data": [floats] } (replaces the selection with the given samples)
bool AudioEditor::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	int changed = 0;
	for (const QJsonValue &v : operations.value(QStringLiteral("operations")).toArray()) {
		const QJsonObject o = v.toObject();
		const QString op = o.value(QStringLiteral("op")).toString();
		if (op == QLatin1String("select")) {
			setSelection(qint64(o.value(QStringLiteral("from")).toDouble()), qint64(o.value(QStringLiteral("to")).toDouble(double(m_buffer.frames()))));
		} else if (op == QLatin1String("gain")) {
			const double db = o.value(QStringLiteral("db")).toDouble();
			process(tr("Amplify"), [db](Buffer &b, Range r) { gain(b, r, db); });
		} else if (op == QLatin1String("normalize")) {
			const double db = o.value(QStringLiteral("db")).toDouble(-1);
			process(tr("Normalize"), [db](Buffer &b, Range r) { normalize(b, r, db); });
		} else if (op == QLatin1String("fadeIn") || op == QLatin1String("fadeOut")) {
			const bool in = op == QLatin1String("fadeIn");
			process(in ? tr("Fade In") : tr("Fade Out"), [in](Buffer &b, Range r) { fade(b, r, in, Curve::SCurve); });
		} else if (op == QLatin1String("reverse")) {
			process(tr("Reverse"), [](Buffer &b, Range r) { reverse(b, r); });
		} else if (op == QLatin1String("silence")) {
			process(tr("Silence"), [](Buffer &b, Range r) { silence(b, r); });
		} else if (op == QLatin1String("delete")) {
			edit(tr("Delete"), [](Buffer &b, Range &r) { remove(b, r); r.to = r.from; });
		} else if (op == QLatin1String("speed") || op == QLatin1String("stretch")) {
			const double f = o.value(QStringLiteral("factor")).toDouble(1);
			if (f <= 0.05 || f > 20) {
				*error = QStringLiteral("The factor must be between 0.05 and 20");
				return false;
			}
			const bool speed = op == QLatin1String("speed");
			process(speed ? tr("Change Speed") : tr("Stretch Time"), [f, speed](Buffer &b, Range r) { speed ? changeSpeed(b, r, f) : timeStretch(b, r, f); });
		} else if (op == QLatin1String("pitch")) {
			const double s = o.value(QStringLiteral("semitones")).toDouble();
			process(tr("Shift Pitch"), [s](Buffer &b, Range r) { pitchShift(b, r, s); });
		} else if (op == QLatin1String("eq")) {
			QList<EqBand> bands;
			static const QStringList types { QStringLiteral("lowshelf"), QStringLiteral("peak"), QStringLiteral("highshelf"), QStringLiteral("lowpass"),
				QStringLiteral("highpass"), QStringLiteral("notch") };
			for (const QJsonValue &bv : o.value(QStringLiteral("bands")).toArray()) {
				const QJsonObject bo = bv.toObject();
				EqBand b;
				b.type = EqBand::Type(qMax(0, int(types.indexOf(bo.value(QStringLiteral("type")).toString(QStringLiteral("peak")).toLower()))));
				b.frequency = bo.value(QStringLiteral("frequency")).toDouble(1000);
				b.gainDb = bo.value(QStringLiteral("gain")).toDouble();
				b.q = bo.value(QStringLiteral("q")).toDouble(0.707);
				bands << b;
			}
			process(tr("Parametric EQ"), [bands](Buffer &b, Range r) { equalize(b, r, bands); });
		} else if (op == QLatin1String("compress")) {
			Dynamics d;
			d.thresholdDb = o.value(QStringLiteral("threshold")).toDouble(-18);
			d.ratio = o.value(QStringLiteral("ratio")).toDouble(4);
			process(tr("Compressor"), [d](Buffer &b, Range r) { compress(b, r, d); });
		} else if (op == QLatin1String("reverb")) {
			ReverbSettings rv;
			rv.roomSize = o.value(QStringLiteral("room")).toDouble(0.6);
			rv.wet = o.value(QStringLiteral("wet")).toDouble(0.3);
			process(tr("Reverb"), [rv](Buffer &b, Range r) { reverb(b, r, rv); });
		} else if (op == QLatin1String("samples")) {
			const int ch = o.value(QStringLiteral("channel")).toInt();
			const QJsonArray data = o.value(QStringLiteral("data")).toArray();
			if (ch < 0 || ch >= m_buffer.channelCount()) {
				*error = QStringLiteral("No channel %1").arg(ch);
				return false;
			}
			edit(tr("Extension Change"), [ch, data](Buffer &b, Range &r) {
				const Range t = r.length() > 0 ? r : Range { 0, b.frames() };
				for (qint64 i = 0; i < t.length() && i < data.size(); ++i) b.channels[size_t(ch)][size_t(t.from + i)] = float(data.at(i).toDouble());
			});
		} else {
			*error = QStringLiteral("Unknown operation \"%1\"").arg(op);
			return false;
		}
		++changed;
	}
	if (result) {
		result->insert(QStringLiteral("changed"), changed);
	}
	return true;
}
