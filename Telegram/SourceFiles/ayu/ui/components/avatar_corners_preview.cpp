// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/components/avatar_corners_preview.h"

#include "ayu/features/lux/lux_text.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "main/main_session.h"
#include "ui/painter.h"
#include "window/window_session_controller.h"

#include "styles/style_dialogs.h"
#include "styles/style_settings.h"

AvatarCornersPreview::AvatarCornersPreview(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: RpWidget(parent)
, _user(controller->session().user()) {
	setFixedHeight(st::defaultDialogRow.height);

	_user->loadUserpic();
	_user->session().downloaderTaskFinished(
	) | rpl::on_next([=] {
		update();
	}, lifetime());
}

void AvatarCornersPreview::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);

	const auto &row = st::defaultDialogRow;
	const auto xShift = st::settingsButtonNoIcon.padding.left()
		- row.padding.left();
	const auto available = width() - row.nameLeft - 2 * xShift;

	p.fillRect(rect(), st::windowBg);
	_user->paintUserpicLeft(
		p,
		_userpicView,
		row.padding.left() + xShift,
		(height() - row.photoSize) / 2,
		width(),
		row.photoSize);

	p.setPen(st::dialogsNameFg);
	p.setFont(st::semiboldFont);
	p.drawText(
		row.nameLeft + xShift,
		row.nameTop + st::semiboldFont->ascent,
		st::semiboldFont->elided(_user->name(), available));

	p.setPen(st::dialogsTextFg);
	p.setFont(st::dialogsTextFont);
	p.drawText(
		row.textLeft + xShift,
		row.textTop + st::dialogsTextFont->ascent,
		st::dialogsTextFont->elided(
			Lux::Text(
				"This is how photos look in the chat list",
				"Так выглядят фото в списке чатов"),
			available));
}
