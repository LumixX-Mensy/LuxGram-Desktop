/*
LuxGram: the arc of liquid glass that Santa pulls over the screen.
Licensed under GNU GPL v. 2 or later.
*/
#include "lux_glass_arc.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Lux {
namespace {

constexpr auto kWide = 31.f; // half of the width of the arc
constexpr auto kBack = kArcBack;
constexpr auto kEchoWide = 13.f;
constexpr auto kEchoBack = 92.f;

struct Color {
	float r = 0.f;
	float g = 0.f;
	float b = 0.f;
};

// Color is multiplied by alpha already.
struct Layer {
	Color color;
	float alpha = 0.f;
};

struct Line { // the arc as one row of the screen sees it
	float nx = 1.f; // which way it goes here
	float ny = 0.f;
	float middle = 0.f;
};

[[nodiscard]] float Clamp(float value, float from = 0.f, float till = 1.f) {
	return std::min(std::max(value, from), till);
}

[[nodiscard]] float Smooth(float from, float till, float value) {
	const auto part = Clamp((value - from) / (till - from));
	return part * part * (3.f - 2.f * part);
}

[[nodiscard]] float Mix(float a, float b, float part) {
	return a + (b - a) * part;
}

// One of the colours only, the glass takes each of them from another place.
[[nodiscard]] float Look(const ArcPicture &picture, float x, float y, int shift) {
	const auto px = Clamp(x * picture.unit - 0.5f, 0.f, float(picture.width - 1));
	const auto py = Clamp(y * picture.unit - 0.5f, 0.f, float(picture.height - 1));
	const auto ix = int(px);
	const auto iy = int(py);
	const auto jx = (ix + 1 < picture.width) ? (ix + 1) : ix;
	const auto kx = px - float(ix);
	const auto ky = py - float(iy);
	const auto up = picture.pixels + size_t(iy) * picture.stride;
	const auto down = (iy + 1 < picture.height) ? (up + picture.stride) : up;
	const auto value = [&](uint32_t pixel) {
		return float((pixel >> shift) & 0xFFU);
	};
	return Mix(
		Mix(value(up[ix]), value(up[jx]), kx),
		Mix(value(down[ix]), value(down[jx]), kx),
		ky) / 255.f;
}

[[nodiscard]] Color Look(const ArcPicture &picture, float x, float y) {
	const auto px = Clamp(x * picture.unit - 0.5f, 0.f, float(picture.width - 1));
	const auto py = Clamp(y * picture.unit - 0.5f, 0.f, float(picture.height - 1));
	const auto ix = int(px);
	const auto iy = int(py);
	const auto jx = std::min(ix + 1, picture.width - 1);
	const auto jy = std::min(iy + 1, picture.height - 1);
	const auto kx = px - float(ix);
	const auto ky = py - float(iy);
	const auto up = picture.pixels + size_t(iy) * picture.stride;
	const auto down = picture.pixels + size_t(jy) * picture.stride;
	const uint32_t p[4] = { up[ix], up[jx], down[ix], down[jx] };
	const float w[4] = { (1.f - kx) * (1.f - ky), kx * (1.f - ky), (1.f - kx) * ky, kx * ky };
	auto result = Color();
	for (auto i = 0; i != 4; ++i) {
		result.b += float(p[i] & 0xFFU) * w[i];
		result.g += float((p[i] >> 8) & 0xFFU) * w[i];
		result.r += float((p[i] >> 16) & 0xFFU) * w[i];
	}
	constexpr auto k = 1.f / 255.f;
	return { result.r * k, result.g * k, result.b * k };
}

[[nodiscard]] uint32_t Pixel(const Color &color, float alpha) {
	const auto a = uint32_t(Clamp(alpha) * 255.f + 0.5f);
	const auto part = [&](float value) {
		return std::min(uint32_t(Clamp(value) * 255.f + 0.5f), a);
	};
	return (a << 24) | (part(color.r) << 16) | (part(color.g) << 8) | part(color.b);
}

class Arc {
public:
	Arc(
		const ArcPicture &before,
		const ArcPicture &after,
		const ArcMoment &moment,
		float height,
		bool whole)
	: _before(before)
	, _after(after)
	, _moment(moment)
	, _height(height)
	, _calm(whole ? (1.f - Smooth(0.78f, 1.f, moment.done)) : 0.f)
	, _drag(whole ? 1.f : 0.f)
	, _late(whole ? (44.f * (1.f - moment.done)) : 0.f)
	, _birth(Smooth(0.f, 40.f, moment.handX))
	, _fade(_birth * (1.f - Smooth(0.55f, 0.95f, moment.done))) {
	}

	[[nodiscard]] Line line(float y, float bow) const {
		const auto u = (y - _moment.handY) / _height;
		const auto r = std::sqrt(1.f + 9.f * u * u);
		const auto slope = _moment.sag * bow * 9.f * u / (r * _height);
		const auto length = std::sqrt(1.f + slope * slope);
		return {
			1.f / length,
			slope / length,
			_moment.handX - _moment.sag * bow * (r - 1.f),
		};
	}

