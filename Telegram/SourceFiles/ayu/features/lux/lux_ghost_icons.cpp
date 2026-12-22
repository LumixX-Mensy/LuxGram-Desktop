// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_ghost_icons.h"

#include "ayu/ayu_settings.h"
#include "ayu/features/lux/lux_text.h"
#include "ayu/ui/settings/settings_ayu.h"
#include "main/main_session.h"
#include "ui/painter.h"
#include "ui/ui_utility.h"
#include "window/window_session_controller.h"

#include "styles/style_dialogs.h"

#include <QtSvg/QSvgRenderer>

namespace Lux {
namespace {

constexpr auto kOnline = R"(
	<path d="M7.6 7.3L8.7 3.4C9 2.4 9.9 2 10.8 2.4L12 2.9L13.2 2.4C14.1 2 15 2.4
		15.3 3.4L16.4 7.3ZM4.3 8.3H19.7A.95 .95 0 0 1 19.7 10.2H4.3A.95 .95 0 0 1
		4.3 8.3Z"/>
	<path d="M8.3 11.3H15.7C15.6 13.9 14.2 15.6 12 16.2C9.8 15.6 8.4 13.9 8.3
		11.3Z"/>
	<path d="M7.3 14.2C8 15.7 9.1 16.8 10.6 17.4L11.3 21.8H3.9C3.4 21.8 3 21.4
		3.1 20.8C3.4 17.6 4.8 15.4 7.3 14.2ZM16.7 14.2C16 15.7 14.9 16.8 13.4
		17.4L12.7 21.8H20.1C20.6 21.8 21 21.4 20.9 20.8C20.6 17.6 19.2 15.4 16.7
		14.2Z"/>
)"_cs;
constexpr auto kTyping = R"(
	<path d="M4.1 20.6C3.6 20.7 3.3 20.4 3.4 19.9L4.4 15.7L14 6.1L17.9 10L8.3
		19.6ZM15.2 4.9L16.6 3.5C17.4 2.7 18.6 2.7 19.4 3.5L20.5 4.6C21.3 5.4 21.3
		6.6 20.5 7.4L19.1 8.8Z"/>
)"_cs;
constexpr auto kRead = R"(
	<path d="M2.6 12C5 7.7 8.2 5.6 12 5.6C15.8 5.6 19 7.7 21.4 12C19 16.3 15.8
		18.4 12 18.4C8.2 18.4 5 16.3 2.6 12Z" fill="none" stroke="#fff"
		stroke-width="1.9" stroke-linejoin="round"/>
	<circle cx="12" cy="12" r="3.1"/>
)"_cs;

constexpr auto kViewBox = 24.;
constexpr auto kLine = 1.9;
constexpr auto kGap = 4.4;

[[nodiscard]] int IconSize() {
	return style::ConvertScale(17);
}

[[nodiscard]] int IconSkip() {
	return style::ConvertScale(6);
}

[[nodiscard]] int EdgeSkip() {
	return style::ConvertScale(8);
}

} // namespace

