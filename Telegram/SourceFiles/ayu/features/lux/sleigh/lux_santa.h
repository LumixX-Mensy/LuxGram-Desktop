/*
LuxGram: Santa flies over the screen in his sleigh and pulls an arc by the hand.
Licensed under GNU GPL v. 2 or later.

Everything is known from the time alone, and everything is measured in units: 360 of them are the width of a phone.
*/
#pragma once

#include "lux_glass_arc.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Lux {

// The bells are shaken four times: when, and how strongly. The sound and the phone in the hand do it together.
struct SantaShake {
	float at = 0.f;
	float strength = 0.f;
};
constexpr SantaShake kSantaShakes[] = {
	{ 0.07f, 0.62f },
	{ 0.40f, 0.80f },
	{ 0.73f, 0.78f },
	{ 1.08f, 1.00f },
};

struct SantaGradient {
	bool round = false; // from the middle at x1, y1 to nothing at the radius x2
	float x1 = 0.f;
	float y1 = 0.f;
	float x2 = 0.f;
	float y2 = 0.f;
	std::vector<uint32_t> colors;
};

// What every system draws in its own way. Colors are ARGB, not multiplied. A path stays until the next one is started.
class SantaPainter {
public:
	virtual ~SantaPainter() = default;

	virtual void save() = 0;
	virtual void restore() = 0;
	virtual void move(float x, float y) = 0;
	virtual void turn(float angle) = 0;
	virtual void scale(float by) = 0;

	virtual void start() = 0;
	virtual void moveTo(float x, float y) = 0;
	virtual void lineTo(float x, float y) = 0;
	virtual void curveTo(float x1, float y1, float x2, float y2, float x, float y) = 0;
	virtual void close() = 0;
	virtual void oval(float x, float y, float rx, float ry, float angle) = 0;
	virtual void box(float x, float y, float width, float height, float radius) = 0;

	virtual void fill(uint32_t color) = 0;
	virtual void fill(const SantaGradient &gradient) = 0;
	virtual void stroke(uint32_t color, float width) = 0; // with round ends

	// A white ball without an edge: snow in the air, or a soft cloud of it.
	virtual void ball(float x, float y, float radius, float alpha, bool cloud) = 0;
};

class Santa {
public:
	Santa(float width, float height);

	// In seconds: when he is gone, and when the last snow has fallen.
	[[nodiscard]] float gone() const {
		return _gone;
	}
	[[nodiscard]] float all() const {
		return _gone + 0.36f;
	}

	[[nodiscard]] ArcMoment moment(float t) const;

	// Three parts, one over the other.
	void drawBehind(SantaPainter &p, float t) const;
	void drawTeam(SantaPainter &p, float t) const;
	void drawFront(SantaPainter &p, float t) const;

	// Where the team is, for those who draw it apart: the middle of the sleigh.
	[[nodiscard]] bool teamSeen(float t) const;
	void teamPlace(float t, float &x, float &y) const;
	static constexpr float kTeamLeft = 100.f;
	static constexpr float kTeamRight = 215.f;
	static constexpr float kTeamUp = 105.f;
	static constexpr float kTeamDown = 60.f;

private:
	struct Shape {
		uint32_t fill = 0;
		uint32_t stroke = 0;
		float width = 0.f;
		SantaGradient gradient;
		std::vector<std::string> steps;
	};
	struct Place {
		float x = 0.f;
		float y = 0.f;
	};
	struct Sleigh {
		ArcMoment arc;
		float x = 0.f;
		float y = 0.f;
		float angle = 0.f;
		float sin = 0.f;
		float cos = 0.f;

		[[nodiscard]] Place at(float px, float py) const {
			return { x + px * cos - py * sin, y + px * sin + py * cos };
		}
	};
	struct Snow {
		float born = 0.f;
		Place from;
		float vx = 0.f;
		float vy = 0.f;
		float life = 0.f;
		float size = 0.f;
		float turn = 0.f;
		bool flake = false;
	};

	[[nodiscard]] Sleigh sleigh(float t) const;
	static std::vector<Shape> Shapes(
		const char *name,
		uint32_t coat = 0,
		uint32_t deep = 0,
		uint32_t horn = 0);
	static void Draw(SantaPainter &p, const std::vector<Shape> &shapes, float flap);
	void drawDeer(SantaPainter &p, const Sleigh &s, float t, float dx, float dy, float k, bool isFar, bool nose) const;
	void drawTrail(SantaPainter &p, float t, int from) const;

	const float _w = 0.f;
	const float _h = 0.f;
	const float _gone = 0.f;
	const float _end = 0.f;
	const float _speed = 0.f;
	const float _rise = 0.f;
	int _flakes = 0;
	std::vector<Shape> _near;
	std::vector<Shape> _far;
	std::vector<Shape> _red;
	std::vector<Shape> _dark;
	std::vector<Shape> _santa;
	std::vector<Snow> _trail;

};

} // namespace Lux
