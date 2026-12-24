// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_sleigh.h"

#include "ayu/ayu_settings.h"
#include "ayu/features/lux/sleigh/lux_santa.h"
#include "base/event_filter.h"
#include "ui/effects/animations.h"
#include "ui/rp_widget.h"
#include "ui/style/style_core.h"
#include "ui/ui_utility.h"
#include "styles/palette.h"

#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QRadialGradient>
#include <atomic>
#include <thread>

namespace Lux {
namespace {

// A frame that comes late moves the sleigh on by no more than this: it goes
// slower for a moment, but doesn't jump.
constexpr auto kLongestFrame = crl::time(24);

// The flight was drawn for a second and a half, it goes by this much faster.
constexpr auto kSpeed = 1.3;

constexpr auto kGlassDetail = 1.5; // pixels for a unit, the glass is soft
constexpr auto kGlassRows = 48;
constexpr auto kGlassHelpers = 3;
constexpr auto kBallSide = 64;

[[nodiscard]] QColor FromArgb(uint32 color) {
	return QColor::fromRgba(color);
}

// A white ball without an edge, drawn once and then only made larger or
// smaller.
[[nodiscard]] QPixmap Ball(bool cloud) {
	auto image = QImage(
		QSize(kBallSide, kBallSide),
		QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	auto p = QPainter(&image);
	const auto half = kBallSide / 2.;
	auto gradient = QRadialGradient(QPointF(half, half), half);
	if (cloud) {
		gradient.setColorAt(0., QColor(255, 255, 255, 242));
		gradient.setColorAt(0.45, QColor(226, 240, 255, 140));
		gradient.setColorAt(1., QColor(200, 225, 255, 0));
	} else {
		gradient.setColorAt(0., QColor(255, 255, 255, 255));
		gradient.setColorAt(0.3, QColor(246, 251, 255, 255));
		gradient.setColorAt(0.6, QColor(190, 220, 250, 158));
		gradient.setColorAt(1., QColor(150, 195, 240, 0));
	}
	p.fillRect(image.rect(), gradient);
	p.end();
	return Ui::PixmapFromImage(std::move(image));
}

class Painter final : public SantaPainter {
public:
	Painter(QPainter &p, const QPixmap &snow, const QPixmap &cloud)
	: _p(p)
	, _snow(snow)
	, _cloud(cloud) {
	}

	void save() override {
		_p.save();
	}
	void restore() override {
		_p.restore();
	}
	void move(float x, float y) override {
		_p.translate(x, y);
	}
	void turn(float angle) override {
		_p.rotate(angle * 180. / M_PI);
	}
	void scale(float by) override {
		_p.scale(by, by);
	}

	void start() override {
		_path = QPainterPath();
		_path.setFillRule(Qt::WindingFill);
	}
	void moveTo(float x, float y) override {
		_path.moveTo(x, y);
	}
	void lineTo(float x, float y) override {
		_path.lineTo(x, y);
	}
	void curveTo(
			float x1,
			float y1,
			float x2,
			float y2,
			float x,
			float y) override {
		_path.cubicTo(x1, y1, x2, y2, x, y);
	}
	void close() override {
		_path.closeSubpath();
	}
	void oval(float x, float y, float rx, float ry, float angle) override {
		auto path = QPainterPath();
		path.addEllipse(QPointF(), rx, ry);
		auto place = QTransform();
		place.translate(x, y);
		place.rotate(angle * 180. / M_PI);
		_path.addPath(place.map(path));
	}
	void box(float x, float y, float w, float h, float radius) override {
		_path.addRoundedRect(QRectF(x, y, w, h), radius, radius);
	}

	void fill(uint32_t color) override {
		_p.fillPath(_path, FromArgb(color));
	}
	void fill(const SantaGradient &gradient) override {
		const auto count = int(gradient.colors.size());
		const auto set = [&](QGradient &&to) {
			for (auto i = 0; i != count; ++i) {
				to.setColorAt(
					i / float64(std::max(count - 1, 1)),
					FromArgb(gradient.colors[i]));
			}
			_p.fillPath(_path, to);
		};
		if (gradient.round) {
			set(QRadialGradient(
				QPointF(gradient.x1, gradient.y1),
				gradient.x2));
		} else {
			set(QLinearGradient(
				gradient.x1,
				gradient.y1,
				gradient.x2,
				gradient.y2));
		}
	}
	void stroke(uint32_t color, float width) override {
		_p.strokePath(
			_path,
			QPen(
				FromArgb(color),
				width,
				Qt::SolidLine,
				Qt::RoundCap,
				Qt::RoundJoin));
	}

	void ball(
			float x,
			float y,
			float radius,
			float alpha,
			bool cloud) override {
		if (alpha <= 0. || radius <= 0.) {
			return;
		}
		const auto was = _p.opacity();
		_p.setOpacity(was * std::min(alpha, 1.f));
		_p.drawPixmap(
			QRectF(x - radius, y - radius, radius * 2., radius * 2.),
			cloud ? _cloud : _snow,
			QRectF(0, 0, kBallSide, kBallSide));
		_p.setOpacity(was);
	}

private:
	QPainter &_p;
	const QPixmap &_snow;
	const QPixmap &_cloud;
	QPainterPath _path;

};

// Several threads draw the glass, whoever is free takes the next rows.
void DrawGlass(
		QImage &to,
		float unit,
		const ArcPicture &before,
		const ArcPicture &after,
		const ArcMoment &moment) {
	struct Work {
		std::atomic<int> next = 0;
		std::atomic<int> left = 0;
		Fn<void(int)> draw;
	};
	const auto pixels = reinterpret_cast<uint32_t*>(to.bits());
	const auto stride = int(to.bytesPerLine() / 4);
	const auto width = to.width();
	const auto height = to.height();
	const auto parts = (height + kGlassRows - 1) / kGlassRows;
	const auto work = std::make_shared<Work>();
	work->left = parts;
	work->draw = [=](int part) {
		DrawArc(
			pixels,
			width,
			height,
			stride,
			unit,
			before,
			after,
			moment,
			false,
			part * kGlassRows,
			(part + 1) * kGlassRows);
	};
	const auto help = [=] {
		// Who comes too late finds nothing to do and touches nothing.
		while (true) {
			const auto part = work->next.fetch_add(1);
			if (part >= parts) {
				return;
			}
			work->draw(part);
			work->left.fetch_sub(1);
		}
	};
	for (auto i = 0; i != kGlassHelpers; ++i) {
		crl::async(help);
	}
	help();
	while (work->left.load() > 0) {
		std::this_thread::yield();
	}
}

class Sleigh final : public Ui::RpWidget {
public:
	Sleigh(not_null<QWidget*> parent, QPixmap old);

	void start();

protected:
	void paintEvent(QPaintEvent *e) override;

private:
	[[nodiscard]] ArcPicture picture(const QImage &image) const;
	void prepareGlass(const ArcMoment &moment);
	void finish();
	void fit();

	const not_null<QWidget*> _body;
	const QPixmap _taken; // the old account as it was
	const QPoint _takenAt; // and its place in the window
	const float64 _unit = 1.; // how large a unit is in the window
	QPixmap _old;
	std::optional<Santa> _santa;
	bool _started = false;
	const QPixmap _snow;
	const QPixmap _cloud;
	QImage _before;
	QImage _after;
	QImage _glass;
	Ui::Animations::Basic _animation;
	crl::time _last = 0;
	float64 _at = 0.;
	bool _grabbing = false;

};

Sleigh::Sleigh(not_null<QWidget*> parent, QPixmap old)
: RpWidget(parent)
, _body(parent)
, _taken(std::move(old))
, _takenAt(parent->mapTo(parent->window(), QPoint()))
, _unit(style::Scale() / 100.)
, _old(_taken)
, _snow(Ball(false))
, _cloud(Ball(true))
, _animation([=](crl::time now) {
	const auto passed = _last
		? std::clamp(now - _last, crl::time(0), kLongestFrame)
		: crl::time(0);
	_last = now;
	_at += passed * kSpeed / 1000.;
	update();
	if (_at < _santa->all()) {
		return true;
	}
	crl::on_main(this, [=] {
		finish();
	});
	return false;
}) {
	setAttribute(Qt::WA_TransparentForMouseEvents);
	setGeometry(parent->rect());
	show();
	raise();

	// The folders at the left come and go with the accounts, so until the
	// flight begins the old account only has to stay where it was. Later what
	// the window shows can't be stretched, a new size ends it all.
	base::install_event_filter(this, parent, [=](not_null<QEvent*> e) {
		const auto type = e->type();
		if (!_started) {
			if (type == QEvent::Resize || type == QEvent::Move) {
				fit();
			}
		} else if (type == QEvent::Resize && _body->size() != size()) {
			hide();
			deleteLater();
		}
		return base::EventFilterResult::Continue;
	});
}

void Sleigh::fit() {
	setGeometry(_body->rect());
	const auto shift = _takenAt - _body->mapTo(_body->window(), QPoint());
	const auto ratio = _taken.devicePixelRatio();
	if (shift.isNull() && size() * ratio == _taken.size()) {
		_old = _taken;
	} else if (!size().isEmpty()) {
		auto moved = QPixmap(size() * ratio);
		moved.setDevicePixelRatio(ratio);
		moved.fill(st::windowBg->c);
		QPainter(&moved).drawPixmap(shift, _taken);
		_old = std::move(moved);
	}
	update();
}

void Sleigh::finish() {
	hide();
	deleteLater();
}

void Sleigh::start() {
	fit();
	raise();
	_started = true;
	_santa.emplace(width() / _unit, height() / _unit);
	const auto prepare = [](QPixmap from) {
		auto image = from.toImage().convertToFormat(QImage::Format_RGB32);
		image.setDevicePixelRatio(1.);
		return image;
	};
	_before = prepare(_old);
	_grabbing = true;
	_after = prepare(Ui::GrabWidget(_body));
	_grabbing = false;
	if (_before.isNull() || _after.isNull()) {
		hide();
		deleteLater();
		return;
	}
	const auto detail = std::min(
		_unit * style::DevicePixelRatio(),
		kGlassDetail);
	_glass = QImage(
		(QSizeF(size()) / _unit * detail).toSize(),
		QImage::Format_ARGB32_Premultiplied);
	_glass.fill(Qt::transparent);
	_animation.start();
}

ArcPicture Sleigh::picture(const QImage &image) const {
	return {
		reinterpret_cast<const uint32_t*>(image.constBits()),
		image.width(),
		image.height(),
		int(image.bytesPerLine() / 4),
		float(image.width() * _unit / width()),
	};
}

void Sleigh::prepareGlass(const ArcMoment &moment) {
	DrawGlass(
		_glass,
		float(_glass.width() * _unit / width()),
		picture(_before),
		picture(_after),
		moment);
}

void Sleigh::paintEvent(QPaintEvent *e) {
	if (_grabbing) {
		return;
	}
	auto p = QPainter(this);
	if (_glass.isNull()) { // the new account makes itself ready below
		p.drawPixmap(0, 0, _old);
		return;
	}
	const auto at = float(_at);
	const auto moment = _santa->moment(at);
	const auto pulls = (at < _santa->gone());
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	if (moment.handX <= 0.f) {
		p.drawPixmap(0, 0, _old);
	} else if (pulls) {
		// The edge of the old account lies under the middle of the glass.
		const auto h = height() / _unit;
		auto rest = QPainterPath();
		constexpr auto kSteps = 48;
		for (auto i = 0; i <= kSteps; ++i) {
			const auto y = h * i / kSteps;
			const auto u = (y - moment.handY) / h;
			const auto r = std::sqrt(1. + 9. * u * u);
			const auto slope = moment.sag * 9. * u / (r * h);
			const auto x = moment.handX
				- moment.sag * (r - 1.)
				- kArcBack * std::sqrt(1. + slope * slope);
			const auto point = QPointF(x, y) * _unit;
			if (i) {
				rest.lineTo(point);
			} else {
				rest.moveTo(point);
			}
		}
		rest.lineTo(width() + 1., height());
		rest.lineTo(width() + 1., 0.);
		rest.closeSubpath();
		p.save();
		p.setClipPath(rest);
		p.drawPixmap(QPointF(26. * moment.done * _unit, 0.), _old);
		if (moment.done * 26. > 0.5) { // keeps the edge of the window
			p.setClipRect(
				QRectF(0., 0., 26. * moment.done * _unit, height()),
				Qt::IntersectClip);
			p.drawPixmap(0, 0, _old);
		}
		p.restore();
		prepareGlass(moment);
		p.drawImage(QRectF(rect()), _glass);
	}
	p.scale(_unit, _unit);
	auto painter = Painter(p, _snow, _cloud);
	_santa->drawBehind(painter, at);
	_santa->drawTeam(painter, at);
	_santa->drawFront(painter, at);
}

QPointer<Sleigh> Shown;

} // namespace

void ShowSleigh(not_null<QWidget*> body) {
	if (!AyuSettings::getInstance().luxSleigh()
		|| anim::Disabled()
		|| !body->isVisible()
		|| body->window()->isMinimized()
		|| body->size().isEmpty()) {
		return;
	} else if (const auto before = Shown.data()) {
		before->hide();
		before->deleteLater();
	}
	const auto sleigh = Ui::CreateChild<Sleigh>(
		body.get(),
		Ui::GrabWidget(body));
	Shown = sleigh;

	// The new account needs a moment, nothing must jump because of it.
	crl::on_main(sleigh, [=] {
		crl::on_main(sleigh, [=] {
			sleigh->start();
		});
	});
}

} // namespace Lux
