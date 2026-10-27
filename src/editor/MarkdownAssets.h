#pragma once

#include <QString>
#include <QStringList>

class QImage;

// Images dropped or pasted into a Markdown file are stored next to it (in the
// "markdown.imageFolder" folder, assets/ by default) and linked with ![](assets/…).
namespace MarkdownAssets {

// Whether a path is an image a Markdown preview can show (png, jpg, gif, svg, webp …).
bool isImage(const QString &path);
// Path of target relative to the folder of fromFile, with forward slashes.
QString relativePath(const QString &fromFile, const QString &target);
// Links for image files: files outside the Markdown file's folder are copied into the
// asset folder first. Returns an empty string and sets error when nothing could be linked.
QString linksForFiles(const QString &markdownPath, const QStringList &images, QString *error);
// Saves clipboard image data (a screenshot) as a PNG in the asset folder and returns its link.
QString linkForImage(const QString &markdownPath, const QImage &image, QString *error);

} // namespace MarkdownAssets
