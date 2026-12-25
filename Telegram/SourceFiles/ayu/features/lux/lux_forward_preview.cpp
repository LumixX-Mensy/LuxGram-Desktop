// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_forward_preview.h"

#include "ayu/features/lux/lux_text.h"
#include "base/random.h"
#include "base/unixtime.h"
#include "data/data_document.h"
#include "data/data_file_click_handler.h"
#include "data/data_forum_topic.h"
#include "data/data_groups.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "data/data_thread.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_helpers.h"
#include "history/view/controls/history_view_forward_panel.h"
#include "history/view/history_view_cursor_state.h"
#include "history/view/history_view_element.h"
#include "main/main_session.h"
#include "media/player/media_player_instance.h"
#include "ui/chat/chat_style.h"
#include "ui/chat/chat_theme.h"
#include "ui/chat/forward_options_box.h"
#include "ui/effects/path_shift_gradient.h"
#include "ui/painter.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/menu/menu.h"
#include "ui/widgets/menu/menu_item_base.h"
#include "ui/widgets/popup_menu.h"
#include "ui/widgets/scroll_area.h"
#include "window/section_widget.h"
#include "window/themes/window_theme.h"
#include "styles/style_chat.h"
#include "styles/style_layers.h"
#include "styles/style_widgets.h"

#include <QtGui/QMouseEvent>
#include <QtGui/QPainterPath>
#include <QtGui/QScreen>

namespace Lux {
namespace {

using HistoryView::Element;

constexpr auto kSkip = 6;
constexpr auto kRadius = 8;
constexpr auto kMost = 300;

class Delegate final : public HistoryView::DefaultElementDelegate {
public:
	Delegate(not_null<Ui::ChatStyle*> st, Fn<void()> update)
	: _gradient(HistoryView::MakePathShiftGradient(st, update)) {
	}

	bool elementAnimationsPaused() override {
		return false;
	}
	not_null<Ui::PathShiftGradient*> elementPathShiftGradient() override {
		return _gradient.get();
	}
	HistoryView::Context elementContext() override {
		return HistoryView::Context::Replies;
	}

private:
	const std::unique_ptr<Ui::PathShiftGradient> _gradient;

};

// Copies of the messages, they live only as long as the menu.
class Messages final : public Ui::RpWidget {
public:
	Messages(
		QWidget *parent,
		not_null<History*> to,
		const MessageIdsList &ids,
		const TextWithTags &comment);
	~Messages();

	void show(Data::ForwardOptions options);

private:
	struct Entry {
		HistoryItem *item = nullptr;
		std::unique_ptr<Element> view;
	};

