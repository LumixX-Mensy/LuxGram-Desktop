// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_send.h"

#include "ayu/ayu_settings.h"
#include "ui/painter.h"
#include "ui/style/style_core.h"
#include "styles/style_chat_helpers.h"

#include <QtGui/QLinearGradient>
#include <QtGui/QPainterPath>

namespace Lux {
namespace {

constexpr auto kSide = 58.;

[[nodiscard]] const QPainterPath &Plane() {
	static const auto result = [] {
		auto path = QPainterPath();
		path.setFillRule(Qt::OddEvenFill);
		path.moveTo(59.6, 25.4);
		path.cubicTo(56.4, 37.6, 54, 49.6, 52, 59.8);
		path.cubicTo(51.4, 62.8, 48.2, 63.6, 46.2, 61.4);
		path.cubicTo(44.2, 59.2, 42, 56.4, 39.2, 57.2);
		path.cubicTo(36.4, 58, 35, 61.8, 32, 60.6);
		path.cubicTo(29.8, 59.7, 29.4, 57, 29.4, 54.4);
		path.lineTo(29.4, 47.6);
		path.lineTo(41, 35.2);
		path.lineTo(25.6, 45.2);
		path.cubicTo(23.8, 46.4, 21.8, 46.4, 20.2, 44.8);
		path.cubicTo(18.2, 42.8, 16.8, 40.4, 14, 41);
		path.cubicTo(11.6, 41.5, 9.4, 43.6, 7, 42.2);
		path.cubicTo(4.4, 40.7, 5, 37.4, 7.6, 36);
		path.cubicTo(17.6, 30.8, 29.2, 23.4, 40.6, 15.4);
		path.cubicTo(46.4, 11.3, 52.6, 9, 57, 12.4);
		path.cubicTo(61.2, 15.7, 60.8, 20.8, 59.6, 25.4);
		path.closeSubpath();
		const auto eye = [&](float64 x, float64 y) {
			auto ellipse = QPainterPath();
			ellipse.addEllipse(QPointF(), 2.9, 3.9);
			auto place = QTransform();
			place.translate(x, y);
			place.rotate(40);
			path.addPath(place.map(ellipse));
		};
		eye(45.4, 20);
		eye(53.6, 26.4);
		return path;
	}();
	return result;
}

void PaintRim(QPainter &p, QRectF rect, float64 alpha) {
	const auto width = 1.1 * style::Scale() / 100.;
	const auto line = rect.marginsRemoved(
		{ width / 2., width / 2., width / 2., width / 2. });
	auto light = QLinearGradient(rect.topLeft(), rect.bottomLeft());
	light.setColorAt(0., QColor(255, 255, 255, int(190 * alpha)));
	light.setColorAt(0.4, QColor(255, 255, 255, int(38 * alpha)));
	light.setColorAt(0.7, QColor(255, 255, 255, int(30 * alpha)));
	light.setColorAt(1., QColor(255, 255, 255, int(102 * alpha)));
	p.setBrush(Qt::NoBrush);
	p.setPen(QPen(QBrush(light), width));
	p.drawRoundedRect(line, line.height() / 2., line.height() / 2.);
	p.setPen(Qt::NoPen);
}

} // namespace

void PaintSendPlane(
		QPainter &p,
		QPointF center,
		float64 size,
		QColor color) {
	auto hq = PainterHighQualityEnabler(p);
	p.save();
	p.translate(center);
	p.scale(size / kSide, size / kSide);
	p.translate(-33.5, -36.5);
	p.setPen(Qt::NoPen);
	p.setBrush(color);
	p.drawPath(Plane());
	p.restore();
}

const std::vector<SendColor> &SendColors() {
	static const auto result = std::vector<SendColor>{
		{ "Blue", "Синий", QColor(0x3F, 0x97, 0xFF), QColor(0x15, 0x60, 0xD8) },
		{ "Purple", "Фиолетовый", QColor(0x9A, 0x5C, 0xFF), QColor(0x4A, 0x1F, 0xB0) },
		{ "Turquoise", "Бирюзовый", QColor(0x22, 0xC3, 0xC9), QColor(0x0A, 0x7F, 0x8C) },
		{ "Green", "Зелёный", QColor(0x35, 0xC4, 0x6A), QColor(0x11, 0x7F, 0x3F) },
		{ "Red", "Красный", QColor(0xF5, 0x50, 0x5F), QColor(0xB9, 0x1A, 0x31) },
		{ "Pink", "Розовый", QColor(0xFF, 0x6B, 0xB5), QColor(0xC0, 0x2A, 0x78) },
		{ "Orange", "Оранжевый", QColor(0xFF, 0x9F, 0x2E), QColor(0xD9, 0x6A, 0x0B) },
	};
	return result;
}

void PaintSendButton(QPainter &p, QRectF circle, bool over, bool disabled) {
	auto hq = PainterHighQualityEnabler(p);
	p.save();
	p.setBrushOrigin(0, 0); // The styles with a scene move it.
	p.setPen(Qt::NoPen);
	if (disabled) {
		p.setBrush(st::historyRecordVoiceFg);
	} else {
		auto fill = QLinearGradient(circle.topLeft(), circle.bottomRight());
		const auto &list = SendColors();
		const auto &color = list[std::clamp(
			AyuSettings::getInstance().luxSendColor(),
			0,
			int(list.size()) - 1)];
		fill.setColorAt(0., over ? color.top.lighter(112) : color.top);
		fill.setColorAt(1., over ? color.bottom.lighter(118) : color.bottom);
		p.setBrush(fill);
	}
	p.drawEllipse(circle);
	PaintRim(p, circle, 1.);
	p.restore();
	PaintSendPlane(
		p,
		circle.center(),
		circle.width() * 0.73,
		QColor(255, 255, 255));
}

void PaintVoiceStrip(
		QPainter &p,
		QRect rect,
		QRect chosen,
		QColor color,
		QColor under) {
	if (rect.isEmpty()) {
		return;
	}
	auto hq = PainterHighQualityEnabler(p);
	const auto radius = rect.height() / 2.;
	const auto dark = (under.lightnessF() < 0.5);
	p.save();
	p.setBrushOrigin(0, 0); // The styles with a scene move it.
	p.setPen(Qt::NoPen);
	auto shape = QPainterPath();
	shape.addRoundedRect(rect, radius, radius);

	// White dots lie on it: on a white panel the glass is less clear.
	color.setAlphaF(dark ? 0.4 : 0.8);
	p.fillPath(shape, color);
	if (!chosen.isEmpty() && chosen != rect) {
		auto rest = QPainterPath();
		rest.addRect(chosen);
		p.fillPath(shape.subtracted(rest), QColor(0, 0, 0, 52));
	}
	auto light = QLinearGradient(
		QPointF(0, rect.y()),
		QPointF(0, rect.y() + rect.height()));
	light.setColorAt(0., QColor(255, 255, 255, 87));
	light.setColorAt(0.28, QColor(255, 255, 255, 26));
	light.setColorAt(0.5, QColor(255, 255, 255, 5));
	light.setColorAt(0.75, QColor(255, 255, 255, 5));
	light.setColorAt(1., QColor(255, 255, 255, 51));
	p.fillPath(shape, light);
	PaintRim(p, rect, 1.);
	p.restore();
}

void PaintVoicePill(QPainter &p, QRect rect) {
	auto hq = PainterHighQualityEnabler(p);
	const auto radius = rect.height() / 2.;
	p.save();
	p.setBrushOrigin(0, 0); // The styles with a scene move it.
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(0, 0, 0, 140));
	p.drawRoundedRect(rect, radius, radius);
	p.setBrush(QColor(255, 255, 255, 30));
	p.drawRoundedRect(rect, radius, radius);
	PaintRim(p, rect, 0.8);
	p.restore();
}

} // namespace Lux
