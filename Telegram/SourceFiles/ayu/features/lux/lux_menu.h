// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
// The user chooses what the menu of a message shows.
//
#pragma once

#include "base/object_ptr.h"

class HistoryItem;

namespace Ui {
class PopupMenu;
class RpWidget;
} // namespace Ui

namespace Lux {

// Takes the hidden items out of a menu that is ready to be shown. A message
// that was not sent keeps the whole menu: there is no other way to cancel it
// or to try again.
void HideMenuItems(not_null<Ui::PopupMenu*> menu, HistoryItem *item);

// Ticks on one side, the menu on the other. What loses its tick leaves the
// menu at once.
[[nodiscard]] object_ptr<Ui::RpWidget> CreateMenuEditor(QWidget *parent);

} // namespace Lux
