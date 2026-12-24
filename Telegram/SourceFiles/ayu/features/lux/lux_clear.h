// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
// Empties a group, a channel or a discussion for everybody, as if it had just
// been created. Only messages are deleted here: nothing in this file leaves a
// chat, deletes it or changes who owns it.
//
#pragma once

class PeerData;

namespace Window {
class SessionController;
} // namespace Window

namespace Lux {

// Whether the user may delete the messages of others here.
[[nodiscard]] bool CanClearForAll(not_null<PeerData*> peer);

// What is written where the messages are marked that stay.
[[nodiscard]] QString ExceptionsHint();
[[nodiscard]] QString ExceptionsButton(int count);

// Asks twice and then shows how far it is.
void AskClearForAll(
	not_null<Window::SessionController*> controller,
	not_null<PeerData*> peer);

} // namespace Lux
