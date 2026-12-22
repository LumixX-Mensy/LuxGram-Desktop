// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_tags.h"

#include "ayu/ayu_settings.h"
#include "data/data_chat_filters.h"
#include "main/main_session.h"

namespace Lux {
namespace {

constexpr auto kColors = 7;
constexpr auto kNoColor = -1;

// "account folder color;account folder color;..."
[[nodiscard]] QString Place(
		not_null<Main::Session*> session,
		FilterId id) {
	return QString::number(session->userId().bare)
		+ ' '
		+ QString::number(id)
		+ ' ';
}

[[nodiscard]] std::optional<int> Saved(
		not_null<Main::Session*> session,
		FilterId id) {
	const auto place = Place(session, id);
	const auto &saved = AyuSettings::getInstance().luxTagColors();
	for (const auto &one : saved.split(';', Qt::SkipEmptyParts)) {
		if (one.startsWith(place)) {
			const auto color = one.mid(place.size()).toInt();
			return (color >= kNoColor && color < kColors)
				? std::make_optional(color)
				: std::nullopt;
		}
	}
	return std::nullopt;
}

} // namespace

bool LocalTags(not_null<Main::Session*> session) {
	return !session->premium();
}

Data::ChatFilter WithTagColor(
		not_null<Main::Session*> session,
		Data::ChatFilter filter) {
	if (!filter.id() || filter.colorIndex() || !LocalTags(session)) {
		return filter;
	}
	// Until the user picks one, each folder has a color of its own.
	const auto color = Saved(session, filter.id()).value_or(
		int(filter.id()) % kColors);
	return (color == kNoColor)
		? filter
		: filter.withColorIndex(uint8(color), true);
}

void RememberTagColor(
		not_null<Main::Session*> session,
		const Data::ChatFilter &filter) {
	if (!filter.id() || !LocalTags(session)) {
		return;
	}
	const auto place = Place(session, filter.id());
	auto &settings = AyuSettings::getInstance();
	auto list = settings.luxTagColors().split(';', Qt::SkipEmptyParts);
	list.erase(
		ranges::remove_if(list, [&](const QString &one) {
			return one.startsWith(place);
		}),
		list.end());
	const auto color = filter.colorIndex()
		? int(*filter.colorIndex())
		: kNoColor;
	list.push_back(place + QString::number(color));
	settings.setLuxTagColors(list.join(';'));
}

} // namespace Lux
