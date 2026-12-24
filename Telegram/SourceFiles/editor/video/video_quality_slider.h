/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "editor/video/video_editor_quality.h"
#include "ui/effects/animations.h"
#include "ui/rp_widget.h"

namespace Editor {

// LuxGram: a thick coloured line with a stop for every size, the last one is
// the video as it is. Over it stand SD, HD and OS, each goes to its stops.
class VideoQualitySlider final : public Ui::RpWidget {
public:
	explicit VideoQualitySlider(not_null<Ui::RpWidget*> parent);

	void setLevels(std::vector<VideoQualityLevel> levels);
	[[nodiscard]] const std::vector<VideoQualityLevel> &levels() const {
		return _levels;
	}

	// Bytes for every level, zero for what is not known.
	void setWeights(std::vector<int64> weights);

	[[nodiscard]] bool hasChoice() const;

	[[nodiscard]] int value() const;
	void setValue(int shorterSide);

	[[nodiscard]] rpl::producer<int> valueChanges() const {
		return _valueChanges.events();
	}

	[[nodiscard]] int resizeGetHeight(int newWidth) override;

private:
	enum class Kind {
		SD,
		HD,
		OS,
	};

	void paintEvent(QPaintEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	void leaveEventHook(QEvent *e) override;
	void wheelEvent(QWheelEvent *e) override;

	[[nodiscard]] float64 share(int index) const;
	[[nodiscard]] float64 shareAt(int x) const;
	[[nodiscard]] float64 xOf(float64 share) const;
	[[nodiscard]] int closest(float64 share) const;
	[[nodiscard]] Kind kind(int index) const;
	[[nodiscard]] bool has(Kind kind) const;
	[[nodiscard]] QRect badge(Kind kind) const;
	[[nodiscard]] std::optional<Kind> badgeAt(QPoint position) const;
	void setIndex(int index, bool notify);
	void press(Kind kind);
	void over(QPoint position);

	void paintTop(QPainter &p, const QColor &color);
	void paintLine(QPainter &p, float64 shown);
	void paintLabels(QPainter &p);

	std::vector<VideoQualityLevel> _levels;
	std::vector<QString> _labels;
	std::vector<int64> _weights;
	int _index = 0;
	bool _pressed = false;
	float64 _finger = 0.;
	std::optional<Kind> _over;
	int _wheel = 0;

	Ui::Animations::Simple _place;
	Ui::Animations::Simple _grip;

	rpl::event_stream<int> _valueChanges;

};

} // namespace Editor
