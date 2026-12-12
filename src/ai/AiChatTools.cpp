// AI chat › RYTE's own tools: text tools (decode / encode / hash / convert), reading executables,
// converting media with ffmpeg and recording RYTE's window.
#include "ai/AiChatPanel.h"

#include "agent/AgentScreen.h"
#include "agent/AgentDisplay.h"
#include "ai/AiPermissions.h"
#include "ai/AiRyteTools.h"
#include "core/Settings.h"
#include "editor/Languages.h"
#include "log/Log.h"
#include "media/MediaConverter.h"
#include "media/ScreenRecorder.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QMessageBox>
#include <QPointer>
#include <QProcess>
#include <QTimer>

namespace {

QJsonObject object(const QJsonObject &properties, const QStringList &required)
{
	return QJsonObject { { QStringLiteral("type"), QStringLiteral("object") }, { QStringLiteral("properties"), properties },
		{ QStringLiteral("required"), QJsonArray::fromStringList(required) } };
}

QJsonObject field(const char *type, const QString &description)
{
	return QJsonObject { { QStringLiteral("type"), QString::fromLatin1(type) }, { QStringLiteral("description"), description } };
}
} // namespace

QList<Ai::Tool> AiChatPanel::ryteTools() const
{
	QStringList formats;
	for (const MediaConvert::Target &t : MediaConvert::targets()) formats << t.id;
	QList<Ai::Tool> tools;
	QJsonArray definitions = AiRyteTools::definitions();
	for (const QJsonValue &v : AgentScreen::definitions()) definitions.append(v);
	for (const QJsonValue &v : definitions) {
		const QJsonObject d = v.toObject();
		tools.append({ d.value(QStringLiteral("name")).toString(), d.value(QStringLiteral("description")).toString(), d.value(QStringLiteral("inputSchema")).toObject() });
	}
	return tools + QList<Ai::Tool> {
		{ QStringLiteral("media_convert"),
			QStringLiteral("Convert an audio or video file with ffmpeg into a new file next to it (the original stays). Formats: %1.").arg(formats.join(QStringLiteral(", "))),
			object({ { QStringLiteral("path"), field("string", QStringLiteral("The audio or video file")) },
					   { QStringLiteral("format"), field("string", QStringLiteral("Target format id, e.g. mp3, mp4, gif, webm")) },
					   { QStringLiteral("quality"), field("string", QStringLiteral("high, normal (default) or small")) } },
				{ QStringLiteral("path"), QStringLiteral("format") }) },
		{ QStringLiteral("record_window"),
			QStringLiteral("Record RYTE's own window (never other apps) for some seconds into a GIF or MP4, e.g. to show a bug or a feature. "
						   "Needs ffmpeg. The user sees a note while it records."),
			object({ { QStringLiteral("path"), field("string", QStringLiteral("Output file ending in .gif or .mp4, relative to the open folder or absolute")) },
					   { QStringLiteral("seconds"), field("integer", QStringLiteral("1 to 120")) },
					   { QStringLiteral("fps"), field("integer", QStringLiteral("Frames per second, 5 to 30 (default 15)")) } },
				{ QStringLiteral("path"), QStringLiteral("seconds") }) },
	};
}

