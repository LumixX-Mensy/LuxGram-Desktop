// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

#include "base/object_ptr.h"

namespace Ui {
class RpWidget;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace Lux {

// All the styles as small pictures of a chat, the chosen one is marked.
// The shades of the liquid glass, nothing while there is no glass.
[[nodiscard]] object_ptr<Ui::RpWidget> CreateGlassDrops(QWidget *parent);

// The colours of the "Send" button.
[[nodiscard]] object_ptr<Ui::RpWidget> CreateSendDrops(QWidget *parent);

[[nodiscard]] object_ptr<Ui::RpWidget> CreateStyleTiles(
	QWidget *parent,
	not_null<Window::SessionController*> controller);

} // namespace Lux
