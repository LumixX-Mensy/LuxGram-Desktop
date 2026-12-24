/*
LuxGram: Santa flies over the screen in his sleigh and pulls an arc by the hand.
Licensed under GNU GPL v. 2 or later.
*/
#include "lux_santa.h"

#include "lux_santa_drawing.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace Lux {
namespace {

constexpr auto kPi = 3.14159265f;
constexpr auto kStart = -236.f;
constexpr auto kSag = 175.f;
constexpr auto kGallop = 5.2f;
constexpr auto kBig = 1.12f;
constexpr auto kTug = 0.6f;
constexpr auto kPull = 3.f;

// Two pairs of deer: how far ahead, how high, and at which moment of a leap.
constexpr float kTeam[2][3] = {
	{ 62.f, 0.f, 0.f },
	{ 113.f, -3.f, 0.16f },
};

[[nodiscard]] float Part(float value) {
	return std::min(std::max(value, 0.f), 1.f);
}

[[nodiscard]] float Smooth(float value) {
	value = Part(value);
	return value * value * (3.f - 2.f * value);
}

[[nodiscard]] float Mix(float a, float b, float k) {
	return a + (b - a) * k;
}

// Always the same for a number, but not in a row.
[[nodiscard]] float Random(int i, int k) {
	const auto value = std::sin(i * 127.1 + k * 311.7) * 43758.5453;
	return float(value - std::floor(value));
}

[[nodiscard]] float Wave(float t, float k) {
	return std::sin((t * kGallop + k) * 2.f * kPi);
}

void QuadTo(SantaPainter &p, float x0, float y0, float x1, float y1, float x, float y) {
	p.curveTo(
		x0 + (x1 - x0) * 2.f / 3.f,
		y0 + (y1 - y0) * 2.f / 3.f,
		x + (x1 - x) * 2.f / 3.f,
		y + (y1 - y) * 2.f / 3.f,
		x,
		y);
}

void Line(SantaPainter &p, float x1, float y1, float x2, float y2, uint32_t color, float width) {
	p.start();
	p.moveTo(x1, y1);
	p.lineTo(x2, y2);
	p.stroke(color, width);
}

void Leg(SantaPainter &p, float x, float y, float step, bool back, uint32_t color) {
	const auto lift = std::max(0.f, std::cos(step));
	const auto a = 0.85f * std::sin(step) + (back ? 0.1f : -0.05f);
	const auto b = a - 1.25f * lift - (back ? 0.12f : 0.f);
	const auto kx = x + std::sin(a) * 11.f;
	const auto ky = y + std::cos(a) * 11.f;
	const auto fx = kx + std::sin(b) * 12.f;
	const auto fy = ky + std::cos(b) * 12.f;
	Line(p, x, y, Mix(x, kx, 0.8f), Mix(y, ky, 0.8f), color, 5.4f);
	Line(p, x, y, kx, ky, color, 3.1f);
	Line(p, kx, ky, fx, fy, color, 3.1f);
	Line(p, Mix(kx, fx, 0.86f), Mix(ky, fy, 0.86f), fx, fy, 0xFF33231AU, 3.6f);
}

void Mitten(SantaPainter &p, float x, float y, float rx, float ry, float turn, uint32_t color, float width) {
	p.start();
	p.oval(x, y, rx, ry, turn);
	p.fill(color);
	p.stroke(0xFF1F5A31U, width);
}

void Flake(SantaPainter &p, float x, float y, float r, float turn, uint32_t color, float alpha) {
	if (alpha <= 0.f) {
		return;
	}
	p.start();
	for (auto i = 0; i != 6; ++i) {
		const auto a = turn + i * kPi / 3.f;
		const auto c = std::cos(a) * r;
		const auto s = std::sin(a) * r;
		p.moveTo(x, y);
		p.lineTo(x + c, y + s);
		for (auto j = -1; j <= 1; j += 2) {
			p.moveTo(x + c * 0.55f, y + s * 0.55f);
			p.lineTo(
				x + c * 0.55f + std::cos(a + j * 0.6f) * r * 0.36f,
				y + s * 0.55f + std::sin(a + j * 0.6f) * r * 0.36f);
		}
	}
	p.stroke((uint32_t(255.f * Part(alpha)) << 24) | color, std::max(0.7f, r * 0.11f));
}

[[nodiscard]] float Number(const std::string &text, float flap = 0.f) {
	const auto value = float(std::atof(text.c_str()));
	const auto last = text.empty() ? ' ' : text.back();
	return value + ((last == 'f') ? flap : (last == 'g') ? (flap * 0.3f) : 0.f);
}

[[nodiscard]] std::vector<std::string> Split(const std::string &text, char by) {
	auto result = std::vector<std::string>();
	auto stream = std::istringstream(text);
	auto part = std::string();
	while (std::getline(stream, part, by)) {
		result.push_back(part);
	}
	return result;
}

} // namespace

