// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

namespace Lux {

// The ghost of LuxGram folded like a paper plane.
void PaintSendPlane(QPainter &p, QPointF center, float64 size, QColor color);

// The colours of the "Send" button, the first one is used by default.
struct SendColor {
	const char *en = nullptr;
	const char *ru = nullptr;
	QColor top;
	QColor bottom;
};
[[nodiscard]] const std::vector<SendColor> &SendColors();

// The "Send" button: a drop of glass in the chosen colour.
void PaintSendButton(QPainter &p, QRectF circle, bool over, bool disabled);

// The strip of a recorded voice message: glass, darker where it is cut off.
void PaintVoiceStrip(
	QPainter &p,
	QRect rect,
	QRect chosen,
	QColor color,
	QColor under);

// The drop with the play button and the time.
void PaintVoicePill(QPainter &p, QRect rect);

} // namespace Lux
