#include "office/viewers/OfficeDoc.h"
#include "office/viewers/OfficeDocInternal.h"

#include "core/Zip.h"

using namespace Office::Internal;

namespace Office {

QString Paragraph::plain() const
{
	QString out;
	for (const Run &r : runs) {
		out += r.text;
	}
	return out;
}

// ---------------------------------------------------------------------------
// OLE compound files and HWP 5
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Output
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Spreadsheets and slides
// ---------------------------------------------------------------------------

} // namespace Office
