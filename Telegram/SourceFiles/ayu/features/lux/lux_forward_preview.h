// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

#include "core/click_handler_types.h"

class DocumentClickHandler;
class DocumentData;
class History;
class HistoryItem;
struct TextWithTags;

namespace HistoryView {
class Element;
} // namespace HistoryView

namespace Data {
enum class ForwardOptions;
} // namespace Data

namespace Ui {
class PopupMenu;
struct ForwardOptions;
} // namespace Ui

namespace Lux {

// Voice messages, music and round videos play right in the windows that show
// how forwarded messages will arrive. What plays there is a copy.
class PreviewSound final {
public:
	using Element = HistoryView::Element;

	// Whether a click there starts, stops or seeks something.
	[[nodiscard]] static bool Over(not_null<Element*> view, QPoint point);

	bool press(not_null<Element*> view, QPoint point);
	void move(not_null<Element*> view, QPoint point);
	void release(Element *view, QPoint point);

	// Before the views and the messages are destroyed.
	void forget();
	static void Stop(not_null<const HistoryItem*> item);

private:
	[[nodiscard]] static std::shared_ptr<DocumentClickHandler> Find(
		not_null<Element*> view,
		QPoint point);

	Element *_view = nullptr;
	std::shared_ptr<DocumentClickHandler> _link;

};

// The first row of the menu over a "Send" button: the messages as they will
// arrive to that chat, photos too. Call the result when the choice changes.
[[nodiscard]] Fn<void(Ui::ForwardOptions)> AddForwardPreview(
	not_null<Ui::PopupMenu*> menu,
	not_null<History*> to,
	const MessageIdsList &ids,
	const TextWithTags &comment,
	Ui::ForwardOptions options);

} // namespace Lux
