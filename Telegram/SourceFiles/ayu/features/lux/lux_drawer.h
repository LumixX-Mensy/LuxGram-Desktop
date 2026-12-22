// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
// The user chooses what the side menu shows and in which order.
//
#pragma once

#include "base/flat_set.h"
#include "base/object_ptr.h"

namespace Ui {
class PopupMenu;
class RpWidget;
class VerticalLayout;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace Lux {

struct DrawerRow {
	QString key;
	not_null<Ui::RpWidget*> widget;
};

// Puts the ready rows of the menu, which begin at this place, in order.
void ArrangeDrawer(
	not_null<Ui::VerticalLayout*> menu,
	int from,
	const std::vector<DrawerRow> &rows);

// The thin line between two parts of the menu.
[[nodiscard]] bool DrawerLineShown(bool byDefault);

// "Remove from the menu" and "Set up the menu".
void FillDrawerMenu(
	not_null<Ui::PopupMenu*> menu,
	not_null<Window::SessionController*> controller,
	const QString &key,
	not_null<Ui::RpWidget*> row);

// The same by a right click on a row that has no menu of its own.
void SetupDrawerMenu(
	not_null<Window::SessionController*> controller,
	const QString &key,
	not_null<Ui::RpWidget*> row);

// The rows are dragged and switched on and off in place.
[[nodiscard]] object_ptr<Ui::RpWidget> CreateDrawerEditor(
	QWidget *parent,
	base::flat_set<QString> unavailable);

} // namespace Lux
