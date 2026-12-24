/*
LuxGram: the arc of liquid glass that Santa pulls over the screen.
Licensed under GNU GPL v. 2 or later.
*/
#pragma once

#include <cstdint>

namespace Lux {

// 32 bits for a pixel, blue first; the pixels of both accounts have no holes.
struct ArcPicture {
	const uint32_t *pixels = nullptr;
	int width = 0;
	int height = 0;
	int stride = 0; // in pixels
	float unit = 1.f; // how many pixels a unit is, 360 units are the width of a phone
};

// Where the hand is, how far the ends of the arc stay behind it, and which part of the way is done.
struct ArcMoment {
	float handX = 0.f;
	float handY = 0.f;
	float sag = 0.f;
	float done = 0.f;
};

// How far the middle of the glass is behind the hand.
constexpr float kArcBack = 24.f;

// Draws some rows, so that several threads can share the work. With `whole` the result is the whole screen: the old
// account before the arc and the new one behind it. Without it only the glass and its shadow, all around it is clear.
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
	int tillRow);

} // namespace Lux
