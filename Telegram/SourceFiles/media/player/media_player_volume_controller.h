/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "ui/effects/animations.h"
#include "ui/rp_widget.h"

class QWheelEvent;

namespace Media::Player {

class Dropdown;

// A tall drop that gets filled. Voice and video messages go up to 500%: the
// lower half of it is the usual volume, the upper one makes them louder.
class VolumeController final : public Ui::RpWidget {
public:
	VolumeController(QWidget *parent, rpl::producer<bool> voice);

	void outerWheelEvent(not_null<QWheelEvent*> e);

protected:
	void paintEvent(QPaintEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	void wheelEvent(QWheelEvent *e) override;
	void enterEventHook(QEnterEvent *e) override;
	void leaveEventHook(QEvent *e) override;

private:
	[[nodiscard]] QRectF barRect() const;
	[[nodiscard]] int current() const;
	[[nodiscard]] float64 toShare(int percent) const;
	[[nodiscard]] int toPercent(float64 share) const;

	void moveTo(QPoint position);
	void apply(int percent, bool finished);
	void refresh(anim::type animated);
	void setWide(bool wide);

	bool _voice = false;
	bool _pressed = false;
	bool _wide = false;
	float64 _share = 0.;
	int _wheel = 0;
	Ui::Animations::Simple _shareAnimation;
	Ui::Animations::Simple _wideAnimation;

};

void PrepareVolumeDropdown(
	not_null<Dropdown*> dropdown,
	rpl::producer<bool> voice,
	rpl::producer<not_null<QWheelEvent*>> outerWheelEvents);

} // namespace Media::Player
