// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_menu.h"

#include "ayu/ayu_settings.h"
#include "ayu/features/lux/lux_text.h"
#include "history/history_item.h"
#include "lang/lang_keys.h"
#include "ui/effects/animations.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "ui/style/style_scene.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/popup_menu.h"
#include "styles/style_ayu_icons.h"
#include "styles/style_chat.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_widgets.h"

namespace Lux {
namespace {

constexpr auto kDuration = crl::time(180);

struct MenuItem {
	const char *key = nullptr;
	const style::icon *icon = nullptr;
	const char *en = nullptr; // If it is not called like the first phrase.
	const char *ru = nullptr;
	std::vector<tr::phrase<>> phrases;

	// Some items have a setting of their own.
	ContextMenuVisibility (AyuSettings::*visibility)() const = nullptr;
	void (AyuSettings::*setVisibility)(ContextMenuVisibility) = nullptr;
};

[[nodiscard]] const std::vector<MenuItem> &Items() {
	static const auto result = std::vector<MenuItem>{
		{
			.key = "menuReply",
			.icon = &st::menuIconReply,
			.phrases = {
				tr::lng_context_reply_msg,
				tr::lng_context_quote_and_reply,
			},
		},
		{
			.key = "menuThread",
			.icon = &st::menuIconViewReplies,
			.en = "View Replies",
			.ru = "Посмотреть ответы",
			.phrases = { tr::lng_replies_view_topic },
		},
		{
			.key = "menuEdit",
			.icon = &st::menuIconEdit,
			.phrases = { tr::lng_context_edit_msg },
		},
		{
			.key = "menuPin",
			.icon = &st::menuIconPin,
			.phrases = { tr::lng_context_pin_msg, tr::lng_context_unpin_msg },
		},
		{
			.key = "menuHistory",
			.icon = &st::ayuEditsHistoryIcon,
			.phrases = { tr::ayu_EditsHistoryMenuText },
		},
		{
			.icon = &st::menuIconClear,
			.phrases = { tr::ayu_ContextHideMessage },
			.visibility = &AyuSettings::showHideMessageInContextMenu,
			.setVisibility = &AyuSettings::setShowHideMessageInContextMenu,
		},
		{
			.icon = &st::menuIconTTL,
			.phrases = { tr::ayu_UserMessagesMenuText },
			.visibility = &AyuSettings::showUserMessagesInContextMenu,
			.setVisibility = &AyuSettings::setShowUserMessagesInContextMenu,
		},
		{
			.icon = &st::ayuRepeatMenuIcon,
			.phrases = { tr::ayu_RepeatMessage },
			.visibility = &AyuSettings::showRepeatMessageInContextMenu,
			.setVisibility = &AyuSettings::setShowRepeatMessageInContextMenu,
		},
		{
			.icon = &st::menuIconInfo,
			.phrases = { tr::ayu_MessageDetailsPC },
			.visibility = &AyuSettings::showMessageDetailsInContextMenu,
			.setVisibility = &AyuSettings::setShowMessageDetailsInContextMenu,
		},
		{
			.key = "menuCopy",
			.icon = &st::menuIconCopy,
			.phrases = { tr::lng_context_copy_text },
		},
		{
			.key = "menuCopyPhoto",
			.icon = &st::menuIconCopy,
			.phrases = { tr::lng_context_copy_image },
		},
		{
			.key = "menuTranslate",
			.icon = &st::menuIconTranslate,
			.phrases = { tr::lng_context_translate },
		},
		{
			.key = "menuSave",
			.icon = &st::menuIconDownload,
			.phrases = {
				tr::lng_context_save_file,
				tr::lng_context_save_image,
				tr::lng_context_save_video,
				tr::lng_context_save_audio_file,
				tr::lng_context_save_audio,
				tr::lng_context_save_music_to,
				tr::lng_context_save_gif,
			},
		},
		{
			.key = "menuShow",
			.icon = &st::menuIconShowInFolder,
			.phrases = {
				tr::lng_context_show_in_folder,
				tr::lng_context_show_in_finder,
			},
		},
		{
			.key = "menuStickers",
			.icon = &st::menuIconStickers,
			.phrases = {
				tr::lng_context_pack_info,
				tr::lng_context_pack_add,
				tr::lng_faved_stickers_add,
				tr::lng_faved_stickers_remove,
			},
		},
		{
			.key = "menuCopyLink",
			.icon = &st::menuIconLink,
			.phrases = {
				tr::lng_context_copy_message_link,
				tr::lng_context_copy_post_link,
			},
		},
		{
			.key = "menuForward",
			.icon = &st::menuIconForward,
			.phrases = { tr::lng_context_forward_msg },
		},
		{
			.key = "menuDelete",
			.icon = &st::menuIconDelete,
			.phrases = { tr::lng_context_delete_msg },
		},
		{
			.key = "menuReport",
			.icon = &st::menuIconReport,
			.phrases = { tr::lng_context_report_msg },
		},
		{
			.key = "menuSelect",
			.icon = &st::menuIconSelect,
			.phrases = { tr::lng_context_select_msg },
		},
		{
			.key = "menuReadUntil",
			.icon = &st::menuIconShowInChat,
			.phrases = { tr::ayu_ReadUntilMenuText },
		},
		{
			.icon = &st::menuIconAddToFolder,
			.phrases = { tr::ayu_RegexFilterQuickAdd },
			.visibility = &AyuSettings::showAddFilterInContextMenu,
			.setVisibility = &AyuSettings::setShowAddFilterInContextMenu,
		},
	};
	return result;
}

[[nodiscard]] QStringList HiddenKeys() {
	return AyuSettings::getInstance().luxMenuHidden().split(
		',',
		Qt::SkipEmptyParts);
}

[[nodiscard]] bool Shown(const MenuItem &item) {
	const auto &settings = AyuSettings::getInstance();
	return item.visibility
		? ((settings.*item.visibility)() == ContextMenuVisibility::Visible)
		: !HiddenKeys().contains(QString::fromLatin1(item.key));
}

void SetShown(const MenuItem &item, bool shown) {
	auto &settings = AyuSettings::getInstance();
	if (item.setVisibility) {
		(settings.*item.setVisibility)(shown
			? ContextMenuVisibility::Visible
			: ContextMenuVisibility::Hidden);
		return;
	}
	const auto key = QString::fromLatin1(item.key);
	auto hidden = HiddenKeys();
	hidden.removeAll(key);
	if (!shown) {
		hidden.push_back(key);
	}
	settings.setLuxMenuHidden(hidden.join(','));
}

[[nodiscard]] QString Name(const MenuItem &item) {
	return item.en
		? Text(item.en, item.ru)
		: item.phrases.front()(tr::now);
}

[[nodiscard]] int Px(float64 value) {
	return style::ConvertScale(value);
}

class MenuEditor final : public Ui::RpWidget {
public:
	explicit MenuEditor(QWidget *parent);

protected:
	int resizeGetHeight(int newWidth) override;
	void paintEvent(QPaintEvent *e) override;

private:
	struct Row {
		not_null<const MenuItem*> item;
		not_null<Ui::Checkbox*> check;
		Ui::Animations::Simple shown;
		bool on = false;
	};

