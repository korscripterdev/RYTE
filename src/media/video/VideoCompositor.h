#pragma once

#include "media/video/VideoProject.h"

#include <QImage>
#include <QSize>

#include <functional>

// One picture of a video project at a time: every visible clip drawn in track order with its
// position, scale, rotation, opacity, fades, colour correction, grey and blur; titles and colour
// cards drawn here too. Pure drawing (QPainter), so the preview, the export and the tests share it.
namespace VideoCompositor {

using VideoProject::Clip;
using VideoProject::Project;

// The source picture of a media or picture clip at `sourceSeconds` (null when there is none).
using SourcePicture = std::function<QImage(const Clip &clip, double sourceSeconds)>;

// `infos` tells which media files have pictures (sound-only files draw nothing).
QImage compose(const Project &p, double t, QSize size, const SourcePicture &source, const QHash<QString, VideoProject::MediaInfo> &infos);

bool drawsPicture(const Project &p, const Clip &c, const VideoProject::MediaInfo &info);
double sourceTime(const Clip &c, double t); // in + (t − start) × speed
double fadeFactor(const Clip &c, double t);	// 0–1 from the fades
QImage titlePicture(const Clip &c, QSize projectSize);
// Brightness, contrast, saturation, grey and blur on a picture (ARGB32 premultiplied).
void correct(QImage &img, const Clip &c);

} // namespace VideoCompositor
