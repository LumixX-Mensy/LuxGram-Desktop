// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
// Ghost mode and a password of a single chat. Both live only on this computer.
//
#pragma once

class PeerData;

namespace Window {
class SectionMemento;
class SessionController;
} // namespace Window

namespace Lux {

enum class ChatGhost : uchar {
	Common, // As the switches in the settings say.
	Always,
	Never,
};

[[nodiscard]] ChatGhost GhostIn(not_null<const PeerData*> peer);
void SetGhostIn(not_null<const PeerData*> peer, ChatGhost ghost);

// The rule of the chat, or the common switch when it has none.
[[nodiscard]] bool SendsRead(not_null<const PeerData*> peer);
[[nodiscard]] bool SendsTyping(not_null<const PeerData*> peer);
[[nodiscard]] bool SendsStoryViews(not_null<const PeerData*> peer);

[[nodiscard]] bool ChatHasPassword(not_null<const PeerData*> peer);
[[nodiscard]] bool ChatLocked(not_null<const PeerData*> peer);

// What the list of chats shows instead of the text of a locked chat.
[[nodiscard]] QString CoveredText();

// For a locked chat asks for the password and returns true. "open" is called
// when the password was right.
bool AskChatPassword(
	not_null<Window::SessionController*> controller,
	const PeerData *peer,
	Fn<void()> open);

// The chat that a page belongs to, if there is one.
[[nodiscard]] PeerData *PeerOfPage(not_null<Window::SectionMemento*> page);

// Ghost mode and the password of this chat.
void ShowChatRules(
	not_null<Window::SessionController*> controller,
	not_null<PeerData*> peer);

// Chats with a password are closed when no window of LuxGram is left on the
// screen and together with the passcode of the whole program.
void WatchChats(not_null<QWidget*> window);
void LeaveLockedChats(
	not_null<Window::SessionController*> controller,
	rpl::lifetime &lifetime);

} // namespace Lux
