#include "profiler/GpuProfile.h"
#include "data/CsvData.h"
#include <QRegularExpression>
#include <cmath>
GpuProfile::Report GpuProfile::parse(const QString &text)
{
	Report result;const auto csv=CsvData::parse(text,CsvData::guessDelimiter(text,QStringLiteral("csv")),200001);
	if(csv.rows.size()<2){result.error=QStringLiteral("empty-report");return result;}
	if(csv.rows.size()>200000){result.error=QStringLiteral("report-row-limit");return result;}
	QStringList names;for(const auto &field:csv.rows.first())names<<field.text.trimmed();
	auto column=[&](const QStringList &choices){for(int i=0;i<names.size();++i)for(const auto &choice:choices)if(names[i].compare(choice,Qt::CaseInsensitive)==0)return i;return -1;};
	const int file=column({"File","Source File","Source File Name"}),line=column({"Line","Source Line","Line Number"});
	const int metric=column({"Metric","Metric Name"}),value=column({"Value","Metric Value","Nanoseconds"}),unit=column({"Unit","Metric Unit"});
	if(file<0||line<0){result.error=QStringLiteral("missing-file-or-line-column");return result;}
	for(int r=1;r<csv.rows.size();++r){const auto &row=csv.rows[r];auto get=[&](int c){return c>=0&&c<row.size()?row[c].text:QString();};bool ok=false;const int number=get(line).toInt(&ok);if(!ok||number<1||number>10000000||get(file).isEmpty())continue;
		for(int c=0;c<names.size();++c){if(value>=0&&c!=value)continue;if(c==file||c==line||c==metric||c==unit)continue;QString numeric=get(c);numeric.remove(QLatin1Char(','));const double amount=numeric.toDouble(&ok);if(!ok||!std::isfinite(amount)||amount<0)continue;QString metricName=metric>=0?get(metric):names[c];if(metricName.isEmpty())continue;const auto metricUnit=unit>=0?get(unit):names[c].compare(QLatin1String("Nanoseconds"),Qt::CaseInsensitive)==0?QStringLiteral("ns"):QStringLiteral("count");result.lines<<Line{get(file),number,metricName,metricUnit,amount};}
	}
	if(result.lines.isEmpty())result.error=QStringLiteral("no-source-measurements");return result;
}
