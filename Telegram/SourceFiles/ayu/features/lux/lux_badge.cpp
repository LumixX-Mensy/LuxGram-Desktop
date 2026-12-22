// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_badge.h"

#include "apiwrap.h"
#include "ayu/ayu_settings.h"
#include "data/data_changes.h"
#include "data/data_premium_limits.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "main/main_session.h"
#include "settings.h"
#include "ui/painter.h"

#include <QtCore/QFile>

namespace Lux {
namespace {

constexpr auto kNameLimit = 64;

const auto kMark = u"\u2063\u2064\u2063"_q;

[[nodiscard]] QString PeoplePath() {
	return cWorkingDir() + u"tdata/lux_people"_q;
}

// Those with the mark in the bio.
[[nodiscard]] base::flat_set<uint64> &People() {
	static auto result = [] {
		auto list = base::flat_set<uint64>();
		auto file = QFile(PeoplePath());
		if (file.open(QIODevice::ReadOnly)) {
			for (const auto &line : file.readAll().split('\n')) {
				if (const auto id = line.trimmed().toULongLong()) {
					list.emplace(uint64(id));
				}
			}
		}
		return list;
	}();
	return result;
}

void SavePeople() {
	auto file = QFile(PeoplePath());
	if (!file.open(QIODevice::WriteOnly)) {
		return;
	}
	auto data = QByteArray();
	for (const auto id : People()) {
		data.append(QByteArray::number(qulonglong(id))).append('\n');
	}
	file.write(data);
}

[[nodiscard]] bool Carries(not_null<const UserData*> user) {
	return user->lastName.contains(kMark) || user->firstName.contains(kMark);
}

[[nodiscard]] QString Without(QString text) {
	return text.remove(QChar(0x2063)).remove(QChar(0x2064));
}

[[nodiscard]] QString With(const QString &text, int limit) {
	const auto plain = Without(text);
	return (plain.isEmpty() || plain.size() + kMark.size() > limit)
		? plain
		: (plain + kMark);
}

[[nodiscard]] QImage Prepare(QSize size) {
	const auto ratio = style::DevicePixelRatio();
	auto result = QImage(
		size * ratio,
		QImage::Format_ARGB32_Premultiplied);
	result.setDevicePixelRatio(ratio);
	result.fill(Qt::transparent);

	auto p = QPainter(&result);
	auto hq = PainterHighQualityEnabler(p);
	p.setPen(Qt::NoPen);
	p.scale(size.width() / 840., size.height() / 840.);
	auto gradient = QLinearGradient(18, 18, 822, 822);
	gradient.setColorAt(0., QColor(0x9A, 0x62, 0xFF));
	gradient.setColorAt(1., QColor(0x4A, 0x17, 0xAE));
	p.setBrush(gradient);
	p.drawRoundedRect(QRectF(0, 0, 840, 840), 210, 210);

	// The same shape as on the icon of the program.
	auto body = QPainterPath();
	body.moveTo(512, 246);
	body.cubicTo(378, 246, 296, 346, 296, 478);
	body.lineTo(296, 742);
	body.cubicTo(296, 782, 338, 790, 362, 762);
	body.cubicTo(384, 736, 416, 736, 438, 762);
	body.cubicTo(474, 802, 550, 802, 586, 762);
	body.cubicTo(608, 736, 640, 736, 662, 762);
	body.cubicTo(686, 790, 728, 782, 728, 742);
	body.lineTo(728, 478);
	body.cubicTo(728, 346, 646, 246, 512, 246);
	body.closeSubpath();
	p.translate(420, 420);
	p.scale(1.18, 1.18);
	p.translate(-512, -518);
	p.setBrush(Qt::white);
	p.drawPath(body);
	p.setBrush(QColor(0x2B, 0x0B, 0x6B));
	p.drawEllipse(QPointF(432, 477), 44, 63);
	p.drawEllipse(QPointF(592, 477), 44, 63);
	return result;
}

[[nodiscard]] int NameBadgeSize(int height) {
	return std::max(int(base::SafeRound(height * 0.84)), 1);
}

} // namespace

bool HasBadge(not_null<PeerData*> peer) {
	const auto user = peer->asUser();
	if (!user
		|| user->isBot()
		|| !AyuSettings::getInstance().luxShowBadges()) {
		return false;
	}
	return Carries(user) || People().contains(peerToUser(user->id).bare);
}

rpl::producer<bool> HasBadgeValue(not_null<PeerData*> peer) {
	return peer->session().changes().peerFlagsValue(
		peer,
		Data::PeerUpdate::Flag::Name
	) | rpl::map([=] {
		return HasBadge(peer);
	}) | rpl::distinct_until_changed();
}

void LearnBadge(not_null<UserData*> user, const QString &about) {
	const auto id = uint64(peerToUser(user->id).bare);
	auto &people = People();
	const auto marked = about.contains(kMark);
	if (marked == people.contains(id)) {
		return;
	} else if (marked) {
		people.emplace(id);
	} else {
		people.remove(id);
	}
	SavePeople();
	user->session().changes().peerUpdated(
		user,
		Data::PeerUpdate::Flag::Name);
}

void PaintBadge(QPainter &p, QRect rect) {
	static auto Images = base::flat_map<int, QImage>();
	if (rect.isEmpty()) {
		return;
	}
	const auto key = rect.width() * style::DevicePixelRatio();
	auto i = Images.find(key);
	if (i == end(Images)) {
		i = Images.emplace(key, Prepare(rect.size())).first;
	}
	p.drawImage(rect.topLeft(), i->second);
}

int NameBadgeWidth(PeerData *peer, int height) {
	return (peer && HasBadge(peer))
		? (NameBadgeSize(height) + style::ConvertScale(4))
		: 0;
}

void PaintNameBadge(QPainter &p, QPoint nameRight, int height) {
	const auto size = NameBadgeSize(height);
	PaintBadge(p, QRect(
		nameRight.x() + style::ConvertScale(4),
		nameRight.y() + (height - size + 1) / 2,
		size,
		size));
}

bool BadgeOn(not_null<Main::Session*> session) {
	return Carries(session->user());
}

rpl::producer<bool> BadgeOnValue(not_null<Main::Session*> session) {
	return session->changes().peerFlagsValue(
		session->user(),
		Data::PeerUpdate::Flag::Name
	) | rpl::map([=] {
		return BadgeOn(session);
	}) | rpl::distinct_until_changed();
}

void TurnBadge(
		not_null<Main::Session*> session,
		bool on,
		Fn<void(bool)> done) {
	using Flag = MTPaccount_UpdateProfile::Flag;

	const auto self = session->user();
	auto first = Without(self->firstName);
	auto last = Without(self->lastName);
	if (on && last.isEmpty()) {
		first = With(first, kNameLimit);
	} else if (on) {
		last = With(last, kNameLimit);
	}
	const auto limits = Data::PremiumLimits(session);
	const auto was = self->about();
	const auto about = on
		? With(was, session->premium()
			? limits.aboutLengthPremium()
			: limits.aboutLengthDefault())
		: Without(was);
	const auto withAbout = (about != was);
	session->api().request(MTPaccount_UpdateProfile(
		MTP_flags(Flag::f_first_name
			| Flag::f_last_name
			| (withAbout ? Flag::f_about : Flag(0))),
		MTP_string(first),
		MTP_string(last),
		MTP_string(about)
	)).done([=](const MTPUser &result) {
		session->data().processUser(result);
		if (withAbout) {
			self->setAbout(about);
		}
		done(true);
	}).fail([=] {
		done(false);
	}).send();
}

} // namespace Lux
