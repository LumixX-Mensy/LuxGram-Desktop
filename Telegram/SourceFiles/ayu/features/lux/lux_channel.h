// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

#include "ui/widgets/buttons.h"

namespace Window {
class SessionController;
} // namespace Window

namespace Lux::Channel {

// The channel of LuxGram is in the settings, and next to the folders for
// those who want it there.
[[nodiscard]] bool Exists();

[[nodiscard]] rpl::producer<bool> ShownValue();
[[nodiscard]] bool Shown();
void SetShown(bool value);

void Open(not_null<Window::SessionController*> controller);

// The list of chats, with a button that copies the same words.
void Share(not_null<Window::SessionController*> controller);
void CopyLink(not_null<Window::SessionController*> controller);
[[nodiscard]] QString ShortLink();

// The ghost of LuxGram in one color, for the column of folders.
bool PaintIcon(QPainter &p, QRect rect, QColor color);

// The last tab in the row of folders above the chats. The folders that do not
// fit fade away under its left edge.
class Tab final : public Ui::RippleButton {
public:
	Tab(QWidget *parent, not_null<Window::SessionController*> controller);

	[[nodiscard]] static int Fade();

private:
	void paintEvent(QPaintEvent *e) override;

};

} // namespace Lux::Channel
