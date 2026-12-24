/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Data {

struct ReportInput final {
	QByteArray optionId;
	QString optionText;
	QString comment;
	std::vector<MsgId> ids;
	std::vector<StoryId> stories;

	// LuxGram: nothing is reported, the chosen messages stay when all the
	// others are cleared. See Lux::AskClearForAll.
	Fn<void(std::vector<FullMsgId>)> exceptions;

	inline bool operator==(const ReportInput &other) const {
		return optionId == other.optionId && comment == other.comment;
	}
};

} // namespace Data
