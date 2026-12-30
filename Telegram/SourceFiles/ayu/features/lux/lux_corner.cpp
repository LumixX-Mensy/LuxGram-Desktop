// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_corner.h"

#include "ayu/features/lux/lux_text.h"
#include "ayu/features/lux/lux_update.h"
#include "core/application.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "ui/painter.h"
#include "ui/ui_utility.h"
#include "window/window_session_controller.h"

#include "styles/style_dialogs.h"

#include <QtSvg/QSvgRenderer>

namespace Lux {
namespace {

constexpr auto kAccount = R"(
	<circle cx="12" cy="9.4" r="3.1" fill="#fff" stroke="none"/>
	<path d="M6.6 17.6C7.2 14.9 9.2 13.7 12 13.7S16.8 14.9 17.4 17.6Z"
		fill="#fff" stroke="none"/>
	<path d="M3.6 9.6A8.9 8.9 0 0 1 18.6 6M20.4 14.4A8.9 8.9 0 0 1 5.4 18"/>
	<path d="M19.2 2.9L18.8 6.3L15.4 5.9M4.8 21.1L5.2 17.7L8.6 18.1"/>
)"_cs;
constexpr auto kUpdate = R"(
	<path d="M4.6 10.4A7.7 7.7 0 0 1 18.4 7.7M19.4 13.6A7.7 7.7 0 0 1 5.6 16.3"/>
	<path d="M18.9 3.9L18.5 7.9L14.5 7.5M5.1 20.1L5.5 16.1L9.5 16.5"/>
)"_cs;

constexpr auto kOver = crl::time(160);
constexpr auto kTurn = crl::time(700);

[[nodiscard]] int Side() {
	return style::ConvertScale(34);
}

[[nodiscard]] std::vector<not_null<Main::Account*>> SignedIn() {
	auto list = Core::App().domain().orderedAccounts();
	list.erase(ranges::remove_if(list, [](const auto &account) {
		return !account->sessionExists();
	}), end(list));
	return list;
}

[[nodiscard]] QImage Prepare(const QByteArray &shape, int size) {
	const auto ratio = style::DevicePixelRatio();
	auto result = QImage(
		QSize(size, size) * ratio,
		QImage::Format_ARGB32_Premultiplied);
	result.fill(Qt::transparent);
	auto renderer = QSvgRenderer(QByteArray(
		"<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\" "
		"fill=\"none\" stroke=\"#fff\" stroke-width=\"2\" "
		"stroke-linecap=\"round\" stroke-linejoin=\"round\">")
		+ shape
		+ "</svg>");
	{
		auto p = QPainter(&result);
		auto hq = PainterHighQualityEnabler(p);
		renderer.render(&p, QRectF(result.rect()));
	}
	result.setDevicePixelRatio(ratio);
	return result;
}

} // namespace

void NextAccount(not_null<Main::Account*> current) {
	const auto list = SignedIn();
	const auto i = ranges::find(list, current);
	if (list.size() > 1 && i != end(list)) {
		const auto next = (i + 1 == end(list)) ? begin(list) : (i + 1);
		Core::App().domain().maybeActivate(*next);
	}
}

CornerButton::CornerButton(
	QWidget *parent,
	not_null<Window::SessionController*> controller,
	Kind kind)
: AbstractButton(parent)
, _controller(controller)
, _kind(kind) {
	resize(Side(), Side());
	setAccessibleName(tooltipText());
	setClickedCallback([=] { press(); });
	if (_kind == Kind::Update) {
		Update::Changes() | rpl::on_next([=] {
			setAccessibleName(tooltipText());
			update();
		}, lifetime());
	}
}

rpl::producer<bool> CornerButton::neededValue() const {
	if (_kind == Kind::Update) {
		return rpl::single(Update::Available());
	}
	return rpl::single(
		rpl::empty
	) | rpl::then(
		Core::App().domain().accountsChanges()
	) | rpl::map([] {
		return SignedIn().size() > 1;
	}) | rpl::distinct_until_changed();
}

void CornerButton::press() {
	Ui::Tooltip::Hide();
	if (_kind == Kind::Update) {
		if (Update::Now() != Update::State::Latest) {
			Update::Press(_controller);
		} else {
			check();
		}
		return;
	}
	spin();
	// This window's contents are replaced, so not from inside of the click.
	const auto account = not_null(&_controller->session().account());
	crl::on_main(this, [=] {
		NextAccount(account);
	});
}

void CornerButton::check() {
	if (_checking) {
		return;
	}
	_checking = true;
	spin();
	Update::Check(crl::guard(this, [=](bool known) {
		checked(known);
	}));
}

