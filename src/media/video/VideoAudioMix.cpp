#include "media/video/VideoAudioMix.h"

#include <cmath>

namespace VideoAudioMix {

using VideoProject::Clip;
using VideoProject::Project;
using VideoProject::Track;

bool isAudible(const Project &p, const Clip &c, const VideoProject::MediaInfo &info)
{
	if (c.kind != Clip::Media || c.muted || c.volume <= 0 || !info.hasAudio) return false;
	if (c.track < 0 || c.track >= p.tracks.size()) return false;
	const Track &track = p.tracks[c.track];
	return !track.muted && track.volume > 0;
}

AudioDsp::Buffer mix(const Project &p, double from, double to, int rate, const SourceSound &sound, const QHash<QString, VideoProject::MediaInfo> &infos)
{
	const qint64 total = qMax<qint64>(0, qint64(std::llround((to - from) * rate)));
	AudioDsp::Buffer out = AudioDsp::make(2, rate, total);
	if (!sound) return out;
	for (const Clip &original : p.clips) {
		if (!isAudible(p, original, infos.value(original.source))) continue;
		Clip c = original;
		if (c.end() <= from || c.start >= to) continue;
		// A clip that starts before the rendered part begins later in its source.
		if (c.start < from) {
			c.in += (from - c.start) * c.speed;
			c.start = from;
		}
		const double dur = qMin(c.end(), to) - c.start;
		if (dur <= 0.001) continue;
		const AudioDsp::Buffer *src = sound(c.source);
		if (!src || src->isEmpty()) continue;
		// The source part, at the mix's rate and in stereo, then its speed with the pitch kept.
		const qint64 a = qBound<qint64>(0, qint64(c.in * src->rate), src->frames());
		const qint64 b = qBound<qint64>(a, qint64((c.in + dur * c.speed) * src->rate), src->frames());
		AudioDsp::Buffer part = AudioDsp::convert(AudioDsp::slice(*src, { a, b }), 2, rate);
		if (part.isEmpty()) continue;
		if (std::fabs(c.speed - 1) > 1e-6) {
			AudioDsp::timeStretch(part, { 0, part.frames() }, 1.0 / c.speed);
		}
		const double gain = c.volume * p.tracks[c.track].volume;
		const qint64 n = part.frames();
		// The fades are measured on the original clip, so a part keeps its place in them.
		for (qint64 i = 0; i < n; ++i) {
			const double t = c.start + double(i) / rate;
			const double g = gain * (original.fadeIn > 0 || original.fadeOut > 0 ? [&] {
				double f = 1;
				const double into = t - original.start, left = original.end() - t;
				if (original.fadeIn > 0 && into < original.fadeIn) f *= qBound(0.0, into / original.fadeIn, 1.0);
				if (original.fadeOut > 0 && left < original.fadeOut) f *= qBound(0.0, left / original.fadeOut, 1.0);
				return f;
			}() : 1.0);
			for (auto &ch : part.channels) ch[size_t(i)] = float(ch[size_t(i)] * g);
		}
		AudioDsp::mixIn(out, qint64(std::llround((c.start - from) * rate)), part, 1.0);
	}
	// mixIn may run past the end with the last clip.
	if (out.frames() > total) out = AudioDsp::slice(out, { 0, total });
	return out;
}

} // namespace VideoAudioMix
