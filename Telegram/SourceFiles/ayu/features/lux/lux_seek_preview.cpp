// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_seek_preview.h"

#include "base/bytes.h"
#include "data/data_document.h"
#include "data/data_file_origin.h"
#include "data/data_session.h"
#include "media/media_video_frames.h"
#include "media/streaming/media_streaming_common.h"
#include "media/streaming/media_streaming_loader.h"
#include "media/streaming/media_streaming_reader.h"
#include "ui/image/image_prepare.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "ui/text/format_values.h"
#include "ui/style/style_core.h"
#include "styles/style_basic.h"

#include <QtGui/QPainterPath>

#include <crl/crl_semaphore.h>

namespace Lux {
namespace {

using Media::Streaming::Reader;

constexpr auto kSide = 212;
constexpr auto kLeast = 92;
constexpr auto kRadius = 12;
constexpr auto kSkip = 10;
constexpr auto kEdge = 8;
constexpr auto kDuration = crl::time(140);
constexpr auto kPriority = 3; // before the video that is paused anyway

[[nodiscard]] QSize FitSize(QSize video) {
	const auto side = style::ConvertScale(kSide);
	const auto least = style::ConvertScale(kLeast);
	if (video.isEmpty()) {
		return QSize(side, side * 9 / 16);
	}
	const auto fitted = video.scaled(side, side, Qt::KeepAspectRatio);
	return QSize(
		std::max(fitted.width(), least),
		std::max(fitted.height(), least));
}

// The least picture is enough here, but what is on the disk needs no network.
[[nodiscard]] not_null<DocumentData*> ChooseDocument(
		not_null<DocumentData*> document,
		HistoryItem *context) {
	if (!document->filepath(true).isEmpty()) {
		return document;
	}
	auto result = document;
	auto height = 0;
	for (const auto &quality : document->resolveQualities(context)) {
		const auto now = quality->resolveVideoQuality();
		if (now > 0 && (!height || now < height)) {
			result = quality;
			height = now;
		}
	}
	return result;
}

} // namespace

// One thread at a time reads here. The main one makes it and takes it away.
struct SeekPreview::Source {
	crl::semaphore data;
	std::shared_ptr<crl::semaphore> finished
		= std::make_shared<crl::semaphore>();
	std::atomic<bool> stopped = false;
	std::atomic<crl::time> wanted = -1;

	int64 size = 0;
	int64 offset = 0;
	bool failed = false;
	std::unique_ptr<Reader> reader;
	std::unique_ptr<Media::Video::FrameReader> frames;

