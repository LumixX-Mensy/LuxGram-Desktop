// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_snow.h"

#include "ayu/ayu_settings.h"
#include "ayu/features/lux/lux_styles.h"
#include "base/random.h"
#include "base/timer.h"
#include "core/application.h"
#include "ui/style/style_core.h"
#include "ui/ui_utility.h"

#include <QtGui/QPainter>
#include <QtGui/QRadialGradient>
#include <QtGui/QtEvents>
#include <QtWidgets/QWidget>
#include <cmath>

namespace Lux {
namespace {

constexpr auto kCount = 90;
constexpr auto kFrame = crl::time(33);
constexpr auto kCovered = crl::time(150);
constexpr auto kLookAgain = crl::time(1000);
constexpr auto kRestAfter = 45 * crl::time(1000);

struct Flake {
	float64 x = 0.;
	float64 y = 0.;
	float64 size = 0.;
	float64 sway = 0.;
	bool falling = false;
};

[[nodiscard]] float64 Part() {
	return base::RandomIndex(1 << 20) / float64(1 << 20);
}

[[nodiscard]] float64 Px(float64 value) {
	return value * style::Scale() / 100.;
}

// A window of its own that lets the mouse through: flakes over the chats must
// not make the chats repaint thirty times a second.
class Snow final : public QWidget {
public:
	explicit Snow(not_null<QWidget*> window);

	void refresh();

protected:
	void paintEvent(QPaintEvent *e) override;
	bool eventFilter(QObject *object, QEvent *e) override;

private:
	[[nodiscard]] bool canSnow() const;
	[[nodiscard]] bool resting() const;
	void tick();
	void start(Flake &flake, bool anywhere) const;
	[[nodiscard]] QRect area(const Flake &flake) const;
	void prepareFlakes();
	void sleep(bool looking);

