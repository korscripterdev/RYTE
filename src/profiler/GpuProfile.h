#pragma once
#include <QList>
#include <QString>
namespace GpuProfile {
struct Line {QString file;int line=0;QString metric;QString unit;double value=0;};
struct Report {QList<Line> lines;QString error;};
Report parse(const QString &csv);
}
