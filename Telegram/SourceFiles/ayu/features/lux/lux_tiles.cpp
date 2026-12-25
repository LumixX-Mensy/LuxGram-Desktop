// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_tiles.h"

#include "ayu/ayu_settings.h"
#include "ayu/features/lux/lux_send.h"
#include "ayu/features/lux/lux_styles.h"
#include "ayu/features/lux/lux_text.h"
#include "ui/effects/animations.h"
#include "ui/image/image_prepare.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include "styles/style_basic.h"
#include "styles/style_widgets.h"

#include <QtGui/QtEvents>

namespace Lux {
namespace {

constexpr auto kDuration = crl::time(220);

[[nodiscard]] float64 Px(float64 value) {
	return style::ConvertScaleExact(value);
}

[[nodiscard]] bool Dark(const QColor &color, float64 border) {
	const auto luma = 0.2126 * color.redF()
		+ 0.7152 * color.greenF()
		+ 0.0722 * color.blueF();
	return luma < border;
}

[[nodiscard]] QBrush Gradient(
		const std::vector<QColor> &colors,
		QPointF from,
		QPointF till) {
	auto gradient = QLinearGradient(from, till);
	for (auto i = 0, count = int(colors.size()); i != count; ++i) {
		gradient.setColorAt((count > 1) ? (i / float64(count - 1)) : 0., colors[i]);
	}
	return gradient;
}

void PaintBubble(
		QPainter &p,
		const QRectF &rect,
		const QBrush &fill,
		const QColor &line,
		float64 share) {
	const auto radius = Px(8);
	p.setPen(Qt::NoPen);
	p.setBrush(fill);
	p.drawRoundedRect(rect, radius, radius);
	p.setBrush(line);
	p.drawRoundedRect(
		QRectF(
			rect.x() + Px(8),
			rect.center().y() - Px(1.5),
			(rect.width() - Px(16)) * share,
			Px(3)),
		Px(1.5),
		Px(1.5));
}

// A small picture of a chat, as it will look with this style.
[[nodiscard]] QImage PreparePicture(const Style &style, QSize size) {
	const auto ratio = style::DevicePixelRatio();
	auto result = QImage(size * ratio, QImage::Format_ARGB32_Premultiplied);
	result.setDevicePixelRatio(ratio);
	result.fill(Qt::transparent);

	auto p = QPainter(&result);
	auto hq = PainterHighQualityEnabler(p);
	const auto w = float64(size.width());
	const auto h = float64(size.height());
	const auto scene = (style.scene != Scene::None);

	auto shape = QPainterPath();
	shape.addRoundedRect(QRectF(0, 0, w, h), Px(12), Px(12));
	if (scene) {
		auto behind = QImage(size * ratio, QImage::Format_ARGB32_Premultiplied);
		behind.setDevicePixelRatio(ratio);
		behind.fill(style.page);
		{
			auto q = QPainter(&behind);
			auto hq = PainterHighQualityEnabler(q);
			PaintScene(q, style, QSizeF(w, h));
		}
		auto brush = QBrush(behind);
		brush.setTransform(QTransform::fromScale(1. / ratio, 1. / ratio));
		p.fillPath(shape, brush);
	} else {
		p.fillPath(shape, Gradient(style.background, {}, { w, h }));
	}

	const auto theirs = QRectF(
		QPointF(Px(9), h * 0.14),
		QPointF(w * 0.62, h * 0.43));
	const auto mine = QRectF(
		QPointF(w * 0.36, h * 0.55),
		QPointF(w - Px(9), h * 0.84));
	PaintBubble(
		p,
		theirs,
		scene ? style.card : style.in,
		(Dark(style.in, 0.5)
			? QColor(255, 255, 255, 0x73)
			: QColor(0, 0, 0, 0x40)),
		0.8);
	if (scene) {
		// The light along the edge of a card.
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(style.edge, Px(1)));
		p.drawRoundedRect(theirs, Px(8), Px(8));
	}
	PaintBubble(
		p,
		mine,
		Gradient({ style.out1, style.out2 }, { w * 0.35, 0. }, { w, 0. }),
		(Dark(style.out1, 0.8)
			? QColor(255, 255, 255, 0xCC)
			: QColor(0, 0, 0, 0x59)),
		0.7);
	if (style.scene == Scene::Winter) {
		// The same flakes every time, none in a round corner.
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(255, 255, 255));
		for (auto i = 1; i != 17; ++i) {
			const auto radius = Px(0.8 + (i % 3) * 0.5);
			p.drawEllipse(
				QPointF((i * 61 % 100) / 100. * w, (i * 37 % 100) / 100. * h),
				radius,
				radius);
		}
	}
	return result;
}

