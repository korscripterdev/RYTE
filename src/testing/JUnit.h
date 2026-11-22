#pragma once

// JUnit tests in Java and Kotlin projects built with Gradle or Maven: found in the source, run
// through the build tool (one test, a class or all), and read back from the JUnit XML reports
// (build/test-results for Gradle, target/surefire-reports for Maven).
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace JUnit {

struct Found
{
	QString className; // fully qualified: "com.example.CalcTest"
	QString method;    // "adds" or "adds two numbers" (Kotlin backticks)
	int line = 0;      // 0-based
};

// The test methods of one source file (@Test, @ParameterizedTest, @RepeatedTest, @TestFactory,
// @TestTemplate; JUnit 4 and 5, Kotlin's kotlin.test).
QList<Found> scan(const QString &source, bool kotlin);
bool isTestSource(const QString &path); // under src/test/… or named *Test / *Tests / *IT

enum class Tool { None, Gradle, Maven };
struct Module
{
	Tool tool = Tool::None;
	QString dir;     // the module with build.gradle(.kts) or pom.xml
	QString runDir;  // where to start the build tool (the wrapper's folder for Gradle)
};
Module moduleOf(const QString &file, const QString &root);

// The command for `tests` ("Class#method", or "Class" for a whole class; empty: all).
QStringList command(const Module &m, const QString &gradle, const QStringList &tests, QString *program);

enum class Result { Passed, Failed, Skipped };
// "com.example.CalcTest#adds" → result, from every report in the module written after `since`.
QHash<QString, Result> readReports(const Module &m, const QDateTime &since, QString *failures = nullptr);
QHash<QString, Result> parseReport(const QByteArray &xml, QString *failures = nullptr);

} // namespace JUnit