	[[nodiscard]] int read(bytes::span buffer);
	[[nodiscard]] int64 seek(int64 to);
	[[nodiscard]] QImage frame(crl::time position, QSize box);
};

int SeekPreview::Source::read(bytes::span buffer) {
	const auto amount = std::min(size - offset, int64(buffer.size()));
	if (stopped) {
		return -1;
	} else if (amount <= 0) {
		return 0;
	}
	buffer = buffer.subspan(0, amount);
	while (true) {
		const auto state = reader->fill(offset, buffer, &data);
		if (state == Reader::FillState::Success) {
			break;
		} else if (state == Reader::FillState::Failed) {
			return -1;
		}
		data.acquire();
		if (stopped || reader->streamingError()) {
			return -1;
		}
	}
	offset += amount;
	return int(amount);
}

int64 SeekPreview::Source::seek(int64 to) {
	if (to < 0 || to > size) {
		return -1;
	}
	return (offset = to);
}

QImage SeekPreview::Source::frame(crl::time position, QSize box) {
	if (failed || stopped) {
		return QImage();
	}
	if (!frames) {
		frames = std::make_unique<Media::Video::FrameReader>(
			Media::Video::FrameReader::Input{
				.size = size,
				.offset = [=] { return offset; },
				.read = [=](bytes::span buffer) { return read(buffer); },
				.seek = [=](int64 to) { return seek(to); },
			},
			box);
		reader->headerDone();
		if (!frames->valid()) {
			failed = true;
			return QImage();
		}
	}
	return frames->frame(position, [=] {
		return stopped || (wanted != position);
	});
}

SeekPreview::SeekPreview(
	not_null<QWidget*> parent,
	not_null<DocumentData*> document,
	not_null<DocumentData*> playing,
	HistoryItem *context,
	const Data::FileOrigin &origin)
: _parent(parent)
, _document(ChooseDocument(document, context))
, _playing(playing)
, _origin(std::make_unique<const Data::FileOrigin>(origin))
, _size(FitSize(document->dimensions)) {
}

SeekPreview::~SeekPreview() {
	close();
}

void SeekPreview::open() {
	if (_opened) {
		return;
	}
	_opened = true;

	auto loader = _document->createStreamingLoader(*_origin, false);
	if (!loader || loader->size() <= 0) {
		return;
	}
	// Two readers of the same video would write over each other in the cache.
	const auto cache = (!loader->baseCacheKey() || _document == _playing)
		? nullptr
		: &_document->owner().cacheBigFile();
	_source = std::make_unique<Source>();
	_source->reader = std::make_unique<Reader>(std::move(loader), cache);
	_source->reader->setLoaderPriority(kPriority);
	_source->reader->startStreaming();
	_source->size = _source->reader->size();
}

void SeekPreview::close() {
	const auto source = base::take(_source);
	if (!source) {
		return;
	}
	source->stopped = true;
	if (_reading) {
		source->data.release();
		source->finished->acquire();
	}
	source->frames = nullptr;
	source->reader->stopStreaming(false);
}

void SeekPreview::request() {
	open();
	if (!_source) {
		return;
	}
	_source->wanted = _position;
	if (_reading || _shown == _position) {
		return;
	}
	_reading = true;
	const auto source = _source.get();
	const auto finished = source->finished;
	const auto position = _position;
	const auto box = _size * style::DevicePixelRatio();
	crl::async([=, weak = base::make_weak(this)] {
		auto image = source->frame(position, box);
		crl::on_main(weak, [=, image = std::move(image)]() mutable {
			_reading = false;
			// Taken here, the next one starts from nothing.
			source->finished->acquire();
			if (source->wanted == position) {
				_shown = position;
			}
			got(std::move(image));
			if (_wanted) {
				request();
			}
		});
		finished->release();
	});
}

void SeekPreview::got(QImage &&image) {
	if (image.isNull()) {
		return;
	}
	const auto ratio = style::DevicePixelRatio();
	image.setDevicePixelRatio(ratio);
	_image = std::move(image);
	if (_widget) {
		_widget->update();
	}
}

void SeekPreview::show(crl::time position, QPoint anchor) {
	_position = position;
	_anchor = anchor;
	if (!_widget) {
		_widget = base::make_unique_q<Ui::RpWidget>(_parent);
		_widget->setAttribute(Qt::WA_TransparentForMouseEvents);
		_widget->resize(_size);
		_widget->paintRequest(
		) | rpl::on_next([=] {
			paint();
		}, _widget->lifetime());
	}
	place();
	if (!_wanted) {
		_wanted = true;
		_widget->show();
		_widget->raise();
		_visible.start([=] { place(); }, _visible.value(0.), 1., kDuration);
	}
	_widget->update();
	request();
}

void SeekPreview::hide() {
	if (!_wanted) {
		return;
	}
	_wanted = false;
	_visible.start([=] {
		place();
		if (!_visible.animating() && !_wanted && _widget) {
			_widget->hide();
		}
	}, 1., 0., kDuration);
}

void SeekPreview::hideFast() {
	_wanted = false;
	_visible.stop();
	if (_widget) {
		_widget->hide();
	}
}

void SeekPreview::place() {
	if (!_widget) {
		return;
	}
	const auto edge = style::ConvertScale(kEdge);
	const auto most = std::max(_parent->width() - edge - _size.width(), edge);
	const auto left = std::clamp(
		_anchor.x() - _size.width() / 2,
		edge,
		most);
	const auto away = 1. - _visible.value(_wanted ? 1. : 0.);
	const auto skip = style::ConvertScale(kSkip);
	_widget->move(
		left,
		(_anchor.y() - skip - _size.height() + int(base::SafeRound(away * skip))));
	_widget->update();
}

void SeekPreview::paint() {
	auto p = QPainter(_widget.get());
	auto hq = PainterHighQualityEnabler(p);
	p.setOpacity(_visible.value(_wanted ? 1. : 0.));

	const auto line = style::ConvertScaleExact(1.);
	const auto radius = float64(style::ConvertScale(kRadius));
	const auto inner = QRectF(_widget->rect()).marginsRemoved(
		{ line / 2, line / 2, line / 2, line / 2 });
	auto path = QPainterPath();
	path.addRoundedRect(inner, radius, radius);

	p.fillPath(path, QColor(16, 18, 22, 235));
	if (!_image.isNull()) {
		p.save();
		p.setClipPath(path);
		const auto size = _image.size() / _image.devicePixelRatio();
		const auto scaled = size.scaled(_size, Qt::KeepAspectRatio);
		p.drawImage(
			QRect(
				(_size.width() - scaled.width()) / 2,
				(_size.height() - scaled.height()) / 2,
				scaled.width(),
				scaled.height()),
			_image);
		p.restore();
	}
	p.setBrush(Qt::NoBrush);
	p.setPen(QPen(QColor(255, 255, 255, 72), line));
	p.drawPath(path);

	const auto text = Ui::FormatDurationText(_position / 1000);
	const auto &font = st::semiboldFont;
	const auto padding = style::ConvertScale(7);
	const auto width = font->width(text) + 2 * padding;
	const auto height = font->height + style::ConvertScale(4);
	const auto pill = QRect(
		(_size.width() - width) / 2,
		_size.height() - height - style::ConvertScale(6),
		width,
		height);
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(0, 0, 0, 150));
	p.drawRoundedRect(pill, height / 2., height / 2.);
	p.setPen(Qt::white);
	p.setFont(font);
	p.drawText(pill, Qt::AlignCenter, text);
}

} // namespace Lux
