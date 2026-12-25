// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_record.h"

#include "base/random.h"
#include "ui/effects/animation_value.h"
#include "ui/effects/animations.h"
#include "ui/painter.h"
#include "ui/style/style_core.h"
#include "ui/ui_utility.h"
#include "window/themes/window_theme.h"

#include <QtGui/QConicalGradient>
#include <QtGui/QRadialGradient>
#include <QtWidgets/QWidget>
#include <cmath>

namespace Lux {
namespace {

constexpr auto kFlakes = 34;
constexpr auto kGrains = 420;
constexpr auto kFlash = 0.36;
constexpr auto kRing = 0.5;
constexpr auto kSlow = 0.26;

[[nodiscard]] float64 Part() {
	return base::RandomIndex(1 << 20) / float64(1 << 20);
}

[[nodiscard]] float64 Px(float64 value) {
	return value * style::Scale() / 100.;
}

[[nodiscard]] QColor Mix(QColor a, QColor b, float64 part) {
	return anim::color(a, b, std::clamp(part, 0., 1.));
}

[[nodiscard]] QColor WithAlpha(QColor color, float64 alpha) {
	color.setAlphaF(std::clamp(alpha, 0., 1.));
	return color;
}

class Burst final : public QWidget {
public:
	Burst(not_null<QWidget*> parent, QRect place);

protected:
	void paintEvent(QPaintEvent *e) override;

private:
	struct Piece {
		QPointF from;
		QPointF speed;
		float64 size = 0.;
		float64 born = 0.;
		float64 life = 0.;
		float64 sway = 0.;
	};
	[[nodiscard]] Piece piece(float64 fast) const;
	[[nodiscard]] QPointF position(const Piece &piece, float64 age) const;

	const QRectF _place;
	const bool _round = false;
	const QColor _ice;
	std::vector<Piece> _flakes;
	std::vector<Piece> _grains;
	QPainterPath _crystal;
	Ui::Animations::Basic _animation;
	crl::time _started = 0;
	float64 _end = 0.;

};

Burst::Burst(not_null<QWidget*> parent, QRect place)
: QWidget(parent.get())
, _place(place)
, _round(place.width() < place.height() * 1.5)
, _ice(Window::Theme::IsNightMode()
	? QColor(0xEA, 0xF8, 0xFF)
	: QColor(0x4A, 0xAA, 0xF0)) {
	setAttribute(Qt::WA_TransparentForMouseEvents);
	setAttribute(Qt::WA_NoSystemBackground);
	setGeometry(parent->rect());

	for (auto i = 0; i != kFlakes; ++i) {
		auto flake = piece(330.);
		flake.size = Px(3.4 + 5.6 * Part() * Part());
		flake.born = 0.06 + 0.16 * Part();
		flake.life = 0.95 + 0.6 * Part();
		_end = std::max(_end, flake.born + flake.life);
		_flakes.push_back(flake);
	}
	for (auto i = 0; i != kGrains; ++i) {
		auto grain = piece(560.);
		grain.size = Px(0.7 + 1.1 * Part());
		grain.born = 0.08 * Part();
		grain.life = 0.35 + 0.65 * Part();
		_grains.push_back(grain);
	}
	for (auto i = 0; i != 6; ++i) {
		const auto line = [&](float64 x1, float64 y1, float64 x2, float64 y2) {
			const auto turned = [&](float64 x, float64 y) {
				const auto angle = i * M_PI / 3.;
				return QPointF(
					x * std::cos(angle) - y * std::sin(angle),
					x * std::sin(angle) + y * std::cos(angle));
			};
			_crystal.moveTo(turned(x1, y1));
			_crystal.lineTo(turned(x2, y2));
		};
		line(0., 0., 0., -0.9);
		line(0., -0.56, 0.24, -0.8);
		line(0., -0.56, -0.24, -0.8);
		line(0., -0.3, 0.16, -0.46);
		line(0., -0.3, -0.16, -0.46);
	}

	_started = crl::now();
	_animation.init([=](crl::time now) {
		if ((now - _started) / 1000. >= _end) {
			hide();
			deleteLater();
			return false;
		}
		update();
		return true;
	});
	_animation.start();
	raise();
	show();
}

Burst::Piece Burst::piece(float64 fast) const {
	const auto angle = Part() * 2. * M_PI;
	const auto part = 0.35 + 0.6 * Part();
	const auto speed = Px(90. + fast * Part());
	auto result = Piece();
	result.from = _place.center() + QPointF(
		_place.width() / 2. * part * std::cos(angle),
		_place.height() / 2. * part * std::sin(angle));
	result.speed = QPointF(
		speed * std::cos(angle),
		speed * std::sin(angle) * 0.8 - Px(170.));
	if (result.speed.x() > 0.
		&& _place.center().x() > width() * 0.7
		&& Part() < 0.75) {
		result.speed.setX(-result.speed.x()); // There is no room there.
	}
	result.sway = Part() * 2. * M_PI;
	return result;
}

QPointF Burst::position(const Piece &piece, float64 age) const {
	const auto thrown = kSlow * (1. - std::exp(-age / kSlow));
	return piece.from + piece.speed * thrown + QPointF(
		Px(9.) * std::min(1., age * 2.) * std::sin(piece.sway + age * 3.2),
		Px(150.) * age * age / (age + 0.55));
}

void Burst::paintEvent(QPaintEvent *e) {
	const auto t = (crl::now() - _started) / 1000.;
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);
	const auto center = _place.center();
	p.setPen(Qt::NoPen);
	if (t < kFlash) {
		const auto k = t / kFlash;
		const auto light = std::min(1., k * 6.) * (1. - k) * (1. - k * 0.4);
		const auto grow = 0.95 + (1. - (1. - k) * (1. - k));
		auto gradient = QRadialGradient(QPointF(), 1.);
		gradient.setColorAt(0., QColor(255, 255, 255));
		gradient.setColorAt(0.28, QColor(0xFF, 0xED, 0xB0, 0xF2));
		gradient.setColorAt(0.6, QColor(0xFF, 0x9A, 0x2E, 0xB3));
		gradient.setColorAt(1., QColor(0xFF, 0x5A, 0x1A, 0));
		p.save();
		p.translate(center);
		p.scale(
			_place.width() / 2. * (_round ? grow : 0.95 + 0.2 * k),
			_place.height() / 2. * (_round ? grow : grow * 1.6));
		p.setOpacity(light);
		p.setBrush(gradient);
		p.drawEllipse(QPointF(), 1., 1.);
		p.restore();
	}
	if (_round && t > 0.05 && t < kRing) {
		const auto k = (t - 0.05) / (kRing - 0.05);
		const auto radius = _place.width() / 2.
			* (0.9 + 1.1 * (1. - std::pow(1. - k, 3.)));
		p.setPen(QPen(
			WithAlpha(_ice, 0.78 * (1. - k)),
			Px(3. * (1. - k) + 0.4)));
		p.setBrush(Qt::NoBrush);
		p.drawEllipse(center, radius, radius);
		p.setPen(Qt::NoPen);
	}

