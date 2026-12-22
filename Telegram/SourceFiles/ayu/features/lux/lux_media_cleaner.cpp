// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_media_cleaner.h"

#include <QtCore/QBuffer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>

namespace Lux {
namespace {

struct Damaged {
};

using Patch = CleanPlan::Patch;

struct Box {
	int64 start = 0;
	int64 data = 0;
	int64 end = 0;
	QByteArray type;
};

[[nodiscard]] uint32 U8(const QByteArray &b, int64 i) {
	if (i < 0 || i >= b.size()) {
		throw Damaged();
	}
	return uchar(b[qsizetype(i)]);
}

[[nodiscard]] uint32 U16(const QByteArray &b, int64 i) {
	return (U8(b, i) << 8) | U8(b, i + 1);
}

[[nodiscard]] int64 U32(const QByteArray &b, int64 i) {
	return (int64(U16(b, i)) << 16) | U16(b, i + 2);
}

[[nodiscard]] int64 U64(const QByteArray &b, int64 i) {
	return int64((uint64(U32(b, i)) << 32) | uint64(U32(b, i + 4)));
}

[[nodiscard]] int64 Number(
		const QByteArray &b,
		int64 at,
		int size,
		bool little) {
	auto result = uint64(0);
	for (auto i = 0; i != size; ++i) {
		result = (result << 8) | U8(b, little ? (at + size - 1 - i) : (at + i));
	}
	return int64(result);
}

[[nodiscard]] uint32 Crc32(const QByteArray &data) {
	auto crc = 0xFFFFFFFFU;
	for (const auto byte : data) {
		crc ^= uchar(byte);
		for (auto i = 0; i != 8; ++i) {
			crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320U : 0U);
		}
	}
	return ~crc;
}

[[nodiscard]] QByteArray Zeros(int64 count) {
	return QByteArray(qsizetype(count), char(0));
}

// Only how the picture is turned.
[[nodiscard]] QByteArray MinimalExif(int orientation) {
	auto result = QByteArray("II*\0\x08\0\0\0\x01\0\x12\x01\x03\0\x01\0\0\0", 18);
	result.append(char(orientation));
	result.append(Zeros(7));
	return result;
}

[[nodiscard]] int Orientation(const QByteArray &b, int64 start) {
	try {
		const auto little = (U8(b, start) == 'I');
		const auto directory = start + Number(b, start + 4, 4, little);
		const auto count = Number(b, directory, 2, little);
		for (auto i = int64(0); i != count; ++i) {
			const auto entry = directory + 2 + i * 12;
			if (Number(b, entry, 2, little) == 0x0112) {
				const auto value = int(Number(b, entry + 8, 2, little));
				return (value >= 1 && value <= 8) ? value : 1;
			}
		}
	} catch (const Damaged &) {
		// A damaged note says nothing about the turn.
	}
	return 1;
}

// The parameters of HDR live in XMP next to the notes of the camera.
[[nodiscard]] QByteArray HdrPacket(const QByteArray &source, int64 size) {
	if (!source.contains("hdrgm")) {
		return {};
	}
	const auto packet = QString::fromUtf8(source);
	static const auto kPrivate = QRegularExpression(
		u"(?i)date|time|gps|location|city|country|creator|author|serial|owner"
		"|motionphoto|microvideo|history|document"_q);
	static const auto kGainMap = QRegularExpression(
		u"<[^<>]*Semantic=\"GainMap\"[^<>]*>"_q);
	auto result = QString();
	if (!kPrivate.match(packet).hasMatch()) {
		result = packet;
	} else {
		auto body = QString();
		const auto item = kGainMap.match(packet);
		if (item.hasMatch()) {
			static const auto kLength = QRegularExpression(
				u"Length=\"(\\d+)\""_q);
			const auto count = kLength.match(item.captured());
			if (!count.hasMatch()) {
				return {};
			}
			body = u"<rdf:Description xmlns:Container=\"http://ns.google.com/photos/1.0/container/\" xmlns:Item=\"http://ns.google.com/photos/1.0/container/item/\" xmlns:hdrgm=\"http://ns.adobe.com/hdr-gain-map/1.0/\" hdrgm:Version=\"1.0\"><Container:Directory><rdf:Seq>"
				"<rdf:li rdf:parseType=\"Resource\"><Container:Item Item:Semantic=\"Primary\" Item:Mime=\"image/jpeg\"/></rdf:li>"
				"<rdf:li rdf:parseType=\"Resource\"><Container:Item Item:Semantic=\"GainMap\" Item:Mime=\"image/jpeg\" Item:Length=\""_q
				+ count.captured(1)
				+ u"\"/></rdf:li></rdf:Seq></Container:Directory></rdf:Description>"_q;
		} else {
			static const auto kValue = QRegularExpression(
				u"hdrgm:\\w+=\"[-0-9.eEA-Za-z, ]*\""_q);
			body = u"<rdf:Description xmlns:hdrgm=\"http://ns.adobe.com/hdr-gain-map/1.0/\""_q;
			auto values = kValue.globalMatch(packet);
			while (values.hasNext()) {
				body += ' ' + values.next().captured();
			}
			body += u"/>"_q;
		}
		result = u"<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">"_q
			+ body
			+ u"</rdf:RDF></x:xmpmeta>"_q;
	}
	auto bytes = result.toUtf8();
	if (bytes.size() > size) {
		return {};
	}
	bytes.append(QByteArray(qsizetype(size - bytes.size()), ' '));
	return bytes;
}

class Cleaner final {
public:
	explicit Cleaner(not_null<QIODevice*> in)
	: _in(in)
	, _length(in->size())
	, _newLength(_length) {
	}

