// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/settings/settings_chats.h"

#include "lang_auto.h"
#include "ayu/features/lux/lux_mark.h"
#include "ayu/features/lux/lux_menu.h"
#include "ayu/features/lux/lux_seek.h"
#include "ayu/features/lux/lux_text.h"
#include "ayu/features/lux/lux_voice_button.h"
#include "ayu/ui/boxes/edit_mark_box.h"
#include "ayu/ui/components/message_preview.h"
#include "ayu/ui/settings/ayu_builder.h"
#include "ayu/ui/settings/settings_ayu_utils.h"
#include "ayu/ui/settings/settings_main.h"
#include "ayu/ayu_settings.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"

#include "styles/style_ayu_icons.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

#include <memory>

namespace Settings {

using namespace Builder;
using namespace AyuBuilder;

namespace {

constexpr auto kMinStickerSize = 40;
constexpr auto kMaxStickerSize = 160;
constexpr auto kStickerSizeStep = 5;

struct PreviewState {
	MessagePreview *widget = nullptr;
};

using ContextMenuSetter = void (AyuSettings::*)(ContextMenuVisibility);

[[nodiscard]] Fn<void(int)> SetContextMenuVisibility(
		ContextMenuSetter setter) {
	return [=](int index) {
		(AyuSettings::getInstance().*setter)(
			static_cast<ContextMenuVisibility>(index));
	};
}

void BuildStickersAndEmoji(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	builder.addSubsectionTitle(tr::lng_settings_stickers_emoji());

	ayu.addSettingToggle({
		.id = u"ayu/showOnlyAddedEmojisAndStickers"_q,
		.title = tr::ayu_ShowOnlyAddedEmojisAndStickers(),
		.getter = &AyuSettings::showOnlyAddedEmojisAndStickers,
		.setter = &AyuSettings::setShowOnlyAddedEmojisAndStickers,
	});

	ayu.addSettingToggle({
		.id = u"ayu/unlimitedRecentStickers"_q,
		.altIds = { u"ayu/recentStickersCount"_q },
		.title = tr::ayu_SettingsUnlimitedRecentStickers(),
		.getter = &AyuSettings::unlimitedRecentStickers,
		.setter = &AyuSettings::setUnlimitedRecentStickers,
	});

	ayu.addSettingToggle({
		.id = u"ayu/luxHideStickerTime"_q,
		.title = Lux::TextValue(
			"Hide time on stickers",
			"Скрыть время на стикерах"),
		.getter = &AyuSettings::luxHideStickerTime,
		.setter = &AyuSettings::setLuxHideStickerTime,
	});

	ayu.addCollapsibleToggle({
		.id = u"ayu/hideReactions"_q,
		.title = tr::ayu_HideReactions(),
		.checkboxes = {
			NestedEntry{
				tr::ayu_HideReactionsInChannels(tr::now),
				[] { return !AyuSettings::getInstance().showChannelReactions(); },
				[](bool v) { AyuSettings::getInstance().setShowChannelReactions(!v); }
			},
			NestedEntry{
				tr::ayu_HideReactionsInGroups(tr::now),
				[] { return !AyuSettings::getInstance().showGroupReactions(); },
				[](bool v) { AyuSettings::getInstance().setShowGroupReactions(!v); }
			},
			NestedEntry{
				tr::ayu_HideReactionsInPrivateChats(tr::now),
				[] { return !AyuSettings::getInstance().showPrivateChatReactions(); },
				[](bool v) { AyuSettings::getInstance().setShowPrivateChatReactions(!v); }
			}
		},
		.toggledWhenAll = false,
	});

	builder.addSkip();
	ayu.addSlider({
		.id = u"ayu/luxStickerSize"_q,
		.title = Lux::TextValue("Sticker size", "Размер стикеров"),
		.steps = (kMaxStickerSize - kMinStickerSize) / kStickerSizeStep + 1,
		.current = (AyuSettings::getInstance().luxStickerSize()
			- kMinStickerSize) / kStickerSizeStep,
		.onChanged = nullptr,
		.onFinalChanged = [](int index) {
			AyuSettings::getInstance().setLuxStickerSize(
				kMinStickerSize + index * kStickerSizeStep);
		},
		.formatLabel = [](int index) {
			return QString::number(kMinStickerSize + index * kStickerSizeStep)
				+ '%';
		},
	});

	ayu.addSectionDivider();
}

void BuildGroupsAndChannels(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	const auto settings = &AyuSettings::getInstance();

	builder.addSubsectionTitle(tr::lng_premium_double_limits_subtitle_channels());

	static constexpr auto kBottomButtons = std::array{
		ChannelBottomButton::Hidden,
		ChannelBottomButton::AddToNews,
		ChannelBottomButton::MuteUnmute,
		ChannelBottomButton::DiscussWithFallback,
	};
	const auto bottomButton = ranges::find(
		kBottomButtons,
		settings->channelBottomButton());
	ayu.addChooseButton({
		.id = u"ayu/channelBottomButton"_q,
		.altIds = { u"ayu/bottomButton"_q },
		.title = tr::ayu_ChannelBottomButton(),
		.boxTitle = tr::ayu_ChannelBottomButton(),
		.initialSelection = int(bottomButton - kBottomButtons.begin()),
		.options = {
			tr::ayu_ChannelBottomButtonHide(tr::now),
			tr::lng_channel_add_to_news(tr::now),
			tr::ayu_ChannelBottomButtonMute(tr::now),
			tr::ayu_ChannelBottomButtonDiscuss(tr::now),
		},
		.setter = [](int index) {
			AyuSettings::getInstance().setChannelBottomButton(
				kBottomButtons[index]);
		},
	});

	ayu.addSettingToggle({
		.id = u"ayu/quickAdminShortcuts"_q,
		.title = tr::ayu_QuickAdminShortcuts(),
		.getter = &AyuSettings::quickAdminShortcuts,
		.setter = &AyuSettings::setQuickAdminShortcuts,
	});
	ayu.addSettingToggle({
		.id = u"ayu/disableGreetingSticker"_q,
		.title = tr::ayu_DisableGreetingSticker(),
		.getter = &AyuSettings::disableGreetingSticker,
		.setter = &AyuSettings::setDisableGreetingSticker,
	});
	ayu.addSettingToggle({
		.id = u"ayu/autoRunWidgets"_q,
		.title = tr::ayu_AutoRunWidgets(),
		.getter = &AyuSettings::autoRunWidgets,
		.setter = &AyuSettings::setAutoRunWidgets,
	});
	ayu.addSettingToggle({
		.id = u"ayu/luxHideSendAs"_q,
		.title = Lux::TextValue(
			"Hide “Send as”",
			"Скрыть «Отправить как»"),
		.getter = &AyuSettings::luxHideSendAs,
		.setter = &AyuSettings::setLuxHideSendAs,
	});
	ayu.addSettingToggle({
		.id = u"ayu/showMessageShot"_q,
		.title = tr::ayu_SettingsShowMessageShot(),
		.getter = &AyuSettings::showMessageShot,
		.setter = &AyuSettings::setShowMessageShot,
	});

	builder.addSkip();
	builder.addDividerText(tr::ayu_SettingsShowMessageShotDescription());
	builder.addSkip();
}

void BuildMarks(
		SectionBuilder &builder,
		AyuSectionBuilder &ayu,
		std::shared_ptr<PreviewState> previewState) {
	const auto settings = &AyuSettings::getInstance();
	const auto controller = builder.controller();

	builder.addSubsectionTitle(tr::lng_settings_messages());

	builder.add([=](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		auto preview = object_ptr<MessagePreview>(ctx.container, controller);
		previewState->widget = preview.data();
		return {
			.widget = std::move(preview),
			.margin = style::margins(
				0,
				st::defaultVerticalListSkip,
				0,
				st::settingsPrivacySkipTop),
		};
	});

	ayu.addSettingToggle({
		.id = u"ayu/replaceBottomInfoWithIcons"_q,
		.altIds = { u"ayu/replaceEditedWithIcon"_q },
		.title = tr::ayu_ReplaceMarksWithIcons(),
		.getter = &AyuSettings::replaceBottomInfoWithIcons,
		.setter = &AyuSettings::setReplaceBottomInfoWithIcons,
	});

	builder.scope([&] {
		builder.addButton({
			.id = u"ayu/deletedMark"_q,
			.title = tr::ayu_DeletedMarkText(),
			.st = &st::settingsButtonNoIcon,
			.label = AyuSettings::getInstance().deletedMarkValue(),
			.onClick = [=] {
				controller->show(Box<EditMarkBox>(
					tr::ayu_DeletedMarkText(),
					settings->deletedMark(),
					u"🧹"_q,
					[=](const QString &value) {
						AyuSettings::getInstance().setDeletedMark(value);
					}));
			},
		});

		builder.addButton({
			.id = u"ayu/editedMark"_q,
			.title = tr::ayu_EditedMarkText(),
			.st = &st::settingsButtonNoIcon,
			.label = AyuSettings::getInstance().editedMarkValue(),
			.onClick = [=] {
				controller->show(Box<EditMarkBox>(
					tr::ayu_EditedMarkText(),
					settings->editedMark(),
					tr::lng_edited(tr::now),
					[=](const QString &value) {
						AyuSettings::getInstance().setEditedMark(value);
					}));
			},
		});
	}, AyuSettings::getInstance().replaceBottomInfoWithIconsValue()
		| rpl::map([](bool v) { return !v; }));

	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		return { .widget = Lux::CreateMarkColorPicker(ctx.container) };
	}, [] {
		return SearchEntry{
			.id = u"ayu/luxDeletedColor"_q,
			.title = Lux::Text(
				"Color of the deleted mark",
				"Цвет пометки «удалено»"),
		};
	});

