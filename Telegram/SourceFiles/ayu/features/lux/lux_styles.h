// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
// The ten styles. The first five are themes, the other five also bring a
// picture that stands behind the whole window, see ui/style/style_scene.h.
//
#pragma once

namespace Ui {
class ChatTheme;
} // namespace Ui

namespace Window {
class Controller;
} // namespace Window

namespace Lux {

enum class Scene : uchar {
	None,
	Glass,
	Winter,
	Sunset,
	Vice,
	Matrix,
	Light, // Soft lights behind any other theme, see RefreshGlass.
};

struct Style {
	const char *en = nullptr;
	const char *ru = nullptr;
	QString path; // Of the theme.
	bool night = false;

	// The picture in the list: my bubble, their bubble, the chat background.
	QColor out1;
	QColor out2;
	QColor in;
	std::vector<QColor> background;

	// What follows is only for the themes that are made here.
	QColor accent; // Of the texts.
	QColor fill; // Of the buttons and of the opened chat.

	// The tone of everything grey: the hue and how strong it is on dark
	// colors and on light ones.
	float64 hue = 0.;
	float64 dark = 0.;
	float64 light = 0.;

	// The plain color of a page, a see-through card, the light on its edge.
	Scene scene = Scene::None;
	QColor page;
	QColor card;
	QColor edge;

	// How much lighter grey text gets, a picture takes contrast away.
	float64 lift = 0.;

	[[nodiscard]] QString name() const;
	[[nodiscard]] bool own() const {
		return accent.isValid();
	}

	// What a card looks like where it can not be see-through.
	[[nodiscard]] QColor solid() const;
};

[[nodiscard]] const std::vector<Style> &Styles();

// The index of the style that is on or -1 for another theme.
[[nodiscard]] int CurrentStyle();
void ApplyStyle(not_null<Window::Controller*> window, int index);

// The place of these themes instead of a file on the disk.
[[nodiscard]] bool IsStylePath(const QString &path);
[[nodiscard]] QByteArray StyleThemeContent(const QString &path);
[[nodiscard]] QImage StyleThemeBackground(const QByteArray &content);

// Has to be called each time when the palette was changed.
void Dress();

// Call when "Liquid glass in any style" was switched on or off.
void RefreshGlass();

// The shades of the glass, the first one is clear.
struct GlassTint {
	const char *en = nullptr;
	const char *ru = nullptr;
	QColor color;
};
[[nodiscard]] const std::vector<GlassTint> &GlassTints();
[[nodiscard]] bool GlassShown();

// The windows tell their size and what is under a menu to be opened.
void WatchWindow(not_null<QWidget*> window);

void PaintScene(QPainter &p, const Style &style, QSizeF size);

// True if the chat shows the common picture and it was painted already.
[[nodiscard]] bool PaintChatScene(
	QPainter &p,
	not_null<Ui::ChatTheme*> theme,
	QRect clip);
[[nodiscard]] QImage BubblesBackground();

[[nodiscard]] bool SnowsNow();

} // namespace Lux