	void scan();

	[[nodiscard]] std::shared_ptr<const CleanPlan> plan() {
		return (_patches.empty() && (_newLength == _length))
			? nullptr
			: std::make_shared<CleanPlan>(std::move(_patches), _newLength);
	}

private:
	[[nodiscard]] QByteArray read(int64 offset, int64 count);
	void zero(int64 offset, int64 count);
	void put(int64 offset, QByteArray bytes);

	void jpegFile();
	[[nodiscard]] int64 jpeg(int64 start);
	void segment(int64 p, int type, int size);
	[[nodiscard]] int64 endOfScan(int64 p);

	void png();
	void webp();

	void tiff(int64 start, int64 end);
	void dates(int64 start, int64 end);
	void directory(
		int64 start,
		int64 end,
		int64 offset,
		bool little,
		int depth);
	void zeroInside(int64 offset, int64 count, int64 end);

	[[nodiscard]] Box box(int64 p, int64 limit);
	[[nodiscard]] std::vector<Box> boxes(int64 from, int64 to);
	[[nodiscard]] std::vector<Box> topBoxes();
	void free(const Box &box);
	void mp4();
	void movie(const Box &movie);
	void track(const Box &track);
	void times(const Box &box);
	[[nodiscard]] std::optional<Box> find(
		Box parent,
		std::initializer_list<const char*> path);
	[[nodiscard]] QByteArray handler(const Box &track);
	void samples(const Box &track);
	void heif();
	void items(const Box &meta);

	[[nodiscard]] int width(int64 p);
	void elements(int64 p, int64 end);

	const not_null<QIODevice*> _in;
	const int64 _length = 0;
	int64 _newLength = 0;
	std::vector<Patch> _patches;