	// They burn first and get cold on the way.
	for (const auto &grain : _grains) {
		const auto age = t - grain.born;
		if (age <= 0. || age >= grain.life) {
			continue;
		}
		const auto left = 1. - age / grain.life;
		const auto hot = Mix(
			QColor(0xFF, 0xD0, 0x6A),
			QColor(0xFF, 0x5A, 0x1F),
			grain.sway / (2. * M_PI));
		p.setBrush(WithAlpha(
			Mix(hot, _ice, (t - 0.17) / 0.3),
			std::min(1., left * 1.8)));
		p.drawEllipse(position(grain, age), grain.size, grain.size);
	}
	p.setBrush(Qt::NoBrush);
	for (const auto &flake : _flakes) {
		const auto age = t - flake.born;
		if (age <= 0. || age >= flake.life) {
			continue;
		}
		const auto left = 1. - age / flake.life;
		const auto alpha = std::min(1., age * 12.) * std::min(1., left / 0.4);
		const auto size = flake.size * std::min(1., 0.3 + age * 6.);
		p.save();
		p.translate(position(flake, age));
		p.rotate(flake.sway * 57. + (flake.speed.x() > 0. ? 130. : -130.) * age);
		p.scale(size, size);
		p.setPen(QPen(
			WithAlpha(Mix(QColor(0xFF, 0xB3, 0x47), _ice, age / 0.3), alpha),
			0.14,
			Qt::SolidLine,
			Qt::RoundCap));
		p.drawPath(_crystal);
		p.restore();
	}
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

void BurstRecord(not_null<QWidget*> parent, QRect place) {
	if (anim::Disabled() || place.isEmpty() || !parent->isVisible()) {
		return;
	}
	Ui::CreateChild<Burst>(parent.get(), place);
}

} // namespace Lux