	ayu.addSettingToggle({
		.id = u"ayu/removeMessageTail"_q,
		.title = tr::ayu_RemoveMessageTail(),
		.getter = &AyuSettings::removeMessageTail,
		.setter = &AyuSettings::setRemoveMessageTail,
	});
	ayu.addSettingToggle({
		.id = u"ayu/showForwardsCount"_q,
		.title = tr::ayu_ShowForwardsCount(),
		.getter = &AyuSettings::showForwardsCount,
		.setter = &AyuSettings::setShowForwardsCount,
	});

	ayu.addSettingToggle({
		.id = u"ayu/hideFastShare"_q,
		.altIds = { u"ayu/hideShareButton"_q },
		.title = tr::ayu_HideShareButton(),
		.getter = &AyuSettings::hideFastShare,
		.setter = &AyuSettings::setHideFastShare,
	});
	ayu.addSettingToggle({
		.id = u"ayu/simpleQuotesAndReplies"_q,
		.altIds = { u"ayu/disableColorfulReplies"_q, u"ayu/replyElements"_q },
		.title = tr::ayu_SimpleQuotesAndReplies(),
		.getter = &AyuSettings::simpleQuotesAndReplies,
		.setter = &AyuSettings::setSimpleQuotesAndReplies,
	});

	const auto semiTransparent = ayu.addSettingToggle({
		.id = u"ayu/semiTransparentDeletedMessages"_q,
		.altIds = { u"ayu/translucentDeletedMessages"_q },
		.title = tr::ayu_SemiTransparentDeletedMessages(),
		.getter = &AyuSettings::semiTransparentDeletedMessages,
		.setter = &AyuSettings::setSemiTransparentDeletedMessages,
	});
	if (semiTransparent) {
		ayu.addBetaBadge(semiTransparent);
	}