class Tiles final : public Ui::RpWidget {
public:
	Tiles(QWidget *parent, not_null<Window::SessionController*> controller);

private:
	struct Tile {
		QRect picture;
		QImage cache;
		Ui::Animations::Simple chosen;
	};

	int resizeGetHeight(int newWidth) override;
	void paintEvent(QPaintEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;

	void refreshCurrent();
	[[nodiscard]] int nameTop() const;
	[[nodiscard]] int tileAt(QPoint position) const;

	const not_null<Window::SessionController*> _controller;
	std::vector<Tile> _tiles;
	int _current = -1;
	int _pressed = -1;

};

Tiles::Tiles(QWidget *parent, not_null<Window::SessionController*> controller)
: RpWidget(parent)
, _controller(controller)
, _tiles(Styles().size())
, _current(CurrentStyle()) {
	setMouseTracking(true);
	style::PaletteChanged(
	) | rpl::on_next([=] {
		refreshCurrent();
	}, lifetime());
}

int Tiles::nameTop() const {
	return style::ConvertScale(5);
}

int Tiles::resizeGetHeight(int newWidth) {
	const auto skip = style::ConvertScale(12);
	const auto columns = std::clamp(
		(newWidth + skip) / style::ConvertScale(118),
		2,
		5);
	const auto width = (newWidth - skip * (columns - 1)) / columns;
	if (width <= 0) {
		return height();
	}
	const auto height = std::clamp(
		int(width * 0.66),
		style::ConvertScale(56),
		style::ConvertScale(84));
	const auto row = height
		+ nameTop()
		+ st::normalFont->height
		+ style::ConvertScale(10);
	for (auto i = 0; i != int(_tiles.size()); ++i) {
		_tiles[i].picture = QRect(
			(i % columns) * (width + skip),
			(i / columns) * row,
			width,
			height);
	}
	return ((int(_tiles.size()) + columns - 1) / columns) * row;
}

void Tiles::refreshCurrent() {
	const auto now = CurrentStyle();
	if (_current != now) {
		const auto animate = [&](int index, float64 from, float64 till) {
			if (index >= 0) {
				_tiles[index].chosen.start(
					[=] { update(); },
					from,
					till,
					kDuration,
					anim::easeOutCubic);
			}
		};
		animate(_current, 1., 0.);
		animate(now, 0., 1.);
		_current = now;
	}
	update();
}

int Tiles::tileAt(QPoint position) const {
	for (auto i = 0; i != int(_tiles.size()); ++i) {
		const auto below = nameTop() + st::normalFont->height;
		if (_tiles[i].picture.marginsAdded(
				{ 0, 0, 0, below }).contains(position)) {
			return i;
		}
	}
	return -1;
}

void Tiles::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);

	const auto &styles = Styles();
	const auto clip = e->rect();
	for (auto i = 0; i != int(_tiles.size()); ++i) {
		auto &tile = _tiles[i];
		const auto &rect = tile.picture;
		if (!rect.marginsAdded(
				{ 0, 0, 0, nameTop() + st::normalFont->height }
			).intersects(clip)) {
			continue;
		}
		if (tile.cache.size() != rect.size() * style::DevicePixelRatio()) {
			tile.cache = PreparePicture(styles[i], rect.size());
		}
		p.drawImage(rect.topLeft(), tile.cache);

		const auto on = tile.chosen.value((i == _current) ? 1. : 0.);
		const auto line = Px(1. + 1.4 * on);
		auto border = (on > 0.) ? st::windowBgActive->c : st::windowFg->c;
		border.setAlphaF((on > 0.) ? (0.3 + 0.7 * on) : 0.14);
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(border, line));
		p.drawRoundedRect(
			QRectF(rect).marginsRemoved(
				{ line / 2, line / 2, line / 2, line / 2 }),
			Px(12) - line / 2,
			Px(12) - line / 2);

		const auto chosen = (i == _current);
		const auto &font = chosen ? st::semiboldFont : st::normalFont;
		p.setFont(font);
		p.setPen(chosen ? st::windowActiveTextFg : st::windowFg);
		p.drawText(
			QRect(
				rect.x(),
				rect.y() + rect.height() + nameTop(),
				rect.width(),
				font->height),
			font->elided(styles[i].name(), rect.width()),
			style::al_top);
	}
}

void Tiles::mouseMoveEvent(QMouseEvent *e) {
	setCursor((tileAt(e->pos()) >= 0)
		? style::cur_pointer
		: style::cur_default);
}

void Tiles::mousePressEvent(QMouseEvent *e) {
	_pressed = (e->button() == Qt::LeftButton) ? tileAt(e->pos()) : -1;
}

void Tiles::mouseReleaseEvent(QMouseEvent *e) {
	const auto index = std::exchange(_pressed, -1);
	if (index >= 0 && index == tileAt(e->pos()) && index != _current) {
		ApplyStyle(&_controller->window(), index);
	}
}

