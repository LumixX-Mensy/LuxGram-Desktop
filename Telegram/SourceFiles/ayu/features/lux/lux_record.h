// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

namespace Lux {

// The button of a voice message while it is recorded: glass with a light that
// runs around it, faster when the voice is louder. The center is at (0, 0).
void PaintRecordButton(
	QPainter &p,
	float64 radius,
	QColor color,
	QColor under,
	float64 level,
	crl::time now);

} // namespace Lux
