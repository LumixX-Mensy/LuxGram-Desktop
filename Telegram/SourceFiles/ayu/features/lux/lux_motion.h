// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

namespace Lux {

enum class Motion : uchar {
	Off,
	Aurora,
	Neon,
	Ocean,
	Fireflies,
	Stardust,
	Sakura,
	Grid,
};

[[nodiscard]] std::vector<QString> MotionNames();

// A moving background over the whole window, in any style.
void AttachMotion(not_null<QWidget*> window);

// The setting was changed.
void RefreshMotion();

} // namespace Lux
