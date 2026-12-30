// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_channel.h"

#include "ayu/features/lux/lux_text.h"
#include "ayu/features/lux/lux_update.h"
#include "boxes/share_box.h"
#include "core/click_handler_types.h"
#include "core/local_url_handlers.h"
#include "lang/lang_keys.h"
#include "ui/basic_click_handlers.h"
#include "ui/painter.h"
#include "window/window_session_controller.h"

#include "styles/style_dialogs.h"

#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>

namespace Lux::Channel {
namespace {

const auto kKey = u"channelTab"_q;
const auto kTitle = u"LuxGram"_q;

[[nodiscard]] rpl::variable<bool> &ShownVariable() {
	static auto result = rpl::variable<bool>(
		Exists() && Update::Flag(kKey, false));
	return result;
}

// The same shape as on the icon of the program.
[[nodiscard]] QPainterPath Ghost() {
	auto body = QPainterPath();
	body.moveTo(512, 246);
	body.cubicTo(378, 246, 296, 346, 296, 478);
	body.lineTo(296, 742);
	body.cubicTo(296, 782, 338, 790, 362, 762);
	body.cubicTo(384, 736, 416, 736, 438, 762);
	body.cubicTo(474, 802, 550, 802, 586, 762);
	body.cubicTo(608, 736, 640, 736, 662, 762);
	body.cubicTo(686, 790, 728, 782, 728, 742);
	body.lineTo(728, 478);
	body.cubicTo(728, 346, 646, 246, 512, 246);
	body.closeSubpath();
	auto eyes = QPainterPath();
	eyes.addEllipse(QPointF(434, 474), 36, 48);
	eyes.addEllipse(QPointF(590, 474), 36, 48);
	return body.subtracted(eyes);
}

} // namespace

bool Exists() {
	return !Update::ChannelLink().isEmpty();
}

rpl::producer<bool> ShownValue() {
	return ShownVariable().value();
}

bool Shown() {
	return ShownVariable().current();
}

void SetShown(bool value) {
	Update::SetFlag(kKey, value);
	ShownVariable() = value && Exists();
}

void Open(not_null<Window::SessionController*> controller) {
	UrlClickHandler::Open(
		Core::TryConvertUrlToLocal(Update::ChannelLink()),
		QVariant::fromValue(ClickHandlerContext{
			.sessionWindow = base::make_weak(controller),
		}));
}

void Share(not_null<Window::SessionController*> controller) {
	FastShareLink(controller, Text(
		"LuxGram is Telegram with more features, free, for Android and "
		"Windows. Download it here: ",
		"LuxGram это Telegram с дополнительными функциями, бесплатно, для "
		"Android и Windows. Скачать можно здесь: ") + Update::ChannelLink());
}

void CopyLink(not_null<Window::SessionController*> controller) {
	QGuiApplication::clipboard()->setText(Update::ChannelLink());
	controller->showToast(tr::lng_background_link_copied(tr::now));
}

QString ShortLink() {
	return Update::ChannelLink().replace(u"https://"_q, QString());
}

bool PaintIcon(QPainter &p, QRect rect, QColor color) {
	static const auto kGhost = Ghost();
	const auto bounds = kGhost.boundingRect();
	const auto scale = rect.height() * 0.8 / bounds.height();
	auto hq = PainterHighQualityEnabler(p);
	p.save();
	p.translate(QRectF(rect).center());
	p.scale(scale, scale);
	p.translate(-bounds.center());
	p.setPen(Qt::NoPen);
	p.setBrush(color);
	p.drawPath(kGhost);
	p.restore();
	return true;
}

Tab::Tab(QWidget *parent, not_null<Window::SessionController*> controller)
: RippleButton(parent, st::dialogsSearchTabs.ripple) {
	const auto &st = st::dialogsSearchTabs;
	resize(
		Fade() + st.labelStyle.font->width(kTitle) + st.strictSkip,
		st.height);
	setAccessibleName(kTitle);
	setClickedCallback([=] { Open(controller); });
}

int Tab::Fade() {
	return style::ConvertScale(24);
}

void Tab::paintEvent(QPaintEvent *e) {
	const auto &st = st::dialogsSearchTabs;
	const auto over = isOver() || isDown();
	const auto fade = Fade();
	const auto solid = fade * 7 / 10;
	auto p = QPainter(this);
	p.fillRect(solid, 0, width() - solid, height(), st::dialogsBg);
	// Not a gradient: in some styles the background is a picture.
	for (auto x = 0; x != solid; ++x) {
		p.setOpacity(x / float64(solid));
		p.fillRect(x, 0, 1, height(), st::dialogsBg);
	}
	p.setOpacity(1.);
	const auto ripple = st.rippleBg->c;
	paintRipple(p, fade, 0, &ripple);
	p.setFont(st.labelStyle.font);
	p.setPen(over ? st.labelFgActive : st.labelFg);
	p.drawText(
		fade,
		st.labelTop + st.labelStyle.font->ascent,
		kTitle);
}

} // namespace Lux::Channel
