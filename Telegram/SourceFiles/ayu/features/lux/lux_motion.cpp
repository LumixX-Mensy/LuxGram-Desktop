// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_motion.h"

#include "ayu/ayu_settings.h"
#include "ayu/features/lux/lux_text.h"
#include "base/random.h"
#include "base/timer.h"
#include "core/application.h"
#include "ui/style/style_core.h"
#include "ui/ui_utility.h"

#include <QtGui/QLinearGradient>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QRadialGradient>
#include <QtGui/QtEvents>
#include <QtWidgets/QWidget>
#include <cmath>

namespace Lux {
namespace {

constexpr auto kPi = 3.14159265358979;

// Particles are small and move each frame of the screen. The big lights are
// soft and slow, they do not need more than this.
constexpr auto kFrame = crl::time(16);
constexpr auto kCovered = crl::time(150);
constexpr auto kSlowFrame = crl::time(33);

// The lights are drawn that much smaller: they have no edges to lose.
constexpr auto kSoftPart = 8;

struct Particle {
	float64 x = 0.;
	float64 y = 0.;
	float64 size = 0.;
	float64 turn = 0.;
	float64 age = 0.;
	float64 life = 1.;
};

[[nodiscard]] float64 Part() {
	return base::RandomIndex(1 << 20) / float64(1 << 20);
}

[[nodiscard]] float64 Px(float64 value) {
	return value * style::Scale() / 100.;
}

[[nodiscard]] QImage Transparent(QSize size) {
	auto result = QImage(size, QImage::Format_ARGB32_Premultiplied);
	result.fill(Qt::transparent);
	return result;
}

[[nodiscard]] QImage Glow(int side, QColor color) {
	auto result = Transparent(QSize(side, side));
	auto p = QPainter(&result);
	p.setRenderHint(QPainter::Antialiasing);
	const auto center = side / 2.;
	auto middle = color;
	middle.setAlpha(0x73);
	auto edge = color;
	edge.setAlpha(0);
	auto light = QRadialGradient(QPointF(center, center), center);
	light.setColorAt(0., color);
	light.setColorAt(0.45, middle);
	light.setColorAt(1., edge);
	p.setPen(Qt::NoPen);
	p.setBrush(light);
	p.drawEllipse(QPointF(center, center), center, center);
	return result;
}

[[nodiscard]] QImage Petal(int side) {
	auto result = Transparent(QSize(side, side));
	auto p = QPainter(&result);
	p.setRenderHint(QPainter::Antialiasing);
	const auto at = [&](float64 x, float64 y) {
		return QPointF(side * x, side * y);
	};
	auto path = QPainterPath(at(0.5, 0.96));
	path.cubicTo(at(0.02, 0.7), at(0.1, 0.2), at(0.34, 0.06));
	path.lineTo(at(0.5, 0.2));
	path.lineTo(at(0.66, 0.06));
	path.cubicTo(at(0.9, 0.2), at(0.98, 0.7), at(0.5, 0.96));
	auto light = QLinearGradient(0, 0, 0, side);
	light.setColorAt(0., QColor(0xFF, 0xD9, 0xE8));
	light.setColorAt(1., QColor(0xFF, 0x8F, 0xB8));
	p.fillPath(path, light);
	return result;
}

[[nodiscard]] QImage Bubble(int side) {
	auto result = Transparent(QSize(side, side));
	auto p = QPainter(&result);
	p.setRenderHint(QPainter::Antialiasing);
	const auto color = QColor(255, 255, 255, 0xBF);
	const auto width = side * 0.055;
	p.setPen(QPen(color, width));
	p.setBrush(Qt::NoBrush);
	const auto center = QPointF(side / 2., side / 2.);
	p.drawEllipse(center, side / 2. - width, side / 2. - width);
	p.setPen(Qt::NoPen);
	p.setBrush(color);
	p.drawEllipse(
		QPointF(side * 0.36, side * 0.32),
		side * 0.08,
		side * 0.08);
	return result;
}

// A window of its own that lets the mouse through, as the snow has it.
class Moving final : public QWidget {
public:
	explicit Moving(not_null<QWidget*> window);

	void refresh();

protected:
	void paintEvent(QPaintEvent *e) override;
	bool eventFilter(QObject *object, QEvent *e) override;

private:
	[[nodiscard]] Motion wanted() const;
	[[nodiscard]] bool particles() const;
	[[nodiscard]] QRect area(const Particle &particle) const;
	[[nodiscard]] QRegion frameArea() const;
	void tick();
	void make(Motion kind);
	void start(Particle &particle, bool anywhere) const;
	void move(Particle &particle, float64 seconds) const;
	[[nodiscard]] float64 alpha(const Particle &particle) const;
	void renderLights();
	void paintFrame(QPainter &p) const;
	void paintGrid(QPainter &p) const;

