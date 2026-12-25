// This file is part of LuxGram. Licensed under GNU GPL v. 2 or later.
//
#include "lux_patch.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>

#ifdef LUX_PATCH_OWN
// The packing has to be the very same on every device, so zlib of the system is of no use here.
#include "z/zlib.h"
#else
#include <zlib.h>
#endif
extern "C" {
#include "lz/LzmaDec.c"
}

namespace LuxPatch {
namespace {

constexpr char kMagic[] = "LUXPATCH1\n";
constexpr size_t kMagicSize = 10;
constexpr uint64_t kMost = uint64_t(1) << 30;
constexpr size_t kBlock = 256 * 1024;

void *LzmaAlloc(void*, size_t size) { return std::malloc(size); }
void LzmaFree(void*, void *data) { std::free(data); }

voidpf ZAlloc(voidpf, uInt items, uInt size) { return std::calloc(items, size); }
void ZFree(voidpf, voidpf data) { std::free(data); }

struct Free { void operator()(uint8_t *data) const { std::free(data); } };
using Buffer = std::unique_ptr<uint8_t, Free>;

struct Reader {
	const uint8_t *at = nullptr;
	const uint8_t *end = nullptr;
	bool good = true;

	uint64_t number() {
		uint64_t result = 0;
		for (int shift = 0; shift < 63; shift += 7) {
			if (at == end) {
				break;
			}
			const uint8_t byte = *at++;
			result |= uint64_t(byte & 0x7F) << shift;
			if (!(byte & 0x80)) {
				return result;
			}
		}
		good = false;
		return 0;
	}
	// A size or a place: nothing here is bigger than a gigabyte.
	uint64_t size() {
		const uint64_t result = number();
		if (result > kMost) {
			good = false;
			return 0;
		}
		return result;
	}
	Reader take(uint64_t length) {
		if (length > uint64_t(end - at)) {
			good = false;
			length = 0;
		}
		Reader result{ at, at + length };
		at += length;
		return result;
	}
};

struct Packed { uint64_t offset = 0, packed = 0, size = 0; };
struct Region { uint64_t offset = 0, size = 0, level = 0; };

struct Plan {
	Buffer memory;
	std::vector<uint64_t> old, fresh;
	std::vector<Packed> inflate;
	std::vector<Region> deflate;
	uint64_t whole = 0; // before the regions are packed
	Reader control, gaps, values, literals;
};

bool Unpack(Span patch, Plan &plan) {
	const size_t header = kMagicSize + 8 + LZMA_PROPS_SIZE;
	if (patch.size <= header || std::memcmp(patch.data, kMagic, kMagicSize)) {
		return false;
	}
	uint64_t size = 0;
	for (int i = 0; i < 8; ++i) {
		size |= uint64_t(patch.data[kMagicSize + i]) << (8 * i);
	}
	if (!size || size > kMost / 2) {
		return false;
	}
	plan.memory.reset(static_cast<uint8_t*>(std::malloc(size_t(size))));
	if (!plan.memory) {
		return false;
	}
	ISzAlloc alloc = { LzmaAlloc, LzmaFree };
	SizeT to = SizeT(size), from = SizeT(patch.size - header);
	ELzmaStatus status = LZMA_STATUS_NOT_SPECIFIED;
	const auto result = LzmaDecode(plan.memory.get(), &to, patch.data + header, &from,
		patch.data + kMagicSize + 8, LZMA_PROPS_SIZE, LZMA_FINISH_ANY, &status, &alloc);
	if (result != SZ_OK || to != size) {
		return false;
	}
	Reader all{ plan.memory.get(), plan.memory.get() + size };
	const auto count = [&] { const uint64_t n = all.number(); return (n <= 100000) ? n : (all.good = false, uint64_t(0)); };
	for (uint64_t i = count(); i && all.good; --i) {
		plan.old.push_back(all.size());
	}
	for (uint64_t i = count(), at = 0; i && all.good; --i) {
		Packed one;
		one.offset = at += all.size();
		at += one.packed = all.size();
		one.size = all.size();
		plan.inflate.push_back(one);
	}
	for (uint64_t i = count(); i && all.good; --i) {
		plan.fresh.push_back(all.size());
	}
	uint64_t place = 0;
	for (uint64_t i = count(); i && all.good; --i) {
		Region one;
		one.offset = place += all.size();
		place += one.size = all.size();
		one.level = all.number();
		plan.deflate.push_back(one);
	}
	plan.whole = all.size();
	const uint64_t control = all.size(), gaps = all.size(), values = all.size(), literals = all.size();
	plan.control = all.take(control);
	plan.gaps = all.take(gaps);
	plan.values = all.take(values);
	plan.literals = all.take(literals);
	return all.good && place <= plan.whole;
}

// The installed version, together with the unpacked insides of its archive.
class Old {
public:
	bool open(const std::vector<Span> &files, const Plan &plan) {
		if (files.size() != plan.old.size()) {
			return false;
		}
		for (size_t i = 0; i < files.size(); ++i) {
			if (files[i].size != plan.old[i]) {
				return false;
			}
			add(files[i]);
		}
		if (plan.inflate.empty()) {
			return true;
		}
		uint64_t size = 0;
		for (const auto &one : plan.inflate) {
			size += one.size;
		}
		if (files.size() != 1 || size > kMost) {
			return false;
		}
		_memory.reset(static_cast<uint8_t*>(std::malloc(size_t(size + 1))));
		if (!_memory) {
			return false;
		}
		uint8_t *to = _memory.get();
		for (const auto &one : plan.inflate) {
			if (one.offset + one.packed > files[0].size || !inflateOne(files[0].data + one.offset, one, to)) {
				return false;
			}
			to += one.size;
		}
		add({ _memory.get(), size });
		return true;
	}
	bool read(uint64_t offset, uint8_t *to, size_t size) const {
		if (offset > _size || size > _size - offset) {
			return false;
		}
		for (const auto &part : _parts) {
			if (offset < part.size) {
				const size_t now = size_t(std::min<uint64_t>(part.size - offset, size));
				std::memcpy(to, part.data + offset, now);
				to += now;
				size -= now;
				offset = 0;
				if (!size) {
					break;
				}
			} else {
				offset -= part.size;
			}
		}
		return !size;
	}

private:
	void add(Span part) { _parts.push_back(part); _size += part.size; }
	static bool inflateOne(const uint8_t *from, const Packed &one, uint8_t *to) {
		z_stream stream = {};
		stream.zalloc = ZAlloc;
		stream.zfree = ZFree;
		if (inflateInit2(&stream, -15) != Z_OK) {
			return false;
		}
		stream.next_in = const_cast<Bytef*>(from);
		stream.avail_in = uInt(one.packed);
		stream.next_out = to;
		stream.avail_out = uInt(one.size);
		const int result = inflate(&stream, Z_FINISH);
		const bool good = result == Z_STREAM_END && !stream.avail_out;
		inflateEnd(&stream);
		return good;
	}