	ayu.addSectionDivider();
}

void BuildWideMessagesMultiplier(
		SectionBuilder &builder,
		AyuSectionBuilder &ayu,
		std::shared_ptr<PreviewState> previewState) {
	const auto settings = &AyuSettings::getInstance();

	constexpr auto kMinSize = 1.00;
	constexpr auto kStep = 0.05;

	const auto valueToIndex = [=](double value) {
		return static_cast<int>(std::round((value - kMinSize) / kStep));
	};

	const auto controller = builder.controller();
	ayu.addSlider({
		.id = u"ayu/messageBubbleRadius"_q,
		.title = tr::ayu_MessageBubbleRadius(),
		.steps = 17,
		.current = settings->messageBubbleRadius(),
		.indexToValue = [](int index) { return index; },
		.onChanged = [=](int index) {
			if (previewState->widget) {
				previewState->widget->setBubbleRadius(index);
			}
		},
		.onFinalChanged = [=](int index) {
			if (previewState->widget) {
				previewState->widget->setBubbleRadius(index);
			}
			AyuSettings::getInstance().setMessageBubbleRadius(index);
			ShowRestartPrompt(controller);
		},
		.formatLabel = [](int index) {
			return QString::number(index);
		},
	});

	ayu.addSectionDivider();

	ayu.addSlider({
		.id = u"ayu/wideMultiplier"_q,
		.title = tr::ayu_SettingsWideMultiplier(),
		.steps = 61, // (4.00 - 1.00) / 0.05 + 1
		.current = valueToIndex(settings->wideMultiplier()),
		.indexToValue = [](int index) { return index; },
		.onChanged = nullptr,
		.onFinalChanged = [=](int index) {
			AyuSettings::getInstance().setWideMultiplier(
				kMinSize + index * kStep);
			ShowRestartPrompt(controller);
		},
		.formatLabel = [=](int index) {
			return QString::number(kMinSize + index * kStep, 'f', 2);
		},
	});

	builder.addSkip();
	builder.addDividerText(tr::ayu_SettingsWideMultiplierDescription());
	builder.addSkip();
}