	[[nodiscard]] Color oldAt(float x, float y, const Line &a, float d) const {
		const auto pull = 16.f * _drag * std::exp(std::min(d, 0.f) / 60.f);
		return Look(_before, x - 26.f * _moment.done - a.nx * pull, y - a.ny * pull);
	}
	[[nodiscard]] Color freshAt(float x, float y, const Line &a, float d) const {
		const auto pull = 34.f * std::exp(-std::max(d, 0.f) / 95.f) * _calm;
		return Look(_after, x + _late - a.nx * pull, y - a.ny * pull);
	}

	// Both accounts lie at different depths and are drawn along with the arc.
	[[nodiscard]] Color scene(float x, float y) const {
		const auto a = line(y, 1.f);
		const auto d = (a.middle - x) * a.nx - kBack;
		const auto seen = Smooth(-3.f, 3.f, d);
		if (seen <= 0.f) {
			return oldAt(x, y, a, d);
		} else if (seen >= 1.f) {
			return freshAt(x, y, a, d);
		}
		const auto o = oldAt(x, y, a, d);
		const auto f = freshAt(x, y, a, d);
		return { Mix(o.r, f.r, seen), Mix(o.g, f.g, seen), Mix(o.b, f.b, seen) };
	}

	// The same for the three places the glass takes its colours from: they are close together, all is counted once.
	[[nodiscard]] Color split(float x, float y, float bx, float by, float apart, float sign) const {
		const auto a = line(y, 1.f);
		const auto d = (a.middle - x) * a.nx - kBack;
		const auto olds = 16.f * _drag * std::exp(std::min(d, 0.f) / 60.f);
		const auto news = 34.f * std::exp(-std::max(d, 0.f) / 95.f) * _calm;
		const auto one = [&](float along, int shift) {
			const auto px = x + bx * along;
			const auto py = y + by * along;
			const auto seen = Smooth(-3.f, 3.f, d + along * sign);
			auto result = 0.f;
			if (seen < 1.f) {
				result += (1.f - seen) * Look(_before, px - 26.f * _moment.done - a.nx * olds, py - a.ny * olds, shift);
			}
			if (seen > 0.f) {
				result += seen * Look(_after, px + _late - a.nx * news, py - a.ny * news, shift);
			}
			return result;
		};
		return { one(apart, 16), one(0.f, 8), one(-apart, 0) };
	}

	// A bar of glass, d is the way from its middle.
	void glass(Layer &to, float x, float y, const Line &a, float d, float wide, float bent, float power) const {
		const auto u = std::abs(d) / wide;
		if (power <= 0.f || u > 1.6f + 30.f / wide) {
			return;
		} else if (u >= 1.f) { // its shadow
			const auto shadow = 0.34f * power * std::exp(-(u - 1.f) * wide / 11.f);
			put(to, {}, shadow);
			return;
		}
		const auto sign = (d > 0.f) ? 1.f : (d < 0.f) ? -1.f : 0.f;
		const auto bx = -a.nx * sign; // from the middle outwards
		const auto by = -a.ny * sign;
		const auto bend = std::pow(u, 2.1f) * bent;
		const auto qx = x + bx * bend;
		const auto qy = y + by * bend;
		const auto v = split(qx, qy, bx, by, 1.f + bend * 0.15f, sign);
		const auto grey = v.r * 0.3f + v.g * 0.59f + v.b * 0.11f;
		const auto e = (1.f - u) * wide;
		const auto lit = -(bx * 0.5478f + by * 0.8366f);
		const auto dark = 1.f - 0.34f * power * u * u * u * u * u * (1.f - 0.5f * std::max(lit, 0.f));
		const auto side = d / wide;
		const auto one = (side + 0.52f) / 0.13f;
		const auto two = (side - 0.45f) / 0.25f;
		const auto light = power * (0.34f * std::exp(-one * one) + 0.12f * std::exp(-two * two));
		const auto rim = 0.92f * (1.f - Smooth(0.2f, 1.9f, std::abs(e - 1.1f))) * (0.45f + 0.55f * std::abs(lit));
		const auto finish = [&](float value, float tone, float more) {
			value = (Mix(grey, value, 1.35f) * tone + more) * dark + light;
			return Clamp(Mix(value, 1.f, rim));
		};
		put(
			to,
			{ finish(v.r, 0.93f, 0.045f), finish(v.g, 0.955f, 0.05f), finish(v.b, 1.f, 0.07f) },
			power * Clamp(e + 0.5f));
	}

