// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_renew.h"

#include "ayu/features/lux/lux_text.h"
#include "base/event_filter.h"
#include "base/timer.h"
#include "base/weak_qptr.h"
#include "calls/calls_instance.h"
#include "core/application.h"
#include "data/data_download_manager.h"
#include "export/export_manager.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "settings.h"
#include "ui/effects/animations.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "window/main_window.h"
#include "window/window_controller.h"
#include "styles/style_basic.h"
#include "styles/style_layers.h"

#include <QtCore/QDateTime>
#include <QtCore/QFileInfo>
#include <QtGui/QKeyEvent>

namespace Lux {
namespace {

constexpr auto kLook = 2 * crl::time(1000);
constexpr auto kShown = 4 * crl::time(1000);
constexpr auto kSmallest = qint64(1024) * 1024;

struct Mark {
	qint64 size = 0;
	QDateTime time;

	friend inline bool operator==(const Mark &, const Mark &) = default;
};

[[nodiscard]] Mark Look() {
	const auto info = QFileInfo(cExeDir() + cExeName());
	return info.exists() ? Mark{ info.size(), info.lastModified() } : Mark();
}

// Nothing that would be lost is interrupted, it waits until that is over.
[[nodiscard]] bool Busy() {
	auto &app = Core::App();
	if (app.calls().inCall()
		|| app.calls().inGroupCall()
		|| app.exportManager().inProgress()
		|| app.downloadManager().loadingInProgress()) {
		return true;
	} else if (!app.domain().started()) {
		return false;
	}
	for (const auto &[index, account] : app.domain().accounts()) {
		if (account->sessionExists()
			&& account->session().uploadsInProgress()) {
			return true;
		}
	}
	return false;
}

class Renewing final : public Ui::RpWidget {
public:
	Renewing(not_null<QWidget*> body, Fn<void()> done);

protected:
	void paintEvent(QPaintEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override {
		e->accept();
	}
	void wheelEvent(QWheelEvent *e) override {
		e->accept();
	}
	void keyPressEvent(QKeyEvent *e) override {
		e->accept();
	}

private:
	const QImage _logo;
	Fn<void()> _done;
	Ui::Animations::Basic _animation;
	crl::time _started = 0;
	crl::time _passed = 0;

};

Renewing::Renewing(not_null<QWidget*> body, Fn<void()> done)
: RpWidget(body)
, _logo(Window::Logo().scaled(
	QSize(1, 1) * style::ConvertScale(72) * style::DevicePixelRatio(),
	Qt::KeepAspectRatio,
	Qt::SmoothTransformation))
, _done(std::move(done))
, _animation([=](crl::time now) {
	_passed = now - _started;
	update();
	if (_passed < kShown) {
		return true;
	}
	crl::on_main(this, [=] {
		if (const auto done = base::take(_done)) {
			done();
		}
	});
	return false;
}) {
	setGeometry(body->rect());
	base::install_event_filter(this, body, [=](not_null<QEvent*> e) {
		if (e->type() == QEvent::Resize) {
			setGeometry(body->rect());
		}
		return base::EventFilterResult::Continue;
	});
	show();
	raise();
	setFocus();
	_started = crl::now();
	_animation.start();
}

void Renewing::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);
	const auto scale = [](int value) { return style::ConvertScale(value); };
	const auto seen = std::clamp(_passed / 200., 0., 1.);
	p.setOpacity(seen);
	p.fillRect(rect(), QColor(0, 0, 0, 184));

	const auto width = std::min(scale(340), this->width() - scale(24));
	const auto card = QRect(
		(this->width() - width) / 2,
		(height() - scale(236)) / 2,
		width,
		scale(236));
	p.setPen(Qt::NoPen);
	p.setBrush(st::boxBg);
	p.drawRoundedRect(card, scale(18), scale(18));

	const auto side = scale(72);
	p.drawImage(
		QRect(
			card.x() + (card.width() - side) / 2,
			card.y() + scale(24),
			side,
			side),
		_logo);

	const auto line = [&](int top, const style::font &font, QString text) {
		p.setFont(font);
		p.drawText(
			QRect(card.x(), card.y() + top, card.width(), font->height),
			Qt::AlignCenter,
			text);
	};
	const auto left = std::max(
		int((kShown - _passed + 999) / 1000),
		1);
	p.setPen(st::boxTitleFg);
	line(
		scale(110),
		st::boxTitleFont,
		Text("LuxGram is being updated", "LuxGram обновляется"));
	p.setPen(st::windowSubTextFg);
	line(
		scale(142),
		st::normalFont,
		Text("It will open again by itself in ", "Откроется снова сам через ")
			+ QString::number(left)
			+ Text(" s", " с"));

	const auto track = QRectF(
		card.x() + scale(32),
		card.y() + scale(188),
		card.width() - 2 * scale(32),
		scale(6));
	const auto radius = track.height() / 2.;
	p.setPen(Qt::NoPen);
	p.setBrush(st::windowBgRipple);
	p.drawRoundedRect(track, radius, radius);
	const auto ready = std::clamp(_passed / float64(kShown), 0., 1.);
	p.setBrush(st::windowBgActive);
	p.drawRoundedRect(
		QRectF(
			track.topLeft(),
			QSizeF(
				std::max(track.width() * ready, track.height()),
				track.height())),
		radius,
		radius);
}

class Watcher final {
public:
	Watcher();

private:
	void look();
	void renew();
	void restart(bool hidden);

	const Mark _mine;
	Mark _last;
	base::Timer _timer;
	base::weak_qptr<QWidget> _shown;

};

Watcher::Watcher()
: _mine(Look())
, _last(_mine)
, _timer([=] { look(); }) {
	if (_mine.size) {
		_timer.callEach(kLook);
	}
}

void Watcher::look() {
	const auto now = Look();
	const auto same = (now == _last);
	_last = now;
	if (same // It is there completely.
		&& (now != _mine)
		&& (now.size > kSmallest)
		&& !_shown
		&& !Core::Quitting()
		&& !Busy()) {
		renew();
	}
}

void Watcher::renew() {
	const auto window = Core::App().activePrimaryWindow();
	const auto widget = window ? window->widget().get() : nullptr;
	if (!widget || widget->isHidden() || widget->isMinimized()) {
		restart(true);
		return;
	}
	Core::App().hideMediaView();
	_shown = ShowRenewing(widget->bodyWidget(), [=] {
		restart(false);
	}).get();
}

void Watcher::restart(bool hidden) {
	cSetStartInTray(hidden);
	cSetRestarting(true);
	Core::Quit();
	if (!Core::Quitting()) { // Something has just begun, a bit later then.
		cSetRestarting(false);
		if (const auto shown = _shown.get()) {
			shown->hide();
			shown->deleteLater();
		}
	}
}

std::unique_ptr<Watcher> Instance;

} // namespace

void WatchOwnProgram() {
	if (Instance) {
		return;
	}
	Instance = std::make_unique<Watcher>();
	QObject::connect(
		QCoreApplication::instance(),
		&QCoreApplication::aboutToQuit,
		[] { Instance = nullptr; });
}

not_null<QWidget*> ShowRenewing(not_null<QWidget*> body, Fn<void()> done) {
	return Ui::CreateChild<Renewing>(body.get(), std::move(done));
}

} // namespace Lux