GhostIcons::GhostIcons(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: AbstractButton(parent)
, _controller(controller) {
	resize(0, style::ConvertScale(28));

	const auto &ghost = AyuSettings::ghost(&controller->session());
	rpl::combine(
		ghost.sendOnlinePacketsValue(),
		ghost.sendUploadProgressValue(),
		ghost.sendReadMessagesValue()
	) | rpl::on_next([=] {
		refresh();
	}, lifetime());

	style::PaletteChanged(
	) | rpl::on_next([=] {
		_images.clear();
	}, lifetime());

	setClickedCallback([=] {
		_controller->showSettings(Settings::AyuGhostId());
	});
}

void GhostIcons::refresh() {
	const auto &ghost = AyuSettings::ghost(&_controller->session());
	_shown.clear();
	if (!ghost.sendOnlinePackets()) {
		_shown.push_back(Icon::Online);
	}
	if (!ghost.sendUploadProgress()) {
		_shown.push_back(Icon::Typing);
	}
	if (!ghost.sendReadMessages()) {
		_shown.push_back(Icon::Read);
	}
	const auto count = int(_shown.size());
	setAccessibleName(tooltipText());
	resize(
		(count
			? (2 * EdgeSkip() + count * IconSize() + (count - 1) * IconSkip())
			: 0),
		height());
	update();
}

QImage GhostIcons::Prepare(Icon icon, int size, QColor color) {
	const auto ratio = style::DevicePixelRatio();
	auto result = QImage(
		QSize(size, size) * ratio,
		QImage::Format_ARGB32_Premultiplied);
	result.fill(Qt::transparent);
	{
		const auto &shape = (icon == Icon::Online)
			? kOnline
			: (icon == Icon::Typing)
			? kTyping
			: kRead;
		auto renderer = QSvgRenderer(QByteArray(
			"<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\" "
			"fill=\"#fff\">") + shape.utf8() + "</svg>");
		auto p = QPainter(&result);
		auto hq = PainterHighQualityEnabler(p);
		renderer.render(&p, QRectF(result.rect()));
		p.scale(result.width() / kViewBox, result.height() / kViewBox);
		if (icon != Icon::Online) {
			// Crossed out, with a gap around the line.
			const auto from = QPointF(4.3, 4.3);
			const auto till = QPointF(19.7, 19.7);
			const auto edge = QPointF(6., 6.);
			p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
			p.setPen(QPen(Qt::white, kGap, Qt::SolidLine, Qt::FlatCap));
			p.drawLine(from - edge, till + edge);
			p.setCompositionMode(QPainter::CompositionMode_SourceOver);
			p.setPen(QPen(Qt::white, kLine, Qt::SolidLine, Qt::RoundCap));
			p.drawLine(from, till);
		}
	}
	result = style::colorizeImage(result, color);
	result.setDevicePixelRatio(ratio);
	return result;
}

void GhostIcons::paintEvent(QPaintEvent *e) {
	if (_shown.empty()) {
		return;
	}
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);

	const auto color = (isOver() || isDown())
		? st::dialogsMenuIconFgOver->c
		: st::dialogsMenuIconFg->c;
	auto back = st::dialogsMenuIconFg->c;
	back.setAlpha(back.alpha() * 0x1C / 0xFF);
	p.setPen(Qt::NoPen);
	p.setBrush(back);
	p.drawRoundedRect(rect(), height() / 2., height() / 2.);

	auto x = EdgeSkip();
	const auto size = IconSize();
	for (const auto icon : _shown) {
		auto i = _images.find(icon);
		if (i == end(_images)) {
			i = _images.emplace(
				icon,
				Prepare(icon, size, st::dialogsMenuIconFg->c)).first;
		}
		p.setOpacity((color == st::dialogsMenuIconFg->c) ? 1. : 0.8);
		p.drawImage(QPoint(x, (height() - size) / 2), i->second);
		x += size + IconSkip();
	}
}

void GhostIcons::enterEventHook(QEnterEvent *e) {
	AbstractButton::enterEventHook(e);
	Ui::Tooltip::Show(600, this);
}

void GhostIcons::leaveEventHook(QEvent *e) {
	AbstractButton::leaveEventHook(e);
	Ui::Tooltip::Hide();
}

QString GhostIcons::tooltipText() const {
	auto parts = QStringList();
	for (const auto icon : _shown) {
		parts.push_back((icon == Icon::Online)
			? Text("you are online", "что ты в сети")
			: (icon == Icon::Typing)
			? Text("you are typing", "что ты печатаешь")
			: Text("you have read a message", "что ты прочитал сообщение"));
	}
	return parts.isEmpty()
		? QString()
		: (Text("Nobody sees that ", "Никто не видит, ")
			+ parts.join(u", "_q));
}

QPoint GhostIcons::tooltipPos() const {
	return QCursor::pos();
}

bool GhostIcons::tooltipWindowActive() const {
	return Ui::AppInFocus() && Ui::InFocusChain(window());
}

} // namespace Lux
