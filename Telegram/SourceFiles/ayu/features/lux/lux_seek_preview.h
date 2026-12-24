// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

#include "base/unique_qptr.h"
#include "base/weak_ptr.h"
#include "ui/effects/animations.h"

class DocumentData;
class HistoryItem;

namespace Data {
struct FileOrigin;
} // namespace Data

namespace Ui {
class RpWidget;
} // namespace Ui

namespace Lux {

// A small picture over the line of a video: what is shown at the place under
// the mouse. Nothing is read before the mouse gets there for the first time.
class SeekPreview final : public base::has_weak_ptr {
public:
	SeekPreview(
		not_null<QWidget*> parent,
		not_null<DocumentData*> document,
		not_null<DocumentData*> playing,
		HistoryItem *context,
		const Data::FileOrigin &origin);
	~SeekPreview();

	// The middle of the lower edge, in the coordinates of the parent.
	void show(crl::time position, QPoint anchor);
	void hide();
	void hideFast();

private:
	struct Source;

	void open();
	void close();
	void request();
	void got(QImage &&image);
	void place();
	void paint();

	const not_null<QWidget*> _parent;
	const not_null<DocumentData*> _document;
	const not_null<DocumentData*> _playing;
	const std::unique_ptr<const Data::FileOrigin> _origin;
	const QSize _size;

	std::unique_ptr<Source> _source;
	bool _opened = false;
	bool _reading = false;
	crl::time _shown = -1;

	base::unique_qptr<Ui::RpWidget> _widget;
	Ui::Animations::Simple _visible;
	bool _wanted = false;
	QImage _image;
	QPoint _anchor;
	crl::time _position = 0;

};

} // namespace Lux
