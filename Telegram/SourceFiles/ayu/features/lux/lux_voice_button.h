// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

#include "ui/effects/animations.h"
#include "ui/widgets/buttons.h"

namespace style {
struct RecordBar;
} // namespace style

namespace Ui {
class PopupMenu;
} // namespace Ui

namespace Lux {

// Whose voice speaks in voice messages and in video messages: 0 is the own
// one, the others are numbered like in voice/lux_voice.h.
inline constexpr auto kVoiceNames = 6;

// All the sound of a recording is needed to change the voice in it, so for a
// longer one it can't be done any more.
inline constexpr auto kVoiceChangeTill = crl::time(5 * 60 * 1000);

[[nodiscard]] QString VoiceName(int voice);

// A mask above the lock of a recording. With another voice it shows a face
// and has the name of the voice next to it.
class VoiceButton final : public Ui::RippleButton {
public:
	VoiceButton(
		not_null<QWidget*> parent,
		const style::RecordBar &st,
		Fn<QRect(QPainter&, QRect)> paintCircle,
		Fn<void(int)> choose);
	~VoiceButton();

	void setVoice(int voice);
	void setChanging(bool changing);

private:
	void paintEvent(QPaintEvent *e) override;
	void hideEvent(QHideEvent *e) override;
	QImage prepareRippleMask() const override;
	QPoint prepareRippleStartPosition() const override;

	void showMenu();
	[[nodiscard]] QRect rippleRect() const;

	const Fn<QRect(QPainter&, QRect)> _paintCircle;
	const Fn<void(int)> _choose;
	const int _side = 0;
	int _voice = 0;
	QString _name;
	bool _changing = false;
	Ui::Animations::Basic _changingAnimation;
	base::unique_qptr<Ui::PopupMenu> _menu;

};

} // namespace Lux
