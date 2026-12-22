// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

#include "ui/rp_widget.h"

namespace Lux {

// A slider under a video message while it is recorded: a dark pill with
// a picture on both sides of the line and a number at the end. The same
// ones are on the phone.
class Slider : public Ui::RpWidget {
public:
	Slider(not_null<QWidget*> parent, const QString &name);

protected:
	// Where it stands, from 0 to 1, and where the mark on the line is.
	[[nodiscard]] virtual float64 position() const = 0;
	[[nodiscard]] virtual float64 origin() const = 0;
	[[nodiscard]] virtual QString label() const = 0;

	virtual void moveTo(float64 position, bool click) = 0;
	virtual void step(bool more) = 0;
	virtual void wheel(float64 steps) = 0;
	virtual void reset() = 0;

	virtual void paintPicture(
		QPainter &p,
		QPointF center,
		bool more,
		const QColor &color) const = 0;

	[[nodiscard]] static float64 Px(float64 value);

private:
	void paintEvent(QPaintEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	void wheelEvent(QWheelEvent *e) override;

	[[nodiscard]] QRectF track() const;
	[[nodiscard]] float64 positionAt(float64 x) const;

	float64 _pressedAt = 0.;
	bool _pressed = false;
	bool _dragging = false;

};

// Every stop is twice more or twice less light, zero is automatic.
[[nodiscard]] std::unique_ptr<Ui::RpWidget> MakeExposureSlider(
	not_null<QWidget*> parent,
	Fn<void(int)> changed);

// How many times closer the picture is, from 1.
[[nodiscard]] std::unique_ptr<Ui::RpWidget> MakeZoomSlider(
	not_null<QWidget*> parent,
	Fn<void(float64)> changed);

} // namespace Lux
