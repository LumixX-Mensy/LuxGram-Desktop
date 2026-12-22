// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_slider.h"

#include "ayu/features/lux/lux_exposure.h"
#include "ayu/features/lux/lux_text.h"
#include "ui/effects/animations.h"
#include "ui/painter.h"

#include "styles/style_basic.h"
#include "styles/style_widgets.h"

#include <QtGui/QtEvents>
#include <QtWidgets/QApplication>

namespace Lux {
namespace {

constexpr auto kStops = CameraExposure::kStops;

// So close to the mark it is the mark.
constexpr auto kMagnet = 0.025;

constexpr auto kMostZoom = 4.;
constexpr auto kZoomGlide = crl::time(260);

class ExposureSlider final : public Slider {
public:
	ExposureSlider(not_null<QWidget*> parent, Fn<void(int)> changed);

private:
	float64 position() const override;
	float64 origin() const override;
	QString label() const override;
	void moveTo(float64 position, bool click) override;
	void step(bool more) override;
	void wheel(float64 steps) override;
	void reset() override;
	void paintPicture(
		QPainter &p,
		QPointF center,
		bool more,
		const QColor &color) const override;

	void change(int value);

	const Fn<void(int)> _changed;
	int _value = 0;
	float64 _wheel = 0.;

};

ExposureSlider::ExposureSlider(
	not_null<QWidget*> parent,
	Fn<void(int)> changed)
: Slider(parent, Text("Exposure", "Яркость съёмки"))
, _changed(std::move(changed)) {
}

float64 ExposureSlider::position() const {
	return (_value + kStops) / float64(2 * kStops);
}

float64 ExposureSlider::origin() const {
	return 0.5;
}

QString ExposureSlider::label() const {
	return !_value
		? Text("Auto", "Авто")
		: ((_value < 0 ? u"−"_q : u"+"_q) + QString::number(std::abs(_value)));
}

void ExposureSlider::moveTo(float64 position, bool click) {
	change(int(std::round(position * 2 * kStops)) - kStops);
}

void ExposureSlider::step(bool more) {
	change(_value + (more ? 1 : -1));
}

void ExposureSlider::wheel(float64 steps) {
	_wheel += steps;
	const auto whole = int(_wheel);
	_wheel -= whole;
	change(_value + whole);
}

void ExposureSlider::reset() {
	change(0);
}

void ExposureSlider::change(int value) {
	value = std::clamp(value, -kStops, kStops);
	if (_value == value) {
		return;
	}
	_value = value;
	update();
	_changed(value);
}

// A small sun on the left, a big one on the right.
void ExposureSlider::paintPicture(
		QPainter &p,
		QPointF center,
		bool more,
		const QColor &color) const {
	const auto body = Px(more ? 3.8 : 2.4);
	const auto reach = Px(more ? 8.5 : 6.);
	const auto ray = Px(more ? 2.6 : 1.6);
	p.setPen(Qt::NoPen);
	p.setBrush(color);
	p.drawEllipse(center, body, body);
	p.setPen(QPen(color, Px(1.4), Qt::SolidLine, Qt::RoundCap));
	for (auto i = 0; i != 8; ++i) {
		const auto angle = M_PI * i / 4;
		const auto way = QPointF(std::cos(angle), std::sin(angle));
		p.drawLine(center + way * (reach - ray), center + way * reach);
	}
}

class ZoomSlider final : public Slider {
public:
	ZoomSlider(not_null<QWidget*> parent, Fn<void(float64)> changed);

private:
	float64 position() const override;
	float64 origin() const override;
	QString label() const override;
	void moveTo(float64 position, bool click) override;
	void step(bool more) override;
	void wheel(float64 steps) override;
	void reset() override;
	void paintPicture(
		QPainter &p,
		QPointF center,
		bool more,
		const QColor &color) const override;

	void change(float64 value);
	void glideTo(float64 value);