void BuildContextMenuElements(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	const auto settings = &AyuSettings::getInstance();

	builder.addSubsectionTitle({
		.id = u"ayu/luxMenu"_q,
		.title = Lux::TextValue("Message menu", "Меню сообщения"),
	});
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		return { .widget = Lux::CreateMenuEditor(ctx.container) };
	});
	builder.addSkip();
	builder.addDividerText(Lux::TextValue(
		"Without a tick the item is not in the menu. On the right you see at "
		"once how the menu will look.",
		"Убираешь галочку, и пункт исчезает из меню. Справа сразу видно, как "
		"оно будет выглядеть."));
	builder.addSkip();

	builder.addSubsectionTitle(tr::ayu_ContextMenuElementsHeader());

	const auto options = std::vector{
		tr::ayu_SettingsContextMenuItemHidden(tr::now),
		tr::ayu_SettingsContextMenuItemShown(tr::now),
		tr::ayu_SettingsContextMenuItemExtended(tr::now),
	};

	ayu.addChooseButton({
		.id = u"ayu/showReactionsPanelInContextMenu"_q,
		.title = tr::ayu_SettingsContextMenuReactionsPanel(),
		.boxTitle = tr::ayu_SettingsContextMenuTitle(),
		.initialSelection = static_cast<int>(settings->showReactionsPanelInContextMenu()),
		.options = options,
		.setter = SetContextMenuVisibility(
			&AyuSettings::setShowReactionsPanelInContextMenu),
		.icon = { &st::menuIconReactions },
	});
	ayu.addChooseButton({
		.id = u"ayu/showViewsPanelInContextMenu"_q,
		.title = tr::ayu_SettingsContextMenuViewsPanel(),
		.boxTitle = tr::ayu_SettingsContextMenuTitle(),
		.initialSelection = static_cast<int>(settings->showViewsPanelInContextMenu()),
		.options = options,
		.setter = SetContextMenuVisibility(
			&AyuSettings::setShowViewsPanelInContextMenu),
		.icon = { &st::menuIconShowInChat },
	});

	builder.addSkip();
	builder.addDividerText(tr::ayu_SettingsContextMenuDescription());
	builder.addSkip();
}

