/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "editor/video/video_quality_slider.h"

#include "ui/painter.h"
#include "ui/text/format_values.h"

#include "styles/style_editor.h"

#include <QtGui/QLinearGradient>
#include <QtGui/QtEvents>

namespace Editor {
namespace {

constexpr auto kGlide = crl::time(260);
constexpr auto kGrip = crl::time(160);
constexpr auto kHighDefinition = 720;

// From the smallest file to the original one.
constexpr auto kColors = std::array{
	0x37D3F7,
	0x2F86FF,
	0x8B5CFF,
	0xFF4F9E,
	0xFFB938,
};

[[nodiscard]] QColor White(float64 opacity) {
	return QColor(255, 255, 255, int(std::round(opacity * 255)));
}

[[nodiscard]] QColor ColorAt(float64 share) {
	const auto at = std::clamp(share, 0., 1.) * (int(kColors.size()) - 1);
	const auto from = std::min(int(at), int(kColors.size()) - 2);
	const auto a = QColor::fromRgb(QRgb(kColors[from]));
	const auto b = QColor::fromRgb(QRgb(kColors[from + 1]));
	const auto part = at - from;
	const auto mix = [&](int x, int y) {
		return int(std::round(x + (y - x) * part));
	};
	return QColor(
		mix(a.red(), b.red()),
		mix(a.green(), b.green()),
		mix(a.blue(), b.blue()));
}

[[nodiscard]] int Px(int value) {
	return style::ConvertScale(value);
}

} // namespace

VideoQualitySlider::VideoQualitySlider(not_null<Ui::RpWidget*> parent)
: RpWidget(parent) {
	setMouseTracking(true);
}

void VideoQualitySlider::setLevels(std::vector<VideoQualityLevel> levels) {
	if (_levels == levels) {
		return;
	}
	const auto was = value();
	_levels = std::move(levels);
	_weights.clear();

	_labels.clear();
	_labels.reserve(_levels.size());
	for (const auto &level : _levels) {
		_labels.push_back(VideoQualityLabel(level));
	}

	// Keep the chosen resolution, not the chosen position; when it is gone,
	// fall back to the original one.
	auto index = int(_levels.size()) - 1;
	for (auto i = 0, count = int(_levels.size()); i != count; ++i) {
		const auto side = _levels[i].shorterSide;
		if (side == was || (was && side > was)) {
			index = i;
			break;
		}
	}
	_index = index;
	_place.stop();
	setVisible(hasChoice());
	update();
	if (value() != was) {
		_valueChanges.fire(value());
	}
}

void VideoQualitySlider::setWeights(std::vector<int64> weights) {
	if (_weights != weights) {
		_weights = std::move(weights);
		update();
	}
}

bool VideoQualitySlider::hasChoice() const {
	return _levels.size() > 1;
}

int VideoQualitySlider::value() const {
	return (_index >= 0 && _index < int(_levels.size()))
		? _levels[_index].shorterSide
		: 0;
}

void VideoQualitySlider::setValue(int shorterSide) {
	for (auto i = 0, count = int(_levels.size()); i != count; ++i) {
		if (_levels[i].shorterSide == shorterSide) {
			_index = i;
			_place.stop();
			update();
			return;
		}
	}
}

void VideoQualitySlider::setIndex(int index, bool notify) {
	const auto count = int(_levels.size());
	index = count ? std::clamp(index, 0, count - 1) : 0;
	if (_index == index) {
		return;
	}
	const auto from = _place.value(share(_index));
	_index = index;
	if (!_pressed) {
		_place.start(
			[=] { update(); },
			from,
			share(_index),
			kGlide,
			anim::easeOutQuint);
	}
	update();
	if (notify) {
		_valueChanges.fire(value());
	}
}

int VideoQualitySlider::resizeGetHeight(int newWidth) {
	return st::videoQualitySliderHeight;
}

float64 VideoQualitySlider::share(int index) const {
	const auto count = int(_levels.size());
	return (count < 2) ? 1. : (index / float64(count - 1));
}

float64 VideoQualitySlider::xOf(float64 share) const {
	const auto side = st::videoQualitySliderKnob / 2.;
	return side + (width() - 2 * side) * share;
}

float64 VideoQualitySlider::shareAt(int x) const {
	const auto from = xOf(0.);
	const auto till = xOf(1.);
	return (till > from)
		? std::clamp((x - from) / (till - from), 0., 1.)
		: 1.;
}

int VideoQualitySlider::closest(float64 share) const {
	return int(std::round(share * (int(_levels.size()) - 1)));
}

VideoQualitySlider::Kind VideoQualitySlider::kind(int index) const {
	const auto side = _levels[index].shorterSide;
	return !side ? Kind::OS : (side >= kHighDefinition) ? Kind::HD : Kind::SD;
}

bool VideoQualitySlider::has(Kind kind) const {
	for (auto i = 0, count = int(_levels.size()); i != count; ++i) {
		if (this->kind(i) == kind) {
			return true;
		}
	}
	return false;
}

QRect VideoQualitySlider::badge(Kind kind) const {
	if (!has(kind)) {
		return QRect();
	}
	const auto size = st::videoQualitySliderBadge;
	const auto skip = Px(6);
	auto before = 0;
	auto count = 0;
	for (const auto other : { Kind::SD, Kind::HD, Kind::OS }) {
		if (has(other)) {
			before += (other < kind) ? 1 : 0;
			++count;
		}
	}
	const auto whole = count * size.width() + (count - 1) * skip;
	return QRect(
		QPoint(
			(width() - whole) / 2 + before * (size.width() + skip),
			0),
		size);
}

std::optional<VideoQualitySlider::Kind> VideoQualitySlider::badgeAt(
		QPoint position) const {
	for (const auto kind : { Kind::SD, Kind::HD, Kind::OS }) {
		if (badge(kind).contains(position)) {
			return kind;
		}
	}
	return std::nullopt;
}

// The best stop of this kind. Pressed once more, the next smaller one of the
// same kind, and round again.
void VideoQualitySlider::press(Kind kind) {
	auto best = -1;
	for (auto i = 0, count = int(_levels.size()); i != count; ++i) {
		if (this->kind(i) == kind) {
			best = i;
		}
	}
	if (best < 0) {
		return;
	}
	const auto again = (this->kind(_index) == kind)
		&& (_index > 0)
		&& (this->kind(_index - 1) == kind);
	setIndex(again ? (_index - 1) : best, true);
}

void VideoQualitySlider::paintEvent(QPaintEvent *e) {
	if (_levels.size() < 2) {
		return;
	}
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);

