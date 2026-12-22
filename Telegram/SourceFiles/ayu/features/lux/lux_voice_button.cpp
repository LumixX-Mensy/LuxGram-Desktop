// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_voice_button.h"

#include "ayu/features/lux/lux_text.h"
#include "ayu/features/lux/voice/lux_voice.h"
#include "ui/effects/ripple_animation.h"
#include "ui/painter.h"
#include "ui/rect.h"
#include "ui/widgets/popup_menu.h"

#include "styles/style_ayu_icons.h"
#include "styles/style_chat.h"
#include "styles/style_chat_helpers.h"
#include "styles/style_history_view_voice_record_bar.h"
#include "styles/style_menu_icons.h"
#include "styles/style_widgets.h"

namespace Lux {
namespace {

static_assert(kVoiceNames == lux::kVoices);

constexpr auto kTurn = crl::time(900);

[[nodiscard]] const style::icon &VoiceIcon(int voice) {
	switch (voice) {
	case 1: return st::luxVoiceChildIcon;
	case 2: return st::luxVoiceGirlIcon;
	case 3: return st::luxVoiceManIcon;
	case 4: return st::luxVoiceRoughIcon;
	case 5: return st::luxVoiceDemonIcon;
	}
	return st::luxVoiceOwnIcon;
}

[[nodiscard]] int NamePadding() {
	return style::ConvertScale(9);
}

[[nodiscard]] int NameHeight() {
	return st::semiboldFont->height + style::ConvertScale(8);
}

} // namespace

QString VoiceName(int voice) {
	switch (voice) {
	case 1: return Text("Child", "Ребёнок");
	case 2: return Text("Girl", "Девушка");
	case 3: return Text("Man", "Мужчина");
	case 4: return Text("Rough man", "Грубый мужчина");
	case 5: return Text("Demon", "Демон");
	}
	return Text("Own voice", "Свой голос");
}

VoiceButton::VoiceButton(
	not_null<QWidget*> parent,
	const style::RecordBar &st,
	Fn<QRect(QPainter&, QRect)> paintCircle,
	Fn<void(int)> choose)
: RippleButton(parent, st.lock.ripple)
, _paintCircle(std::move(paintCircle))
, _choose(std::move(choose))
, _side(st::historyRecordLockTopShadow.width())
, _voice(-1)
, _changingAnimation([=] { update(); }) {
	setClickedCallback([=] { showMenu(); });
	setVoice(0);
}

VoiceButton::~VoiceButton() = default;

void VoiceButton::setVoice(int voice) {
	if (_voice == voice) {
		return;
	}
	_voice = voice;
	_name = voice ? VoiceName(voice) : QString();
	const auto right = x() + width();
	resize(
		(_side
			+ (_name.isEmpty()
				? 0
				: (st::semiboldFont->width(_name) + 2 * NamePadding()))),
		_side);
	move(right - width(), y());
	setAccessibleName(Text("Change the voice", "Подменить голос")
		+ u": "_q
		+ VoiceName(voice));
	update();
}

void VoiceButton::setChanging(bool changing) {
	if (_changing == changing) {
		return;
	}
	_changing = changing;
	if (changing) {
		_menu = nullptr;
		_changingAnimation.start();
	} else {
		_changingAnimation.stop();
	}
	update();
}

void VoiceButton::hideEvent(QHideEvent *e) {
	_menu = nullptr;
	setChanging(false);
}

void VoiceButton::showMenu() {
	if (_changing) {
		return;
	}
	_menu = base::make_unique_q<Ui::PopupMenu>(
		this,
		st::popupMenuWithIcons);
	for (auto i = 0; i != kVoiceNames; ++i) {
		_menu->addAction(
			VoiceName(i) + ((i == _voice) ? u"\t\u2713"_q : QString()),
			[=] { _choose(i); },
			&VoiceIcon(i));
	}
	_menu->setForcedOrigin(Ui::PanelAnimation::Origin::BottomRight);
	_menu->popup(mapToGlobal(QPoint(width() - _side / 2, _side / 4)));
}

QRect VoiceButton::rippleRect() const {
	return QRect(width() - _side, 0, _side, _side)
		- st::historyRecordLockRippleMargin;
}

QImage VoiceButton::prepareRippleMask() const {
	return Ui::RippleAnimation::EllipseMask(rippleRect().size());
}

QPoint VoiceButton::prepareRippleStartPosition() const {
	return mapFromGlobal(QCursor::pos()) - rippleRect().topLeft();
}

void VoiceButton::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);

	if (!_name.isEmpty()) {
		const auto height = NameHeight();
		const auto name = QRect(
			0,
			(_side - height) / 2,
			width() - _side,
			height);
		p.setPen(Qt::NoPen);
		p.setBrush(st::importantTooltipBg);
		p.drawRoundedRect(name, height / 2., height / 2.);
		p.setPen(st::importantTooltipFg);
		p.setFont(st::semiboldFont);
		p.drawText(name, _name, style::al_center);
	}

	const auto inner = _paintCircle(
		p,
		QRect(width() - _side, 0, _side, _side));
	const auto ripple = rippleRect();
	paintRipple(p, ripple.x(), ripple.y());

	const auto &icon = _voice ? VoiceIcon(_voice) : st::luxVoiceIcon;
	if (_voice) {
		const auto skip = style::ConvertScale(4);
		p.setPen(Qt::NoPen);
		p.setBrush(st::windowBgActive);
		p.drawEllipse(inner.marginsRemoved({ skip, skip, skip, skip }));
	}
	const auto color = _voice ? st::windowFgActive->c : st::windowSubTextFg->c;
	if (_changing) {
		// All that was said is spoken anew.
		const auto side = style::ConvertScale(18);
		const auto turned = ((crl::now() - _changingAnimation.started()) % kTurn)
			/ float64(kTurn);
		p.setPen(QPen(
			color,
			style::ConvertScaleExact(2.),
			Qt::SolidLine,
			Qt::RoundCap));
		p.setBrush(Qt::NoBrush);
		p.drawArc(
			QRect(
				inner.x() + (inner.width() - side) / 2,
				inner.y() + (inner.height() - side) / 2,
				side,
				side),
			int(-turned * 360 * 16),
			270 * 16);
	} else {
		icon.paintInCenter(p, inner, color);
	}
}

} // namespace Lux
