// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

class History;
struct TextWithTags;

namespace Data {
enum class ForwardOptions;
} // namespace Data

namespace Ui {
class PopupMenu;
struct ForwardOptions;
} // namespace Ui

namespace Lux {

// The first row of the menu over a "Send" button: the messages as they will
// arrive to that chat, photos too. Call the result when the choice changes.
[[nodiscard]] Fn<void(Ui::ForwardOptions)> AddForwardPreview(
	not_null<Ui::PopupMenu*> menu,
	not_null<History*> to,
	const MessageIdsList &ids,
	const TextWithTags &comment,
	Ui::ForwardOptions options);

} // namespace Lux
