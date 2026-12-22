// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

namespace Data {
class ChatFilter;
} // namespace Data

namespace Main {
class Session;
} // namespace Main

namespace Lux {

// Folder tags for everyone. The server keeps them only for Premium, so without
// it the switch and the colors live on this computer.
[[nodiscard]] bool LocalTags(not_null<Main::Session*> session);

// The color of a folder that came from the server without one.
[[nodiscard]] Data::ChatFilter WithTagColor(
	not_null<Main::Session*> session,
	Data::ChatFilter filter);
void RememberTagColor(
	not_null<Main::Session*> session,
	const Data::ChatFilter &filter);

} // namespace Lux
