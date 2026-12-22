// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_round.h"

#include "ayu/ayu_settings.h"
#include "ayu/features/lux/lux_exposure.h"
#include "ayu/features/lux/lux_slider.h"
#include "ayu/features/lux/lux_text.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "ui/controls/round_video_recorder.h"
#include "ui/image/image_prepare.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"

namespace Lux {
namespace {

constexpr auto kStandardSide = 400;
constexpr auto kStandardBitrate = 1024 * 1024;
constexpr auto kLowestBitrate = 512 * 1024;

// Telegram takes a circle up to 12 MB, a whole minute has to fit there.
constexpr auto kHighestCircleBitrate = 1400 * 1024;
constexpr auto kHighestSquareBitrate = 8000 * 1000;

constexpr auto kFrameRate = 30;

[[nodiscard]] int Bitrate(int side, bool square) {
	const auto chosen = AyuSettings::getInstance().luxRoundBitrate();
	const auto standard = int64(kStandardBitrate) * side * side
		/ (kStandardSide * kStandardSide);
	return std::clamp(
		chosen ? (chosen * 1000) : int(standard),
		kLowestBitrate,
		square ? kHighestSquareBitrate : kHighestCircleBitrate);
}

[[nodiscard]] QString Mega(float64 value) {
	const auto whole = (value >= 9.95)
		|| (std::abs(value - std::round(value)) < 0.05);
	return QString::number(value, 'f', whole ? 0 : 1);
}

} // namespace

void PrepareRoundVideo(Ui::RoundVideoRecorderDescriptor &descriptor) {
	const auto &settings = AyuSettings::getInstance();
	descriptor.side = settings.luxRoundSide() / 16 * 16;
	descriptor.square = settings.luxRoundSquare();
	descriptor.bitrate = Bitrate(descriptor.side, descriptor.square);
	if (!settings.luxRoundInfo()) {
		return;
	}
	const auto side = descriptor.side;
	const auto promised = descriptor.bitrate;
	descriptor.details = [=](const Ui::RoundVideoStats &stats) {
		const auto seconds = int(stats.duration / 1000);
		const auto frames = (std::abs(stats.frames - kFrameRate) < 2)
			? 0
			: stats.frames;
		return QStringList{
			u"%1:%2"_q
				.arg(seconds / 60)
				.arg(seconds % 60, 2, 10, QChar('0')),
			u"%1p"_q.arg(side),
			(QString::number(frames ? frames : kFrameRate)
				+ Text(" FPS", " к/с")),
			(Mega((stats.bitrate ? stats.bitrate : promised) / 1'000'000.)
				+ Text(" Mbps", " Мбит/с")),
			(u"≈ "_q
				+ QString::number(stats.bytes / 1048576., 'f', 1)
				+ Text(" MB", " МБ")),
		}.join(u"  ·  "_q);
	};
}

void AddRoundVideoSliders(not_null<Ui::RoundVideoRecorder*> recorder) {
	const auto &settings = AyuSettings::getInstance();
	if (settings.luxRoundZoom()) {
		recorder->showBelow([=](not_null<QWidget*> parent) {
			return MakeZoomSlider(parent, [=](float64 zoom) {
				recorder->setZoom(zoom);
			});
		});
	}
	if (!settings.luxRoundExposure()) {
		return;
	}
	const auto camera = recorder->lifetime().make_state<
		std::unique_ptr<CameraExposure>>();
	const auto changed = [=](int stops) {
		(*camera)->set(stops);
	};
	*camera = std::make_unique<CameraExposure>(
		Core::App().settings().cameraDeviceId(),
		crl::guard(recorder.get(), [=] {
			recorder->showBelow([=](not_null<QWidget*> parent) {
				return MakeExposureSlider(parent, changed);
			}, true);
		}));
}

QImage RoundVideoMask(QSize full) {
	if (!AyuSettings::getInstance().luxRoundSquare()) {
		return Images::EllipseMask(full);
	}
	auto result = QImage(full, QImage::Format_ARGB32_Premultiplied);
	result.fill(Qt::transparent);
	auto p = QPainter(&result);
	auto hq = PainterHighQualityEnabler(p);
	const auto radius = full.width() * 0.08;
	p.setPen(Qt::NoPen);
	p.setBrush(Qt::white);
	p.drawRoundedRect(QRect(QPoint(), full), radius, radius);
	return result;
}

} // namespace Lux
