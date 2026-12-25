// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
// The picture behind the windows of a style.
//
// The colors that let the picture through keep their plain value in
// ColorData::c, while ColorData::b becomes a texture of the size of a window.
// Every widget shows the part of the texture that lies under it, so the whole
// window looks like one picture seen through a glass.
//
#pragma once

#include "base/basic_types.h"

#include <QtCore/QPoint>
#include <QtCore/QSize>
#include <QtGui/QBrush>
#include <QtGui/QColor>

class QPainter;
class QWidget;

namespace style {
namespace internal {

inline bool SceneShown = false;

void AlignScene(QPainter *p, const QWidget *widget);
void OpenForScene(QWidget *widget);

} // namespace internal

[[nodiscard]] inline bool SceneShown() {
	return internal::SceneShown;
}

[[nodiscard]] inline bool ShowsScene(const QBrush &brush) {
	return internal::SceneShown && (brush.style() == Qt::TexturePattern);
}

struct SceneCallbacks {
	// A window does not fit into the textures.
	Fn<void(QSize)> grow;

	// A menu is about to be opened over this window.
	Fn<void(not_null<QWidget*>)> menu;
};

// The size of the textures. An empty one takes the scene away.
void SetSceneSize(QSize size);
void SetSceneCallbacks(SceneCallbacks callbacks);

// Menus and other small windows show what this window has under them.
void SetSceneHost(QWidget *window);

// Where the left top corner of the window is in the textures.
[[nodiscard]] QPoint SceneOffset(QSize window);

// Call before filling with a texture when the painter may be translated, as
// it is for the rows of a list: the picture has to stay where it was.
void PinScene(QPainter &p);

// Call before a menu gets painted for the first time.
void PrepareSceneMenu(not_null<QWidget*> menu);

// The light along the edge of a glass panel.
void SetSceneRim(QColor color);
void PaintSceneRim(QPainter &p, const QRectF &rect, float64 radius);

// The field of a chat is a drop of glass that lies on the background.
void SetSceneBar(bool shown);
[[nodiscard]] bool SceneBarShown();
[[nodiscard]] QRectF SceneBarRect(const QRect &full);
void PaintSceneBar(QPainter &p, const QRect &full, const QBrush &brush);

} // namespace style