	std::vector<Span> _parts;
	uint64_t _size = 0;
	Buffer _memory;
};

// Takes the bytes of the new version one after another and packs again what is packed in it.
class Output {
public:
	Output(const Plan &plan, const Write &write) : _plan(plan), _write(write), _packed(kBlock) {}
	~Output() { if (_packing) deflateEnd(&_stream); }

	bool put(const uint8_t *data, size_t size) {
		while (size) {
			const auto &regions = _plan.deflate;
			while (!_packing && _region < regions.size() && !regions[_region].size) {
				++_region; // nothing is ever packed to nothing, see make_patch.cpp
			}
			if (_region == regions.size()) {
				return raw(data, size);
			}
			const Region &region = regions[_region];
			if (_place < region.offset) {
				const size_t now = size_t(std::min<uint64_t>(region.offset - _place, size));
				if (!raw(data, now)) {
					return false;
				}
				_place += now; data += now; size -= now;
				continue;
			}
			if (!_packing) {
				std::memset(&_stream, 0, sizeof(_stream));
				_stream.zalloc = ZAlloc;
				_stream.zfree = ZFree;
				if (deflateInit2(&_stream, int(region.level), Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
					return false;
				}
				_packing = true;
			}
			const uint64_t left = region.offset + region.size - _place;
			const size_t now = size_t(std::min<uint64_t>(left, size));
			if (!pack(data, now, now == left)) {
				return false;
			}
			_place += now; data += now; size -= now;
			if (now == left) {
				deflateEnd(&_stream);
				_packing = false;
				++_region;
			}
		}
		return true;
	}
	bool finished() {
		while (_file < _plan.fresh.size() && _inFile == _plan.fresh[_file]) {
			++_file;
			_inFile = 0;
		}
		return !_packing && _file == _plan.fresh.size();
	}

private:
	bool pack(const uint8_t *data, size_t size, bool last) {
		_stream.next_in = const_cast<Bytef*>(data);
		_stream.avail_in = uInt(size);
		while (true) {
			_stream.next_out = _packed.data();
			_stream.avail_out = uInt(_packed.size());
			const int result = deflate(&_stream, last ? Z_FINISH : Z_NO_FLUSH);
			if (result != Z_OK && result != Z_STREAM_END && result != Z_BUF_ERROR) {
				return false;
			}
			const size_t ready = _packed.size() - _stream.avail_out;
			if (ready && !raw(_packed.data(), ready)) {
				return false;
			}
			if (last ? (result == Z_STREAM_END) : (!_stream.avail_in && _stream.avail_out)) {
				return true;
			} else if (!ready && result == Z_BUF_ERROR) {
				return false;
			}
		}
	}
	bool raw(const uint8_t *data, size_t size) {
		while (size) {
			while (_file < _plan.fresh.size() && _inFile == _plan.fresh[_file]) {
				++_file;
				_inFile = 0;
			}
			if (_file == _plan.fresh.size()) {
				return false;
			}
			const size_t now = size_t(std::min<uint64_t>(_plan.fresh[_file] - _inFile, size));
			if (!_write(int(_file), data, now)) {
				return false;
			}
			_inFile += now; data += now; size -= now;
		}
		return true;
	}

	const Plan &_plan;
	const Write &_write;
	std::vector<uint8_t> _packed;
	z_stream _stream = {};
	bool _packing = false;
	size_t _region = 0, _file = 0;
	uint64_t _place = 0, _inFile = 0;
};

} // namespace

bool Sizes(Span patch, std::vector<uint64_t> &old, std::vector<uint64_t> &fresh) {
	Plan plan;
	if (!Unpack(patch, plan)) {
		return false;
	}
	old = plan.old;
	fresh = plan.fresh;
	return true;
}

bool Apply(const std::vector<Span> &files, Span patch, const Write &write, const Going &going) {
	Plan plan;
	Old old;
	if (!Unpack(patch, plan) || !old.open(files, plan)) {
		return false;
	}
	Output output(plan, write);
	std::vector<uint8_t> block(kBlock);
	uint64_t ready = 0, from = 0;
	while (ready < plan.whole) {
		if (going && !going(ready, plan.whole)) {
			return false;
		}
		const uint64_t literal = plan.control.size(), copy = plan.control.size(), jump = plan.control.number();
		if (!plan.control.good || literal + copy == 0 || literal + copy > plan.whole - ready) {
			return false;
		}
		const Reader part = plan.literals.take(literal);
		if (!plan.literals.good || !output.put(part.at, size_t(literal))) {
			return false;
		}
		from = uint64_t(int64_t(from) + int64_t((jump >> 1) ^ (~(jump & 1) + 1)));
		// The bytes of the old version, some of them changed: a gap and four bytes to be added as one number, again and again.
		uint64_t next = copy ? plan.gaps.size() : 0;
		uint32_t value = 0;
		int bytes = 0; // of the number that still have to be added in the next block
		uint32_t carry = 0;
		for (uint64_t done = 0; done < copy;) {
			const size_t now = size_t(std::min<uint64_t>(copy - done, block.size()));
			if (!old.read(from + done, block.data(), now)) {
				return false;
			}
			size_t i = 0;
			while (true) {
				for (; bytes && i < now; --bytes, ++i) {
					carry += uint32_t(block[i]) + (value & 0xFF);
					block[i] = uint8_t(carry);
					carry >>= 8;
					value >>= 8;
				}
				if (i == now) {
					break;
				}
				if (next >= copy - done || next - 0 >= now) {
					break;
				}
				i = size_t(next);
				bytes = int(std::min<uint64_t>(4, copy - done - next));
				const Reader number = plan.values.take(4);
				if (!plan.values.good) {
					return false;
				}
				value = uint32_t(number.at[0]) | (uint32_t(number.at[1]) << 8) | (uint32_t(number.at[2]) << 16) | (uint32_t(number.at[3]) << 24);
				carry = 0;
				next += uint64_t(bytes) + plan.gaps.size();
				if (!plan.gaps.good) {
					return false;
				}
			}
			if (!output.put(block.data(), now)) {
				return false;
			}
			done += now;
			next -= std::min<uint64_t>(next, now);
			if (going && !going(ready + literal + done, plan.whole)) {
				return false;
			}
		}
		from += copy;
		ready += literal + copy;
	}
	return output.finished();
}

} // namespace LuxPatch
