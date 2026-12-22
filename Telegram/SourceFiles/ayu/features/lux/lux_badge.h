// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
// The sign of LuxGram next to the name of those who switched it on. Telegram
// has no place for it, so they carry an invisible mark at the end of the name
// and of the bio. Other apps show both the way they were.
//
#pragma once

class PeerData;
class UserData;

namespace Main {
class Session;
} // namespace Main

namespace Lux {

[[nodiscard]] bool HasBadge(not_null<PeerData*> peer);
[[nodiscard]] rpl::producer<bool> HasBadgeValue(not_null<PeerData*> peer);

// The bio of a person has arrived. A contact has the name this user gave,
// there is no mark in it.
void LearnBadge(not_null<UserData*> user, const QString &about);

void PaintBadge(QPainter &p, QRect rect);

// Behind a name of this height, zero if there is no sign.
[[nodiscard]] int NameBadgeWidth(PeerData *peer, int height);
void PaintNameBadge(QPainter &p, QPoint nameRight, int height);

// This account.
[[nodiscard]] bool BadgeOn(not_null<Main::Session*> session);
[[nodiscard]] rpl::producer<bool> BadgeOnValue(
	not_null<Main::Session*> session);
void TurnBadge(
	not_null<Main::Session*> session,
	bool on,
	Fn<void(bool)> done);

} // namespace Lux
