// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_drawer.h"

#include "ayu/ayu_settings.h"
#include "ayu/features/lux/lux_text.h"
#include "ayu/ui/settings/settings_appearance.h"
#include "base/unique_qptr.h"
#include "lang_auto.h"
#include "settings/settings_common.h"
#include "ui/painter.h"
#include "ui/ui_utility.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/popup_menu.h"
#include "ui/wrap/slide_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/wrap/vertical_layout_reorder.h"
#include "window/window_session_controller.h"

#include "styles/style_ayu_icons.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "styles/style_wallet.h"
#include "styles/style_widgets.h"

namespace Lux {
namespace {

const auto kLine = u"line"_q;

struct DrawerItem {
	QString key;
	const style::icon *icon = nullptr;
	Fn<rpl::producer<QString>()> title;

	// The settings are always in the menu.
	bool (AyuSettings::*shown)() const = nullptr;
	void (AyuSettings::*setShown)(bool) = nullptr;
};

// In the order they have from the beginning.
[[nodiscard]] const std::vector<DrawerItem> &Items() {
	static const auto result = std::vector<DrawerItem>{
		{
			.key = u"profile"_q,
			.icon = &st::menuIconProfile,
			.title = [] { return tr::lng_menu_my_profile(); },
			.shown = &AyuSettings::showMyProfileInDrawer,
			.setShown = &AyuSettings::setShowMyProfileInDrawer,
		},
		{
			.key = u"bots"_q,
			.icon = &st::menuIconBot,
			.title = [] { return tr::lng_filters_type_bots(); },
			.shown = &AyuSettings::showBotsInDrawer,
			.setShown = &AyuSettings::setShowBotsInDrawer,
		},
		{
			.key = kLine,
			.title = [] { return TextValue("Line", "Линия"); },
		},
		{
			.key = u"group"_q,
			.icon = &st::menuIconGroups,
			.title = [] { return tr::lng_create_group_title(); },
			.shown = &AyuSettings::showNewGroupInDrawer,
			.setShown = &AyuSettings::setShowNewGroupInDrawer,
		},
		{
			.key = u"channel"_q,
			.icon = &st::menuIconChannel,
			.title = [] { return tr::lng_create_channel_title(); },
			.shown = &AyuSettings::showNewChannelInDrawer,
			.setShown = &AyuSettings::setShowNewChannelInDrawer,
		},
		{
			.key = u"contacts"_q,
			.icon = &st::menuIconUserShow,
			.title = [] { return tr::lng_menu_contacts(); },
			.shown = &AyuSettings::showContactsInDrawer,
			.setShown = &AyuSettings::setShowContactsInDrawer,
		},
		{
			.key = u"calls"_q,
			.icon = &st::menuIconPhone,
			.title = [] { return tr::lng_menu_calls(); },
			.shown = &AyuSettings::showCallsInDrawer,
			.setShown = &AyuSettings::setShowCallsInDrawer,
		},
		{
			.key = u"saved"_q,
			.icon = &st::menuIconSavedMessages,
			.title = [] { return tr::lng_saved_messages(); },
			.shown = &AyuSettings::showSavedMessagesInDrawer,
			.setShown = &AyuSettings::setShowSavedMessagesInDrawer,
		},
		{
			.key = u"readLocal"_q,
			.icon = &st::ayuLReadMenuIcon,
			.title = [] { return tr::ayu_LReadMessages(); },
			.shown = &AyuSettings::showLReadToggleInDrawer,
			.setShown = &AyuSettings::setShowLReadToggleInDrawer,
		},
		{
			.key = u"readServer"_q,
			.icon = &st::ayuSReadMenuIcon,
			.title = [] { return tr::ayu_SReadMessages(); },
			.shown = &AyuSettings::showSReadToggleInDrawer,
			.setShown = &AyuSettings::setShowSReadToggleInDrawer,
		},
		{
			.key = u"wallet"_q,
			.icon = &st::walletMenuIcon,
			.title = [] { return tr::lng_wallet_menu(); },
			.shown = &AyuSettings::showMoneyInDrawer,
			.setShown = &AyuSettings::setShowMoneyInDrawer,
		},
		{
			.key = u"news"_q,
			.icon = &st::menuIconNews,
			.title = [] { return tr::lng_menu_news(); },
			.shown = &AyuSettings::showNewsInDrawer,
			.setShown = &AyuSettings::setShowNewsInDrawer,
		},
		{
			.key = u"settings"_q,
			.icon = &st::menuIconSettings,
			.title = [] { return tr::lng_menu_settings(); },
		},
		{
			.key = u"night"_q,
			.icon = &st::menuIconNightMode,
			.title = [] { return tr::lng_menu_night_mode(); },
			.shown = &AyuSettings::showNightModeToggleInDrawer,
			.setShown = &AyuSettings::setShowNightModeToggleInDrawer,
		},
		{
			.key = u"ghost"_q,
			.icon = &st::ayuGhostIcon,
			.title = [] { return tr::ayu_GhostModeToggle(); },
			.shown = &AyuSettings::showGhostToggleInDrawer,
			.setShown = &AyuSettings::setShowGhostToggleInDrawer,
		},
		{
			.key = u"streamer"_q,
			.icon = &st::ayuStreamerModeMenuIcon,
			.title = [] { return tr::ayu_StreamerModeToggle(); },
			.shown = &AyuSettings::showStreamerToggleInDrawer,
			.setShown = &AyuSettings::setShowStreamerToggleInDrawer,
		},
	};
	return result;
}

[[nodiscard]] const DrawerItem *FindItem(const QString &key) {
	const auto i = ranges::find(Items(), key, &DrawerItem::key);
	return (i != end(Items())) ? &*i : nullptr;
}

[[nodiscard]] QStringList SavedOrder() {
	return AyuSettings::getInstance().luxDrawerOrder().split(
		',',
		Qt::SkipEmptyParts);
}

// Every item once. What the saved order doesn't know stands behind the item
// it stood behind in the beginning.
[[nodiscard]] QStringList Order() {
	auto result = QStringList();
	for (const auto &key : SavedOrder()) {
		if (FindItem(key) && !result.contains(key)) {
			result.push_back(key);
		}
	}
	auto previous = -1;
	for (const auto &item : Items()) {
		const auto place = int(result.indexOf(item.key));
		if (place >= 0) {
			previous = place;
		} else {
			result.insert(++previous, item.key);
		}
	}
	return result;
}

void SaveOrder(QStringList order, bool line) {
	auto initial = QStringList();
	for (const auto &item : Items()) {
		initial.push_back(item.key);
	}
	if (!line) {
		order.removeAll(kLine);
	}
	AyuSettings::getInstance().setLuxDrawerOrder((order == initial)
		? QString()
		: order.join(','));
}

[[nodiscard]] int IndexOf(
		not_null<Ui::VerticalLayout*> layout,
		not_null<Ui::RpWidget*> widget) {
	for (auto i = 0, count = layout->count(); i != count; ++i) {
		if (layout->widgetAt(i) == widget) {
			return i;
		}
	}
	return -1;
}

class DrawerEditor final : public Ui::VerticalLayout {
public:
	DrawerEditor(QWidget *parent, base::flat_set<QString> unavailable);

private:
	struct Row {
		not_null<const DrawerItem*> item;
		not_null<Ui::RpWidget*> widget;
	};

