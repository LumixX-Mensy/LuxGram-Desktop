// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

#include "ui/abstract_button.h"
#include "ui/widgets/tooltip.h"

namespace Window {
class SessionController;
} // namespace Window

namespace Lux {

// Next to the search field: what the others don't see now. A man in a coat
// is "not online", a crossed pen "not typing", a crossed eye "not read".
// It has no width at all when nothing is hidden.
class GhostIcons final
	: public Ui::AbstractButton
	, public Ui::AbstractTooltipShower {
public:
	GhostIcons(
		QWidget *parent,
		not_null<Window::SessionController*> controller);

	QString tooltipText() const override;
	QPoint tooltipPos() const override;
	bool tooltipWindowActive() const override;

private:
	enum class Icon : uchar {
		Online,
		Typing,
		Read,
	};

	void paintEvent(QPaintEvent *e) override;
	void enterEventHook(QEnterEvent *e) override;
	void leaveEventHook(QEvent *e) override;

	void refresh();
	[[nodiscard]] static QImage Prepare(Icon icon, int size, QColor color);

	const not_null<Window::SessionController*> _controller;
	std::vector<Icon> _shown;
	base::flat_map<Icon, QImage> _images;

};

} // namespace Lux