void CornerButton::checked(bool known) {
	_checking = false;
	if (Update::Now() != Update::State::Latest) {
		Update::Press(_controller);
	} else {
		_controller->showToast(known
			? Text("You have the newest version", "Стоит самая новая версия")
			: Text(
				"Could not check. Is there internet?",
				"Не получилось проверить. Есть ли интернет?"));
	}
}

void CornerButton::spin() {
	_turn.start([=] {
		_angle = _turn.value(360.);
		update();
		if (!_turn.animating() && _checking) {
			crl::on_main(this, [=] { spin(); });
		}
	}, 0., 360., kTurn, _checking ? anim::linear : anim::sineInOut);
}

void CornerButton::onStateChanged(State was, StateChangeSource source) {
	const auto over = isOver() || isDown();
	const auto before = bool(was & StateFlag::Over)
		|| bool(was & StateFlag::Down);
	if (over != before) {
		_over.start(
			[=] { update(); },
			over ? 0. : 1.,
			over ? 1. : 0.,
			kOver);
	}
	update();
}

void CornerButton::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);

	const auto over = _over.value((isOver() || isDown()) ? 1. : 0.);
	const auto one = style::ConvertScaleExact(1.);
	const auto full = QRectF(rect());
	const auto center = full.center();
	const auto first = (_kind == Kind::Account)
		? QColor(0xFF, 0x5C, 0xA8)
		: QColor(0x2F, 0xE0, 0xD0);
	const auto last = (_kind == Kind::Account)
		? QColor(0x7B, 0x5C, 0xFF)
		: QColor(0x2F, 0x7C, 0xFF);

	// The glow is stronger under the mouse.
	auto glow = QRadialGradient(center, full.width() / 2.);
	auto shine = last;
	shine.setAlphaF(0.30 + 0.45 * over);
	glow.setColorAt(0.70, shine);
	shine.setAlphaF(0.);
	glow.setColorAt(1., shine);
	p.setPen(Qt::NoPen);
	p.setBrush(glow);
	p.drawEllipse(full);

	const auto inset = (isDown() ? 4.5 : (3.5 - 0.7 * over)) * one;
	const auto circle = full.marginsRemoved({ inset, inset, inset, inset });
	auto gradient = QLinearGradient(circle.topLeft(), circle.bottomRight());
	gradient.setColorAt(0., first);
	gradient.setColorAt(1., last);
	p.setBrush(gradient);
	p.drawEllipse(circle);

	// A soft light from above, as on glass.
	auto light = QLinearGradient(circle.topLeft(), circle.bottomLeft());
	light.setColorAt(0., QColor(255, 255, 255, 84));
	light.setColorAt(0.55, QColor(255, 255, 255, 0));
	p.setBrush(light);
	p.drawEllipse(circle);

	const auto size = style::ConvertScale(18);
	if (_icon.isNull()) {
		_icon = Prepare(
			((_kind == Kind::Account) ? kAccount : kUpdate).utf8(),
			size);
	}
	p.save();
	p.translate(center);
	p.rotate(_turn.animating() ? _angle : 0.);
	p.drawImage(QRectF(-size / 2., -size / 2., size, size), _icon);
	p.restore();

	if (_kind != Kind::Update) {
		return;
	}
	const auto state = Update::Now();
	if (state == Update::State::Loading) {
		const auto ring = circle.marginsRemoved({ one, one, one, one });
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(
			QColor(255, 255, 255),
			2. * one,
			Qt::SolidLine,
			Qt::RoundCap));
		p.drawArc(ring, 90 * 16, -int(Update::Percent() * 57.6));
	} else if (state != Update::State::Latest) {
		const auto dot = 9. * one;
		p.setPen(QPen(st::dialogsBg->c, 1.5 * one));
		p.setBrush(QColor(0xFF, 0x4D, 0x5E));
		p.drawEllipse(QRectF(
			full.right() - dot - 0.5 * one,
			0.5 * one,
			dot,
			dot));
	}
}

void CornerButton::enterEventHook(QEnterEvent *e) {
	AbstractButton::enterEventHook(e);
	Ui::Tooltip::Show(600, this);
}

void CornerButton::leaveEventHook(QEvent *e) {
	AbstractButton::leaveEventHook(e);
	Ui::Tooltip::Hide();
}

QString CornerButton::tooltipText() const {
	return (_kind == Kind::Account)
		? Text("Switch the account", "Сменить аккаунт")
		: (Update::Now() == Update::State::Latest)
		? (Text("Check for a new version", "Проверить обновление")
			+ '\n'
			+ Text("Last update: ", "Последнее обновление: ")
			+ Update::Released())
		: Update::ButtonText();
}

QPoint CornerButton::tooltipPos() const {
	return QCursor::pos();
}

bool CornerButton::tooltipWindowActive() const {
	return Ui::AppInFocus() && Ui::InFocusChain(window());
}

} // namespace Lux
