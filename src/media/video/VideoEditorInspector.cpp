// Video editor › the inspector: the selected clip's properties.
#include "media/video/VideoEditor.h"

#include "core/Env.h"
#include "office/common/EditorKit.h"

#include <cmath>

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>

using namespace VideoProject;

void VideoEditor::refreshInspector()
{
	m_updating = true;
	const int i = m_project.clipIndex(m_selected);
	m_inspector->setEnabled(i >= 0);
	if (i >= 0) {
		const Clip &c = m_project.clips[i];
		m_start->setValue(c.start);
		m_in->setValue(c.in);
		m_out->setValue(c.out);
		m_speed->setValue(c.speed);
		m_volume->setValue(c.volume);
		m_mute->setChecked(c.muted);
		m_opacity->setValue(c.opacity);
		m_x->setValue(c.x);
		m_y->setValue(c.y);
		m_scale->setValue(c.scale);
		m_rotation->setValue(c.rotation);
		m_fadeIn->setValue(c.fadeIn);
		m_fadeOut->setValue(c.fadeOut);
		m_brightness->setValue(c.brightness);
		m_contrast->setValue(c.contrast);
		m_saturation->setValue(c.saturation);
		m_blur->setValue(c.blur);
		m_gray->setChecked(c.grayscale);
		m_text->setText(c.text);
		m_fontSize->setValue(c.fontSize);
		m_text->setEnabled(c.kind == Clip::Title);
		m_fontSize->setEnabled(c.kind == Clip::Title);
	}
	m_updating = false;
	m_timecode->setText(timecode(m_playhead, m_project.fps) + QStringLiteral(" / ") + timecode(m_project.duration(), m_project.fps));
}