void BuildMessageFieldElements(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	builder.addSubsectionTitle(tr::ayu_MessageFieldElementsHeader());

	ayu.addSettingToggle({
		.id = u"ayu/showAttachButtonInMessageField"_q,
		.title = tr::ayu_MessageFieldElementAttach(),
		.getter = &AyuSettings::showAttachButtonInMessageField,
		.setter = &AyuSettings::setShowAttachButtonInMessageField,
		.icon = { &st::messageFieldAttachIcon },
	});
	ayu.addSettingToggle({
		.id = u"ayu/showCommandsButtonInMessageField"_q,
		.title = tr::ayu_MessageFieldElementCommands(),
		.getter = &AyuSettings::showCommandsButtonInMessageField,
		.setter = &AyuSettings::setShowCommandsButtonInMessageField,
		.icon = { &st::messageFieldCommandsIcon },
	});
	ayu.addSettingToggle({
		.id = u"ayu/showAutoDeleteButtonInMessageField"_q,
		.title = tr::ayu_MessageFieldElementTTL(),
		.getter = &AyuSettings::showAutoDeleteButtonInMessageField,
		.setter = &AyuSettings::setShowAutoDeleteButtonInMessageField,
		.icon = { &st::messageFieldTTLIcon },
	});
	ayu.addSettingToggle({
		.id = u"ayu/showEmojiButtonInMessageField"_q,
		.title = tr::ayu_MessageFieldElementEmoji(),
		.getter = &AyuSettings::showEmojiButtonInMessageField,
		.setter = &AyuSettings::setShowEmojiButtonInMessageField,
		.icon = { &st::messageFieldEmojiIcon },
	});
	ayu.addSettingToggle({
		.id = u"ayu/showMicrophoneButtonInMessageField"_q,
		.title = tr::ayu_MessageFieldElementVoice(),
		.getter = &AyuSettings::showMicrophoneButtonInMessageField,
		.setter = &AyuSettings::setShowMicrophoneButtonInMessageField,
		.icon = { &st::messageFieldVoiceIcon },
	});
	ayu.addSettingToggle({
		.id = u"ayu/showGiftButtonInMessageField"_q,
		.title = tr::lng_profile_action_short_gift(),
		.getter = &AyuSettings::showGiftButtonInMessageField,
		.setter = &AyuSettings::setShowGiftButtonInMessageField,
		.icon = { &st::settingsButtonIconGift },
	});
	ayu.addSettingToggle({
		.id = u"ayu/showAiEditorButtonInMessageField"_q,
		.title = tr::lng_ai_compose_title(),
		.getter = &AyuSettings::showAiEditorButtonInMessageField,
		.setter = &AyuSettings::setShowAiEditorButtonInMessageField,
		.icon = { &st::messageFieldCocoonAiIcon },
	});

	ayu.addSectionDivider();
}

void BuildMessageFieldPopups(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	builder.addSubsectionTitle(tr::ayu_MessageFieldPopupsHeader());

	ayu.addSettingToggle({
		.id = u"ayu/showAttachPopup"_q,
		.title = tr::ayu_MessageFieldElementAttach(),
		.getter = &AyuSettings::showAttachPopup,
		.setter = &AyuSettings::setShowAttachPopup,
		.icon = { &st::messageFieldAttachIcon },
	});
	ayu.addSettingToggle({
		.id = u"ayu/showEmojiPopup"_q,
		.title = tr::ayu_MessageFieldElementEmoji(),
		.getter = &AyuSettings::showEmojiPopup,
		.setter = &AyuSettings::setShowEmojiPopup,
		.icon = { &st::messageFieldEmojiIcon },
	});
}

void BuildSending(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	builder.addSkip();
	builder.addDivider();
	builder.addSkip();
	builder.addSubsectionTitle(Lux::TextValue("Sending", "Отправка"));

	ayu.addSettingToggle({
		.id = u"ayu/luxCleanFiles"_q,
		.title = Lux::TextValue(
			"Remove the place and the camera from files",
			"Убирать из файлов место и камеру"),
		.getter = &AyuSettings::luxCleanFiles,
		.setter = &AyuSettings::setLuxCleanFiles,
	});
	ayu.addSettingToggle({
		.id = u"ayu/luxCommaAfterMention"_q,
		.title = Lux::TextValue(
			"Comma after a mention",
			"Запятая после упоминания"),
		.getter = &AyuSettings::luxCommaAfterMention,
		.setter = &AyuSettings::setLuxCommaAfterMention,
	});

	builder.addSkip();
	builder.addDividerText(Lux::TextValue(
		"Photos and videos sent as files keep where, when and with what they "
		"were taken. LuxGram takes this out before sending, the picture itself "
		"stays the same.",
		"В фото и видео, отправленных файлом, записано, где, когда и чем они "
		"сняты. LuxGram убирает это перед отправкой, сама картинка не "
		"меняется."));
	builder.addSkip();
}