Santa::Santa(float width, float height)
: _w(width)
, _h(height)
, _gone(0.94f + 0.21f * Part((width - 420.f) / 800.f)) // a little longer over a wide window
, _end(width + 262.f)
, _speed((_end - kStart) / _gone)
, _rise(std::min(0.13f, 0.4f * height / _end)) {
	_near = Shapes("deer", 0xFFA5693AU, 0xFF7D4B27U, 0xFFE9CB97U);
	_far = Shapes("deer", 0xFF7A4D2BU, 0xFF5E3A20U, 0xFFC9A676U);
	_red = Shapes("red");
	_dark = Shapes("dark");
	_santa = Shapes("santa");
	_flakes = int(std::min(54.f * std::max(1.f, width * height / (360.f * 780.f)), 170.f));

	// The snow that flies up from the hooves and from under the sleigh, as dense on every screen.
	const auto rate = 760.f * std::min(2.2f, std::max(1.f, _speed / 912.f));
	for (auto i = 0; i < int(rate * _gone); ++i) {
		const auto t = i / rate;
		const auto s = sleigh(t);
		if (s.x - 70.f > _w) {
			break;
		}
		const auto pair = kTeam[i % 2];
		const auto from = (Random(i, 1) < 0.42f)
			? s.at(pair[0] - 14.f + 30.f * Random(i, 2), pair[1] + 24.f)
			: s.at(-36.f + 34.f * Random(i, 2), 24.f);
		const auto size = Random(i, 6);
		_trail.push_back({
			t,
			from,
			40.f - 190.f * Random(i, 3),
			-70.f + 120.f * Random(i, 4),
			0.3f + 0.55f * Random(i, 5),
			1.1f + 2.3f * size * size,
			Random(i, 8),
			Random(i, 7) < 0.13f,
		});
	}
}

ArcMoment Santa::moment(float t) const {
	const auto way = kStart + _speed * t; // one speed from the first moment to the last
	return {
		way,
		_h * 0.60f - ((way > 0.f) ? _rise : 0.1f) * way,
		(way > 0.f) ? (kSag * (1.f - std::exp(-way / 235.f))) : 0.f,
		Part(way / _end),
	};
}

Santa::Sleigh Santa::sleigh(float t) const {
	auto result = Sleigh{ moment(t) };
	result.angle = -0.09f
		- _rise * Smooth(result.arc.handX / 120.f) * 0.5f
		+ 0.03f * Wave(t, 0.1f);
	result.x = result.arc.handX + (51.f + 7.f * kTug) * kBig;
	result.y = result.arc.handY + 6.f + 2.f * Wave(t, 0.f);
	result.sin = std::sin(result.angle) * kBig;
	result.cos = std::cos(result.angle) * kBig;
	return result;
}

bool Santa::teamSeen(float t) const {
	return (t > 0.f) && (sleigh(t).x - 90.f <= _w);
}

void Santa::teamPlace(float t, float &x, float &y) const {
	const auto s = sleigh(t);
	x = s.x;
	y = s.y;
}

void Santa::drawBehind(SantaPainter &p, float t) const {
	if (t <= 0.f || t >= all()) {
		return;
	}
	// Two beats in every leap, and with each of them a cloud of snow under the hooves.
	const auto from = std::max(int((t - 0.55f) * kGallop * 2.f), 0);
	for (auto j = from; j / 2.f / kGallop < std::min(t, _gone - 0.14f); ++j) {
		const auto then = j / 2.f / kGallop + ((j % 2) ? 0.075f : 0.01f);
		const auto age = t - then;
		if (age < 0.f || age > 0.45f) {
			continue;
		}
		const auto s = sleigh(then);
		if (s.x > _w + 20.f) {
			continue;
		}
		for (auto i = 0; i != 4; ++i) {
			const auto pair = kTeam[i % 2];
			const auto place = s.at(pair[0] - 12.f + 22.f * Random(j * 9 + i, 1), pair[1] + 24.f);
			p.ball(
				place.x - 46.f * age,
				place.y + 10.f * age,
				8.f + 38.f * std::sqrt(age) * (0.6f + Random(j * 9 + i, 2)),
				0.8f * std::pow(1.f - age / 0.45f, 1.5f),
				true);
		}
	}
	drawTrail(p, t, 1);
}

