// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

namespace Lux {

// Snow over the whole window in the "Snowfall" style.
void AttachSnow(not_null<QWidget*> window);

// The style or the setting was changed.
void RefreshSnow();

} // namespace Lux
