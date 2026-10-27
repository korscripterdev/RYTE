#pragma once

#include <QSplitter>
#include <QSplitterHandle>

// Splitter of the editor area: double-clicking the line between two groups makes the
// groups of that row (or column) the same size again.
class EditorSplitter : public QSplitter
{
public:
	explicit EditorSplitter(Qt::Orientation orientation, QWidget *parent = nullptr)
		: QSplitter(orientation, parent)
	{
	}

	void equalize()
	{
		QList<int> sizes;
		for (int i = 0; i < count(); ++i) {
			sizes << 1000;
		}
		setSizes(sizes);
	}

protected:
	QSplitterHandle *createHandle() override
	{
		struct Handle : QSplitterHandle
		{
			using QSplitterHandle::QSplitterHandle;
			void mouseDoubleClickEvent(QMouseEvent *) override
			{
				if (auto *s = dynamic_cast<EditorSplitter *>(splitter())) {
					s->equalize();
				}
			}
		};
		return new Handle(orientation(), this);
	}
};
