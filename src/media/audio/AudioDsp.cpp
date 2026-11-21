#include "media/audio/AudioDsp.h"
#include "media/audio/AudioDspInternal.h"

#include <climits>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

using namespace AudioDsp::Internal;

namespace AudioDsp {

Buffer make(int channels, int rate, qint64 frames)
{
	Buffer b;
	b.rate = rate;
	b.channels.assign(size_t(qMax(1, channels)), std::vector<float>(size_t(qMax<qint64>(0, frames)), 0.f));
	return b;
}

QString timeText(double seconds)
{
	const bool neg = seconds < 0;
	seconds = std::fabs(seconds);
	const int m = int(seconds / 60);
	const double s = seconds - m * 60;
	return (neg ? QStringLiteral("-") : QString()) + QStringLiteral("%1:%2").arg(m).arg(s, 6, 'f', 3, QLatin1Char('0'));
}

// ---- Files ----------------------------------------------------------------------------------

// ---- Edits ----------------------------------------------------------------------------------

// ---- Effects --------------------------------------------------------------------------------

// ---- Analysis --------------------------------------------------------------------------------

} // namespace AudioDsp