bool AiChatPanel::runRyteTool(const Ai::ToolCall &call, std::function<void(QString, bool)> &done)
{
	const QJsonObject a = call.arguments;
	if (call.name == QLatin1String("binary_inspect")) {
		bool inside = false;
		const QString path = resolvePath(a.value(QStringLiteral("path")).toString(), &inside);
		if (!inside
			&& QMessageBox::question(this, tr("AI wants to read outside the folder"), tr("Let the AI read %1?").arg(QDir::toNativeSeparators(path)), QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
				!= QMessageBox::Yes) {
			done(QStringLiteral("The user did not allow reading this path."), true);
			return true;
		}
		QString out, error;
		AiRyteTools::run(call.name, a, path, &out, &error);
		error.isEmpty() ? done(out, false) : done(error, true);
		return true;
	}
	if (AgentScreen::handles(call.name)) {
		// The hidden RYTE can do whatever RYTE does in its window (edit, run terminals), so the user agrees once per chat.
		const bool window = call.name.startsWith(QLatin1String("win_"));
		if (window && !m_windowAllowed && call.name != QLatin1String("win_stop")) {
			if (QMessageBox::question(this, tr("Let the AI start and play a program?"),
					tr("The AI wants to start a program (for example a game it built) on an invisible screen, look at its window and click and press "
					   "keys in it to test it. The window does not appear on your screen; keys go to that program only, and for each click your pointer "
					   "jumps there and straight back (a few hundredths of a second). The program runs on this "
					   "computer with your permissions. You can watch and stop it in the AI Screen tab.\n\nAllow it for this chat?"),
					QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
				!= QMessageBox::Yes) {
				done(QStringLiteral("The user did not allow starting and playing a program."), true);
				return true;
			}
			m_windowAllowed = true;
		}
		if (!window && !m_screenAllowed && call.name != QLatin1String("app_stop")) {
			if (QMessageBox::question(this, tr("Let the AI test with its own RYTE?"),
					tr("The AI wants to start a hidden copy of RYTE with its own settings, then look at it, click and type to test. It never moves your "
					   "mouse or types into your windows, but inside that copy it can do what RYTE does, such as editing files of the folder it opens. "
					   "You can watch and stop it in the AI Screen tab.\n\nAllow it for this chat?"),
					QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
				!= QMessageBox::Yes) {
				done(QStringLiteral("The user did not allow driving a RYTE copy."), true);
				return true;
			}
			m_screenAllowed = true;
		}
		const AgentScreen::Result r = window ? AgentDisplay::call(call.name, a) : AgentScreen::call(call.name, a, QCoreApplication::applicationFilePath());
		m_toolImage = r.image;
		done(r.text, r.error);
		return true;
	}
	QString out, error;
	if (AiRyteTools::run(call.name, a, QString(), &out, &error)) { // the rest of the registry needs no file
		error.isEmpty() ? done(out, false) : done(error, true);
		return true;
	}
	if (call.name == QLatin1String("media_convert")) {
		const QString tool = MediaConvert::ffmpeg();
		const MediaConvert::Target *target = MediaConvert::target(a.value(QStringLiteral("format")).toString().toLower());
		bool inside = false;
		const QString input = resolvePath(a.value(QStringLiteral("path")).toString(), &inside);
		if (tool.isEmpty() || !target || !QFileInfo(input).isFile()) {
			done(tool.isEmpty() ? QStringLiteral("ffmpeg is not installed.") : !target ? QStringLiteral("Unknown format.") : QStringLiteral("%1 does not exist.").arg(input), true);
			return true;
		}
		const QString output = MediaConvert::outputPath(input, QFileInfo(input).absolutePath(), *target);
		if (!permitted(int(AiPermissions::Kind::WriteFile), output, inside, false, QString(), tr("AI wants to convert a file"),
				tr("Convert %1 to %2?").arg(QDir::toNativeSeparators(input), QDir::toNativeSeparators(output)))) {
			done(QStringLiteral("The user did not allow the conversion."), true);
			return true;
		}
		const QString q = a.value(QStringLiteral("quality")).toString();
		const MediaConvert::Quality quality = q == QLatin1String("high") ? MediaConvert::Quality::High : q == QLatin1String("small") ? MediaConvert::Quality::Small : MediaConvert::Quality::Normal;
		auto *p = new QProcess(this);
		p->setProgram(tool);
		p->setArguments(MediaConvert::ffmpegArgs(input, output, *target, quality, Languages::isVideoFile(input), false, MediaConvert::ffmpegEncoders()));
		p->setProcessChannelMode(QProcess::MergedChannels);
		note(tr("Converting %1 to %2…").arg(QFileInfo(input).fileName(), target->label));
		connect(p, &QProcess::finished, this, [this, p, output, done](int code, QProcess::ExitStatus status) {
			const QByteArray log = p->readAll().right(1500);
			p->deleteLater();
			const QFileInfo out(output);
			if (status != QProcess::NormalExit || code != 0 || !out.isFile() || out.size() == 0) {
				QFile::remove(output); // a half-written file is no use
				done(QStringLiteral("ffmpeg failed (exit %1):\n%2").arg(code).arg(QString::fromUtf8(log)), true);
				return;
			}
			Log::info(QStringLiteral("AI"), QStringLiteral("AI converted a file"), { { QStringLiteral("output"), output }, { QStringLiteral("bytes"), out.size() } });
			done(QStringLiteral("Converted: %1 (%2 bytes)").arg(output).arg(out.size()), false);
		});
		QTimer::singleShot(qMax(10, Settings::intValue("ai.chat.commandTimeout")) * 1000, p, [p] { p->kill(); });
		p->start();
		return true;
	}
	if (call.name == QLatin1String("record_window")) {
		bool inside = false;
		const QString path = resolvePath(a.value(QStringLiteral("path")).toString(), &inside);
		const QString suffix = QFileInfo(path).suffix().toLower();
		const int seconds = qBound(1, a.value(QStringLiteral("seconds")).toInt(5), ScreenRecorder::MaxSeconds);
		if (suffix != QLatin1String("gif") && suffix != QLatin1String("mp4")) {
			done(QStringLiteral("The file must end in .gif or .mp4."), true);
			return true;
		}
		if (MediaConvert::ffmpeg().isEmpty()) {
			done(QStringLiteral("ffmpeg is not installed."), true);
			return true;
		}
		if (!permitted(int(AiPermissions::Kind::Record), path, inside, false, QString(), tr("AI wants to record RYTE's window"),
				tr("Record RYTE's window for %n second(s) into %1? Everything RYTE shows meanwhile is recorded.", nullptr, seconds).arg(QDir::toNativeSeparators(path)))
			|| (!inside && !permitted(int(AiPermissions::Kind::WriteFile), path, false, false, QString(), tr("AI wants to create a file"), tr("Create %1?").arg(QDir::toNativeSeparators(path))))) {
			done(QStringLiteral("The user did not allow the recording."), true);
			return true;
		}
		auto *recorder = new ScreenRecorder(this);
		QString error;
		if (!recorder->start(window(), qBound(5, a.value(QStringLiteral("fps")).toInt(15), 30), &error)) {
			recorder->deleteLater();
			done(QStringLiteral("Could not record: %1").arg(error), true);
			return true;
		}
		note(tr("● Recording RYTE's window for %n second(s)…", nullptr, seconds));
		QTimer::singleShot(seconds * 1000, recorder, [this, recorder, path, done] {
			recorder->stop();
			const int frames = recorder->frames();
			recorder->save(path, [this, recorder, path, frames, done](bool ok, const QString &error) {
				recorder->deleteLater();
				const QFileInfo out(path);
				if (!ok || !out.isFile() || out.size() == 0) {
					done(QStringLiteral("Recording failed: %1").arg(error), true);
					return;
				}
				Log::info(QStringLiteral("AI"), QStringLiteral("AI recorded RYTE's window"), { { QStringLiteral("output"), path }, { QStringLiteral("frames"), frames } });
				note(tr("Recording saved: %1").arg(QDir::toNativeSeparators(path)));
				done(QStringLiteral("Recorded %1 frames into %2 (%3 bytes)").arg(frames).arg(path).arg(out.size()), false);
			});
		});
		return true;
	}
	return false;
}