void BuildVoice(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	builder.addSubsectionTitle(Lux::TextValue(
		"Voice changer",
		"Подмена голоса"));

	auto voices = std::vector<QString>();
	for (auto i = 0; i != Lux::kVoiceNames; ++i) {
		voices.push_back(Lux::VoiceName(i));
	}
	ayu.addChooseButton({
		.id = u"ayu/luxVoice"_q,
		.title = Lux::TextValue(
			"Voice in voice and video messages",
			"Голос в голосовых и кружках"),
		.boxTitle = Lux::TextValue("Voice", "Голос"),
		.initialSelection = AyuSettings::getInstance().luxVoice(),
		.options = std::move(voices),
		.setter = [](int index) {
			AyuSettings::getInstance().setLuxVoice(index);
		},
	});

	builder.addSkip();
	builder.addDividerText(Lux::TextValue(
		"An artificial voice says your words, your own one isn't in the "
		"message at all, so no program can bring it back. The words, the "
		"accent and the manner of speaking stay: who knows you well may guess "
		"by them. The voice can also be chosen while recording, with the mask "
		"above the lock.",
		"Твои слова произносит искусственный голос, твоего в сообщении нет "
		"совсем, поэтому никакая программа его не вернёт. Слова, акцент и "
		"манера говорить остаются: по ним близкий человек может догадаться. "
		"Голос можно сменить и во время записи, кнопкой с маской над замком."));
	builder.addSkip();
}

void BuildWatching(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	builder.addSubsectionTitle({
		.id = u"ayu/luxWatching"_q,
		.title = Lux::TextValue("Watching videos", "Просмотр видео"),
	});
	const auto &steps = Lux::SeekSteps();
	auto stepNames = std::vector<QString>();
	for (const auto step : steps) {
		stepNames.push_back(Lux::SeekStepName(step));
	}
	ayu.addChooseButton({
		.id = u"ayu/luxSeekSeconds"_q,
		.title = Lux::TextValue(
			"Buttons under a video skip by",
			"Кнопки под видео перематывают на"),
		.boxTitle = Lux::TextValue("Skip by", "Перематывать на"),
		.initialSelection = int(
			ranges::find(steps, Lux::SeekSeconds()) - begin(steps)),
		.options = std::move(stepNames),
		.setter = [](int index) {
			Lux::ChooseSeekSeconds(Lux::SeekSteps()[index]);
		},
	});
	builder.addSkip();
	builder.addDividerText(Lux::TextValue(
		"The same choice opens with a right click on these buttons.",
		"Тот же выбор открывается правым кликом по этим кнопкам."));
	builder.addSkip();
}

