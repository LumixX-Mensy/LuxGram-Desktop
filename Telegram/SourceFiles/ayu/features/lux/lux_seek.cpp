// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_seek.h"

#include "ayu/ayu_settings.h"
#include "ayu/features/lux/lux_text.h"
#include "ui/painter.h"
#include "ui/widgets/popup_menu.h"
#include "ui/style/style_core.h"
#include "styles/style_basic.h"
#include "styles/style_media_player.h"
#include "styles/style_media_view.h"

#include <QtGui/QContextMenuEvent>
#include <QtGui/QPainterPath>

namespace Lux {
namespace {

constexpr auto kSide = 40;
constexpr auto kTurn = crl::time(260);
constexpr auto kUsual = 15;

[[nodiscard]] rpl::variable<int> &Chosen() {
	static auto result = rpl::variable<int>(kUsual);
	return result;
}

} // namespace

const std::vector<int> &SeekSteps() {
	static const auto result = std::vector<int>{ 5, 10, 15, 30, 60 };
	return result;
}

QString SeekStepName(int seconds) {
	return (seconds == 60)
		? Text("1 minute", "1 минута")
		: Text("%1 seconds", "%1 секунд").arg(seconds);
}

int SeekSeconds() {
	return Chosen().current();
}

void ApplySeekSeconds(int seconds) {
	Chosen() = ranges::contains(SeekSteps(), seconds) ? seconds : kUsual;
}

void ChooseSeekSeconds(int seconds) {
	ApplySeekSeconds(seconds);
	AyuSettings::save();
}

SeekButton::SeekButton(QWidget *parent, bool forward)
: AbstractButton(parent)
, _forward(forward) {
	const auto side = style::ConvertScale(kSide);
	resize(side, side);
	setFocusPolicy(Qt::NoFocus);
	Chosen().value() | rpl::on_next([=](int seconds) {
		setAccessibleName(
			(forward ? u"+"_q : u"-"_q) + SeekStepName(seconds));
		update();
	}, lifetime());
}

SeekButton::~SeekButton() = default;

void SeekButton::contextMenuEvent(QContextMenuEvent *e) {
	e->accept();
	_menu = base::make_unique_q<Ui::PopupMenu>(
		window(),
		st::mediaviewPopupMenu);
	const auto now = SeekSeconds();
	for (const auto step : SeekSteps()) {
		_menu->addAction(
			SeekStepName(step),
			[=] { ChooseSeekSeconds(step); },
			(step == now) ? &st::mediaPlayerMenuCheck : nullptr);
	}
	_menu->popup(e->globalPos());
}

void SeekButton::onStateChanged(State was, StateChangeSource source) {
	const auto over = isOver();
	if (over != bool(was & StateFlag::Over)) {
		_over.start(
			[=] { update(); },
			over ? 0. : 1.,
			over ? 1. : 0.,
			st::universalDuration);
	}
	if (isDown() && !(was & StateFlag::Down)) {
		_turn.stop();
		_turn.start([=] { update(); }, 1., 0., kTurn, anim::easeOutCubic);
	}
}

void SeekButton::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);
	const auto over = _over.value(isOver() ? 1. : 0.);
	const auto full = QRectF(rect());
	const auto unit = full.width() / kSide;
	const auto color = anim::color(
		st::mediaviewPlaybackIconFg,
		st::mediaviewPlaybackIconFgOver,
		over);

	// The arrow goes around the number and gives a little turn when it is
	// pressed.
	const auto side = _forward ? 1. : -1.;
	const auto radius = 11. * unit;
	const auto center = full.center() + QPointF(0., unit);
	p.save();
	p.translate(center);
	p.rotate(-side * 50. * _turn.value(0.));
	p.scale(side, 1.);
	auto arc = QPainterPath();
	const auto box = QRectF(-radius, -radius, 2 * radius, 2 * radius);
	arc.arcMoveTo(box, 60.);
	arc.arcTo(box, 60., -302.);
	p.strokePath(
		arc,
		QPen(color, 1.8 * unit, Qt::SolidLine, Qt::RoundCap));
	auto head = QPainterPath();
	const auto size = 4.2 * unit;
	head.moveTo(-size * 0.1, -radius - size);
	head.lineTo(size * 1.5, -radius);
	head.lineTo(-size * 0.1, -radius + size);
	head.closeSubpath();
	p.fillPath(head, color);
	p.restore();

	auto font = st::semiboldFont->f;
	font.setPixelSize(int(std::round(10.5 * unit)));
	p.setFont(font);
	p.setPen(color);
	p.drawText(
		full.translated(0., unit),
		QString::number(SeekSeconds()),
		style::al_center);
}

} // namespace Lux
