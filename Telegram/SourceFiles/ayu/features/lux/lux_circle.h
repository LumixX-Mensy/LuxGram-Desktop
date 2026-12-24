// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
// Any video of the computer as a round one.
//
#pragma once

namespace Api {
struct SendAction;
} // namespace Api

namespace Main {
class Session;
} // namespace Main

namespace Ui {
struct PreparedFile;
} // namespace Ui

namespace Lux {

[[nodiscard]] bool CanBeCircle(const Ui::PreparedFile &file);

// The square in the middle, up to a minute. It is made in the background and
// goes to the chat when it is ready.
void SendCircle(
	not_null<Main::Session*> session,
	const Ui::PreparedFile &file,
	const Api::SendAction &action);

} // namespace Lux
