/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "media/player/media_player_volume_controller.h"

#include "ayu/ayu_settings.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "lang/lang_keys.h"
#include "media/audio/media_audio.h"
#include "media/player/media_player_dropdown.h"
#include "ui/painter.h"
#include "ui/ui_utility.h"

#include "styles/style_media_player.h"
#include "styles/style_widgets.h"

#include <QtGui/QtEvents>

namespace Media::Player {
namespace {

constexpr auto kUsual = 100;
constexpr auto kMost = 500;
constexpr auto kStick = 0.022;
constexpr auto kDuration = crl::time(160);
constexpr auto kWheelStep = 120;

[[nodiscard]] float64 Px(float64 value) {
	return style::ConvertScaleExact(value);
}

} // namespace

VolumeController::VolumeController(
	QWidget *parent,
	rpl::producer<bool> voice)
: RpWidget(parent) {
	setCursor(style::cur_pointer);
	setAccessibleName(tr::lng_ringtones_box_volume(tr::now));

	std::move(
		voice
	) | rpl::on_next([=](bool value) {
		_voice = value;
		refresh(anim::type::instant);
	}, lifetime());

	rpl::merge(
		Core::App().settings().songVolumeChanges() | rpl::to_empty,
		AyuSettings::getInstance().luxVoiceVolumeChanges() | rpl::to_empty
	) | rpl::on_next([=] {
		if (!_pressed) {
			refresh(anim::type::normal);
		}
	}, lifetime());
}

int VolumeController::current() const {
	return _voice
		? AyuSettings::getInstance().luxVoiceVolume()
		: int(base::SafeRound(Core::App().settings().songVolume() * kUsual));
}

float64 VolumeController::toShare(int percent) const {
	if (!_voice) {
		return std::clamp(percent / float64(kUsual), 0., 1.);
	}
	return (percent <= kUsual)
		? (percent / float64(2 * kUsual))
		: (0.5 + (percent - kUsual) / float64(2 * (kMost - kUsual)));
}

int VolumeController::toPercent(float64 share) const {
	share = std::clamp(share, 0., 1.);
	if (!_voice) {
		return int(base::SafeRound(share * kUsual));
	} else if (std::abs(share - 0.5) < kStick) {
		return kUsual;
	} else if (share < 0.5) {
		return int(base::SafeRound(share * 2 * kUsual));
	}
	const auto above = (share - 0.5) * 2 * (kMost - kUsual);
	return kUsual + int(base::SafeRound(above / 10.)) * 10;
}

void VolumeController::apply(int percent, bool finished) {
	if (_voice) {
		AyuSettings::getInstance().setLuxVoiceVolume(percent, finished);
		return;
	}
	const auto volume = percent / float64(kUsual);
	auto &settings = Core::App().settings();
	if (volume != settings.songVolume()) {
		mixer()->setSongVolume(volume);
		settings.setSongVolume(volume);
	}
	if (finished) {
		if (volume > 0.) {
			settings.setRememberedSongVolume(volume);
		}
		Core::App().saveSettingsDelayed();
	}
}

void VolumeController::refresh(anim::type animated) {
	const auto now = toShare(current());
	const auto was = _shareAnimation.value(_share);
	_share = now;
	if (animated == anim::type::instant) {
		_shareAnimation.stop();
	} else {
		_shareAnimation.start(
			[=] { update(); },
			was,
			now,
			kDuration,
			anim::easeOutCubic);
	}
	update();
}

void VolumeController::setWide(bool wide) {
	if (_wide == wide) {
		return;
	}
	_wide = wide;
	_wideAnimation.start(
		[=] { update(); },
		wide ? 0. : 1.,
		wide ? 1. : 0.,
		kDuration,
		anim::easeOutCubic);
}

QRectF VolumeController::barRect() const {
	const auto top = Px(30);
	const auto bottom = Px(12);
	const auto width = Px(26);
	return QRectF(
		(this->width() - width) / 2.,
		top,
		width,
		height() - top - bottom);
}

void VolumeController::moveTo(QPoint position) {
	const auto bar = barRect();
	const auto share = (bar.y() + bar.height() - position.y()) / bar.height();
	apply(toPercent(share), false);
	refresh(anim::type::instant);
}

void VolumeController::mousePressEvent(QMouseEvent *e) {
	if (e->button() != Qt::LeftButton) {
		return;
	}
	_pressed = true;
	setWide(true);
	const auto was = _shareAnimation.value(_share);
	moveTo(e->pos());
	_shareAnimation.start(
		[=] { update(); },
		was,
		_share,
		kDuration,
		anim::easeOutCubic);
}

void VolumeController::mouseMoveEvent(QMouseEvent *e) {
	if (_pressed) {
		moveTo(e->pos());
	}
}

void VolumeController::mouseReleaseEvent(QMouseEvent *e) {
	if (std::exchange(_pressed, false)) {
		apply(current(), true);
		setWide(rect().contains(e->pos()));
	}
}

void VolumeController::enterEventHook(QEnterEvent *e) {
	setWide(true);
	return RpWidget::enterEventHook(e);
}

void VolumeController::leaveEventHook(QEvent *e) {
	if (!_pressed) {
		setWide(false);
	}
	return RpWidget::leaveEventHook(e);
}

void VolumeController::wheelEvent(QWheelEvent *e) {
	outerWheelEvent(e);
}

void VolumeController::outerWheelEvent(not_null<QWheelEvent*> e) {
	e->accept();
	if (_pressed) {
		return;
	}
	const auto delta = e->angleDelta();
	const auto by = delta.y() ? delta.y() : delta.x();
	_wheel += (e->inverted() ? -by : by);
	const auto steps = _wheel / kWheelStep;
	if (!steps) {
		return;
	}
	_wheel -= steps * kWheelStep;

	auto now = current();
	for (auto i = 0; i != std::abs(steps); ++i) {
		const auto up = (steps > 0);
		const auto above = _voice && (up ? (now >= kUsual) : (now > kUsual));
		const auto step = above ? 20 : 5;
		const auto next = now + (up ? step : -step);
		now = (above || !up)
			? next
			: std::min(next, kUsual); // Stops at the usual volume once.
		if (above && !up) {
			now = std::max(now, kUsual);
		}
	}
	apply(std::clamp(now, 0, _voice ? kMost : kUsual), true);
}

void VolumeController::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);
	p.setBrushOrigin(0, 0);

	const auto percent = current();
	const auto loud = (percent > kUsual);
	const auto share = _shareAnimation.value(_share);
	const auto wide = _wideAnimation.value(_wide ? 1. : 0.);
	const auto grow = Px(2.) * wide;
	const auto bar = barRect().marginsAdded({ grow, 0., grow, 0. });
	const auto radius = Px(11.) + grow / 2.;
	const auto amber = QColor(0xFF, 0xA2, 0x1F);
	const auto red = QColor(0xFF, 0x45, 0x3A);

	p.setFont(st::semiboldFont);
	p.setPen(loud ? amber : st::windowFg->c);
	p.drawText(
		QRectF(0., Px(6.), width(), Px(20.)),
		QString::number(percent) + '%',
		QTextOption(style::al_center));

	auto shape = QPainterPath();
	shape.addRoundedRect(bar, radius, radius);
	auto track = st::windowFg->c;
	track.setAlphaF(0.13);
	p.fillPath(shape, track);

	const auto level = bar.y() + bar.height() * (1. - share);
	const auto middle = bar.y() + bar.height() / 2.;
	p.save();
	p.setClipPath(shape);
	if (share > 0.) {
		const auto active = st::windowBgActive->c;
		auto usual = QLinearGradient(0., bar.bottom(), 0., bar.y());
		usual.setColorAt(0., active.darker(118));
		usual.setColorAt(_voice ? 0.5 : 1., active.lighter(116));
		if (_voice) {
			usual.setColorAt(0.56, amber);
			usual.setColorAt(1., red);
		}
		p.fillRect(
			QRectF(bar.x(), level, bar.width(), bar.bottom() - level),
			usual);

		// The light on the left side of the drop.
		auto shine = QLinearGradient(bar.x(), 0., bar.right(), 0.);
		shine.setColorAt(0., QColor(255, 255, 255, 0x3D));
		shine.setColorAt(0.45, QColor(255, 255, 255, 0x0F));
		shine.setColorAt(1., QColor(255, 255, 255, 0));
		p.fillRect(
			QRectF(bar.x(), level, bar.width(), bar.bottom() - level),
			shine);
	}
	if (_voice) {
		// The usual volume, the slider sticks to it a little.
		auto mark = (share > 0.5) ? QColor(255, 255, 255) : st::windowFg->c;
		mark.setAlphaF(0.45);
		p.fillRect(
			QRectF(bar.x(), middle - Px(0.5), bar.width(), Px(1.)),
			mark);
	}
	p.restore();

	// The grip.
	const auto grip = Px(3.);
	const auto y = std::clamp(
		level + Px(5.),
		bar.y() + Px(5.),
		bar.bottom() - Px(5.) - grip);
	p.setPen(Qt::NoPen);
	p.setBrush((share > 0.05)
		? QColor(255, 255, 255, 0xE6)
		: st::windowFg->c);
	p.drawRoundedRect(
		QRectF(bar.center().x() - Px(6.), y, Px(12.), grip),
		grip / 2.,
		grip / 2.);
}

void PrepareVolumeDropdown(
		not_null<Dropdown*> dropdown,
		rpl::producer<bool> voice,
		rpl::producer<not_null<QWheelEvent*>> outerWheelEvents) {
	const auto volume = Ui::CreateChild<VolumeController>(
		dropdown.get(),
		std::move(voice));
	volume->show();

	dropdown->sizeValue(
	) | rpl::on_next([=](QSize size) {
		volume->setGeometry(
			QRect(QPoint(), size).marginsRemoved(dropdown->getMargin()));
	}, volume->lifetime());

	std::move(
		outerWheelEvents
	) | rpl::on_next([=](not_null<QWheelEvent*> e) {
		volume->outerWheelEvent(e);
	}, volume->lifetime());
}

} // namespace Media::Player
