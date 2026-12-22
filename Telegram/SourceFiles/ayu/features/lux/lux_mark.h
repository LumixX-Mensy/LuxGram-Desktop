// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

#include "base/object_ptr.h"

namespace Ui {
class RpWidget;
} // namespace Ui

namespace Ui::Text {
struct SpecialColor;
} // namespace Ui::Text

namespace Lux {

// Wrap the mark of a deleted message in Ui::Text::Colorized() with this.
constexpr auto kMarkColorized = 1;

// Its color, nothing if it is the same as the color of the time.
[[nodiscard]] std::span<Ui::Text::SpecialColor> MarkColors();

// The row of the settings where the color is picked.
[[nodiscard]] object_ptr<Ui::RpWidget> CreateMarkColorPicker(
	QWidget *parent);

} // namespace Lux
