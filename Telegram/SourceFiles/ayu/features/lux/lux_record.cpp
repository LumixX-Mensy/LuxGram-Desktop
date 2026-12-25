// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_record.h"

#include "ui/effects/animation_value.h"
#include "ui/painter.h"
#include "ui/style/style_core.h"

#include <QtGui/QConicalGradient>
#include <QtGui/QRadialGradient>
#include <QtWidgets/QWidget>
#include <cmath>

namespace Lux {
namespace {

[[nodiscard]] float64 Px(float64 value) {
	return value * style::Scale() / 100.;
}

[[nodiscard]] QColor WithAlpha(QColor color, float64 alpha) {
	color.setAlphaF(std::clamp(alpha, 0., 1.));
	return color;
}

} // namespace

void PaintRecordButton(
		QPainter &p,
		float64 radius,
		QColor color,
		QColor under,
		float64 level,
		crl::time now) {
	if (radius <= 0.) {
		return;
	}
	static auto Last = crl::time();
	static auto Turn = 0.;
	static auto Travel = 0.;
	static auto Loud = 0.;
	const auto seconds = std::clamp((now - Last) / 1000., 0., 0.05);
	Last = now;
	Loud += (level - Loud) * std::min(1., seconds * 9.);
	Turn = std::fmod(Turn + seconds * (50. + 260. * Loud), 360.);
	Travel = std::fmod(Travel + seconds * (0.45 + 0.5 * Loud), 1.);

	const auto light = anim::color(color, QColor(255, 255, 255), 0.22);
	p.setBrush(Qt::NoBrush);
	for (auto i = 0; i != 2; ++i) {
		const auto way = std::fmod(Travel + i * 0.5, 1.);
		const auto seen = std::min(1., Loud * 2.2)
			* std::min(1., way * 5.)
			* (1. - way);
		if (seen < 0.02) {
			continue;
		}
		p.setPen(QPen(WithAlpha(light, 0.75 * seen), Px(2.4 - 1.6 * way)));
		const auto wave = radius * (1. + 0.62 * way);
		p.drawEllipse(QPointF(), wave, wave);
	}

	// The usual button is right below, its icon must not shine through.
	auto cover = QRadialGradient(QPointF(), radius);
	cover.setColorAt(0., under);
	cover.setColorAt(0.6, under);
	cover.setColorAt(0.9, WithAlpha(under, 0.));
	p.setPen(Qt::NoPen);
	p.setBrush(cover);
	p.drawEllipse(QPointF(), radius, radius);

	auto body = QRadialGradient(QPointF(0., -0.25 * radius), 1.25 * radius);
	body.setColorAt(0., WithAlpha(light, 0.55));
	body.setColorAt(0.55, WithAlpha(color, 0.63));
	body.setColorAt(1., WithAlpha(color, 0.88));
	p.setPen(Qt::NoPen);
	p.setBrush(body);
	p.drawEllipse(QPointF(), radius, radius);

	const auto white = [](float64 alpha) {
		return WithAlpha(QColor(255, 255, 255), alpha);
	};
	auto rim = QConicalGradient(QPointF(), 90. - Turn);
	rim.setColorAt(0., white(0.15));
	rim.setColorAt(0.16, white(0.9));
	rim.setColorAt(0.34, white(0.15));
	rim.setColorAt(0.5, white(0.1));
	rim.setColorAt(0.68, white(0.55));
	rim.setColorAt(1., white(0.15));
	const auto width = Px(1.6);
	p.setPen(QPen(QBrush(rim), width));
	p.setBrush(Qt::NoBrush);
	p.drawEllipse(QPointF(), radius - width / 2., radius - width / 2.);
	p.setPen(Qt::NoPen);
}

} // namespace Lux