	const auto shown = _pressed ? _finger : _place.value(share(_index));
	paintTop(p, ColorAt(share(_index)));
	paintLine(p, shown);
	paintLabels(p);
}

void VideoQualitySlider::paintTop(QPainter &p, const QColor &color) {
	const auto height = st::videoQualitySliderBadge.height();
	const auto title = st::videoQualitySliderTitle;
	const auto line = QRect(Px(2), 0, width() - Px(4), height);
	p.setFont(title);
	p.setPen(White(1.));
	p.drawText(line, Qt::AlignLeft | Qt::AlignVCenter, _labels[_index]);
	if (_index < int(_weights.size()) && _weights[_index] > 0) {
		p.setPen(color);
		p.drawText(
			line,
			Qt::AlignRight | Qt::AlignVCenter,
			QString::fromUtf8("≈ ") + Ui::FormatSizeText(_weights[_index]));
	}
	p.setFont(st::videoQualitySliderStyle.font);
	const auto active = kind(_index);
	for (const auto kind : { Kind::SD, Kind::HD, Kind::OS }) {
		const auto rect = badge(kind);
		if (rect.isEmpty()) {
			continue;
		}
		p.setPen(Qt::NoPen);
		p.setBrush((kind == active)
			? color
			: White((_over == kind) ? 0.22 : 0.13));
		p.drawRoundedRect(rect, Px(7), Px(7));
		p.setPen(White((kind == active) ? 1. : 0.7));
		p.drawText(
			rect,
			Qt::AlignCenter,
			(kind == Kind::SD) ? u"SD"_q : (kind == Kind::HD) ? u"HD"_q : u"OS"_q);
	}
}