	// A part of a row without any glass. What pulls the accounts along fades evenly from one point to the next.
	void row(uint32_t *to, int from, int till, float y, float step, const Line &a) const {
		const auto first = (a.middle - (from + 0.5f) * step) * a.nx - kBack;
		const auto fade = step * a.nx;
		auto news = 34.f * std::exp(-std::max(first, 0.f) / 95.f) * _calm;
		auto olds = 16.f * _drag * std::exp(std::min(first, 0.f) / 60.f);
		const auto newer = std::exp(fade / 95.f);
		const auto older = std::exp(-fade / 60.f);
		auto d = first;
		for (auto i = from; i != till; ++i, d -= fade) {
			const auto x = (i + 0.5f) * step;
			const auto color = (d > 0.f)
				? Look(_after, x + _late - a.nx * news, y - a.ny * news)
				: Look(_before, x - 26.f * _moment.done - a.nx * olds, y - a.ny * olds);
			to[i] = Pixel(color, 1.f);
			if (d > 0.f) {
				news *= newer;
			} else {
				olds *= older;
			}
		}
	}

	[[nodiscard]] Layer at(float x, float y, const Line &a, const Line &b) const {
		auto result = Layer();
		const auto d = (a.middle - x) * a.nx - kBack;
		// an echo of it, deeper and slower
		glass(result, x, y, b, (b.middle - x) * b.nx - kBack - kEchoBack, kEchoWide, 20.f, 0.62f * _fade);
		glass(result, x, y, a, d, kWide, 62.f, _birth);
		const auto slit = d / 1.7f;
		const auto shine = d / 10.f;
		if (std::abs(d) < kWide) {
			const auto light = _birth * (0.75f * std::exp(-slit * slit) + 0.2f * std::exp(-shine * shine));
			result.color.r += 0.80f * light;
			result.color.g += 0.92f * light;
			result.color.b += light;
		}
		return result;
	}

private:
	static void put(Layer &to, const Color &color, float alpha) {
		const auto left = 1.f - alpha;
		to.color.r = to.color.r * left + color.r * alpha;
		to.color.g = to.color.g * left + color.g * alpha;
		to.color.b = to.color.b * left + color.b * alpha;
		to.alpha = to.alpha * left + alpha;
	}

	const ArcPicture &_before;
	const ArcPicture &_after;
	const ArcMoment _moment;
	const float _height = 0.f;
	const float _calm = 0.f;
	const float _drag = 0.f; // around a glass alone the accounts just lie there
	const float _late = 0.f;
	const float _birth = 0.f;
	const float _fade = 0.f;

};

} // namespace

void DrawArc(
		uint32_t *to,
		int width,
		int height,
		int stride,
		float unit,
		const ArcPicture &before,
		const ArcPicture &after,
		const ArcMoment &moment,
		bool whole,
		int fromRow,
		int tillRow) {
	if (!before.pixels || !after.pixels || unit <= 0.f) {
		return;
	}
	const auto step = 1.f / unit;
	const auto arc = Arc(before, after, moment, height * step, whole);
	const auto started = (moment.handX > 0.f);
	constexpr auto near1 = kWide * 1.6f + 31.f;
	constexpr auto near2 = kEchoWide * 1.6f + 31.f;
	for (auto row = std::max(fromRow, 0); row < std::min(tillRow, height); ++row) {
		const auto y = (row + 0.5f) * step;
		const auto line = to + size_t(row) * stride;
		if (!started) {
			for (auto x = 0; x != width; ++x) {
				line[x] = whole ? Pixel(Look(before, (x + 0.5f) * step, y), 1.f) : 0U;
			}
			continue;
		}
		const auto a = arc.line(y, 1.f);
		const auto b = arc.line(y, 1.22f);
		if (!whole) {
			std::memset(line, 0, size_t(width) * 4);
		}
		// Only between these two places something else than an account is seen.
		const auto left = std::min(a.middle - (kBack + near1) / a.nx, b.middle - (kBack + kEchoBack + near2) / b.nx);
		const auto right = std::max(a.middle - (kBack - near1) / a.nx, b.middle - (kBack + kEchoBack - near2) / b.nx);
		const auto from = std::clamp(int(std::floor(left * unit)), 0, width);
		const auto till = std::clamp(int(std::ceil(right * unit)), from, width);
		if (whole) {
			arc.row(line, 0, from, y, step, a);
			arc.row(line, till, width, y, step, a);
		}
		for (auto x = from; x != till; ++x) {
			const auto px = (x + 0.5f) * step;
			const auto glass = arc.at(px, y, a, b);
			if (!whole) {
				line[x] = Pixel(glass.color, glass.alpha);
			} else if (glass.alpha >= 1.f) {
				line[x] = Pixel(glass.color, 1.f);
			} else {
				const auto under = arc.scene(px, y);
				const auto rest = 1.f - glass.alpha;
				line[x] = Pixel({
					glass.color.r + under.r * rest,
					glass.color.g + under.g * rest,
					glass.color.b + under.b * rest,
				}, 1.f);
			}
		}
	}
}

} // namespace Lux