	void addRow(not_null<const DrawerItem*> item);
	void addGrip(not_null<Ui::RpWidget*> row);
	void startDragging();
	void save();
	void reset();

	const base::flat_set<QString> _unavailable;
	Ui::VerticalLayout *_list = nullptr;
	std::vector<Row> _rows;
	rpl::variable<bool> _line = true;
	int _dragging = 0;
	std::unique_ptr<Ui::VerticalLayoutReorder> _reorder;

};

DrawerEditor::DrawerEditor(
	QWidget *parent,
	base::flat_set<QString> unavailable)
: VerticalLayout(parent)
, _unavailable(std::move(unavailable))
, _line(DrawerLineShown(true)) {
	_list = add(object_ptr<Ui::VerticalLayout>(this));
	for (const auto &key : Order()) {
		if (!_unavailable.contains(key)) {
			addRow(FindItem(key));
		}
	}
	startDragging();

	const auto wrap = add(object_ptr<Ui::SlideWrap<Ui::SettingsButton>>(
		this,
		Settings::CreateButtonWithIcon(
			this,
			TextValue("Put in the first order", "Вернуть порядок"),
			st::settingsButtonLight,
			{ &st::menuIconRestore })));
	wrap->toggleOn(
		AyuSettings::getInstance().luxDrawerOrderValue(
		) | rpl::map([](const QString &order) { return !order.isEmpty(); }));
	wrap->finishAnimating();
	wrap->entity()->setClickedCallback([=] { reset(); });
}

void DrawerEditor::addRow(not_null<const DrawerItem*> item) {
	const auto button = Settings::AddButtonWithIcon(
		_list,
		item->title(),
		st::settingsButton,
		{ item->icon });
	_rows.push_back({ item, button });
	addGrip(button);
	if (item->key == kLine) {
		button->toggleOn(_line.value(), true);
	} else if (item->shown) {
		const auto on = button->lifetime().make_state<rpl::variable<bool>>(
			(AyuSettings::getInstance().*item->shown)());
		button->toggleOn(on->value(), true);
		button->setClickedCallback([=] {
			if (!_dragging) {
				*on = !on->current();
				(AyuSettings::getInstance().*item->setShown)(on->current());
			}
		});
		return;
	}
	button->setClickedCallback([=] {
		if (!_dragging && item->key == kLine) {
			_line = !_line.current();
			save();
		}
	});
}

void DrawerEditor::addGrip(not_null<Ui::RpWidget*> row) {
	const auto grip = Ui::CreateChild<Ui::RpWidget>(row.get());
	grip->setAttribute(Qt::WA_TransparentForMouseEvents);
	row->sizeValue(
	) | rpl::on_next([=](QSize size) {
		grip->setGeometry(0, 0, st::settingsButton.iconLeft, size.height());
	}, grip->lifetime());
	grip->paintRequest(
	) | rpl::on_next([=] {
		auto p = QPainter(grip);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(st::windowSubTextFg);
		p.setOpacity(0.55);
		const auto step = style::ConvertScaleExact(4.5);
		const auto radius = style::ConvertScaleExact(1.2);
		const auto center = QRectF(grip->rect()).center();
		for (auto x = 0; x != 2; ++x) {
			for (auto y = 0; y != 3; ++y) {
				p.drawEllipse(
					center + QPointF((x - 0.5) * step, (y - 1) * step),
					radius,
					radius);
			}
		}
	}, grip->lifetime());
	grip->show();
}

void DrawerEditor::startDragging() {
	_reorder = std::make_unique<Ui::VerticalLayoutReorder>(_list);
	_reorder->updates(
	) | rpl::on_next([=](Ui::VerticalLayoutReorder::Single data) {
		using State = Ui::VerticalLayoutReorder::State;
		if (data.state == State::Started) {
			++_dragging;
			return;
		}
		Ui::PostponeCall(this, [=] {
			--_dragging;
		});
		if (data.state == State::Applied) {
			save();
		}
	}, _list->lifetime());
	_reorder->start();
}

void DrawerEditor::save() {
	auto shown = QStringList();
	for (auto i = 0, count = _list->count(); i != count; ++i) {
		const auto widget = _list->widgetAt(i);
		const auto j = ranges::find(_rows, widget, &Row::widget);
		if (j != end(_rows)) {
			shown.push_back(j->item->key);
		}
	}
	// What this account doesn't have keeps its place.
	auto order = Order();
	auto next = 0;
	for (auto &key : order) {
		if (!_unavailable.contains(key) && next < shown.size()) {
			key = shown[next++];
		}
	}
	SaveOrder(std::move(order), _line.current());
}

void DrawerEditor::reset() {
	_reorder->cancel();
	auto place = 0;
	for (const auto &item : Items()) {
		const auto i = ranges::find(
			_rows,
			&item,
			[](const Row &row) { return row.item.get(); });
		if (i == end(_rows)) {
			continue;
		}
		const auto now = IndexOf(_list, i->widget);
		if (now != place) {
			_list->reorderRows(now, place);
		}
		++place;
	}
	_line = true;
	AyuSettings::getInstance().setLuxDrawerOrder(QString());
	_reorder->start();
}

} // namespace

void ArrangeDrawer(
		not_null<Ui::VerticalLayout*> menu,
		int from,
		const std::vector<DrawerRow> &rows) {
	if (SavedOrder().isEmpty()) {
		return;
	}
	auto place = from;
	for (const auto &key : Order()) {
		for (const auto &row : rows) {
			if (row.key != key) {
				continue;
			}
			const auto now = IndexOf(menu, row.widget);
			if (now >= 0 && now != place) {
				menu->reorderRows(now, place);
			}
			++place;
		}
	}
}

bool DrawerLineShown(bool byDefault) {
	const auto saved = SavedOrder();
	return saved.isEmpty() ? byDefault : saved.contains(kLine);
}

void FillDrawerMenu(
		not_null<Ui::PopupMenu*> menu,
		not_null<Window::SessionController*> controller,
		const QString &key,
		not_null<Ui::RpWidget*> row) {
	const auto item = FindItem(key);
	if (item && item->setShown) {
		menu->addAction(
			Text("Remove from the menu", "Убрать из меню"),
			crl::guard(row, [=] {
				(AyuSettings::getInstance().*item->setShown)(false);
				controller->showToast(Text(
					"You can bring it back in the settings of LuxGram.",
					"Вернуть можно в настройках LuxGram."));
				Ui::PostponeCall(row, [=] {
					delete row.get();
				});
			}),
			&st::menuIconFromMainMenu);
	}
	menu->addAction(
		Text("Set up the menu", "Настроить меню"),
		crl::guard(controller, [=] {
			controller->setHighlightControlId(u"ayu/luxDrawer"_q);
			controller->showSettings(Settings::AyuAppearanceId());
		}),
		&st::menuIconCustomize);
}

void SetupDrawerMenu(
		not_null<Window::SessionController*> controller,
		const QString &key,
		not_null<Ui::RpWidget*> row) {
	using Menu = base::unique_qptr<Ui::PopupMenu>;
	const auto menu = row->lifetime().make_state<Menu>();
	row->events(
	) | rpl::filter([](not_null<QEvent*> e) {
		return (e->type() == QEvent::ContextMenu);
	}) | rpl::on_next([=] {
		*menu = base::make_unique_q<Ui::PopupMenu>(
			row,
			st::popupMenuWithIcons);
		FillDrawerMenu(menu->get(), controller, key, row);
		(*menu)->popup(QCursor::pos());
	}, row->lifetime());
}

object_ptr<Ui::RpWidget> CreateDrawerEditor(
		QWidget *parent,
		base::flat_set<QString> unavailable) {
	return object_ptr<DrawerEditor>(parent, std::move(unavailable));
}

} // namespace Lux