	const not_null<QWidget*> _window;
	std::array<Flake, kCount> _flakes;
	QImage _soft;
	QImage _crystal;
	base::Timer _timer;
	crl::time _last = 0;

};

std::vector<QPointer<Snow>> &All() {
	static auto result = std::vector<QPointer<Snow>>();
	return result;
}

Snow::Snow(not_null<QWidget*> window)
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

bool Snow::canSnow() const {
	return SnowsNow()
		&& AyuSettings::getInstance().luxSnow()
		&& _window->isVisible()
		&& !_window->isMinimized();
}

bool Snow::resting() const {
	return !_window->isActiveWindow()
		|| (crl::now() - Core::App().lastNonIdleTime() > kRestAfter);
}

void Snow::refresh() {
	if (!canSnow()) {
		_timer.cancel();
		_last = 0;
		if (!isHidden()) {
			hide();
		}
		return;
	}
	if (geometry() != _window->geometry()) {
		setGeometry(_window->geometry());
	}
	if (!_timer.isActive()) {
		tick();
	}
}

bool Snow::eventFilter(QObject *object, QEvent *e) {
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
	case QEvent::WindowActivate:
		Ui::PostponeCall(this, [=] { refresh(); });
		break;
	default: break;
	}
	return QWidget::eventFilter(object, e);
}

void Snow::start(Flake &flake, bool anywhere) const {
	// Small ones are far away: they are slower and there are more of them.
	const auto close = Part() * Part();
	flake.size = Px(1.6 + 5.0 * close);
	flake.x = Part() * width();
	flake.y = anywhere
		? (Part() * height())
		: (-flake.size * 2 - Part() * Px(60));
	flake.sway = Part() * 6.28;
	flake.falling = true;
}

QRect Snow::area(const Flake &flake) const {
	const auto half = flake.size * 1.5 + 1.;
	return QRectF(
		flake.x - half,
		flake.y - half,
		half * 2,
		half * 2).toAlignedRect();
}

void Snow::sleep(bool looking) {
	_last = 0;
	if (!isHidden()) {
		hide();
	}
	if (looking) {
		// Nobody was here for a while, the snow goes on when they are back.
		_timer.callOnce(kLookAgain);
	}
}

void Snow::tick() {
	if (!canSnow()) {
		sleep(false);
		return;
	} else if (Core::App().luxMediaViewCovers()) {
		_last = 0; // stands still behind an open photo
		_timer.callOnce(kCovered);
		return;
	}
	const auto rests = resting();
	if (isHidden()) {
		if (rests) {
			sleep(_window->isActiveWindow());
			return;
		}
		setGeometry(_window->geometry());
		for (auto &flake : _flakes) {
			start(flake, !_soft.isNull() ? false : true);
			if (!_soft.isNull()) {
				flake.y -= Part() * height() * 0.6;
			}
		}
		prepareFlakes();
		show();
	}

	const auto now = crl::now();
	const auto passed = _last ? std::min((now - _last) / 1000., 0.1) : 0.;
	_last = now;

	auto dirty = QRegion();
	auto any = false;
	for (auto &flake : _flakes) {
		if (!flake.falling) {
			if (rests) {
				continue;
			}
			start(flake, false);
		}
		any = true;
		dirty += area(flake);
		const auto close = flake.size / Px(7.);
		flake.sway += passed * (0.7 + close);
		flake.y += passed * Px(34 + 78 * close);
		flake.x += passed * Px(12) * std::sin(flake.sway);
		if (flake.y > height() + flake.size) {
			flake.falling = false;
		} else {
			dirty += area(flake);
		}
	}
	if (!any) {
		sleep(_window->isActiveWindow());
		return;
	}
	update(dirty);
	_timer.callOnce(kFrame);
}

void Snow::prepareFlakes() {
	if (!_soft.isNull()) {
		return;
	}
	const auto ratio = style::DevicePixelRatio();
	const auto side = int(std::ceil(Px(16.))) * ratio;
	const auto center = side / 2.;
	const auto create = [&] {
		auto result = QImage(
			QSize(side, side),
			QImage::Format_ARGB32_Premultiplied);
		result.fill(Qt::transparent);
		return result;
	};
	_soft = create();
	{
		auto p = QPainter(&_soft);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(Qt::NoPen);
		auto light = QRadialGradient(QPointF(center, center), center);
		light.setColorAt(0., QColor(255, 255, 255));
		light.setColorAt(0.42, QColor(255, 255, 255, 0xF2));
		light.setColorAt(1., QColor(255, 255, 255, 0));
		p.setBrush(light);
		p.drawEllipse(QPointF(center, center), center, center);
	}
	_crystal = create();
	auto p = QPainter(&_crystal);
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(QPen(
		QColor(255, 255, 255),
		side * 0.075,
		Qt::SolidLine,
		Qt::RoundCap));
	for (auto i = 0; i != 6; ++i) {
		p.save();
		p.translate(center, center);
		p.rotate(60 * i);
		p.translate(-center, -center);
		const auto from = QPointF(center, side * 0.25);
		p.drawLine(QPointF(center, center), QPointF(center, side * 0.06));
		p.drawLine(from, QPointF(center - side * 0.12, side * 0.13));
		p.drawLine(from, QPointF(center + side * 0.12, side * 0.13));
		p.restore();
	}
}

void Snow::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	for (const auto &flake : _flakes) {
		if (!flake.falling || !e->region().intersects(area(flake))) {
			continue;
		}
		const auto close = flake.size / Px(7.);
		const auto half = flake.size;
		p.setOpacity(0.55 + 0.45 * std::min(close, 1.));
		if (close > 0.5) {
			p.save();
			p.translate(flake.x, flake.y);
			p.rotate(flake.sway * 20);
			p.drawImage(QRectF(-half, -half, half * 2, half * 2), _crystal);
			p.restore();
		} else {
			p.drawImage(
				QRectF(
					flake.x - half,
					flake.y - half,
					half * 2,
					half * 2),
				_soft);
		}
	}
}

} // namespace

void AttachSnow(not_null<QWidget*> window) {
	auto &all = All();
	all.erase(
		ranges::remove_if(all, [](const QPointer<Snow> &snow) {
			return snow.isNull();
		}),
		end(all));
	all.push_back(new Snow(window));
}

void RefreshSnow() {
	for (const auto &snow : All()) {
		if (snow) {
			snow->refresh();
		}
	}
}

} // namespace Lux
