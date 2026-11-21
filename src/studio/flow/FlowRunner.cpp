// Flows › running a flow step by step (breakpoints, variables, the step limit).
#include "studio/flow/Flow.h"

#include "studio/flow/FlowInternal.h"

#include <cmath>

using namespace Flow::Internal;

namespace Flow {

Runner::Runner(const Graph &graph)
	: m_graph(graph)
	, m_current(graph.startId())
{
}

void Runner::fail(const QString &message)
{
	m_error = message;
	m_errorNode = m_current;
	m_current.clear();
}

bool Runner::step()
{
	if (m_current.isEmpty()) {
		return false;
	}
	const int i = m_graph.indexOf(m_current);
	if (i < 0) {
		fail(QStringLiteral("missing step"));
		return false;
	}
	const Node &n = m_graph.nodes.at(i);
	++m_steps;
	QString error;
	QString port = QStringLiteral("next");
	if (n.type == QLatin1String("print")) {
		const QVariant v = evaluate(n.props.value(QStringLiteral("text")), m_variables, &error);
		if (error.isEmpty()) {
			m_output << display(v);
		}
	} else if (n.type == QLatin1String("set")) {
		const QString name = n.props.value(QStringLiteral("variable")).trimmed();
		if (!isValidName(name)) {
			error = QStringLiteral("'%1' is not a variable name (letters, digits and _, not starting with a digit)").arg(name);
		} else {
			const QVariant v = evaluate(n.props.value(QStringLiteral("value")), m_variables, &error);
			if (error.isEmpty()) {
				m_variables.insert(name, v);
			}
		}
	} else if (n.type == QLatin1String("if") || n.type == QLatin1String("while")) {
		const QVariant v = evaluate(n.props.value(QStringLiteral("condition")), m_variables, &error);
		const bool yes = error.isEmpty() && truthy(v);
		port = n.type == QLatin1String("if") ? (yes ? QStringLiteral("then") : QStringLiteral("else")) : (yes ? QStringLiteral("loop") : QStringLiteral("done"));
	} else if (n.type == QLatin1String("end")) {
		m_current.clear();
		return false;
	}
	if (!error.isEmpty()) {
		fail(error);
		return false;
	}
	m_current = m_graph.next(n.id, port);
	return !m_current.isEmpty();
}

void Runner::run(const QSet<QString> &breakpoints, int maxSteps)
{
	const int limit = m_steps + maxSteps;
	while (step()) {
		if (breakpoints.contains(m_current)) {
			return;
		}
		if (m_steps >= limit) {
			fail(QStringLiteral("stopped after %1 steps; is there a loop that never ends?").arg(maxSteps));
			return;
		}
	}
}

} // namespace Flow
