// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

#include "ui/abstract_button.h"
#include "ui/effects/animations.h"
#include "base/unique_qptr.h"

namespace Ui {
class PopupMenu;
} // namespace Ui

namespace Lux {

// How far the buttons beside the play button move a video.
[[nodiscard]] const std::vector<int> &SeekSteps();
[[nodiscard]] QString SeekStepName(int seconds);
[[nodiscard]] int SeekSeconds();

// From the settings file; what the person chooses is written there as well.
void ApplySeekSeconds(int seconds);
void ChooseSeekSeconds(int seconds);

// A round arrow with a number in it, beside the play button of a video: some
// seconds back or forward. The right mouse button shows the other steps.
class SeekButton final : public Ui::AbstractButton {
public:
	SeekButton(QWidget *parent, bool forward);
	~SeekButton();

protected:
	void paintEvent(QPaintEvent *e) override;
	void contextMenuEvent(QContextMenuEvent *e) override;
	void onStateChanged(State was, StateChangeSource source) override;

private:
	const bool _forward = false;
	base::unique_qptr<Ui::PopupMenu> _menu;
	Ui::Animations::Simple _over;
	Ui::Animations::Simple _turn;

};

} // namespace Lux
