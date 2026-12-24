/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "base/bytes.h"

namespace Media::Video {

struct FileInfo {
	QSize dimensions;
	crl::time duration = 0;

	[[nodiscard]] bool valid() const {
		return !dimensions.isEmpty() && (duration > 0);
	}
};

[[nodiscard]] FileInfo ReadFileInfo(
	const QString &path,
	const QByteArray &content = QByteArray());

struct ExtractRequest {
	std::vector<crl::time> positions;
	QSize box;
	bool cover = false;
};

using ExtractCallback = Fn<bool(int index, QImage &&frame)>;

void ExtractFrames(
	const QString &path,
	const QByteArray &content,
	const ExtractRequest &request,
	ExtractCallback callback);

[[nodiscard]] QImage ExtractFrame(
	const QString &path,
	const QByteArray &content,
	crl::time position,
	QSize box = QSize());

// LuxGram: a video that stays open while its frames are asked for one by one,
// from one thread at a time.
class FrameReader final {
public:
	struct Input {
		int64 size = 0;
		Fn<int64()> offset;
		Fn<int(bytes::span)> read; // zero at the end, negative if it failed
		Fn<int64(int64)> seek;
	};

	FrameReader(Input input, QSize box);
	~FrameReader();

	[[nodiscard]] bool valid() const;

	// With "hurry" the frames before the asked one are good enough as well.
	[[nodiscard]] QImage frame(crl::time position, Fn<bool()> hurry);

private:
	struct Private;

	const std::unique_ptr<Private> _private;

};

} // namespace Media::Video
