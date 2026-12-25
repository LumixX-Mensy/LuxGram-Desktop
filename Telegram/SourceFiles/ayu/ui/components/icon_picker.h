// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include "ui/effects/animations.h"
#include "ui/rp_widget.h"

class IconPicker : public Ui::RpWidget {
public:
	IconPicker(QWidget *parent);

	static constexpr auto kColumns = 4;

protected:
	void paintEvent(QPaintEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;

private:
	void drawIcon(
		QPainter &p,
		const QImage &icon,
		int x,
		int y,
		float strokeOpacity);
	[[nodiscard]] int cellWidth() const;
	[[nodiscard]] QString shownIcon(int index) const;
	[[nodiscard]] int colorsTop() const;
	[[nodiscard]] float64 colorStep() const;
	[[nodiscard]] int colorAt(QPoint position) const;
	void paintColors(QPainter &p);
	void choose(const QString &icon);
	void updateHeight();

	Ui::Animations::Simple _animation;
	QString _wasSelected;
	std::map<QString, QString> _foxes; // With the background chosen last.
	std::unordered_map<QString, QImage> _cachedIcons;

};