	[[nodiscard]] QRect picture() const;

	std::vector<Row> _rows;

};

MenuEditor::MenuEditor(QWidget *parent) : RpWidget(parent) {
	_rows.reserve(Items().size());
	for (const auto &item : Items()) {
		const auto on = Shown(item);
		const auto check = Ui::CreateChild<Ui::Checkbox>(
			this,
			Name(item),
			on,
			st::defaultBoxCheckbox);
		const auto index = int(_rows.size());
		_rows.push_back({ .item = &item, .check = check, .on = on });
		check->checkedChanges() | rpl::on_next([=](bool on) {
			auto &row = _rows[index];
			row.on = on;
			row.shown.start(
				[=] { update(picture()); },
				on ? 0. : 1.,
				on ? 1. : 0.,
				kDuration,
				anim::easeOutCubic);
			SetShown(*row.item, on);
		}, check->lifetime());
	}
}

QRect MenuEditor::picture() const {
	const auto left = width() / 2 + Px(6);
	return QRect(left, 0, width() - left - Px(18), height());
}

int MenuEditor::resizeGetHeight(int newWidth) {
	const auto skip = Px(22);
	const auto line = Px(31);
	auto top = Px(6);
	for (const auto &row : _rows) {
		row.check->resizeToNaturalWidth(newWidth / 2 - skip);
		row.check->moveToLeft(
			skip,
			top + (line - row.check->height()) / 2,
			newWidth);
		top += line;
	}
	return top + Px(6);
}

void MenuEditor::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);
	const auto outer = QRectF(picture());
	const auto edge = Px(10);

	auto clip = QPainterPath();
	clip.addRoundedRect(outer, Px(12), Px(12));
	p.setClipPath(clip);
	style::PinScene(p);
	p.fillRect(outer, st::windowBgOver);

