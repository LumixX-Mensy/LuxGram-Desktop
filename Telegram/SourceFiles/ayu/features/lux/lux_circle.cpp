// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_circle.h"

#include "api/api_common.h"
#include "apiwrap.h"
#include "ayu/features/lux/lux_text.h"
#include "base/unixtime.h"
#include "main/main_session.h"
#include "media/media_video_encode.h"
#include "ui/chat/attach/attach_prepare.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include <QtCore/QFile>

namespace Lux {
namespace {

constexpr auto kLongest = 60 * crl::time(1000);

// A message that is sent later needs some time ahead of it.
constexpr auto kAhead = 17;

// Telegram keeps a video round only up to this size.
constexpr auto kLargest = 12 * 1024 * 1024 - 64 * 1024;

struct Quality {
	int side = 0;
	float64 fps = 0.;
};
constexpr auto kQualities = std::array{
	Quality{ 640, 60. },
	Quality{ 640, 30. },
	Quality{ 480, 30. },
	Quality{ 384, 30. },
	Quality{ 240, 30. },
};

struct Made {
	QByteArray bytes;
	crl::time duration = 0;
};

void Toast(not_null<Main::Session*> session, const QString &text) {
	if (const auto controller = session->tryResolveWindow()) {
		controller->showToast(text);
	}
}

[[nodiscard]] Made Make(Media::Encode::VideoSource source) {
	const auto info = Media::Encode::ProbeSource(source.path);
	if (info.empty()) {
		return {};
	}
	const auto whole = QRect(QPoint(), info.display);
	const auto area = source.crop.isEmpty()
		? whole
		: source.crop.intersected(whole);
	const auto shortest = std::min(area.width(), area.height());
	if (shortest <= 0) {
		return {};
	}
	source.crop = QRect(
		area.x() + (area.width() - shortest) / 2,
		area.y() + (area.height() - shortest) / 2,
		shortest,
		shortest);
	const auto end = (source.till > source.from)
		? source.till
		: info.duration;
	source.till = std::min(end, source.from + kLongest);

	auto last = 0;
	for (const auto &quality : kQualities) {
		const auto side = std::max(
			std::min(shortest, quality.side) / 16 * 16,
			240);
		const auto now = side * int(quality.fps);
		if (last == now) {
			continue;
		}
		last = now;
		source.exactSize = QSize(side, side);
		source.fpsLimit = quality.fps;
		const auto result = Media::Encode::TranscodeVideo(source);
		if (result.empty()) {
			return {};
		}
		auto file = QFile(result.path);
		const auto fits = (file.size() > 0) && (file.size() <= kLargest);
		auto made = Made();
		if (fits && file.open(QIODevice::ReadOnly)) {
			made = { file.readAll(), result.duration };
			file.close();
		}
		QFile::remove(result.path);
		if (!made.bytes.isEmpty()) {
			return made;
		}
	}
	return {};
}

} // namespace

bool CanBeCircle(const Ui::PreparedFile &file) {
	using Video = Ui::PreparedFileInformation::Video;
	const auto video = file.information
		? std::get_if<Video>(&file.information->media)
		: nullptr;
	return video && !video->isWebmSticker && !file.path.isEmpty();
}

void SendCircle(
		not_null<Main::Session*> session,
		const Ui::PreparedFile &file,
		const Api::SendAction &action) {
	if (!CanBeCircle(file)) {
		return;
	}
	using Video = Ui::PreparedFileInformation::Video;
	const auto &edited = std::get<Video>(
		file.information->media).modifications;
	auto source = Media::Encode::VideoSource{
		.path = file.path,
		.crop = edited.geometry.crop,
		.rotation = edited.geometry.angle,
		.flipped = edited.geometry.flipped,
		.from = edited.from,
		.till = edited.till,
		.silentAudio = true,
	};
	Toast(session, Text(
		"Making a round video, it will be sent by itself.",
		"Делаю кружочек, отправится сам."));
	const auto weak = base::make_weak(session);
	crl::async([=, source = std::move(source)]() mutable {
		auto made = Make(std::move(source));
		crl::on_main([=, made = std::move(made)]() mutable {
			const auto strong = weak.get();
			if (!strong) {
				return;
			} else if (made.bytes.isEmpty()) {
				Toast(strong, Text(
					"This video could not be made round.",
					"Не получилось сделать кружочек из этого видео."));
				return;
			}
			auto now = action;
			if (now.options.scheduled) {
				now.options.scheduled = std::max(
					now.options.scheduled,
					TimeId(base::unixtime::now() + kAhead));
			}
			strong->api().sendVoiceMessage(
				std::move(made.bytes),
				VoiceWaveform(),
				made.duration,
				true,
				nullptr,
				now,
				true);
		});
	});
}

} // namespace Lux