void VideoQualitySlider::paintLine(QPainter &p, float64 shown) {
	const auto height = float64(st::videoQualitySliderLine);
	const auto knob = float64(st::videoQualitySliderKnob);
	const auto y = st::videoQualitySliderLineTop + knob / 2.;
	const auto middle = xOf(shown);
	const auto grip = _grip.value(_pressed ? 1. : 0.);
	const auto whole = QRectF(0., y - height / 2., width(), height);
	p.setPen(Qt::NoPen);
	p.setBrush(White(0.15));
	p.drawRoundedRect(whole, height / 2., height / 2.);

	auto gradient = QLinearGradient(xOf(0.), 0., xOf(1.), 0.);
	for (auto i = 0, count = int(kColors.size()); i != count; ++i) {
		gradient.setColorAt(
			i / float64(count - 1),
			QColor::fromRgb(QRgb(kColors[i])));
	}
	auto filled = whole;
	filled.setRight(std::min(whole.right(), middle + height / 2.));
	p.setBrush(gradient);
	p.drawRoundedRect(filled, height / 2., height / 2.);

	const auto dot = float64(st::videoQualitySliderDotSize) / 2.;
	for (auto i = 0, count = int(_levels.size()); i != count; ++i) {
		const auto x = xOf(share(i));
		p.setBrush(White((x < middle) ? 0.7 : 0.45));
		p.drawEllipse(QPointF(x, y), dot, dot);
	}

	const auto color = ColorAt(shown);
	const auto center = QPointF(middle, y);
	if (grip > 0.) {
		auto glow = color;
		glow.setAlphaF(0.35 * grip);
		p.setBrush(glow);
		const auto radius = knob / 2. + Px(4) * grip;
		p.drawEllipse(center, radius, radius);
	}
	for (auto i = 3; i != 0; --i) {
		p.setBrush(QColor(0, 0, 0, 22));
		const auto radius = knob / 2. - 1. + i * 0.8;
		p.drawEllipse(center + QPointF(0., 1.), radius, radius);
	}
	p.setBrush(White(1.));
	p.drawEllipse(center, knob / 2. - 1., knob / 2. - 1.);
	p.setBrush(color);
	const auto inner = knob * (0.19 + 0.04 * grip);
	p.drawEllipse(center, inner, inner);
}

void VideoQualitySlider::paintLabels(QPainter &p) {
	const auto top = st::videoQualitySliderLineTop
		+ st::videoQualitySliderKnob
		+ st::videoQualitySliderLabelSkip;
	const auto &font = st::videoQualitySliderStyle.font;
	const auto &small = st::videoQualitySliderWeight;
	const auto count = int(_levels.size());
	const auto room = width() / count;
	const auto paint = [&](int i, const style::font &font, int y, QString text) {
		if (font->width(text) > room) {
			text = font->elided(text, room);
		}
		const auto width = font->width(text);
		const auto x = std::clamp(
			int(std::round(xOf(share(i)) - width / 2.)),
			0,
			std::max(this->width() - width, 0));
		p.setFont(font);
		p.drawText(x, y + font->ascent, text);
	};
	for (auto i = 0; i != count; ++i) {
		p.setPen(White((i == _index) ? 1. : 0.6));
		paint(i, font, top, _labels[i]);
		if (i < int(_weights.size()) && _weights[i] > 0) {
			p.setPen(White((i == _index) ? 0.9 : 0.42));
			paint(i, small, top + font->height, Ui::FormatSizeText(_weights[i]));
		}
	}
}

void VideoQualitySlider::over(QPoint position) {
	const auto now = badgeAt(position);
	if (_over != now) {
		_over = now;
		update();
	}
	const auto top = st::videoQualitySliderLineTop;
	setCursor((now || position.y() >= top)
		? style::cur_pointer
		: style::cur_default);
}

void VideoQualitySlider::mousePressEvent(QMouseEvent *e) {
	if (_levels.size() < 2 || e->button() != Qt::LeftButton) {
		return;
	} else if (const auto kind = badgeAt(e->pos())) {
		press(*kind);
		return;
	} else if (e->pos().y() < st::videoQualitySliderLineTop) {
		return;
	}
	_place.stop();
	_pressed = true;
	_grip.start([=] { update(); }, 0., 1., kGrip);
	_finger = shareAt(e->pos().x());
	setIndex(closest(_finger), true);
	update();
}

void VideoQualitySlider::mouseMoveEvent(QMouseEvent *e) {
	if (_pressed) {
		_finger = shareAt(e->pos().x());
		setIndex(closest(_finger), true);
		update();
	} else {
		over(e->pos());
	}
}

void VideoQualitySlider::mouseReleaseEvent(QMouseEvent *e) {
	if (e->button() != Qt::LeftButton || !base::take(_pressed)) {
		return;
	}
	_grip.start([=] { update(); }, 1., 0., kGrip);
	_place.start(
		[=] { update(); },
		_finger,
		share(_index),
		kGlide,
		anim::easeOutQuint);
	update();
}

void VideoQualitySlider::leaveEventHook(QEvent *e) {
	if (_over) {
		_over = std::nullopt;
		update();
	}
}

void VideoQualitySlider::wheelEvent(QWheelEvent *e) {
	if (_levels.size() < 2 || _pressed) {
		return;
	}
	constexpr auto kStep = 120;
	const auto delta = e->angleDelta();
	_wheel += delta.y() ? delta.y() : -delta.x();
	if (std::abs(_wheel) >= kStep) {
		setIndex(_index + ((_wheel > 0) ? 1 : -1), true);
		_wheel = 0;
	}
	e->accept();
}

} // namespace Editor
