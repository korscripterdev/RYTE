#pragma once

#include "log/LogReader.h"

#include <QString>
#include <QStringList>

// Writing events to a file someone can read or share. Only an explicit export makes such a file;
// nothing is sent anywhere. The Log Center exports the log it shows (general unless the private
// one is open) with the rows its filters keep.
namespace Log::Export {

enum class Format { Text, Log, Jsonl, Json, Csv, Html, Zip };

QStringList formatNames(); // "txt", "log", "jsonl", "json", "csv", "html", "zip"
bool formatFromName(const QString &name, Format *out);
QString extension(Format f);

struct Result {
	bool ok = false;
	int events = 0;
	QString error;
};

// `rows`: which rows of `source` (nullptr: all). The zip holds the .jsonl, the .log and a diagnostics
// report. `progress` gets (done, total); returning false from `cancel` stops it.
Result write(const LogSource &source, const std::vector<int> *rows, Format format, const QString &path, const QString &title,
	const std::function<void(int, int)> &progress = {}, const std::atomic<bool> *cancel = nullptr);

// A readable block for one event (the Text format and "Copy").
QString detailText(const Event &e);
QString csvRow(const Event &e);
QString csvHeader();

} // namespace Log::Export