	void paintEvent(QPaintEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	int resizeGetHeight(int width) override;

	[[nodiscard]] std::pair<Element*, QPoint> find(QPoint point) const;

	void clear();
	void removed(not_null<const HistoryItem*> item);
	[[nodiscard]] HistoryItemCommonFields fields() const;

	const not_null<History*> _to;
	const MessageIdsList _ids;
	const TextWithTags _comment;
	const std::unique_ptr<Ui::ChatTheme> _theme;
	const std::unique_ptr<Ui::ChatStyle> _style;
	const std::unique_ptr<Delegate> _delegate;
	std::vector<Entry> _entries;
	PreviewSound _sound;

};

Messages::Messages(
	QWidget *parent,
	not_null<History*> to,
	const MessageIdsList &ids,
	const TextWithTags &comment)
: RpWidget(parent)
, _to(to)
, _ids(ids)
, _comment(comment)
, _theme(Window::Theme::DefaultChatThemeOn(lifetime()))
, _style(std::make_unique<Ui::ChatStyle>(to->session().colorIndicesValue()))
, _delegate(std::make_unique<Delegate>(_style.get(), [=] { update(); })) {
	_style->apply(_theme.get());
	setMouseTracking(true);

	const auto session = &_to->session();
	session->data().viewRepaintRequest(
	) | rpl::on_next([=](Data::RequestViewRepaint data) {
		if (ranges::contains(_entries, data.view.get(), [](const Entry &entry) {
			return static_cast<const Element*>(entry.view.get());
		})) {
			update();
		}
	}, lifetime());
	session->downloaderTaskFinished(
	) | rpl::on_next([=] { update(); }, lifetime());
	session->data().itemRemoved(
	) | rpl::on_next([=](not_null<const HistoryItem*> item) {
		removed(item);
	}, lifetime());
}

Messages::~Messages() {
	clear();
}

void Messages::clear() {
	_sound.forget();
	for (auto &entry : base::take(_entries)) {
		entry.view = nullptr;
		if (const auto item = entry.item) {
			PreviewSound::Stop(item);
			item->destroy();
		}
	}
}

void Messages::removed(not_null<const HistoryItem*> item) {
	if (!ranges::contains(_entries, item.get(), &Entry::item)) {
		return;
	}
	// Somebody clears the whole chat: the rest goes a bit later, as it may be
	// in the list of that clearing already.
	const auto session = &_to->session();
	_sound.forget();
	auto left = std::vector<FullMsgId>();
	for (auto &entry : base::take(_entries)) {
		entry.view = nullptr;
		if (entry.item && entry.item != item) {
			left.push_back(entry.item->fullId());
		}
	}
	update();
	crl::on_main(session, [=] {
		for (const auto &id : left) {
			if (const auto fake = session->data().message(id)) {
				fake->destroy();
			}
		}
	});
}

HistoryItemCommonFields Messages::fields() const {
	return {
		.id = _to->nextNonHistoryEntryId(),
		.flags = (MessageFlag::FakeHistoryItem
			| MessageFlag::Outgoing
			| MessageFlag::HasFromId),
		.from = _to->session().userPeerId(),
		.date = base::unixtime::now(),
	};
}

void Messages::show(Data::ForwardOptions options) {
	using Options = Data::ForwardOptions;
	const auto items = _to->owner().idsToItems(_ids);
	clear();
	if (!_comment.text.trimmed().isEmpty()) { // it is sent first
		_entries.push_back({ _to->addNewLocalMessage(fields(), TextWithEntities{
			_comment.text,
			TextUtilities::ConvertTextTagsToEntities(_comment.tags),
		}, MTP_messageMediaEmpty()) });
	}
	if (!items.empty()) {
		options = HistoryView::Controls::NormalizeForwardOptions(
			&_to->session(),
			items,
			options);
	}
	auto groups = base::flat_map<MessageGroupId, uint64>();
	for (const auto &source : items) {
		auto copy = fields();
		if (source->invertMedia()) {
			copy.flags |= MessageFlag::InvertMedia;
		}
		if (const auto id = source->groupId()) {
			copy.groupedId = groups.emplace(
				id,
				base::RandomValue<uint64>()).first->second;
		}
		copy.ignoreForwardFrom = (options != Options::PreserveInfo);
		copy.ignoreForwardCaptions = (options == Options::NoNamesAndCaptions);
		_entries.push_back({ _to->addNewLocalMessage(std::move(copy), source) });
	}
	for (auto &entry : _entries) {
		entry.view = entry.item->createView(_delegate.get());
	}
	for (auto &entry : _entries) {
		entry.view->initDimensions();
	}
	if (width() > 0) {
		resizeToWidth(width());
	}
	update();
}

int Messages::resizeGetHeight(int width) {
	auto result = st::msgMargin.bottom() + st::msgMargin.top();
	if (width > st::msgMinWidth) {
		for (const auto &entry : _entries) {
			result += entry.view->resizeGetHeight(width);
		}
	}
	return result;
}

void Messages::paintEvent(QPaintEvent *e) {
	if (width() <= st::msgMinWidth) {
		return;
	}
	auto p = QPainter(this);
	p.translate(0, st::msgMargin.bottom());
	auto context = _theme->preparePaintContext(
		_style.get(),
		rect(),
		rect(),
		e->rect(),
		false);
	for (const auto &entry : _entries) {
		context.outbg = entry.view->hasOutLayout();
		entry.view->draw(p, context);
		const auto height = entry.view->height();
		p.translate(0, height);
		context.translate(0, -height);
	}
}

std::pair<Element*, QPoint> Messages::find(QPoint point) const {
	point.setY(point.y() - st::msgMargin.bottom());
	for (const auto &entry : _entries) {
		const auto height = entry.view->height();
		if (point.y() < height) {
			return { entry.view.get(), point };
		}
		point.setY(point.y() - height);
	}
	return {};
}

void Messages::mousePressEvent(QMouseEvent *e) {
	const auto [view, point] = find(e->pos());
	if (e->button() != Qt::LeftButton
		|| !view
		|| !_sound.press(view, point)) {
		e->ignore();
	}
}

void Messages::mouseMoveEvent(QMouseEvent *e) {
	const auto [view, point] = find(e->pos());
	const auto over = view && PreviewSound::Over(view, point);
	setCursor(over ? style::cur_pointer : style::cur_default);
	if (view) {
		_sound.move(view, point);
	}
	e->ignore();
}

void Messages::mouseReleaseEvent(QMouseEvent *e) {
	const auto [view, point] = find(e->pos());
	_sound.release(view, point);
}

class Row final : public Ui::Menu::ItemBase {
public:
	Row(
		not_null<Ui::Menu::Menu*> parent,
		const style::Menu &st,
		not_null<History*> to,
		const MessageIdsList &ids,
		const TextWithTags &comment);

