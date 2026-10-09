#include "git/GitGraphLayout.h"

void layoutLanes(QList<GraphCommit> &commits)
{
	QStringList lanes;
	for (GraphCommit &c : commits) {
		c.before = lanes;
		int lane = int(lanes.indexOf(c.hash));
		if (lane < 0) {
			lane = int(lanes.indexOf(QString()));
			if (lane < 0) {
				lane = int(lanes.size());
				lanes << QString();
			}
		}
		for (int i = 0; i < lanes.size(); ++i) {
			if (i != lane && lanes.at(i) == c.hash) {
				lanes[i].clear(); // other children join here
			}
		}
		lanes[lane] = c.parents.value(0);
		for (int p = 1; p < c.parents.size(); ++p) {
			if (lanes.contains(c.parents.at(p))) {
				continue;
			}
			int free = -1;
			for (int i = 0; i < lanes.size(); ++i) {
				if (i != lane && lanes.at(i).isEmpty()) {
					free = i;
					break;
				}
			}
			if (free < 0) {
				lanes << c.parents.at(p);
			} else {
				lanes[free] = c.parents.at(p);
			}
		}
		while (!lanes.isEmpty() && lanes.last().isEmpty()) {
			lanes.removeLast();
		}
		c.lane = lane;
		c.after = lanes;
	}
}