void Santa::drawFront(SantaPainter &p, float t) const {
	if (t <= 0.f || t >= all()) {
		return;
	}
	drawTrail(p, t, 0);
	const auto seen = Smooth(t / 0.15f) * (1.f - Smooth((t - all() + 0.4f) / 0.4f));
	for (auto i = 0; i != _flakes; ++i) { // a quiet fall over all of it
		const auto deep = 0.45f + 0.55f * Random(i, 13);
		const auto y = std::fmod(Random(i, 11) * (_h + 40.f) + t * 190.f * deep, _h + 40.f) - 20.f;
		const auto x = Random(i, 12) * _w + 12.f * std::sin(t * 1.6f + i);
		if (i % 6) {
			p.ball(x, y, 4.2f * deep, seen * deep * 0.9f, false);
		} else {
			Flake(p, x, y, 7.f * deep, t + i, 0xB5D6F7U, seen * deep * 0.9f);
		}
	}
}

void Santa::drawTrail(SantaPainter &p, float t, int from) const {
	for (auto i = from; i < int(_trail.size()); i += 2) {
		const auto &snow = _trail[i];
		const auto age = t - snow.born;
		if (age < 0.f) {
			break;
		} else if (age > snow.life) {
			continue;
		}
		const auto slow = (1.f - std::exp(-2.2f * age)) / 2.2f;
		const auto k = age / snow.life;
		const auto alpha = (1.f - k * k) * 0.95f;
		const auto x = snow.from.x + snow.vx * slow + 5.f * std::sin(age * 5.f + snow.turn * 6.f);
		const auto y = snow.from.y + snow.vy * slow + 90.f * age * age;
		if (snow.flake) {
			Flake(p, x, y, snow.size * 2.4f + 2.f, snow.turn * 6.f + age * 2.f, 0xA9CFF5U, alpha);
		} else {
			p.ball(x, y, snow.size * 1.7f, alpha, false);
		}
	}
}

void Santa::drawTeam(SantaPainter &p, float t) const {
	if (!teamSeen(t)) {
		return;
	}
	const auto s = sleigh(t);
	for (const auto &pair : kTeam) {
		drawDeer(p, s, t, pair[0] + 9.f, pair[1] - 8.f, pair[2] + 0.31f, true, false);
	}
	for (const auto &pair : kTeam) { // the reins
		const auto from = s.at(25.f, -17.f);
		const auto through = s.at((25.f + pair[0] + 18.f) / 2.f, pair[1] - 8.f + 2.f * Wave(t, 0.3f));
		const auto till = s.at(pair[0] + kPull + 18.f, pair[1] - 9.f);
		p.start();
		p.moveTo(from.x, from.y);
		QuadTo(p, from.x, from.y, through.x, through.y, till.x, till.y);
		p.stroke(0xFF5C3417U, 1.5f);
	}
	p.save();
	p.move(s.x, s.y);
	p.turn(s.angle);
	p.scale(kBig);
	Draw(p, _santa, 2.4f * Wave(t * 1.35f, 0.f));
	p.restore();
	for (const auto &pair : kTeam) {
		drawDeer(p, s, t, pair[0], pair[1], pair[2], false, &pair == &kTeam[1]);
	}

	// The arm that pulls the arc.
	const auto a = s.at(-5.f, -21.f);
	const auto hx = s.arc.handX - ((s.arc.handX > 0.f) ? 3.f : 0.f);
	const auto hy = s.arc.handY - 1.f;
	const auto kx = Mix(a.x, hx, 0.8f);
	const auto ky = Mix(a.y, hy, 0.8f);
	p.start();
	p.moveTo(a.x, a.y);
	QuadTo(p, a.x, a.y, Mix(a.x, hx, 0.5f), Mix(a.y, hy, 0.5f) + 5.f * (1.f - kTug), kx, ky);
	p.stroke(0xFF8F0F1CU, 9.2f);
	p.stroke(0xFFE2323DU, 7.5f);
	Line(p, kx, ky, Mix(a.x, hx, 0.86f), Mix(a.y, hy, 0.86f), 0xFFFFFFFFU, 9.f);
	Mitten(p, hx + 2.f, hy, 6.2f, 5.f, std::atan2(a.y - hy, a.x - hx), 0xFF2F7D46U, 0.8f);
	Mitten(p, hx + 1.f, hy + 3.2f, 3.9f, 2.1f, 0.5f, 0xFF3B9656U, 0.6f);
}