// Drops of colored glass in a row, the name of the chosen one is below.
class Drops final : public Ui::RpWidget {
public:
	Drops(QWidget *parent, bool send);

private:
	[[nodiscard]] const std::vector<GlassTint> &list() const;
	int resizeGetHeight(int newWidth) override;
	void paintEvent(QPaintEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;

	[[nodiscard]] float64 step() const;
	[[nodiscard]] int dropAt(QPoint position) const;

	const bool _send = false;
	int _pressed = -1;

};

Drops::Drops(QWidget *parent, bool send)
: RpWidget(parent)
, _send(send) {
	setMouseTracking(true);
	style::PaletteChanged(
	) | rpl::on_next([=] {
		// The glass came or went.
		crl::on_main(this, [=] { resizeToWidth(width()); });
		update();
	}, lifetime());
}

const std::vector<GlassTint> &Drops::list() const {
	static const auto send = [] {
		auto result = std::vector<GlassTint>();
		for (const auto &color : SendColors()) {
			result.push_back({ color.en, color.ru, color.top });
		}
		return result;
	}();
	return _send ? send : GlassTints();
}

int Drops::resizeGetHeight(int newWidth) {
	return (_send || GlassShown())
		? (style::ConvertScale(58) + st::normalFont->height)
		: 0;
}

float64 Drops::step() const {
	return std::min(Px(48), width() / float64(list().size()));
}

int Drops::dropAt(QPoint position) const {
	const auto index = int(std::floor(position.x() / step()));
	return (position.x() >= 0
		&& position.y() >= 0
		&& position.y() < style::ConvertScale(44)
		&& index < int(list().size()))
		? index
		: -1;
}

void Drops::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);
	p.setBrushOrigin(0, 0);

	const auto &list = this->list();
	const auto chosen = _send
		? AyuSettings::getInstance().luxSendColor()
		: AyuSettings::getInstance().luxGlassTint();
	const auto radius = std::min(Px(14), step() / 2. - Px(5));
	for (auto i = 0; i != int(list.size()); ++i) {
		const auto center = QPointF(step() * (i + 0.5), Px(22));
		const auto color = list[i].color.isValid()
			? list[i].color
			: st::windowSubTextFg->c;
		auto body = color;
		body.setAlpha(list[i].color.isValid() ? 0xB0 : 0x33);
		p.setPen(QPen(color, Px(1)));
		p.setBrush(body);
		p.drawEllipse(center, radius, radius);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(255, 255, 255, 0x73));
		p.drawEllipse(
			center - QPointF(0, radius * 0.52),
			radius * 0.55,
			radius * 0.30);
		if (i == chosen) {
			p.setBrush(Qt::NoBrush);
			p.setPen(QPen(st::windowActiveTextFg, Px(2)));
			p.drawEllipse(center, radius + Px(3.5), radius + Px(3.5));
		}
	}
	if (chosen >= 0 && chosen < int(list.size())) {
		p.setFont(st::normalFont);
		p.setPen(st::windowSubTextFg);
		p.drawText(
			QRect(
				style::ConvertScale(8),
				style::ConvertScale(46),
				width(),
				st::normalFont->height),
			(_send
				? Text("Send button: ", "Кнопка отправки: ")
				: Text("Shade of the glass: ", "Оттенок стекла: "))
				+ Text(list[chosen].en, list[chosen].ru).toLower(),
			style::al_topleft);
	}
}

void Drops::mouseMoveEvent(QMouseEvent *e) {
	setCursor((dropAt(e->pos()) >= 0)
		? style::cur_pointer
		: style::cur_default);
}

void Drops::mousePressEvent(QMouseEvent *e) {
	_pressed = (e->button() == Qt::LeftButton) ? dropAt(e->pos()) : -1;
}

void Drops::mouseReleaseEvent(QMouseEvent *e) {
	const auto index = std::exchange(_pressed, -1);
	if (index >= 0 && index == dropAt(e->pos())) {
		if (_send) {
			AyuSettings::getInstance().setLuxSendColor(index);
		} else {
			AyuSettings::getInstance().setLuxGlassTint(index);
		}
		update();
	}
}

} // namespace

object_ptr<Ui::RpWidget> CreateGlassDrops(QWidget *parent) {
	return object_ptr<Drops>(parent, false);
}

object_ptr<Ui::RpWidget> CreateSendDrops(QWidget *parent) {
	return object_ptr<Drops>(parent, true);
}

object_ptr<Ui::RpWidget> CreateStyleTiles(
		QWidget *parent,
		not_null<Window::SessionController*> controller) {
	return object_ptr<Tiles>(parent, controller);
}

} // namespace Lux
