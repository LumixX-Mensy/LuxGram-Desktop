// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

namespace Lux {

// Notices that another LuxGram was put into the place of this one while it
// runs, says so in a window that can't be closed and starts the new one.
void WatchOwnProgram();

// The window itself, "done" is called when its time is over.
not_null<QWidget*> ShowRenewing(not_null<QWidget*> body, Fn<void()> done);

} // namespace Lux