	const auto &font = st::defaultTextStyle.font;
	const auto message = Text("To the sea?", "На море?");
	const auto bubble = QRectF(
		outer.right() - edge - font->width(message) - Px(24),
		outer.top() + edge,
		font->width(message) + Px(24),
		Px(34));
	p.setPen(Qt::NoPen);
	p.setBrush(st::msgOutBg);
	p.drawRoundedRect(bubble, Px(14), Px(14));
	p.setPen(st::historyTextOutFg);
	p.setFont(font);
	p.drawText(bubble, message, style::al_center);

	auto lines = 0.;
	for (auto &row : _rows) {
		lines += row.shown.value(row.on ? 1. : 0.);
	}
	const auto top = bubble.bottom() + Px(8);
	const auto padding = Px(6);
	const auto line = std::min(
		float64(Px(28)),
		(outer.bottom() - edge - top - 2 * padding) / _rows.size());
	if (lines < 0.01) {
		p.setPen(st::windowSubTextFg);
		p.drawText(
			QRectF(outer.left() + edge, top, outer.width() - 2 * edge, Px(80)),
			Text("The menu will not open", "Меню не откроется"),
			QTextOption(style::al_center));
		return;
	}
	const auto menu = QRectF(
		outer.left() + edge,
		top,
		outer.width() - 2 * edge,
		2 * padding + lines * line);
	const auto radius = Px(10);
	p.setPen(Qt::NoPen);
	for (auto i = 4; i != 0; --i) {
		p.setBrush(QColor(0, 0, 0, 10));
		p.drawRoundedRect(
			menu.adjusted(-i, -i + 1, i, i + 1),
			radius + i,
			radius + i);
	}
	p.setBrush(st::menuBg);
	p.drawRoundedRect(menu, radius, radius);
	style::PaintSceneRim(p, menu, radius);

	auto inside = QPainterPath();
	inside.addRoundedRect(menu, radius, radius);
	p.setClipPath(clip.intersected(inside));
	const auto &style = st::popupMenuWithIcons.menu;
	const auto textLeft = Px(38);
	auto y = menu.top() + padding;
	for (auto &row : _rows) {
		const auto shown = row.shown.value(row.on ? 1. : 0.);
		if (shown < 0.01) {
			continue;
		}
		const auto height = line * shown;
		p.setOpacity(shown);
		const auto &icon = *row.item->icon;
		const auto factor = std::min(1., (line - 2.) / icon.height());
		p.save();
		p.translate(menu.left() + Px(20), y + height / 2.);
		p.scale(factor, factor);
		icon.paint(p, -icon.width() / 2, -icon.height() / 2, width());
		p.restore();
		p.setPen(style.itemFg);
		const auto room = int(menu.width()) - textLeft - Px(8);
		p.drawText(
			QRectF(menu.left() + textLeft, y, room, height),
			font->elided(Name(*row.item), room),
			QTextOption(style::al_left));
		y += height;
	}
}

} // namespace

void HideMenuItems(not_null<Ui::PopupMenu*> menu, HistoryItem *item) {
	if (!item
		|| item->isSending()
		|| item->hasFailed()
		|| item->isSponsored()) {
		return;
	}
	const auto hidden = HiddenKeys();
	if (hidden.isEmpty()) {
		return;
	}
	auto names = base::flat_set<QString>();
	const auto add = [&](const QString &name) {
		names.emplace(name);
		names.emplace(Ui::Text::FixAmpersandInAction(name));
	};
	for (const auto &one : Items()) {
		if (!one.key || !hidden.contains(QString::fromLatin1(one.key))) {
			continue;
		}
		for (const auto &phrase : one.phrases) {
			add(phrase(tr::now));
		}
		if (!strcmp(one.key, "menuThread") && item->repliesCount() > 0) {
			add(tr::lng_replies_view(
				tr::now,
				lt_count,
				item->repliesCount()));
		}
	}
	auto removed = false;
	for (auto i = int(menu->items().size()); i != 0;) {
		const auto &action = menu->items()[--i];
		if (!action->isSeparator() && names.contains(action->text())) {
			menu->removeAction(i);
			removed = true;
		}
	}
	if (!removed) {
		return;
	}
	auto separated = true;
	for (auto i = 0; i != int(menu->items().size());) {
		const auto separator = menu->items()[i]->isSeparator();
		if (separator && separated) {
			menu->removeAction(i);
		} else {
			separated = separator;
			++i;
		}
	}
	if (!menu->empty() && menu->items().back()->isSeparator()) {
		menu->removeAction(int(menu->items().size()) - 1);
	}
}

object_ptr<Ui::RpWidget> CreateMenuEditor(QWidget *parent) {
	return object_ptr<MenuEditor>(parent);
}

} // namespace Lux
