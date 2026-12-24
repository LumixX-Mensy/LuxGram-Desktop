// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
// The pictures of the styles. The same code makes the big ones and those in
// the list of styles.
//
#include "ayu/features/lux/lux_styles.h"

#include "ui/style/style_core.h"
#include "ui/painter.h"

#include <QtGui/QLinearGradient>
#include <QtGui/QPainterPath>
#include <QtGui/QRadialGradient>
#include <cmath>
#include <random>

namespace Lux {
namespace {

class Random final {
public:
	explicit Random(uint32 seed) : _engine(seed) {
	}

	[[nodiscard]] float64 part() {
		return (_engine() & 0xFFFFFFU) / float64(0x1000000);
	}
	[[nodiscard]] int below(int limit) {
		return std::min(int(part() * limit), limit - 1);
	}

private:
	std::mt19937 _engine;

};

struct Canvas {
	QPainter &p;
	float64 w = 0.;
	float64 h = 0.;
	Random random = Random(7);

	[[nodiscard]] float64 unit() const {
		return std::min(w, h);
	}

	// A phone screen is narrow: a wide window needs more of the same things.
	[[nodiscard]] float64 wide() const {
		return std::max(w / (h * 0.46), 1.);
	}
};

[[nodiscard]] QColor C(uint32 argb) {
	return QColor::fromRgba(argb);
}

[[nodiscard]] QColor Alpha(QColor color, float64 part) {
	color.setAlphaF(color.alphaF() * part);
	return color;
}

void Gradient(
		Canvas &c,
		QRectF rect,
		const std::vector<uint32> &colors,
		const std::vector<float64> &stops = {}) {
	auto gradient = QLinearGradient(rect.topLeft(), rect.bottomLeft());
	for (auto i = 0; i != int(colors.size()); ++i) {
		gradient.setColorAt(
			stops.empty() ? (i / float64(colors.size() - 1)) : stops[i],
			C(colors[i]));
	}
	c.p.fillRect(rect, gradient);
}

void Glow(Canvas &c, float64 x, float64 y, float64 radius, uint32 color) {
	auto gradient = QRadialGradient(QPointF(x, y), radius);
	gradient.setColorAt(0., C(color));
	gradient.setColorAt(0.45, Alpha(C(color), 0.55));
	gradient.setColorAt(1., Alpha(C(color), 0.));
	c.p.setBrush(gradient);
	c.p.drawEllipse(QPointF(x, y), radius, radius);
}

void Circle(Canvas &c, float64 x, float64 y, float64 radius) {
	c.p.drawEllipse(QPointF(x, y), radius, radius);
}

// Big soft lights, as a wallpaper behind the control centre of an iPhone.
void Glass(Canvas &c) {
	const auto w = c.w;
	const auto h = c.h;
	const auto r = std::max(std::min(w, h * 1.3), h * 0.42);
	Gradient(
		c,
		{ 0., 0., w, h },
		{ 0xFF0B2A6B, 0xFF33217A, 0xFF5B1F63, 0xFF2A1748 });
	Glow(c, w * 0.08, h * 0.10, r * 0.80, 0xE02E86FF);
	Glow(c, w * 1.00, h * 0.24, r * 0.72, 0xD9A24BFF);
	Glow(c, w * 0.00, h * 0.50, r * 0.68, 0xCCFF4F87);
	Glow(c, w * 1.00, h * 0.66, r * 0.70, 0xCCFF8B3A);
	Glow(c, w * 0.20, h * 0.93, r * 0.72, 0xD914B8C4);
	if (c.wide() > 1.6) {
		Glow(c, w * 0.52, h * 0.06, r * 0.52, 0x99FF4FB2);
		Glow(c, w * 0.62, h * 1.00, r * 0.56, 0xB35B5CFF);
	}
	c.p.fillRect(QRectF(0., 0., w, h), C(0x3D05060F));
}

// The color of the page with a few weak lights in it, two of them in the
// accent of the theme.
void Light(Canvas &c, const Style &style) {
	const auto w = c.w;
	const auto h = c.h;
	const auto r = std::max(std::min(w, h * 1.3), h * 0.42);
	const auto part = style.night ? 1. : 0.62;
	const auto light = [&](
			float64 x,
			float64 y,
			float64 radius,
			QColor color,
			int alpha) {
		color.setAlpha(int(alpha * part));
		Glow(c, w * x, h * y, r * radius, color.rgba());
	};
	c.p.fillRect(QRectF(0., 0., w, h), style.page);
	light(0.05, 0.05, 0.80, style.fill, 0x6B);
	light(1.02, 0.27, 0.72, C(0xFF8A5BFF), 0x52);
	light(-0.02, 0.52, 0.70, C(0xFF14B8C4), 0x42);
	light(1.00, 0.76, 0.76, style.fill, 0x57);
	light(0.12, 0.99, 0.66, C(0xFFB04BFF), 0x47);
}

void Fir(Canvas &c, float64 x, float64 ground, float64 height) {
	for (auto i = 0; i != 4; ++i) {
		const auto top = ground - height + height * 0.19 * i;
		const auto half = height * (0.10 + 0.055 * i);
		const auto low = top + height * 0.36;
		auto path = QPainterPath(QPointF(x, top));
		path.quadTo(x + half * 0.45, low - height * 0.10, x + half, low);
		path.quadTo(x, low - height * 0.055, x - half, low);
		path.quadTo(x - half * 0.45, low - height * 0.10, x, top);
		path.closeSubpath();
		c.p.drawPath(path);
	}
}

void Hills(Canvas &c, float64 base, float64 rise, float64 phase) {
	const auto steps = int(std::round(24 * std::max(c.wide() * 0.6, 1.)));
	auto path = QPainterPath(QPointF(0., c.h));
	for (auto i = 0; i <= steps; ++i) {
		const auto wave = 0.5
			+ 0.35 * std::sin(phase + i * 0.42)
			+ 0.15 * std::sin(phase * 2 + i * 0.95);
		path.lineTo(c.w * i / steps, base - rise * wave);
	}
	path.lineTo(c.w, c.h);
	path.closeSubpath();
	c.p.drawPath(path);
}

// A winter evening: the moon, a forest and snowdrifts below.
void Winter(Canvas &c) {
	const auto w = c.w;
	const auto h = c.h;
	const auto unit = c.unit();
	auto &random = c.random;
	Gradient(
		c,
		{ 0., 0., w, h },
		{ 0xFF0A1B33, 0xFF143458, 0xFF2A5E8E, 0xFF5B93C2 },
		{ 0., 0.38, 0.72, 1. });
	for (auto i = 0, count = int(70 * c.wide()); i != count; ++i) {
		c.p.setBrush(QColor(255, 255, 255, 40 + random.below(140)));
		const auto x = random.part() * w;
		const auto y = random.part() * h * 0.6;
		Circle(c, x, y, unit * (0.0012 + random.part() * 0.0022));
	}
	// In a wide window the moon is over the chat, not behind a profile.
	const auto moon = w * ((c.wide() > 1.6) ? 0.61 : 0.80);
	Glow(c, moon, h * 0.17, unit * 0.42, 0x59BFE3FF);
	c.p.setBrush(C(0xFFEAF5FF));
	Circle(c, moon, h * 0.17, unit * 0.06);

	c.p.setBrush(C(0xFF1E4A74));
	Hills(c, h * 0.86, h * 0.13, 0.6);
	c.p.setBrush(C(0xFF163B5F));
	const auto firs = int(std::round(17 * c.wide()));
	for (auto i = 0; i != firs; ++i) {
		const auto x = w * (i + random.part() * 0.8) / firs;
		Fir(c, x, h * 0.90, h * (0.07 + random.part() * 0.05));
	}
	c.p.setBrush(C(0xFF7FAFD6));
	Hills(c, h * 0.92, h * 0.045, 2.1);
	c.p.setBrush(C(0xFF0E2A47));
	const auto step = std::min(w, h * 0.46);
	Fir(c, step * 0.10, h * 0.965, h * 0.20);
	Fir(c, step * 0.27, h * 0.975, h * 0.13);
	Fir(c, w - step * 0.07, h * 0.970, h * 0.17);
	if (c.wide() > 1.6) {
		Fir(c, step * 0.52, h * 0.985, h * 0.16);
		Fir(c, w - step * 0.34, h * 0.980, h * 0.22);
		Fir(c, w - step * 0.62, h * 0.985, h * 0.12);
		Fir(c, w * 0.47, h * 0.980, h * 0.15);
		Fir(c, w * 0.53, h * 0.985, h * 0.10);
	}
	c.p.setBrush(C(0xFFCFE4F5));
	Hills(c, h * 0.985, h * 0.04, 4.0);
}

// The sun going down into the sea.
void Sunset(Canvas &c) {
	const auto w = c.w;
	const auto h = c.h;
	const auto unit = c.unit();
	const auto sea = h * 0.70;
	auto &random = c.random;
	Gradient(
		c,
		{ 0., 0., w, sea },
		{ 0xFFFFE9CF, 0xFFFFD2A8, 0xFFFFAE8A, 0xFFFF8E7E },
		{ 0., 0.40, 0.78, 1. });
	Glow(c, w * 0.5, sea - unit * 0.05, unit * 0.75, 0x99FFF0C0);
	c.p.setBrush(C(0xFFFFF4D2));
	Circle(c, w * 0.5, sea - unit * 0.04, unit * 0.17);

	const auto span = std::min(w, h * 0.7);
	const auto clouds = 6 * std::max(int(std::round(w / span)), 1);
	const auto round = unit * 0.02;
	for (auto i = 0; i != clouds; ++i) {
		const auto x = w * (random.part() * 1.1 - 0.2);
		const auto y = sea * (0.30 + 0.11 * (i % 6));
		const auto length = span * (0.35 + random.part() * 0.4);
		c.p.setBrush(C((i % 2 == 0) ? 0x59FFFFFF : 0x40FF7F78));
		c.p.drawRoundedRect(
			QRectF(x, y, length, unit * 0.022),
			round,
			round);
		c.p.drawRoundedRect(
			QRectF(
				x + length * 0.2,
				y - unit * 0.018,
				length * 0.5,
				unit * 0.028),
			round,
			round);
	}
	Gradient(
		c,
		{ 0., sea, w, h - sea },
		{ 0xFFFFA184, 0xFFF58C8C, 0xFFE3809B });
	for (auto i = 0; i != 46; ++i) { // The path of light on the water.
		const auto depth = random.part();
		const auto half = unit * (0.05 + 0.22 * depth) * random.part();
		const auto x = w * 0.5
			+ (random.part() - 0.5) * unit * (0.24 + 0.35 * depth);
		const auto y = sea + (h - sea) * depth;
		c.p.setBrush(Alpha(C(0xFFFFF0CF), 0.65 * (1. - depth * 0.7)));
		c.p.drawRoundedRect(
			QRectF(
				x - half,
				y,
				2. * half,
				unit * (0.004 + 0.006 * depth)),
			unit * 0.005,
			unit * 0.005);
	}
}

void Palm(
		Canvas &c,
		float64 x,
		float64 ground,
		float64 height,
		float64 lean) {
	const auto topX = x + lean;
	const auto topY = ground - height;
	const auto thick = height * 0.024;
	auto trunk = QPainterPath(QPointF(x - thick * 1.5, ground));
	trunk.quadTo(
		x - thick + lean * 0.15,
		ground - height * 0.55,
		topX - thick * 0.45,
		topY);
	trunk.lineTo(topX + thick * 0.45, topY);
	trunk.quadTo(
		x + thick + lean * 0.15,
		ground - height * 0.55,
		x + thick * 1.5,
		ground);
	trunk.closeSubpath();
	c.p.drawPath(trunk);

	constexpr float64 kLeaves[][2] = {
		{ -1.00, 0.42 },
		{ -0.98, 0.06 },
		{ -0.70, -0.32 },
		{ -0.22, -0.50 },
		{ 0.28, -0.48 },
		{ 0.74, -0.28 },
		{ 1.00, 0.10 },
		{ 0.96, 0.46 },
		{ -0.55, 0.62 },
		{ 0.52, 0.64 },
	};
	const auto size = height * 0.36;
	for (const auto &[dx, dy] : kLeaves) {
		// A leaf: a bent spine with teeth hanging from it.
		const auto endX = topX + dx * size;
		const auto endY = topY + dy * size;
		const auto midX = topX + dx * size * 0.52;
		const auto midY = topY
			+ std::min(dy, 0.) * size * 0.9
			- size * 0.20;
		auto path = QPainterPath(QPointF(topX, topY));
		path.quadTo(midX, midY, endX, endY);
		for (auto i = 10; i >= 1; --i) {
			const auto t = i / 10.;
			const auto u = 1. - t;
			const auto sx = u * u * topX + 2 * u * t * midX + t * t * endX;
			const auto sy = u * u * topY + 2 * u * t * midY + t * t * endY;
			path.lineTo(sx, sy);
			path.lineTo(
				sx - dx * size * 0.05,
				sy + size * 0.20 * std::sin(
					M_PI * std::min(0.95, t * 0.85 + 0.12)));
		}
		path.closeSubpath();
		c.p.drawPath(path);
	}
}

// An evening by the ocean in a southern city: palms, neon windows, a pink sun.
void Vice(Canvas &c) {
	const auto w = c.w;
	const auto h = c.h;
	const auto unit = c.unit();
	const auto sea = h * 0.70;
	auto &random = c.random;
	Gradient(
		c,
		{ 0., 0., w, sea },
		{ 0xFF180A3A, 0xFF4A1678, 0xFFB02A86, 0xFFFF5E78, 0xFFFFA45C },
		{ 0., 0.34, 0.64, 0.86, 1. });
	const auto sunX = w * 0.52;
	const auto sunY = sea - unit * 0.20;
	const auto sun = unit * 0.27;
	Glow(c, sunX, sunY, unit * 0.62, 0x80FF7AA8);
	auto disk = QPainterPath();
	disk.addEllipse(QPointF(sunX, sunY), sun, sun);
	for (auto i = 0; i != 5; ++i) { // The slits get wider towards the water.
		auto slit = QPainterPath();
		slit.addRect(
			sunX - sun * 2.,
			sunY + sun * (0.10 + 0.19 * i),
			sun * 4.,
			sun * (0.030 + 0.018 * i));
		disk = disk.subtracted(slit);
	}
	auto light = QLinearGradient(0., sunY - sun, 0., sunY + sun);
	light.setColorAt(0., C(0xFFFFE27A));
	light.setColorAt(1., C(0xFFFF4F93));
	c.p.fillPath(disk, light);

	Gradient(
		c,
		{ 0., sea, w, h - sea },
		{ 0xFFD4447F, 0xFF6B1F78, 0xFF1D0B3E });
	for (auto i = 0; i != 60; ++i) {
		const auto depth = random.part();
		const auto half = unit * 0.16 * random.part() * (0.4 + depth);
		const auto x = sunX
			+ (random.part() - 0.5) * unit * (0.55 + 0.5 * depth);
		const auto y = sea + (h - sea) * depth;
		c.p.setBrush(Alpha(
			C((i % 4 == 0) ? 0xFF35E0D0 : 0xFFFFB07A),
			0.60 * (1. - depth * 0.75)));
		c.p.drawRoundedRect(
			QRectF(
				x - half,
				y,
				2. * half,
				unit * (0.004 + 0.005 * depth)),
			unit * 0.004,
			unit * 0.004);
	}

	for (auto x = -unit * 0.02; x < w;) { // The city along the water.
		const auto width = unit * (0.045 + random.part() * 0.055);
		const auto aside = std::min(
			std::abs(x + width / 2 - sunX) / std::min(w * 0.5, h * 0.75),
			1.);
		const auto height = unit
			* (0.05 + 0.24 * aside * (0.45 + 0.55 * random.part()));
		c.p.fillRect(QRectF(x, sea - height, width, height), C(0xFF2B0F4E));
		const auto cell = unit * 0.012;
		for (auto wy = sea - height + cell; wy < sea - cell; wy += cell * 1.7) {
			for (auto wx = x + cell * 0.7
				; wx < x + width - cell
				; wx += cell * 1.5) {
				if (random.part() < 0.36) {
					const auto pick = random.below(3);
					c.p.fillRect(
						QRectF(wx, wy, cell * 0.6, cell * 0.75),
						C((pick == 0)
							? 0xCC35E0D0
							: (pick == 1)
							? 0xCCFFD27A
							: 0xCCFF7AB8));
				}
			}
		}
		x += width + unit * 0.004;
	}

	c.p.setBrush(C(0xFF10041F));
	const auto step = std::min(w, h * 0.46);
	Palm(c, step * 0.02, h * 1.02, h * 0.60, step * 0.17);
	Palm(c, step * 0.20, h * 1.02, h * 0.40, step * 0.09);
	Palm(c, w - step * 0.00, h * 1.02, h * 0.50, -step * 0.12);
	if (c.wide() > 1.6) {
		Palm(c, w - step * 0.30, h * 1.02, h * 0.38, -step * 0.06);
	}
}

// Columns of green signs on black.
void Matrix(Canvas &c) {
	const auto w = c.w;
	const auto h = c.h;
	auto &random = c.random;
	const auto signs = QString::fromUtf8(
		"01001101ABCDEF<>/{}[]#$%&*+=:;"
		"アイウエオカキクケコサシスセソタチツテト");
	c.p.fillRect(QRectF(0., 0., w, h), C(0xFF010502));
	Glow(c, w * 0.5, h * 0.35, std::max(w, h * 0.5), 0x2622E05A);
	const auto step = std::clamp(
		w / 27.,
		6.,
		float64(style::ConvertScale(16)));
	const auto row = step * 1.22;
	auto font = QFont(u"Consolas"_q);
	font.setStyleHint(QFont::Monospace);
	font.setPixelSize(std::max(int(std::round(step)), 5));
	c.p.setFont(font);
	for (auto x = 0.; x < w; x += step) {
		for (auto drop = 0; drop != 3; ++drop) {
			const auto length = 7 + random.below(20);
			const auto head = random.part() * h * 1.25;
			for (auto i = 0; i != length; ++i) {
				const auto y = head - i * row;
				if (y < 0 || y > h + row) {
					continue;
				}
				const auto light = 1. - i / float64(length);
				c.p.setPen((i == 0)
					? C(0xE6D8FFE4)
					: QColor(
						0x22,
						0xE0,
						0x5A,
						int(150 * light * light) + 10));
				c.p.drawText(
					QRectF(x - step, y - row, step * 3., row),
					Qt::AlignHCenter | Qt::AlignBottom,
					signs.mid(random.below(signs.size()), 1));
			}
		}
	}
	c.p.setPen(Qt::NoPen);
}

} // namespace

void PaintScene(QPainter &p, const Style &style, QSizeF size) {
	auto canvas = Canvas{ p, size.width(), size.height() };
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::TextAntialiasing);
	p.setPen(Qt::NoPen);
	switch (style.scene) {
	case Scene::Glass: Glass(canvas); break;
	case Scene::Light: Light(canvas, style); break;
	case Scene::Winter: Winter(canvas); break;
	case Scene::Sunset: Sunset(canvas); break;
	case Scene::Vice: Vice(canvas); break;
	case Scene::Matrix: Matrix(canvas); break;
	case Scene::None: {
		const auto &colors = style.background;
		auto gradient = QLinearGradient(0., 0., size.width(), size.height());
		for (auto i = 0; i != int(colors.size()); ++i) {
			gradient.setColorAt(
				i / std::max(float64(colors.size() - 1), 1.),
				colors[i]);
		}
		p.fillRect(QRectF(QPointF(), size), gradient);
	} break;
	}
	p.restore();
}

} // namespace Lux