	// A DNG: its colors are worked out by the name of the camera, so the name
	// stays there.
	bool _raw = false;

};

QByteArray Cleaner::read(int64 offset, int64 count) {
	if (offset < 0
		|| count < 0
		|| count > (int64(1) << 30)
		|| offset + count > _length
		|| !_in->seek(offset)) {
		throw Damaged();
	}
	auto result = _in->read(count);
	if (result.size() != count) {
		throw Damaged();
	}
	return result;
}

void Cleaner::zero(int64 offset, int64 count) {
	if (count > 0) {
		_patches.push_back({ .offset = offset, .zeros = count });
	}
}

void Cleaner::put(int64 offset, QByteArray bytes) {
	_patches.push_back({ .offset = offset, .bytes = std::move(bytes) });
}

void Cleaner::scan() {
	if (_length < 16) {
		return;
	}
	const auto head = read(0, 16);
	const auto type = head.mid(4, 4);
	if (head.startsWith("\xFF\xD8\xFF")) {
		jpegFile();
	} else if (head.startsWith("\x89PNG")) {
		png();
	} else if (head.startsWith("RIFF") && head.mid(8, 4) == "WEBP") {
		webp();
	} else if (head.startsWith(QByteArray("II*\0", 4))
		|| head.startsWith(QByteArray("MM\0*", 4))) {
		tiff(0, _length);
	} else if (U32(head, 0) == 0x1A45DFA3LL) {
		elements(0, _length);
	} else if (type == "ftyp") {
		// Not in one expression: MSVC 19.52 makes wrong code of it, it takes
		// the count from a place on the stack where nothing was written.
		const auto wanted = std::max(U32(head, 0) - 8, int64(4));
		const auto limit = std::min(int64(256), _length - 8);
		const auto count = (wanted < limit) ? wanted : limit;
		const auto brands = QString::fromLatin1(read(8, count));
		static const auto kPicture = QRegularExpression(
			u"mif1|msf1|hei[cxms]|hev[cxms]|avi[fs]"_q);
		if (kPicture.match(brands).hasMatch()) {
			heif();
		} else {
			mp4();
		}
	} else if (type == "moov" || type == "mdat" || type == "wide") {
		mp4();
	}
}

void Cleaner::jpegFile() {
	auto position = int64(0);
	while (true) {
		position = jpeg(position);

		// A picture may be followed by its HDR map, one more JPEG.
		auto next = position;
		const auto limit = std::min(_length, position + 64 * 1024);
		while (next < limit && !U8(read(next, 1), 0)) {
			++next;
		}
		if (next + 3 > _length || read(next, 3) != "\xFF\xD8\xFF") {
			break;
		}
		position = next;
	}
	// What cameras add after the pictures: the time, the country, a short
	// video of the moment.
	_newLength = position;
}

int64 Cleaner::jpeg(int64 start) {
	auto p = start + 2;
	while (true) {
		auto marker = read(p, 2);
		if (U8(marker, 0) != 0xFF) {
			throw Damaged();
		}
		while (U8(marker, 1) == 0xFF) {
			marker = read(++p, 2);
		}
		const auto type = int(U8(marker, 1));
		if (type == 0xD9) {
			return p + 2;
		} else if (type == 0x01 || (type >= 0xD0 && type <= 0xD8)) {
			p += 2;
			continue;
		}
		const auto size = int(U16(read(p + 2, 2), 0));
		if (size < 2) {
			throw Damaged();
		}
		if ((type >= 0xE0 && type <= 0xEF) || type == 0xFE) {
			segment(p, type, size - 2);
		}
		p += 2 + size;
		if (type == 0xDA) {
			p = endOfScan(p);
		}
	}
}

void Cleaner::segment(int64 p, int type, int size) {
	const auto data = read(p + 4, size);
	const auto starts = [&](const char *prefix, int length) {
		return data.startsWith(QByteArray(prefix, length));
	};
	if ((type == 0xE0 && starts("JFIF\0", 5))
		|| (type == 0xEE && starts("Adobe", 5))
		|| (type == 0xE2
			&& (starts("ICC_PROFILE\0", 12)
				|| starts("MPF\0", 4)
				|| starts("urn:iso:std:iso:ts:21496", 24)))) {
		return; // Colors, parts of the picture, HDR.
	}
	if (type == 0xE1 && starts("Exif\0", 5)) {
		auto exif = Zeros(size);
		if (size >= 32) {
			const auto turn = MinimalExif(Orientation(data, 6));
			exif.replace(0, 6, data.left(6));
			exif.replace(6, turn.size(), turn);
		}
		put(p + 4, std::move(exif));
		return;
	}
	const auto xmp = QByteArray("http://ns.adobe.com/xap/1.0/\0", 29);
	if (type == 0xE1 && data.startsWith(xmp)) {
		auto kept = HdrPacket(data.mid(xmp.size()), size - xmp.size());
		if (!kept.isEmpty()) {
			put(p + 4 + xmp.size(), std::move(kept));
			return;
		}
	}
	// An empty private segment of the same size.
	put(p + 1, QByteArray(1, char(0xEF)));
	zero(p + 4, size);
}

int64 Cleaner::endOfScan(int64 p) {
	auto marker = false;
	while (true) {
		if (p >= _length) {
			throw Damaged();
		}
		const auto buffer = read(p, std::min(_length - p, int64(256 * 1024)));
		const auto count = buffer.size();
		const auto bytes = reinterpret_cast<const uchar*>(buffer.constData());
		for (auto i = qsizetype(0); i != count; ++i) {
			const auto b = bytes[i];
			if (marker && b && b != 0xFF && !(b >= 0xD0 && b <= 0xD7)) {
				return p + i - 1;
			}
			marker = (b == 0xFF);
		}
		p += count;
	}
}

void Cleaner::png() {
	for (auto p = int64(8); p + 12 <= _length;) {
		const auto head = read(p, 8);
		const auto size = U32(head, 0);
		const auto type = head.mid(4, 4);
		if (p + 12 + size > _length) {
			throw Damaged();
		}
		if (type == "eXIf"
			|| type == "tEXt"
			|| type == "zTXt"
			|| type == "iTXt"
			|| type == "tIME") {
			// A private chunk without contents that every reader skips.
			auto chunk = QByteArray("luXx") + Zeros(size);
			const auto sum = Crc32(chunk);
			for (auto i = 0; i != 4; ++i) {
				chunk.append(char((sum >> (24 - 8 * i)) & 0xFF));
			}
			put(p + 4, std::move(chunk));
		}
		p += 12 + size;
		if (type == "IEND") {
			_newLength = p;
			return;
		}
	}
}

void Cleaner::webp() {
	auto flags = int64(-1);
	auto found = false;
	for (auto p = int64(12); p + 8 <= _length;) {
		const auto head = read(p, 8);
		const auto type = head.left(4);
		const auto size = Number(head, 4, 4, true);
		if (type == "VP8X") {
			flags = p + 8;
		} else if (type == "EXIF" || type == "XMP ") {
			put(p, "JUNK");
			zero(p + 8, std::min(size, _length - p - 8));
			found = true;
		}
		p += 8 + size + (size & 1);
	}
	if (found && flags >= 0) {
		put(flags, QByteArray(1, char(U8(read(flags, 1), 0) & ~0x0CU)));
	}
}

void Cleaner::tiff(int64 start, int64 end) {
	const auto head = read(start, 8);
	const auto little = (head[0] == 'I');
	const auto first = Number(head, 4, 4, little);
	const auto count = Number(read(start + first, 2), 0, 2, little);
	const auto entries = read(start + first + 2, count * 12);
	for (auto i = int64(0); i != count; ++i) {
		_raw |= (Number(entries, i * 12, 2, little) == 0xC612);
	}
	directory(start, end, first, little, 0);
	dates(start, end);
}

// Programs leave old copies of the notes that nothing points to any more.
// A date written as text is found anywhere.
void Cleaner::dates(int64 start, int64 end) {
	constexpr auto kPart = int64(1) << 20;
	const auto digit = [](char c) {
		return (c >= '0') && (c <= '9');
	};
	for (auto p = start; p + 19 <= end; p += kPart - 18) {
		const auto buffer = read(p, std::min(kPart, end - p));
		const auto count = buffer.size();
		const auto b = buffer.constData();
		for (auto i = qsizetype(4); i + 15 <= count; ++i) {
			if (b[i] == ':'
				&& b[i + 3] == ':'
				&& b[i + 6] == ' '
				&& b[i + 9] == ':'
				&& b[i + 12] == ':'
				&& digit(b[i - 4])
				&& digit(b[i + 14])) {
				zero(p + i - 4, 19);
			}
		}
	}
}

[[nodiscard]] int64 SizeOf(int64 type) {
	switch (type) {
	case 3:
	case 8: return 2;
	case 4:
	case 9:
	case 11:
	case 13: return 4;
	case 5:
	case 10:
	case 12: return 8;
	}
	return 1;
}

void Cleaner::directory(
		int64 start,
		int64 end,
		int64 offset,
		bool little,
		int depth) {
	for (auto chain = 0; offset && depth < 5; ++chain) {
		if (chain > 64 || start + offset + 2 > end) {
			throw Damaged();
		}
		const auto count = Number(read(start + offset, 2), 0, 2, little);
		const auto entries = read(start + offset + 2, count * 12 + 4);
		for (auto i = int64(0); i != count; ++i) {
			const auto tag = Number(entries, i * 12, 2, little);
			const auto type = Number(entries, i * 12 + 2, 2, little);
			const auto items = Number(entries, i * 12 + 4, 4, little);
			const auto value = Number(entries, i * 12 + 8, 4, little);
			const auto at = start + offset + 2 + i * 12 + 8;
			if (tag == 0x8769 || (tag == 0x014A && items == 1)) {
				directory(start, end, value, little, depth + 1);
			} else if (tag == 0x014A && items <= 32) {
				const auto list = read(start + value, items * 4);
				for (auto k = int64(0); k != items; ++k) {
					directory(
						start,
						end,
						Number(list, k * 4, 4, little),
						little,
						depth + 1);
				}
			} else if (tag == 0x8825) {
				// The place: the directory itself becomes empty, and so do the
				// values it pointed to.
				const auto inside = Number(
					read(start + value, 2),
					0,
					2,
					little);
				const auto list = read(start + value + 2, inside * 12);
				for (auto k = int64(0); k != inside; ++k) {
					const auto size = SizeOf(
						Number(list, k * 12 + 2, 2, little)
					) * Number(list, k * 12 + 4, 4, little);
					if (size > 4) {
						zeroInside(
							start + Number(list, k * 12 + 8, 4, little),
							size,
							end);
					}
				}
				zero(start + value, 2 + inside * 12);
			} else if ((!_raw && (tag == 0x010F || tag == 0x0110))
				|| tag == 0x0131
				|| tag == 0x0132
				|| tag == 0x013B
				|| tag == 0x02BC
				|| tag == 0x83BB
				|| tag == 0x9003
				|| tag == 0x9004
				|| (tag >= 0x9010 && tag <= 0x9012)
				|| (tag >= 0x9290 && tag <= 0x9292)
				|| tag == 0x927C
				|| tag == 0x9286
				|| tag == 0xA420
				|| tag == 0xA430
				|| tag == 0xA431
				|| tag == 0xA435
				|| tag == 0xC62F
				|| tag == 0xC634) {
				const auto size = SizeOf(type) * items;
				if (size > 4) {
					zeroInside(start + value, size, end);
				} else {
					zero(at, 4);
				}
			}
		}
		offset = Number(entries, count * 12, 4, little);
	}
}

void Cleaner::zeroInside(int64 offset, int64 count, int64 end) {
	if (offset < 0 || offset + count > end) {
		throw Damaged();
	}
	zero(offset, count);
}

Box Cleaner::box(int64 p, int64 limit) {
	const auto head = read(p, 8);
	auto result = Box{ .start = p, .data = p + 8, .type = head.mid(4, 4) };
	auto size = U32(head, 0);
	if (size == 1) {
		size = U64(read(p + 8, 8), 0);
		result.data = p + 16;
	} else if (!size) {
		size = limit - p;
	}
	result.end = p + size;
	if (size < result.data - p || result.end > limit) {
		throw Damaged();
	}
	return result;
}

std::vector<Box> Cleaner::boxes(int64 from, int64 to) {
	auto result = std::vector<Box>();
	for (auto p = from; p + 8 <= to;) {
		result.push_back(box(p, to));
		p = result.back().end;
	}
	return result;
}

// An empty box of the same size that every player skips.
void Cleaner::free(const Box &box) {
	put(box.start + 4, "free");
	zero(box.data, box.end - box.data);
}

// The boxes of the file; the notes of the camera among them and after them
// are removed.
std::vector<Box> Cleaner::topBoxes() {
	static const auto kKnown = QByteArray(
		"ftyp styp moov moof mdat mfra sidx ssix prft free skip wide pnot "
		"meta idat emsg ");
	auto result = std::vector<Box>();
	auto p = int64(0);
	while (p + 8 <= _length) {
		auto next = Box();
		try {
			next = box(p, _length);
		} catch (const Damaged &) {
			// A cut film still tells where it was made. Anything else here is
			// a tail of the camera.
			const auto type = read(p + 4, 4);
			if (result.empty() || type == "moov" || type == "meta") {
				throw;
			}
			break;
		}
		if (kKnown.contains(next.type + ' ')) {
			result.push_back(next);
		} else if (next.end < _length) {
			free(next);
		} else {
			_newLength = next.start;
			return result;
		}
		p = next.end;
	}
	if (p < _length) {
		_newLength = p;
	}
	return result;
}

void Cleaner::mp4() {
	const auto top = topBoxes();
	auto video = false;
	for (const auto &box : top) {
		if (box.type != "moov") {
			continue;
		}
		for (const auto &track : boxes(box.data, box.end)) {
			video |= (track.type == "trak") && (handler(track) == "vide");
		}
	}
	if (!video) { // Music keeps its title and its author.
		_patches.clear();
		_newLength = _length;
		return;
	}
	for (const auto &box : top) {
		if (box.type == "moov") {
			movie(box);
		} else if (box.type == "meta") {
			free(box);
		}
	}
}

void Cleaner::movie(const Box &movie) {
	for (const auto &box : boxes(movie.data, movie.end)) {
		if (box.type == "mvhd") {
			times(box);
		} else if (box.type == "udta"
			|| box.type == "meta"
			|| box.type == "uuid") {
			free(box);
		} else if (box.type == "trak") {
			track(box);
		}
	}
}

void Cleaner::track(const Box &track) {
	static const auto kKept = QByteArray(
		"vide soun text sbtl subt clcp auxv pict ");
	const auto type = handler(track);
	if (!type.isEmpty() && !kKept.contains(type + ' ')) {
		// The place second by second, the clock of the camera.
		samples(track);
		free(track);
		return;
	}
	for (const auto &box : boxes(track.data, track.end)) {
		if (box.type == "tkhd") {
			times(box);
		} else if (box.type == "udta"
			|| box.type == "meta"
			|| box.type == "uuid"
			|| box.type == "tref") {
			free(box);
		} else if (box.type == "mdia") {
			for (const auto &inner : boxes(box.data, box.end)) {
				if (inner.type == "mdhd") {
					times(inner);
				} else if (inner.type == "udta" || inner.type == "meta") {
					free(inner);
				}
			}
		}
	}
}

// When it was made and changed.
void Cleaner::times(const Box &box) {
	zero(box.data + 4, (U8(read(box.data, 1), 0) == 1) ? 16 : 8);
}

std::optional<Box> Cleaner::find(
		Box parent,
		std::initializer_list<const char*> path) {
	for (const auto type : path) {
		auto next = std::optional<Box>();
		for (const auto &child : boxes(parent.data, parent.end)) {
			if (child.type == type) {
				next = child;
				break;
			}
		}
		if (!next) {
			return std::nullopt;
		}
		parent = *next;
	}
	return parent;
}

QByteArray Cleaner::handler(const Box &track) {
	const auto box = find(track, { "mdia", "hdlr" });
	return box ? read(box->data + 8, 4) : QByteArray();
}

void Cleaner::samples(const Box &track) {
	const auto table = find(track, { "mdia", "minf", "stbl" });
	if (!table) {
		return;
	}
	const auto sizes = find(*table, { "stsz" });
	const auto chunks = find(*table, { "stsc" });
	auto offsets = find(*table, { "stco" });
	const auto wide = !offsets;
	if (wide) {
		offsets = find(*table, { "co64" });
	}
	if (!sizes || !chunks || !offsets) {
		return;
	}
	const auto same = U32(read(sizes->data + 4, 4), 0);
	const auto total = U32(read(sizes->data + 8, 4), 0);
	const auto each = same
		? QByteArray()
		: read(sizes->data + 12, total * 4);
	const auto runs = read(chunks->data + 8, chunks->end - chunks->data - 8);
	const auto runCount = U32(read(chunks->data + 4, 4), 0);
	const auto chunkCount = U32(read(offsets->data + 4, 4), 0);
	const auto places = read(offsets->data + 8, chunkCount * (wide ? 8 : 4));
	auto run = int64(0);
	auto sample = int64(0);
	for (auto chunk = int64(0)
		; chunk != chunkCount && sample < total
		; ++chunk) {
		while (run + 1 < runCount && U32(runs, (run + 1) * 12) <= chunk + 1) {
			++run;
		}
		auto size = int64(0);
		for (auto i = U32(runs, run * 12 + 4)
			; i > 0 && sample < total
			; --i, ++sample) {
			size += same ? same : U32(each, sample * 4);
		}
		const auto at = wide ? U64(places, chunk * 8) : U32(places, chunk * 4);
		if (at < 0 || at + size > _length) {
			throw Damaged();
		}
		zero(at, size);
	}
}

void Cleaner::heif() {
	for (const auto &box : topBoxes()) {
		if (box.type == "meta") {
			items(box);
		} else if (box.type == "moov") {
			movie(box); // A sequence of pictures.
		}
	}
}

void Cleaner::items(const Box &meta) {
	auto locations = std::optional<Box>();
	auto info = std::optional<Box>();
	auto idat = std::optional<Box>();
	for (const auto &box : boxes(meta.data + 4, meta.end)) {
		if (box.type == "iloc") {
			locations = box;
		} else if (box.type == "iinf") {
			info = box;
		} else if (box.type == "idat") {
			idat = box;
		} else if (box.type == "udta" || box.type == "uuid") {
			free(box);
		}
	}
	if (!locations || !info) {
		return;
	}
	auto types = base::flat_map<int64, QByteArray>();
	const auto skip = U8(read(info->data, 1), 0) ? 8 : 6;
	for (const auto &entry : boxes(info->data + skip, info->end)) {
		const auto b = read(
			entry.data,
			std::min(int64(64), entry.end - entry.data));
		if (entry.type != "infe" || U8(b, 0) < 2) {
			continue;
		}
		const auto second = (U8(b, 0) == 2);
		types[second ? int64(U16(b, 4)) : U32(b, 4)] = b.mid(
			(second ? 6 : 8) + 2,
			4);
	}
	const auto b = read(locations->data, locations->end - locations->data);
	const auto version = int(U8(b, 0));
	const auto offsetSize = int(U8(b, 4) >> 4);
	const auto lengthSize = int(U8(b, 4) & 15);
	const auto baseSize = int(U8(b, 5) >> 4);
	const auto indexSize = (version > 0) ? int(U8(b, 5) & 15) : 0;
	const auto wide = (version >= 2);
	auto p = int64(6);
	const auto count = wide ? U32(b, p) : int64(U16(b, p));
	p += wide ? 4 : 2;
	for (auto i = int64(0); i != count; ++i) {
		const auto id = wide ? U32(b, p) : int64(U16(b, p));
		p += wide ? 4 : 2;
		const auto method = (version > 0) ? int(U16(b, p) & 15) : 0;
		p += (version > 0) ? 4 : 2;
		const auto base = Number(b, p, baseSize, false);
		p += baseSize;
		const auto extents = int(U16(b, p));
		p += 2;
		const auto type = types.contains(id) ? types[id] : QByteArray();
		for (auto e = 0; e != extents; ++e) {
			p += indexSize;
			const auto offset = Number(b, p, offsetSize, false);
			const auto size = Number(b, p + offsetSize, lengthSize, false);
			p += offsetSize + lengthSize;
			if (type != "Exif" && type != "mime" && type != "uri ") {
				continue;
			} else if (method > 1 || (method == 1 && !idat)) {
				throw Damaged();
			}
			const auto at = (method == 1 ? idat->data : 0) + base + offset;
			if (size < 0 || at + size > _length || size > (16 << 20)) {
				throw Damaged();
			}
			if (type == "Exif") {
				// The turn of the picture is kept in another place.
				auto blank = QByteArray("\0\0\0\0II*\0\x08", 9).left(size);
				blank.append(Zeros(size - blank.size()));
				put(at, std::move(blank));
			} else {
				auto packet = HdrPacket(read(at, size), size);
				put(at, packet.isEmpty()
					? QByteArray(qsizetype(size), ' ')
					: std::move(packet));
			}
		}
	}
}

// Matroska and WebM.
int Cleaner::width(int64 p) {
	const auto first = U8(read(p, 1), 0);
	for (auto i = 0; i != 8; ++i) {
		if (first & (0x80U >> i)) {
			return i + 1;
		}
	}
	throw Damaged();
}

void Cleaner::elements(int64 p, int64 end) {
	while (p + 2 <= end) {
		const auto idWidth = width(p);
		const auto id = Number(read(p, idWidth), 0, idWidth, false);
		const auto sizeWidth = width(p + idWidth);
		const auto value = Number(
			read(p + idWidth, sizeWidth),
			0,
			sizeWidth,
			false);
		const auto mask = (int64(1) << (7 * sizeWidth)) - 1;
		const auto data = p + idWidth + sizeWidth;
		const auto open = ((value & mask) == mask);
		const auto next = open ? end : (data + (value & mask));
		if (next > end) {
			throw Damaged();
		}
		if (id == 0x18538067LL || id == 0x1549A966LL) {
			elements(data, next);
		} else if (id == 0x4461 || id == 0x7BA9) { // The date, the title.
			zero(data, next - data);
		} else if (id == 0x1254C367LL && idWidth + sizeWidth - 1 <= 8) {
			// Tags, the place is one of them.
			const auto voidWidth = idWidth + sizeWidth - 1;
			const auto size = next - data;
			auto head = Zeros(1 + voidWidth);
			head[0] = char(0xEC);
			for (auto i = 0; i != voidWidth; ++i) {
				head[voidWidth - i] = char((size >> (8 * i)) & 0xFF);
			}
			head[1] = char(uchar(head[1]) | (1U << (8 - voidWidth)));
			put(p, std::move(head));
			zero(data, size);
		} else if (id == 0x1F43B675LL && open) {
			return; // A live recording: pictures and sound till the end.
		}
		p = next;
	}
}

[[nodiscard]] CleanResult Plan(not_null<QIODevice*> in) {
	if (!in->open(QIODevice::ReadOnly)) {
		return { .damaged = true };
	}
	auto cleaner = Cleaner(in);
	try {
		cleaner.scan();
	} catch (const Damaged &) {
		return { .damaged = true };
	}
	return { .plan = cleaner.plan() };
}

} // namespace