	const Fn<void(float64)> _changed;
	float64 _value = 1.;
	Ui::Animations::Simple _glide;

};

ZoomSlider::ZoomSlider(
	not_null<QWidget*> parent,
	Fn<void(float64)> changed)
: Slider(parent, Text("Zoom", "Зум"))
, _changed(std::move(changed)) {
}

// Every part of the line makes the picture the same number of times larger.
float64 ZoomSlider::position() const {
	return std::log(_value) / std::log(kMostZoom);
}

float64 ZoomSlider::origin() const {
	return 0.;
}

QString ZoomSlider::label() const {
	const auto tenths = int(std::round(_value * 10));
	auto result = QString::number(tenths / 10);
	if (tenths % 10) {
		result += Text(".", ",") + QString::number(tenths % 10);
	}
	return result + u"×"_q;
}

void ZoomSlider::moveTo(float64 position, bool click) {
	const auto value = std::pow(kMostZoom, position);
	if (click) {
		glideTo(value);
	} else {
		_glide.stop();
		change(value);
	}
}

void ZoomSlider::step(bool more) {
	const auto next = more
		? (std::floor(_value + 0.03) + 1.)
		: (std::ceil(_value - 0.03) - 1.);
	glideTo(next);
}

void ZoomSlider::wheel(float64 steps) {
	_glide.stop();
	change(_value * std::pow(1.12, steps));
}

void ZoomSlider::reset() {
	glideTo(1.);
}

// The picture comes closer smoothly, it is in the video.
void ZoomSlider::glideTo(float64 value) {
	const auto from = std::log(_value);
	const auto to = std::log(std::clamp(value, 1., kMostZoom));
	_glide.stop();
	if (from == to) {
		return;
	}
	_glide.start([=] {
		change(std::exp(_glide.value(to)));
	}, from, to, kZoomGlide, anim::sineInOut);
}

void ZoomSlider::change(float64 value) {
	value = std::clamp(value, 1., kMostZoom);
	if (value < 1.005) {
		value = 1.;
	}
	if (_value == value) {
		return;
	}
	_value = value;
	update();
	_changed(value);
}

// A magnifying glass with a minus and one with a plus.
void ZoomSlider::paintPicture(
		QPainter &p,
		QPointF center,
		bool more,
		const QColor &color) const {
	const auto radius = Px(more ? 5.4 : 4.4);
	const auto handle = Px(more ? 3.6 : 2.8);
	const auto sign = radius * 0.45;
	const auto middle = center - QPointF(handle, handle) / 2.6;
	const auto corner = QPointF(radius, radius) * M_SQRT1_2;
	p.setBrush(Qt::NoBrush);
	p.setPen(QPen(color, Px(1.5), Qt::SolidLine, Qt::RoundCap));
	p.drawEllipse(middle, radius, radius);
	p.drawLine(
		middle + corner,
		middle + corner + QPointF(handle, handle));
	p.setPen(QPen(color, Px(1.3), Qt::SolidLine, Qt::RoundCap));
	p.drawLine(middle - QPointF(sign, 0), middle + QPointF(sign, 0));
	if (more) {
		p.drawLine(middle - QPointF(0, sign), middle + QPointF(0, sign));
	}
}

} // namespace

Slider::Slider(not_null<QWidget*> parent, const QString &name)
: RpWidget(parent.get()) {
	resize(int(Px(248)), int(Px(32)));
	setCursor(style::cur_pointer);
	setAccessibleName(name);
}

float64 Slider::Px(float64 value) {
	return style::ConvertScaleExact(value);
}

QRectF Slider::track() const {
	const auto left = Px(40);
	return QRectF(
		left,
		height() / 2. - Px(1.5),
		width() - left - Px(80),
		Px(3));
}

float64 Slider::positionAt(float64 x) const {
	const auto line = track();
	const auto part = (x - line.x()) / line.width();
	return (std::abs(part - origin()) < kMagnet)
		? origin()
		: std::clamp(part, 0., 1.);
}

void Slider::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);

	const auto white = QColor(255, 255, 255);
	const auto faded = QColor(255, 255, 255, 0x55);
	const auto accent = QColor(0xFF, 0xC8, 0x3D);
	const auto cy = height() / 2.;
	const auto line = track();
	const auto now = position();
	const auto standard = origin();
	const auto mark = line.x() + line.width() * standard;
	const auto thumb = line.x() + line.width() * now;

	p.setPen(Qt::NoPen);
	p.setBrush(QColor(0, 0, 0, 0x80));
	p.drawRoundedRect(rect(), cy, cy);

	paintPicture(
		p,
		{ Px(21), cy },
		false,
		(now < standard) ? accent : white);
	paintPicture(
		p,
		{ line.right() + Px(19), cy },
		true,
		(now > standard) ? accent : white);

	p.setPen(Qt::NoPen);
	p.setBrush(faded);
	p.drawRoundedRect(line, line.height() / 2., line.height() / 2.);
	p.drawRect(QRectF(mark - Px(0.75), cy - Px(5), Px(1.5), Px(10)));
	p.setBrush(accent);
	p.drawRect(QRectF(
		std::min(mark, thumb),
		line.y(),
		std::abs(thumb - mark),
		line.height()));
	p.setBrush(white);
	p.drawEllipse(QPointF(thumb, cy), Px(7.5), Px(7.5));

	const auto from = line.right() + Px(32);
	p.setPen((now != standard) ? accent : white);
	p.setFont(st::semiboldFont);
	p.drawText(
		QRectF(from, 0, width() - from - Px(8), height()),
		label(),
		style::al_center);
}

void Slider::mousePressEvent(QMouseEvent *e) {
	if (e->button() != Qt::LeftButton) {
		return;
	}
	const auto x = e->position().x();
	const auto line = track();
	if (x < line.x() - Px(8)) {
		step(false);
	} else if (x <= line.right() + Px(8)) {
		_pressed = true;
		_dragging = false;
		_pressedAt = x;
		moveTo(positionAt(x), true);
	} else if (x <= line.right() + Px(30)) {
		step(true);
	} else {
		reset();
	}
}

void Slider::mouseMoveEvent(QMouseEvent *e) {
	const auto x = e->position().x();
	if (_pressed
		&& !_dragging
		&& std::abs(x - _pressedAt) > QApplication::startDragDistance() / 3) {
		_dragging = true;
	}
	if (_dragging) {
		moveTo(positionAt(x), false);
	}
}

void Slider::mouseReleaseEvent(QMouseEvent *e) {
	_pressed = _dragging = false;
}

void Slider::wheelEvent(QWheelEvent *e) {
	wheel(e->angleDelta().y() / float64(QWheelEvent::DefaultDeltasPerStep));
}

std::unique_ptr<Ui::RpWidget> MakeExposureSlider(
		not_null<QWidget*> parent,
		Fn<void(int)> changed) {
	return std::make_unique<ExposureSlider>(parent, std::move(changed));
}

std::unique_ptr<Ui::RpWidget> MakeZoomSlider(
		not_null<QWidget*> parent,
		Fn<void(float64)> changed) {
	return std::make_unique<ZoomSlider>(parent, std::move(changed));
}

} // namespace Lux