	bool isEnabled() const override {
		return false; // it is only looked at and scrolled
	}
	void show(Data::ForwardOptions options);

private:
	int contentHeight() const override {
		return _height;
	}
	void place();

	const std::unique_ptr<Ui::ChatTheme> _theme;
	const not_null<Ui::RpWidget*> _back;
	const not_null<Ui::ScrollArea*> _scroll;
	const not_null<Ui::RpWidget*> _frame;
	Messages *_messages = nullptr;
	int _height = 0;

};

Row::Row(
	not_null<Ui::Menu::Menu*> parent,
	const style::Menu &st,
	not_null<History*> to,
	const MessageIdsList &ids,
	const TextWithTags &comment)
: ItemBase(parent, st)
, _theme(Window::Theme::DefaultChatThemeOn(lifetime()))
, _back(Ui::CreateChild<Ui::RpWidget>(this))
, _scroll(Ui::CreateChild<Ui::ScrollArea>(this, st::boxScroll))
, _frame(Ui::CreateChild<Ui::RpWidget>(this)) {
	_messages = _scroll->setOwnedWidget(
		object_ptr<Messages>(_scroll, to, ids, comment)).data();
	_messages->show(Data::ForwardOptions::PreserveInfo);

	const auto width = st.widthMax;
	const auto skip = style::ConvertScale(kSkip);
	const auto screen = parent->screen();
	const auto most = std::min(
		style::ConvertScale(kMost),
		screen ? (screen->availableGeometry().height() * 2 / 5) : kMost);
	_messages->resizeToWidth(width - 2 * skip);
	_height = std::min(_messages->height(), most) + 2 * skip;

	_back->setAttribute(Qt::WA_TransparentForMouseEvents);
	_back->paintRequest() | rpl::on_next([=](QRect clip) {
		auto p = QPainter(_back);
		p.setClipRect(clip);
		Window::SectionWidget::PaintBackground(
			p,
			_theme.get(),
			_back->size(),
			clip);
	}, _back->lifetime());

	_frame->setAttribute(Qt::WA_TransparentForMouseEvents);
	_frame->paintRequest() | rpl::on_next([=, bg = st.itemBg] {
		auto p = QPainter(_frame);
		auto hq = PainterHighQualityEnabler(p);
		auto path = QPainterPath();
		path.addRect(_frame->rect());
		auto inner = QPainterPath();
		const auto radius = style::ConvertScale(kRadius);
		inner.addRoundedRect(
			_frame->rect().marginsRemoved({ skip, skip, skip, skip }),
			radius,
			radius);
		p.fillPath(path.subtracted(inner), bg->b);
	}, _frame->lifetime());

	sizeValue() | rpl::on_next([=] { place(); }, lifetime());
	setMinWidth(width);
	fitToMenuWidth();
	resize(width, _height);
}

void Row::place() {
	const auto skip = style::ConvertScale(kSkip);
	const auto inner = rect().marginsRemoved({ skip, skip, skip, skip });
	if (inner.isEmpty()) {
		return;
	}
	_back->setGeometry(inner);
	_messages->resizeToWidth(inner.width());
	// Without the caption it is lower: then it stays in the middle.
	const auto height = std::min(_messages->height(), inner.height());
	_scroll->setGeometry(
		inner.x(),
		inner.y() + (inner.height() - height) / 2,
		inner.width(),
		height);
	_frame->setGeometry(rect());
	_frame->raise();
}

void Row::show(Data::ForwardOptions options) {
	_messages->show(options);
	place();
}

[[nodiscard]] Data::ForwardOptions Resolve(Ui::ForwardOptions options) {
	return (options.captionsCount && options.dropCaptions)
		? Data::ForwardOptions::NoNamesAndCaptions
		: options.dropNames
		? Data::ForwardOptions::NoSenderNames
		: Data::ForwardOptions::PreserveInfo;
}

} // namespace

std::shared_ptr<DocumentClickHandler> PreviewSound::Find(
		not_null<Element*> view,
		QPoint point) {
	auto request = HistoryView::StateRequest();
	request.flags = Ui::Text::StateRequest::Flag::LookupLink;
	const auto state = view->textState(point, request);
	auto link = std::dynamic_pointer_cast<DocumentClickHandler>(state.link);
	if (!link
		|| (!dynamic_cast<DocumentOpenClickHandler*>(link.get())
			&& !dynamic_cast<VoiceSeekClickHandler*>(link.get()))) {
		return nullptr;
	}
	const auto document = link->document();
	return (document->isVoiceMessage()
		|| document->isAudioFile()
		|| document->isVideoMessage())
		? link
		: nullptr;
}

bool PreviewSound::Over(not_null<Element*> view, QPoint point) {
	return Find(view, point) != nullptr;
}

bool PreviewSound::press(not_null<Element*> view, QPoint point) {
	forget();
	_link = Find(view, point);
	if (!_link) {
		return false;
	}
	_view = view;
	_view->clickHandlerPressedChanged(_link, true);
	return true;
}

void PreviewSound::move(not_null<Element*> view, QPoint point) {
	if (_link && _view == view) {
		_view->updatePressed(point);
	}
}

void PreviewSound::release(Element *view, QPoint point) {
	const auto was = base::take(_view);
	const auto link = base::take(_link);
	if (!was || !link) {
		return;
	}
	const auto same = (was == view) && (Find(was, point) == link);
	was->clickHandlerPressedChanged(link, false);
	if (same && !dynamic_cast<VoiceSeekClickHandler*>(link.get())) {
		::Media::Player::instance()->playPause(
			AudioMsgId(link->document(), link->context()));
	}
}

void PreviewSound::forget() {
	_view = nullptr;
	_link = nullptr;
}

void PreviewSound::Stop(not_null<const HistoryItem*> item) {
	const auto player = ::Media::Player::instance();
	for (const auto type : {
		AudioMsgId::Type::Voice,
		AudioMsgId::Type::Song,
	}) {
		const auto now = player->current(type);
		if (now.audio() && now.contextId() == item->fullId()) {
			player->stop(type, true);
		}
	}
}

Fn<void(Ui::ForwardOptions)> AddForwardPreview(
		not_null<Ui::PopupMenu*> menu,
		not_null<History*> to,
		const MessageIdsList &ids,
		const TextWithTags &comment,
		Ui::ForwardOptions options) {
	if (to->owner().idsToItems(ids).empty()) {
		return [](Ui::ForwardOptions) {};
	}
	if (to->peer->isSelf()) {
		// Saved Messages never show "Forwarded from", any other chat does.
		to = to->owner().history(PeerData::kServiceNotificationsId);
	}
	auto row = base::make_unique_q<Row>(
		menu->menu(),
		st::popupMenuWithIcons.menu,
		to,
		ids,
		comment);
	const auto raw = row.get();
	raw->show(Resolve(options));
	menu->addAction(std::move(row));
	return [=](Ui::ForwardOptions now) { raw->show(Resolve(now)); };
}

} // namespace Lux
