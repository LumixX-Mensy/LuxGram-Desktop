// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ui/style/style_scene.h"

#include "ui/style/style_core_scale.h"

#include <QtCore/QPointer>
#include <QtGui/QLinearGradient>
#include <QtGui/QPaintEngine>
#include <QtGui/QPainter>
#include <QtWidgets/QApplication>
#include <QtWidgets/QWidget>

#include <array>
#include <utility>

namespace style {
namespace {

constexpr auto kOpened = "lux_scene_opened";

// Painters nest when a widget is grabbed from the paint event of another one.
struct Pinned {
	const QPainter *painter = nullptr;
	const QPaintEngine *engine = nullptr;
	QPoint origin;
};

QSize SceneSize;
QSize SceneWanted;
QColor SceneRim;
bool SceneBar = false;
QPointer<QWidget> SceneHost;
SceneCallbacks Callbacks;
std::array<Pinned, 8> LastPinned;
int LastPinnedIndex = 0;

[[nodiscard]] QWidget *HostFor(const QWidget *window) {
	const auto host = SceneHost.data();
	return (host
		&& (host != window)
		&& (window->windowType() != Qt::Window))
		? host
		: nullptr;
}

void AskToGrow(QSize space) {
	const auto now = SceneWanted.expandedTo(space);
	if (std::exchange(SceneWanted, now).isEmpty()) {
		QMetaObject::invokeMethod(qApp, [] {
			const auto wanted = std::exchange(SceneWanted, QSize());
			if (internal::SceneShown && Callbacks.grow) {
				Callbacks.grow(wanted);
			}
		}, Qt::QueuedConnection);
	}
}

} // namespace

namespace internal {

void AlignScene(QPainter *p, const QWidget *widget) {
	const auto window = widget->window();
	auto origin = (widget == window)
		? QPoint()
		: widget->mapTo(window, QPoint());
	auto space = window->size();
	if (const auto host = HostFor(window)) {
		origin += window->mapToGlobal(QPoint())
			- host->mapToGlobal(QPoint());
		space = host->size();
	}
	if (space.width() > SceneSize.width()
		|| space.height() > SceneSize.height()) {
		AskToGrow(space);
	}

	const auto result = -SceneOffset(space) - origin;
	p->setBrushOrigin(result);

	for (auto &pinned : LastPinned) {
		if (pinned.painter == p) {
			pinned = Pinned();
		}
	}
	LastPinnedIndex = (LastPinnedIndex + 1) % int(LastPinned.size());
	LastPinned[LastPinnedIndex] = { p, p->paintEngine(), result };
}

[[nodiscard]] const Pinned *FindPinned(const QPainter &p) {
	for (const auto &pinned : LastPinned) {
		if (pinned.painter == &p) {
			return &pinned;
		}
	}

	// A widget that is being rendered into a picture, as for an animation,
	// paints with a painter that stands in for the one of the picture.
	const auto engine = p.paintEngine();
	const auto count = int(LastPinned.size());
	for (auto i = 0; engine && i != count; ++i) {
		const auto index = (LastPinnedIndex + count - i) % count;
		if (LastPinned[index].engine == engine) {
			return &LastPinned[index];
		}
	}
	return nullptr;
}

void OpenForScene(QWidget *widget) {
	// Qt moves the pixels of an opaque widget when it is scrolled, and the
	// picture must not move together with the text.
	if (!widget->isWindow()
		&& widget->testAttribute(Qt::WA_OpaquePaintEvent)) {
		widget->setAttribute(Qt::WA_OpaquePaintEvent, false);
		widget->setProperty(kOpened, true);
	}
}

} // namespace internal

void SetSceneSize(QSize size) {
	SceneSize = size;
	const auto shown = !size.isEmpty();
	if (internal::SceneShown == shown) {
		return;
	}
	internal::SceneShown = shown;
	if (!qobject_cast<QApplication*>(QCoreApplication::instance())) {
		return;
	}
	for (const auto widget : QApplication::allWidgets()) {
		if (shown) {
			internal::OpenForScene(widget);
		} else if (widget->property(kOpened).toBool()) {
			widget->setProperty(kOpened, QVariant());
			widget->setAttribute(Qt::WA_OpaquePaintEvent);
		}
	}
}

void SetSceneCallbacks(SceneCallbacks callbacks) {
	Callbacks = std::move(callbacks);
}

void SetSceneHost(QWidget *window) {
	SceneHost = window;
}

QPoint SceneOffset(QSize window) {
	// The ground of the picture always stands on the bottom of the window.
	return {
		(SceneSize.width() - window.width()) / 2,
		SceneSize.height() - window.height(),
	};
}

void PinScene(QPainter &p) {
	if (!internal::SceneShown) {
		return;
	}
	if (const auto pinned = internal::FindPinned(p)) {
		const auto moved = p.worldTransform();
		p.setBrushOrigin(QPointF(pinned->origin)
			- QPointF(moved.dx(), moved.dy()));
	}
}

void PrepareSceneMenu(not_null<QWidget*> menu) {
	if (!internal::SceneShown || !Callbacks.menu) {
		return;
	}
	auto window = menu->window();
	while (window->windowType() != Qt::Window && window->parentWidget()) {
		window = window->parentWidget()->window();
	}
	if (window->windowType() == Qt::Window) {
		SetSceneHost(window);
		Callbacks.menu(window);
	}
}

void SetSceneRim(QColor color) {
	SceneRim = color;
}

void PaintSceneRim(QPainter &p, const QRectF &rect, float64 radius) {
	if (!internal::SceneShown || !SceneRim.isValid()) {
		return;
	}
	const auto light = [](float64 part) {
		auto result = SceneRim;
		result.setAlphaF(result.alphaF() * part);
		return result;
	};
	const auto width = 1.;
	const auto inner = rect.marginsRemoved(
		{ width / 2., width / 2., width / 2., width / 2. });
	auto gradient = QLinearGradient(inner.topLeft(), inner.bottomLeft());
	gradient.setStops({
		{ 0., light(1.) },
		{ 0.45, light(0.28) },
		{ 1., light(0.55) },
	});
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	p.setBrush(Qt::NoBrush);
	p.setPen(QPen(QBrush(gradient), width));
	p.drawRoundedRect(inner, radius - width / 2., radius - width / 2.);
	p.restore();
}

void SetSceneBar(bool shown) {
	SceneBar = shown;
}

bool SceneBarShown() {
	return internal::SceneShown && SceneBar;
}

QRectF SceneBarRect(const QRect &full) {
	const auto side = ConvertScaleExact(5.);
	return QRectF(full).marginsRemoved(
		{ side, ConvertScaleExact(1.), side, ConvertScaleExact(5.) });
}

void PaintSceneBar(QPainter &p, const QRect &full, const QBrush &brush) {
	const auto rect = SceneBarRect(full);
	const auto radius = std::min(
		ConvertScaleExact(20.),
		rect.height() / 2.);
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(Qt::NoPen);

	// A soft shadow lifts the drop off the background.
	for (auto i = 3; i != 0; --i) {
		const auto by = ConvertScaleExact(0.8) * i;
		p.setBrush(QColor(0, 0, 0, 0x0E));
		p.drawRoundedRect(
			rect.marginsAdded({ by, 0., by, by * 1.5 }),
			radius + by,
			radius + by);
	}
	p.setBrush(brush);
	p.drawRoundedRect(rect, radius, radius);

	// The light that comes from above and gathers at the lower edge.
	auto shine = QLinearGradient(rect.topLeft(), rect.bottomLeft());
	shine.setStops({
		{ 0., QColor(255, 255, 255, 0x2B) },
		{ 0.42, QColor(255, 255, 255, 0x0A) },
		{ 0.75, QColor(255, 255, 255, 0x00) },
		{ 1., QColor(255, 255, 255, 0x17) },
	});
	const auto origin = p.brushOrigin();
	p.setBrushOrigin(0, 0);
	p.setBrush(shine);
	p.drawRoundedRect(rect, radius, radius);
	PaintSceneRim(p, rect, radius);
	p.setBrushOrigin(origin);
	p.restore();
}

} // namespace style
