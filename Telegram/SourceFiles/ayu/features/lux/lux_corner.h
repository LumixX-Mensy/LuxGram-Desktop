// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

#include "ui/abstract_button.h"
#include "ui/effects/animations.h"
#include "ui/widgets/tooltip.h"

namespace Main {
class Account;
} // namespace Main

namespace Window {
class SessionController;
} // namespace Window

namespace Lux {

// Goes to the next account that is signed in.
void NextAccount(not_null<Main::Account*> current);

// The two round buttons at the search field: one goes to the next account, the
// other looks for a new version. Neither of them shows who is signed in.
class CornerButton final
	: public Ui::AbstractButton
	, public Ui::AbstractTooltipShower {
public:
	enum class Kind : uchar {
		Account,
		Update,
	};

	CornerButton(
		QWidget *parent,
		not_null<Window::SessionController*> controller,
		Kind kind);

	// Whether there is something to do for the button at all.
	[[nodiscard]] rpl::producer<bool> neededValue() const;

	QString tooltipText() const override;
	QPoint tooltipPos() const override;
	bool tooltipWindowActive() const override;

private:
	void paintEvent(QPaintEvent *e) override;
	void enterEventHook(QEnterEvent *e) override;
	void leaveEventHook(QEvent *e) override;
	void onStateChanged(State was, StateChangeSource source) override;

	void press();
	void check();
	void checked(bool known);
	void spin();

	const not_null<Window::SessionController*> _controller;
	const Kind _kind;
	QImage _icon;
	Ui::Animations::Simple _over;
	Ui::Animations::Simple _turn;
	float64 _angle = 0.;
	bool _checking = false;

};

} // namespace Lux