CleanPlan::CleanPlan(std::vector<Patch> patches, int64 size)
: _patches(std::move(patches))
, _size(size) {
}

void CleanPlan::apply(int64 offset, QByteArray &piece) const {
	if (offset + piece.size() > _size) {
		piece.truncate(qsizetype(std::max(_size - offset, int64(0))));
	}
	const auto end = offset + piece.size();
	const auto data = piece.data();
	for (const auto &patch : _patches) {
		const auto size = patch.bytes.isEmpty()
			? patch.zeros
			: int64(patch.bytes.size());
		const auto from = std::max(patch.offset, offset);
		const auto till = std::min(patch.offset + size, end);
		if (from >= till) {
			continue;
		} else if (patch.bytes.isEmpty()) {
			memset(data + (from - offset), 0, size_t(till - from));
		} else {
			memcpy(
				data + (from - offset),
				patch.bytes.constData() + (from - patch.offset),
				size_t(till - from));
		}
	}
}

CleanResult PlanCleaning(const QString &path) {
	auto file = QFile(path);
	return Plan(&file);
}

bool CleanBytes(QByteArray &content) {
	auto buffer = QBuffer(&content);
	const auto result = Plan(&buffer);
	buffer.close();
	if (result.plan) {
		result.plan->apply(0, content);
	}
	return !result.damaged;
}

QString CleanName(const QString &name) {
	static const auto kDate = QRegularExpression(
		u"(?<!\\d)(19|20)\\d\\d[-_. ]?(0[1-9]|1[0-2])[-_. ]?"
		"(0[1-9]|[12]\\d|3[01])(?!\\d)"
		"|(?<!\\d)20\\d{12}(?!\\d)"
		"|(?<!\\d)1[3-9]\\d{8}(\\d{3})?(?!\\d)"_q);
	static const auto kPhoto = QStringList{
		u"jpg"_q, u"jpeg"_q, u"heic"_q, u"heif"_q, u"png"_q, u"webp"_q,
		u"avif"_q, u"dng"_q, u"tif"_q, u"tiff"_q,
	};
	static const auto kVideo = QStringList{
		u"mp4"_q, u"mov"_q, u"3gp"_q, u"mkv"_q, u"webm"_q, u"m4v"_q,
	};
	const auto extension = QFileInfo(name).suffix().toLower();
	const auto photo = kPhoto.contains(extension);
	if ((!photo && !kVideo.contains(extension))
		|| !kDate.match(name).hasMatch()) {
		return name;
	}
	return (photo ? u"photo."_q : u"video."_q) + extension;
}

} // namespace Lux
