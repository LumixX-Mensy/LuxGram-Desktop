// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_mark.h"

#include "ayu/ayu_settings.h"
#include "ayu/features/lux/lux_text.h"
#include "ui/effects/animations.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"

#include "styles/style_settings.h"
#include "styles/style_widgets.h"

#include <QtGui/QtEvents>

namespace Lux {
namespace {

constexpr auto kDuration = crl::time(180);

struct MarkColor {
	int value = 0; // It is the same on the phone.
	uint32 rgb = 0;
	const char *en = nullptr;
	const char *ru = nullptr;
};

// In the order of the settings.
constexpr auto kColors = std::array{
	MarkColor{ 0, 0, "Like the time", "Как у времени" },
	MarkColor{ 1, 0xFF3B30, "Red", "Красный" },
	MarkColor{ 6, 0xB3261E, "Dark red", "Тёмно-красный" },
	MarkColor{ 2, 0xFF9500, "Orange", "Оранжевый" },
	MarkColor{ 3, 0xFF2D75, "Pink", "Розовый" },
	MarkColor{ 4, 0xAF52DE, "Purple", "Фиолетовый" },
	MarkColor{ 7, 0x5856D6, "Indigo", "Индиго" },
	MarkColor{ 5, 0x2F7CF6, "Blue", "Синий" },
};

[[nodiscard]] int CurrentPlace() {
	const auto value = AyuSettings::getInstance().luxDeletedColor();
	const auto i = ranges::find(kColors, value, &MarkColor::value);
	return (i != end(kColors)) ? int(i - begin(kColors)) : 0;
}

class Picker final : public Ui::RpWidget {
public:
	explicit Picker(QWidget *parent);

private:
	void paintEvent(QPaintEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;

	void choose(int place);
	void describe();
	[[nodiscard]] int step() const;
	[[nodiscard]] int left() const;
	[[nodiscard]] int placeAt(QPoint position) const;

	Ui::Animations::Simple _animation;
	int _place = 0;
	int _was = -1;

};

Picker::Picker(QWidget *parent)
: RpWidget(parent)
, _place(CurrentPlace()) {
	const auto &st = st::settingsButtonNoIcon;
	resize(width(), st.padding.top() + st.height + st.padding.bottom());
	setMouseTracking(true);
	describe();
}

void Picker::describe() {
	const auto &color = kColors[_place];
	setAccessibleName(Text("Color of the deleted mark: ", "Цвет пометки: ")
		+ Text(color.en, color.ru));
}

int Picker::step() const {
	return style::ConvertScale(25);
}

int Picker::left() const {
	return width()
		- st::settingsButtonNoIcon.padding.right()
		- step() * int(kColors.size())
		+ (step() - style::ConvertScale(18)) / 2;
}

int Picker::placeAt(QPoint position) const {
	const auto from = left();
	const auto result = (position.x() - from) / step();
	return (position.x() >= from && result < int(kColors.size()))
		? result
		: -1;
}

void Picker::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);

	const auto &st = st::settingsButtonNoIcon;
	const auto from = left();
	p.setPen(st.textFg);
	p.setFont(st.style.font);
	p.drawText(
		st.padding.left(),
		st.padding.top() + st.style.font->ascent,
		st.style.font->elided(
			Text("Color of the mark", "Цвет пометки"),
			from - st.padding.left() - step() / 2));

	const auto radius = style::ConvertScaleExact(8.);
	const auto now = _animation.value(1.);
	for (auto i = 0; i != int(kColors.size()); ++i) {
		const auto on = (i == _place) ? now : (i == _was) ? (1. - now) : 0.;
		const auto color = kColors[i].rgb
			? QColor::fromRgb(kColors[i].rgb)
			: st::windowSubTextFg->c;
		const auto center = QPointF(
			from + step() * (i + 0.5),
			height() / 2.);
		p.setPen(Qt::NoPen);
		p.setBrush(color);
		p.drawEllipse(center, radius * (1. - 0.2 * on), radius * (1. - 0.2 * on));
		if (on > 0.) {
			auto ring = color;
			ring.setAlphaF(on);
			const auto wide = radius + style::ConvertScaleExact(2.) * on;
			p.setPen(QPen(ring, style::ConvertScaleExact(1.6)));
			p.setBrush(Qt::NoBrush);
			p.drawEllipse(center, wide, wide);
		}
	}
}

void Picker::mouseMoveEvent(QMouseEvent *e) {
	const auto place = placeAt(e->pos());
	setCursor(place >= 0 ? style::cur_pointer : style::cur_default);
	setToolTip(place >= 0
		? Text(kColors[place].en, kColors[place].ru)
		: QString());
}

void Picker::mousePressEvent(QMouseEvent *e) {
	if (e->button() == Qt::LeftButton) {
		choose(placeAt(e->pos()));
	}
}

void Picker::choose(int place) {
	if (place < 0 || place == _place) {
		return;
	}
	_was = _place;
	_place = place;
	_animation.start([=] { update(); }, 0., 1., kDuration);
	describe();
	AyuSettings::getInstance().setLuxDeletedColor(kColors[place].value);
}

} // namespace

std::span<Ui::Text::SpecialColor> MarkColors() {
	static auto Pens = [] {
		auto result = std::array<QPen, kColors.size()>();
		for (auto i = 0; i != int(kColors.size()); ++i) {
			result[i] = QPen(QColor::fromRgb(kColors[i].rgb));
		}
		return result;
	}();
	static auto Color = std::array<Ui::Text::SpecialColor, 1>();
	const auto place = CurrentPlace();
	if (!place) {
		return {};
	}
	Color[0] = { .pen = &Pens[place], .penSelected = &Pens[place] };
	return Color;
}

object_ptr<Ui::RpWidget> CreateMarkColorPicker(QWidget *parent) {
	return object_ptr<Picker>(parent);
}

} // namespace Lux