	const not_null<QWidget*> _window;
	base::Timer _timer;
	Motion _kind = Motion::Off;
	std::vector<Particle> _particles;
	std::vector<QImage> _lights;
	QImage _picture;
	QImage _soft;
	QImage _frameA;
	QImage _frameB;
	QSize _made;
	float64 _clock = 0.;
	float64 _shown = 0.;
	crl::time _last = 0;

};

std::vector<QPointer<Moving>> &All() {
	static auto result = std::vector<QPointer<Moving>>();
	return result;
}

Moving::Moving(not_null<QWidget*> window)
: QWidget(
	window,
	Qt::Tool
		| Qt::FramelessWindowHint
		| Qt::NoDropShadowWindowHint
		| Qt::WindowDoesNotAcceptFocus
		| Qt::WindowTransparentForInput)
, _window(window)
, _timer([=] { tick(); }) {
	setAttribute(Qt::WA_TranslucentBackground);
	setAttribute(Qt::WA_NoSystemBackground);
	setAttribute(Qt::WA_ShowWithoutActivating);
	setAttribute(Qt::WA_TransparentForMouseEvents);
	setFocusPolicy(Qt::NoFocus);
	hide();
	window->installEventFilter(this);
}

Motion Moving::wanted() const {
	return (_window->isVisible() && !_window->isMinimized())
		? Motion(std::clamp(
			AyuSettings::getInstance().luxMotion(),
			0,
			int(Motion::Grid)))
		: Motion::Off;
}

void Moving::refresh() {
	if (wanted() == Motion::Off) {
		_timer.cancel();
		_last = 0;
		_kind = Motion::Off;
		hide();
	} else if (!_timer.isActive()) {
		tick();
	}
}

bool Moving::eventFilter(QObject *object, QEvent *e) {
	switch (e->type()) {
	case QEvent::Move:
	case QEvent::Resize:
		if (!isHidden()) {
			setGeometry(_window->geometry());
		}
		break;
	case QEvent::Show:
	case QEvent::Hide:
	case QEvent::WindowStateChange:
		Ui::PostponeCall(this, [=] { refresh(); });
		break;
	default: break;
	}
	return QWidget::eventFilter(object, e);
}

bool Moving::particles() const {
	return (_kind == Motion::Ocean)
		|| (_kind == Motion::Fireflies)
		|| (_kind == Motion::Stardust)
		|| (_kind == Motion::Sakura);
}

void Moving::make(Motion kind) {
	_kind = kind;
	_made = size();
	_lights.clear();
	_particles.clear();
	_picture = _soft = _frameA = _frameB = QImage();
	_shown = 0.;

	const auto ratio = style::DevicePixelRatio();
	const auto side = [&](float64 value) {
		return std::max(int(std::ceil(Px(value))) * ratio, 8);
	};
	const auto area = std::min(
		width() * float64(height()) / (Px(400) * Px(850)),
		5.);
	const auto light = [&](uint32 color) {
		_lights.push_back(Glow(256, QColor::fromRgb(color)));
	};
	auto count = 0;
	switch (kind) {
	case Motion::Aurora:
		light(0x2DFFB3);
		light(0x35C9FF);
		light(0xA66BFF);
		break;
	case Motion::Ocean:
		light(0x0F7BFF);
		light(0x16D5E8);
		light(0x1B4BD1);
		_picture = Bubble(side(24));
		count = int(14 * area);
		break;
	case Motion::Fireflies:
		_picture = Glow(side(22), QColor(0xFF, 0xE0, 0x66));
		count = int(18 * area);
		break;
	case Motion::Stardust:
		_picture = Glow(side(12), QColor(255, 255, 255));
		count = int(52 * area);
		break;
	case Motion::Sakura:
		_picture = Petal(side(20));
		count = int(22 * area);
		break;
	case Motion::Neon: {
		const auto outline = [&](QColor color) {
			auto result = Transparent(size() * ratio);
			result.setDevicePixelRatio(ratio);
			auto p = QPainter(&result);
			p.setRenderHint(QPainter::Antialiasing);
			p.setBrush(Qt::NoBrush);
			const auto corner = Px(8.);
			for (auto i = 6; i >= 0; --i) {
				// Wide and weak outside, thin and bright at the edge.
				color.setAlpha(i ? 0x20 : 0xFF);
				p.setPen(QPen(color, Px(i ? 5. * i : 2.)));
				p.drawRoundedRect(QRectF(rect()), corner, corner);
			}
			return result;
		};
		_frameA = outline(QColor(0xFF, 0x2F, 0xD0));
		_frameB = outline(QColor(0x23, 0xE7, 0xFF));
	} break;
	default: break;
	}
	_particles.resize(count);
	for (auto &particle : _particles) {
		start(particle, true);
	}
}

void Moving::start(Particle &particle, bool anywhere) const {
	particle.x = Part() * width();
	particle.turn = Part() * 2 * kPi;
	switch (_kind) {
	case Motion::Fireflies:
		particle.y = height() * (0.12 + 0.85 * Part());
		particle.size = Px(4 + 5 * Part());
		particle.life = 6.;
		break;
	case Motion::Stardust:
		particle.y = Part() * height();
		particle.size = Px(1 + 2 * Part());
		particle.life = 3 + 2 * Part();
		break;
	case Motion::Sakura:
		particle.x = width() * (0.05 + 1.25 * Part());
		particle.y = anywhere ? (Part() * height()) : -Px(16);
		particle.size = Px(4 + 5 * Part());
		particle.life = 1000.; // Until it has fallen.
		break;
	default:
		particle.y = anywhere
			? (height() * (0.5 + 0.5 * Part()))
			: (height() + Px(12));
		particle.size = Px(2 + 7 * Part());
		particle.life = 9.;
		break;
	}
	particle.age = (anywhere && particle.life < 100.)
		? (Part() * particle.life)
		: 0.;
}

void Moving::move(Particle &particle, float64 seconds) const {
	particle.age += seconds;
	const auto close = particle.size / Px(9);
	switch (_kind) {
	case Motion::Fireflies:
		particle.turn += seconds * (Part() - 0.5) * 3;
		particle.x += seconds * Px(14) * std::cos(particle.turn);
		particle.y += seconds * Px(14) * std::sin(particle.turn);
		break;
	case Motion::Stardust:
		particle.y -= seconds * Px(6);
		break;
	case Motion::Sakura:
		particle.turn += seconds * (0.4 + close);
		particle.y += seconds * Px(40 + 24 * close);
		particle.x -= seconds * Px(14 + 8 * std::sin(particle.turn));
		break;
	default:
		particle.y -= seconds * Px(30 + 26 * close);
		particle.x += seconds
			* Px(6)
			* std::sin(particle.turn + particle.age);
		break;
	}
	if (particle.age >= particle.life
		|| particle.y > height() + Px(20)
		|| particle.y < -Px(20)) {
		start(particle, false);
	}
}

float64 Moving::alpha(const Particle &particle) const {
	const auto part = std::clamp(particle.age / particle.life, 0., 1.);
	switch (_kind) {
	case Motion::Fireflies: return std::sin(kPi * part);
	case Motion::Stardust: return 0.8 * std::sin(kPi * part);
	case Motion::Sakura: return 0.85;
	default: return 0.7 * (1. - part);
	}
}

QRect Moving::area(const Particle &particle) const {
	const auto half = particle.size * 1.5 + 1.;
	return QRectF(
		particle.x - half,
		particle.y - half,
		half * 2,
		half * 2).toAlignedRect();
}

QRegion Moving::frameArea() const {
	const auto skip = int(std::ceil(Px(18)));
	return QRegion(rect()).subtracted(
		rect().marginsRemoved({ skip, skip, skip, skip }));
}

void Moving::tick() {
	const auto kind = wanted();
	if (kind == Motion::Off) {
		refresh();
		return;
	} else if (Core::App().luxMediaViewCovers()) {
		// It is seen through the background of an open photo: there anything
		// that moves looks like flickering, so it stands still for that time.
		_last = 0;
		_timer.callOnce(kCovered);
		return;
	}
	if (isHidden() || geometry() != _window->geometry()) {
		setGeometry(_window->geometry());
	}
	if (_kind != kind || _made != size()) {
		make(kind);
		update();
	}
	if (isHidden()) {
		show();
	}
	const auto now = crl::now();
	const auto seconds = _last ? std::min((now - _last) / 1000., 0.1) : 0.;
	_last = now;
	_clock += seconds;
	_shown = std::min(_shown + seconds / 0.8, 1.);

	auto dirty = QRegion();
	for (auto &particle : _particles) {
		dirty += area(particle);
		move(particle, seconds);
		dirty += area(particle);
	}
	if (!_lights.empty()) {
		renderLights();
		update();
	} else if (_kind == Motion::Neon) {
		update(frameArea());
	} else if (_kind == Motion::Grid) {
		const auto horizon = int(height() * 0.64);
		update(0, horizon, width(), height() - horizon);
	} else {
		update(dirty);
	}
	_timer.callOnce(particles() && _lights.empty() ? kFrame : kSlowFrame);
}

void Moving::renderLights() {
	const auto size = QSize(
		std::max(width() / kSoftPart, 1),
		std::max(height() / kSoftPart, 1));
	if (_soft.size() != size) {
		_soft = QImage(size, QImage::Format_ARGB32_Premultiplied);
	}
	_soft.fill(Qt::transparent);
	auto p = QPainter(&_soft);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	p.setOpacity(0.2 * _shown);
	const auto top = (_kind == Motion::Aurora) ? -0.05 : 0.62;
	for (auto i = 0; i != int(_lights.size()); ++i) {
		const auto period = 11. + 4. * i;
		const auto x = size.width() * (0.5
			+ 0.42 * ((i % 2) ? 1 : -1) * std::cos(kPi * _clock / period));
		const auto y = size.height() * (top + 0.12 + 0.1 * i);
		const auto half = size.height()
			* 0.18
			* (1. + 0.25 * std::sin(kPi * _clock / (period * 0.6)));
		p.drawImage(
			QRectF(
				x - size.width() * 0.75,
				y - half,
				size.width() * 1.5,
				half * 2),
			_lights[i]);
	}
}

void Moving::paintFrame(QPainter &p) const {
	const auto beat = kPi * _clock / 3.2;
	p.setOpacity(0.8 * _shown * std::pow(std::sin(beat), 2));
	p.drawImage(0, 0, _frameA);
	p.setOpacity(0.8 * _shown * std::pow(std::cos(beat), 2));
	p.drawImage(0, 0, _frameB);
}

// The floor runs towards the viewer.
void Moving::paintGrid(QPainter &p) const {
	const auto horizon = height() * 0.64;
	const auto depth = height() - horizon;
	const auto middle = width() / 2.;
	auto fade = QLinearGradient(0, horizon, 0, height() * 0.9);
	fade.setColorAt(0., QColor(0xFF, 0x4F, 0xD8, 0));
	fade.setColorAt(1., QColor(0xFF, 0x4F, 0xD8, 0x66));
	p.setRenderHint(QPainter::Antialiasing);
	p.setOpacity(_shown);
	p.setPen(QPen(fade, Px(1.2)));
	const auto lines = int(std::ceil(width() / Px(14.))) / 2 + 1;
	for (auto i = -lines; i <= lines; ++i) {
		p.drawLine(
			QPointF(middle + i * Px(14), horizon),
			QPointF(middle + i * Px(140), height()));
	}
	const auto run = std::fmod(_clock, 1.8) / 1.8;
	for (auto i = 0; i != 12; ++i) {
		const auto near_ = 1. / (1. + (i + 1 - run) * 0.42);
		const auto y = horizon + depth * near_;
		p.drawLine(QPointF(0, y), QPointF(width(), y));
	}
}

void Moving::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	if (_kind == Motion::Neon) {
		paintFrame(p);
		return;
	} else if (_kind == Motion::Grid) {
		paintGrid(p);
		return;
	}
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	if (!_lights.empty() && !_soft.isNull()) {
		p.drawImage(rect(), _soft);
	}
	for (const auto &particle : _particles) {
		if (!e->region().intersects(area(particle))) {
			continue;
		}
		const auto half = particle.size;
		p.setOpacity(alpha(particle) * _shown);
		if (_kind == Motion::Sakura) {
			p.save();
			p.translate(particle.x, particle.y);
			p.rotate(particle.turn * 57);
			p.drawImage(QRectF(-half, -half, half * 2, half * 2), _picture);
			p.restore();
		} else {
			p.drawImage(
				QRectF(
					particle.x - half,
					particle.y - half,
					half * 2,
					half * 2),
				_picture);
		}
	}
}

} // namespace

std::vector<QString> MotionNames() {
	return {
		Text("Off", "Выключен"),
		Text("Northern lights", "Северное сияние"),
		Text("Neon pulse", "Неоновый пульс"),
		Text("Ocean", "Океан"),
		Text("Fireflies", "Светлячки"),
		Text("Stardust", "Звёздная пыль"),
		Text("Sakura", "Сакура"),
		Text("Cyber grid", "Кибер-сетка"),
	};
}

void AttachMotion(not_null<QWidget*> window) {
	auto &all = All();
	all.erase(
		ranges::remove_if(all, [](const QPointer<Moving> &moving) {
			return moving.isNull();
		}),
		end(all));
	all.push_back(new Moving(window));
}

void RefreshMotion() {
	for (const auto &moving : All()) {
		if (moving) {
			moving->refresh();
		}
	}
}

} // namespace Lux
