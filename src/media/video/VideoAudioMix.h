#pragma once

#include "media/audio/AudioDsp.h"
#include "media/video/VideoProject.h"

#include <functional>

// The sound of a video project: every audible clip's part of its source, at its speed (the pitch
// kept), volume and fades, placed on the timeline and mixed. Pure code over decoded sound.
namespace VideoAudioMix {

// A source file's whole sound (any rate); null when it has none.
using SourceSound = std::function<const AudioDsp::Buffer *(const QString &source)>;

bool isAudible(const VideoProject::Project &p, const VideoProject::Clip &c, const VideoProject::MediaInfo &info);

// The timeline from `from` to `to` seconds as stereo at `rate`.
AudioDsp::Buffer mix(const VideoProject::Project &p, double from, double to, int rate, const SourceSound &sound,
	const QHash<QString, VideoProject::MediaInfo> &infos);

} // namespace VideoAudioMix