void Santa::drawDeer(SantaPainter &p, const Sleigh &s, float t, float dx, float dy, float k, bool isFar, bool nose) const {
	const auto phase = (t * kGallop + k) * 2.f * kPi;
	const auto coat = isFar ? 0xFF7A4D2BU : 0xFFA5693AU;
	const auto deep = isFar ? 0xFF5E3A20U : 0xFF7D4B27U;
	const auto place = s.at(dx + kPull, dy - 3.f * std::abs(Wave(t * 0.5f, k / 2.f)));
	p.save();
	p.move(place.x, place.y);
	p.turn(s.angle + 0.07f * std::sin(phase + 0.8f));
	p.scale(isFar ? (kBig * 0.93f) : kBig);
	Leg(p, -14.f, 4.f, phase + 2.6f, true, deep);
	Leg(p, 12.f, 5.f, phase + 0.5f, false, deep);
	Draw(p, isFar ? _far : _near, 0.f);
	Draw(p, nose ? _red : _dark, 0.f);
	Leg(p, -16.f, 4.f, phase + 2.f, true, coat);
	Leg(p, 15.f, 5.f, phase - 0.1f, false, coat);
	p.restore();
}

std::vector<Santa::Shape> Santa::Shapes(const char *name, uint32_t coat, uint32_t deep, uint32_t horn) {
	const auto color = [&](const std::string &text) -> uint32_t {
		if (text == "-") {
			return 0;
		} else if (text == "coat") {
			return coat;
		} else if (text == "deep") {
			return deep;
		} else if (text == "horn") {
			return horn;
		}
		const auto value = uint32_t(std::strtoul(text.c_str() + 1, nullptr, 16));
		return (text.size() > 7) ? value : (0xFF000000U | value);
	};
	auto result = std::vector<Shape>();
	auto here = false;
	for (const auto &line : Split(kSantaDrawing, '\n')) {
		if (line.rfind("= ", 0) == 0) {
			here = (line.substr(2) == name);
			continue;
		}
		const auto parts = Split(line, '|');
		if (!here || parts.size() != 4) {
			continue;
		}
		auto shape = Shape();
		const auto paint = Split(parts[0], ' ');
		if (paint.size() == 5 && paint[0] == "r") {
			shape.gradient.round = true;
			shape.gradient.x1 = Number(paint[1]);
			shape.gradient.y1 = Number(paint[2]);
			shape.gradient.x2 = Number(paint[3]);
			shape.gradient.colors = { color(paint[4]), color(paint[4]) & 0x00FFFFFFU };
		} else if (paint.size() > 4) {
			shape.gradient.x1 = Number(paint[0]);
			shape.gradient.y1 = Number(paint[1]);
			shape.gradient.x2 = Number(paint[2]);
			shape.gradient.y2 = Number(paint[3]);
			for (auto i = 4; i != int(paint.size()); ++i) {
				shape.gradient.colors.push_back(color(paint[i]));
			}
		} else {
			shape.fill = color(paint[0]);
		}
		shape.stroke = color(parts[1]);
		shape.width = Number(parts[2]);
		shape.steps = Split(parts[3], ' ');
		result.push_back(std::move(shape));
	}
	return result;
}

void Santa::Draw(SantaPainter &p, const std::vector<Shape> &shapes, float flap) {
	for (const auto &shape : shapes) {
		p.start();
		auto x = 0.f;
		auto y = 0.f;
		const auto count = int(shape.steps.size());
		for (auto i = 0; i < count;) {
			const auto step = shape.steps[i++].front();
			const auto take = (step == 'M' || step == 'L') ? 2
				: (step == 'C') ? 6
				: (step == 'Q') ? 4
				: (step == 'Z') ? 0
				: 5;
			if (i + take > count) {
				break;
			}
			float n[6] = {};
			for (auto k = 0; k != take; ++k) {
				n[k] = Number(shape.steps[i++], flap);
			}
			switch (step) {
			case 'M': p.moveTo(n[0], n[1]); break;
			case 'L': p.lineTo(n[0], n[1]); break;
			case 'C': p.curveTo(n[0], n[1], n[2], n[3], n[4], n[5]); break;
			case 'Q': QuadTo(p, x, y, n[0], n[1], n[2], n[3]); break;
			case 'Z': p.close(); break;
			case 'E': p.oval(n[0], n[1], n[2], n[3], n[4]); break;
			case 'R': p.box(n[0], n[1], n[2], n[3], n[4]); break;
			}
			if (step != 'E' && step != 'R' && take > 0) {
				x = n[take - 2];
				y = n[take - 1];
			}
		}
		if (!shape.gradient.colors.empty()) {
			p.fill(shape.gradient);
		} else if (shape.fill) {
			p.fill(shape.fill);
		}
		if (shape.stroke) {
			p.stroke(shape.stroke, shape.width);
		}
	}
}

} // namespace Lux
