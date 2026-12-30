// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

namespace Window {
class SessionController;
} // namespace Window

namespace Lux::Update {

enum class State {
	Latest,
	Found,
	Loading,
	Unpacking,
	Ready,
};

// A program that was built without an address of updates never looks for them.
[[nodiscard]] bool Available();

// Looks for a new version soon after the start and then twice a day.
void Start();

[[nodiscard]] State Now();
[[nodiscard]] rpl::producer<> Changes();

// "Windows 12"
[[nodiscard]] QString Name();
// "Windows 12 (7.5.3)"
[[nodiscard]] QString Installed();
// "26.12.2026, 19:26", when the newest published version came out.
[[nodiscard]] QString Released();
[[nodiscard]] QString ButtonText();
[[nodiscard]] QString MenuText();
[[nodiscard]] int Percent();
void Press(not_null<Window::SessionController*> controller);

void Check(Fn<void(bool known)> done);

// Goes on with the update that was found or looks for one and says the result.
void PressOrCheck(not_null<Window::SessionController*> controller);

// The link to the channel of LuxGram, empty if the program has none.
[[nodiscard]] QString ChannelLink();

// Small choices that are kept next to the date of the last check.
[[nodiscard]] bool Flag(const QString &key, bool fallback);
void SetFlag(const QString &key, bool value);

[[nodiscard]] bool Automatic();
void SetAutomatic(bool value);

} // namespace Lux::Update
