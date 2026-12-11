#pragma once

#include <QByteArray>
#include <QList>
#include <QMetaType>
#include <QString>

// A CPU profile as a call tree of sample counts. Node 0 is the root; a function called from
// two places is two nodes (one per call path), like a flame graph shows it. The readers turn
// the output of the samplers RYTE runs into this tree:
//   macOS   /usr/bin/sample "Call graph" text
//   Linux   `perf script` text
//   Python  RYTE's own sampler (JSON, see ProfileRunner)
struct ProfileNode {
	QString name;   // function
	QString module; // binary or library ("busy", "libsystem_c.dylib"); empty for Python
	QString file;   // source file when known
	int line = 0;   // 1-based, 0 when unknown
	qint64 total = 0; // samples in this node and below
	qint64 self = 0;  // samples with this node on top of the stack
	int parent = -1;
	QList<int> children;
};

struct ProfileFrame {
	QString name;
	QString module;
	QString file;
	int line = 0;
};

struct ProfileFunction {
	QString name;
	QString module;
	QString file;
	int line = 0;
	qint64 self = 0;
	qint64 total = 0; // samples where the function is anywhere on the stack (recursion counted once)
};

class Profile
{
public:
	Profile();

	const QList<ProfileNode> &nodes() const { return m_nodes; }
	const ProfileNode &node(int index) const { return m_nodes.at(index); }
	qint64 totalSamples() const { return m_nodes.first().total; }
	bool isEmpty() const { return totalSamples() == 0; }

	// Frames from the outermost call to the innermost.
	void addStack(const QList<ProfileFrame> &stack, qint64 weight);
	QList<ProfileFunction> functions() const;

	static Profile fromSampleText(const QString &text);
	static Profile fromPerfScript(const QString &text);
	static Profile fromPythonJson(const QByteArray &json, QString *error);

private:
	int child(int parent, const ProfileFrame &frame);

	QList<ProfileNode> m_nodes;
};

Q_DECLARE_METATYPE(Profile)