void BuildRoundVideo(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	static constexpr auto kSides = std::array{ 240, 320, 400, 480, 560, 640 };
	static constexpr auto kBitrates = std::array{
		0,
		700,
		1000,
		1400,
		2000,
		3000,
		5000,
		8000,
	};
	const auto settings = &AyuSettings::getInstance();
	const auto find = [](const auto &list, int value) {
		const auto i = ranges::find(list, value);
		return (i != end(list)) ? int(i - begin(list)) : 0;
	};

	builder.addSubsectionTitle(Lux::TextValue(
		"Video messages",
		"Видеосообщения"));

	ayu.addSettingToggle({
		.id = u"ayu/luxRoundSquare"_q,
		.title = Lux::TextValue(
			"Square instead of a circle",
			"Квадрат вместо кружка"),
		.getter = &AyuSettings::luxRoundSquare,
		.setter = &AyuSettings::setLuxRoundSquare,
	});
	ayu.addSettingToggle({
		.id = u"ayu/luxRoundInfo"_q,
		.title = Lux::TextValue(
			"Quality and size while recording",
			"Качество и вес во время записи"),
		.getter = &AyuSettings::luxRoundInfo,
		.setter = &AyuSettings::setLuxRoundInfo,
	});
	ayu.addSettingToggle({
		.id = u"ayu/luxRoundExposure"_q,
		.title = Lux::TextValue(
			"Exposure slider while recording",
			"Ползунок яркости во время записи"),
		.getter = &AyuSettings::luxRoundExposure,
		.setter = &AyuSettings::setLuxRoundExposure,
	});
	ayu.addSettingToggle({
		.id = u"ayu/luxRoundZoom"_q,
		.title = Lux::TextValue(
			"Zoom slider while recording",
			"Ползунок зума во время записи"),
		.getter = &AyuSettings::luxRoundZoom,
		.setter = &AyuSettings::setLuxRoundZoom,
	});

	auto sides = std::vector<QString>();
	for (const auto side : kSides) {
		sides.push_back(u"%1p"_q.arg(side));
	}
	ayu.addChooseButton({
		.id = u"ayu/luxRoundSide"_q,
		.title = Lux::TextValue("Resolution", "Разрешение"),
		.boxTitle = Lux::TextValue("Resolution", "Разрешение"),
		.initialSelection = find(kSides, settings->luxRoundSide()),
		.options = std::move(sides),
		.setter = [](int index) {
			AyuSettings::getInstance().setLuxRoundSide(kSides[index]);
		},
	});

	auto bitrates = std::vector<QString>();
	for (const auto bitrate : kBitrates) {
		bitrates.push_back(!bitrate
			? Lux::Text("Automatic", "Автоматически")
			: (QString::number(bitrate / 1000.)
				+ Lux::Text(" Mbps", " Мбит/с")));
	}
	ayu.addChooseButton({
		.id = u"ayu/luxRoundBitrate"_q,
		.title = Lux::TextValue("Bitrate", "Битрейт"),
		.boxTitle = Lux::TextValue("Bitrate", "Битрейт"),
		.initialSelection = find(kBitrates, settings->luxRoundBitrate()),
		.options = std::move(bitrates),
		.setter = [](int index) {
			AyuSettings::getInstance().setLuxRoundBitrate(kBitrates[index]);
		},
	});

	builder.addSkip();
	builder.addDividerText(Lux::TextValue(
		"Telegram takes circles up to 640p and 12 MB, so for them the bitrate "
		"is not more than 1.4 Mbps. A square goes as an ordinary video and has "
		"no such limit. The exposure slider appears if your camera can do it.",
		"Telegram принимает кружки до 640p и 12 МБ, поэтому для них битрейт не "
		"выше 1,4 Мбит/с. Квадрат уходит обычным видео, у него такого предела "
		"нет. Ползунок яркости появится, если твоя камера это умеет."));
	builder.addSkip();
}

const auto kMeta = BuildHelper({
	.id = AyuChats::Id(),
	.parentId = AyuMain::Id(),
	.title = &tr::ayu_CategoryChats,
	.icon = &st::menuIconChatBubble,
}, [](SectionBuilder &builder) {
	auto ayu = AyuSectionBuilder(builder);
	const auto previewState = std::make_shared<PreviewState>();

	builder.addSkip();
	BuildStickersAndEmoji(builder, ayu);
	BuildGroupsAndChannels(builder, ayu);
	BuildMarks(builder, ayu, previewState);
	BuildWideMessagesMultiplier(builder, ayu, previewState);
	BuildContextMenuElements(builder, ayu);
	BuildMessageFieldElements(builder, ayu);
	BuildMessageFieldPopups(builder, ayu);
	BuildSending(builder, ayu);
	BuildVoice(builder, ayu);
	BuildWatching(builder, ayu);
	BuildRoundVideo(builder, ayu);
	builder.addSkip();
});

} // namespace

rpl::producer<QString> AyuChats::title() {
	return tr::ayu_CategoryChats();
}

AyuChats::AyuChats(
		QWidget *parent,
		not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent();
}

void AyuChats::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	build(content, kMeta.build);
	Ui::ResizeFitChild(this, content);
}

Type AyuChatsId() {
	return AyuChats::Id();
}

} // namespace Settings
