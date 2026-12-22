// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/settings/settings_general.h"

#include "lang_auto.h"
#include "apiwrap.h"
#include "ayu/features/lux/lux_badge.h"
#include "ayu/features/lux/lux_text.h"
#include "ayu/ui/settings/ayu_builder.h"
#include "ayu/ui/settings/settings_ayu_utils.h"
#include "ayu/ui/settings/settings_main.h"
#include "ayu/ayu_settings.h"
#include "base/platform/base_platform_info.h"
#include "core/application.h"
#include "data/data_user.h"
#include "lang/lang_text_entity.h"
#include "platform/platform_translate_provider.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "main/main_session.h"
#include "ui/boxes/confirm_box.h"
#include "ui/boxes/single_choice_box.h"
#include "ui/toast/toast.h"
#include "ui/widgets/buttons.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

namespace Settings {

using namespace Builder;
using namespace AyuBuilder;

namespace {

constexpr auto kNativeTranslateAboutDuration = 6 * crl::time(1000);

void BuildTranslator(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	builder.addSubsectionTitle(tr::lng_context_translate());

	const auto settings = &AyuSettings::getInstance();

	const auto options = std::vector{
		std::pair(TranslationProvider::Telegram, u"Telegram"_q),
		std::pair(TranslationProvider::Google, u"Google"_q),
		std::pair(TranslationProvider::Yandex, u"Yandex"_q),
		std::pair(TranslationProvider::Microsoft, u"Microsoft"_q),
	};
	const auto nativeAvailable = Platform::IsTranslateProviderAvailable();
	auto availableOptions = options;
	if (nativeAvailable) {
		availableOptions.push_back(std::pair(
			TranslationProvider::Native,
			[] {
				if constexpr (Platform::IsMac()) {
					return u"macOS"_q;
				} else if constexpr (Platform::IsWindows()) {
					return u"Windows"_q;
				} else {
					return u"Linux"_q;
				}
			}()));
	}
	auto optionLabels = std::vector<QString>();
	optionLabels.reserve(availableOptions.size());
	for (const auto &option : availableOptions) {
		optionLabels.push_back(option.second);
	}

	const auto getIndex = [=](TranslationProvider val) {
		const auto i = ranges::find(
			availableOptions,
			val,
			&std::pair<TranslationProvider, QString>::first);
		return (i != end(availableOptions))
			? int(i - begin(availableOptions))
			: 0;
	};

	auto currentVal = AyuSettings::getInstance().translationProviderValue()
		| rpl::map(getIndex)
		| rpl::map([=](int val) { return availableOptions[val].second; });

	const auto controller = builder.controller();
	const auto button = builder.addButton({
		.id = u"ayu/translationProvider"_q,
		.title = tr::ayu_TranslationProvider(),
		.st = &st::settingsButtonNoIcon,
		.label = std::move(currentVal),
		.onClick = [=] {
			controller->show(Box([=](not_null<Ui::GenericBox*> box) {
				const auto save = [=](int index) {
					const auto option = availableOptions[index].first;
					AyuSettings::getInstance().setTranslationProvider(option);

					if constexpr (Platform::IsMac()) {
						if (option == TranslationProvider::Native) {
							controller->showToast(Ui::Toast::Config{
								.text = tr::lng_translate_settings_use_platform_mac_about(
									tr::now,
									tr::rich),
								.duration = kNativeTranslateAboutDuration,
							});
						}
					}
				};
				SingleChoiceBox(box, {
					.title = tr::ayu_TranslationProvider(),
					.options = optionLabels,
					.initialSelection = getIndex(
						settings->translationProvider()),
					.callback = save,
				});
			}));
		},
	});
	if (button) {
		ayu.addBetaBadge(button);
	}
}

void BuildShowPeerId(SectionBuilder &builder) {
	const auto settings = &AyuSettings::getInstance();

	const auto options = std::vector{
		tr::ayu_SettingsShowID_Hide(tr::now),
		u"Telegram API"_q,
		u"Bot API"_q,
	};

	auto currentVal = AyuSettings::getInstance().showPeerIdValue()
		| rpl::map([=](PeerIdDisplay val) {
			return OptionAt(options, static_cast<int>(val));
		});

	const auto controller = builder.controller();
	builder.addButton({
		.id = u"ayu/showPeerId"_q,
		.altIds = { u"ayu/showIdAndDc"_q },
		.title = tr::ayu_SettingsShowID(),
		.st = &st::settingsButtonNoIcon,
		.label = std::move(currentVal),
		.onClick = [=] {
			controller->show(Box(
				[=](not_null<Ui::GenericBox*> box) {
					const auto save = [=](int index) {
						AyuSettings::getInstance().setShowPeerId(
							static_cast<PeerIdDisplay>(index));
					};
					SingleChoiceBox(box, {
						.title = tr::ayu_SettingsShowID(),
						.options = options,
						.initialSelection = static_cast<int>(settings->showPeerId()),
						.callback = save,
					});
				}));
		},
	});
}

void BuildBadge(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	builder.addSubsectionTitle({
		.id = u"ayu/luxBadge"_q,
		.title = Lux::TextValue("LuxGram sign", "Значок LuxGram"),
	});
	const auto controller = builder.controller();
	const auto session = controller ? &controller->session() : nullptr;
	const auto back = std::make_shared<rpl::event_stream<bool>>();
	const auto mine = builder.addButton({
		.id = u"ayu/luxMyBadge"_q,
		.title = Lux::TextValue(
			"Sign next to my name",
			"Значок возле моего имени"),
		.st = &st::settingsButtonNoIcon,
		.toggled = (session
			? rpl::merge(Lux::BadgeOnValue(session), back->events())
			: (rpl::single(false) | rpl::type_erased)),
	});
	if (mine && session) {
		// The bio of this account is needed for the sign.
		session->api().requestFullPeer(session->user());

		const auto turn = [=](bool on) {
			Lux::TurnBadge(session, on, crl::guard(mine, [=](bool done) {
				if (!done) {
					back->fire(Lux::BadgeOn(session));
					controller->showToast(Lux::Text(
						"Telegram didn't accept the change. Try again a "
						"little later.",
						"Telegram не принял изменение. Попробуй чуть позже."));
				}
			}));
		};
		mine->toggledChanges(
		) | rpl::filter([=](bool on) {
			return (on != Lux::BadgeOn(session));
		}) | rpl::on_next([=](bool on) {
			if (!on) {
				turn(false);
				return;
			}
			controller->show(Ui::MakeConfirmBox({
				.text = Lux::Text(
					"LuxGram adds an invisible mark to your name and bio in "
					"Telegram. Everybody with LuxGram will see that you use "
					"it. The switch takes the mark away again.",
					"LuxGram добавит невидимую метку к твоему имени и разделу "
					"«О себе» в Telegram. Все, у кого есть LuxGram, увидят, "
					"что ты им пользуешься. Выключишь, и метка исчезнет."),
				.confirmed = [=](Fn<void()> close) { turn(true); close(); },
				.cancelled = [=](Fn<void()> close) {
					back->fire(false);
					close();
				},
				.confirmText = Lux::Text("Show", "Показывать"),
				.title = Lux::Text("Show the sign?", "Показывать значок?"),
			}));
		}, mine->lifetime());
	}
	ayu.addSettingToggle({
		.id = u"ayu/luxShowBadges"_q,
		.title = Lux::TextValue(
			"Show who has LuxGram",
			"Показывать, у кого LuxGram"),
		.getter = &AyuSettings::luxShowBadges,
		.setter = &AyuSettings::setLuxShowBadges,
	});
	builder.addSkip();
	builder.addDividerText(Lux::TextValue(
		"The sign works through an invisible mark at the end of the name and "
		"bio, in other apps they look as before. For your contacts it is "
		"found in the bio, after the chat or the profile was opened.",
		"Значок держится на невидимой метке в конце имени и раздела «О себе», "
		"в других приложениях они выглядят как раньше. У твоих контактов он "
		"находится по разделу «О себе», после того как открыт чат или "
		"профиль."));
	builder.addSkip();
}

void BuildQoLToggles(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	const auto settings = &AyuSettings::getInstance();

	BuildTranslator(builder, ayu);
	ayu.addSectionDivider();

	builder.addSubsectionTitle(tr::ayu_CategoryGeneral());

	const auto controller = builder.controller();
	ayu.addToggle({
		.id = u"ayu/disableStories"_q,
		.altIds = { u"ayu/hideStories"_q },
		.title = tr::ayu_DisableStories(),
		.getter = [=] { return settings->disableStories(); },
		.setter = [=](bool enabled) {
			AyuSettings::getInstance().setDisableStories(enabled);
			ShowRestartPrompt(controller);
		},
	});

	ayu.addSettingToggle({
		.id = u"ayu/disableOpenLinkWarning"_q,
		.title = tr::ayu_DisableOpenLinkWarning(),
		.getter = &AyuSettings::disableOpenLinkWarning,
		.setter = &AyuSettings::setDisableOpenLinkWarning,
	});

	ayu.addCollapsibleToggle({
		.id = u"ayu/similarChannels"_q,
		.title = tr::ayu_DisableSimilarChannels(),
		.checkboxes = {
			NestedEntry{
				tr::ayu_CollapseSimilarChannels(tr::now),
				[] { return AyuSettings::getInstance().collapseSimilarChannels(); },
				[](bool v) { AyuSettings::getInstance().setCollapseSimilarChannels(v); }
			},
			NestedEntry{
				tr::ayu_HideSimilarChannelsTab(tr::now),
				[] { return AyuSettings::getInstance().hideSimilarChannels(); },
				[](bool v) { AyuSettings::getInstance().setHideSimilarChannels(v); }
			}
		},
		.toggledWhenAll = true,
	});

	ayu.addSettingToggle({
		.id = u"ayu/disableNotificationsDelay"_q,
		.title = tr::ayu_DisableNotificationsDelay(),
		.getter = &AyuSettings::disableNotificationsDelay,
		.setter = &AyuSettings::setDisableNotificationsDelay,
	});

	ayu.addSettingToggle({
		.id = u"ayu/luxAskBeforeCall"_q,
		.title = Lux::TextValue(
			"Ask before calling",
			"Спрашивать перед звонком"),
		.getter = &AyuSettings::luxAskBeforeCall,
		.setter = &AyuSettings::setLuxAskBeforeCall,
	});
	ayu.addSettingToggle({
		.id = u"ayu/luxExactNumbers"_q,
		.title = Lux::TextValue("Exact numbers", "Точные числа"),
		.getter = &AyuSettings::luxExactNumbers,
		.setter = &AyuSettings::setLuxExactNumbers,
	});
	ayu.addSettingToggle({
		.id = u"ayu/luxFastDownloads"_q,
		.title = Lux::TextValue(
			"Faster downloads",
			"Ускоренная загрузка"),
		.getter = &AyuSettings::luxFastDownloads,
		.setter = &AyuSettings::setLuxFastDownloads,
	});

	builder.addSkip();
	builder.addDividerText(Lux::TextValue(
		"Exact numbers: 12 437 instead of 12.4K. Faster downloads ask for more "
		"parts of a file at once. The limits of the servers of Telegram still "
		"apply, especially without Premium.",
		"Точные числа: 12 437 вместо 12,4K. Ускоренная загрузка просит сразу "
		"больше кусков файла. Ограничения серверов Telegram всё равно "
		"действуют, особенно без Premium."));
	builder.addSkip();

	const auto zalgoButton = builder.addButton({
		.id = u"ayu/filterZalgo"_q,
		.title = tr::ayu_FilterZalgo(),
		.st = &st::settingsButtonNoIcon,
		.toggled = rpl::single(settings->filterZalgo()),
	});
	if (zalgoButton) {
		zalgoButton->toggledValue(
		) | rpl::filter([=](bool enabled) {
			return (enabled != settings->filterZalgo());
		}) | rpl::on_next([=](bool enabled) {
			AyuSettings::getInstance().setFilterZalgo(enabled);
			ShowRestartPrompt(controller);
		}, zalgoButton->lifetime());
		ayu.addBetaBadge(zalgoButton);
	}

	ayu.addSettingToggle({
		.id = u"ayu/improveLinkPreviews"_q,
		.title = tr::ayu_ImproveLinkPreviews(),
		.getter = &AyuSettings::improveLinkPreviews,
		.setter = &AyuSettings::setImproveLinkPreviews,
	});
	ayu.addCollapsibleToggle({
		.id = u"ayu/confirmations"_q,
		.title = tr::ayu_ConfirmationsTitle(),
		.checkboxes = {
			NestedEntry{
				tr::ayu_StickerConfirmation(tr::now),
				[] { return AyuSettings::getInstance().stickerConfirmation(); },
				[](bool v) { AyuSettings::getInstance().setStickerConfirmation(v); }
			},
			NestedEntry{
				tr::ayu_GIFConfirmation(tr::now),
				[] { return AyuSettings::getInstance().gifConfirmation(); },
				[](bool v) { AyuSettings::getInstance().setGifConfirmation(v); }
			},
			NestedEntry{
				tr::ayu_VoiceConfirmation(tr::now),
				[] { return AyuSettings::getInstance().voiceConfirmation(); },
				[](bool v) { AyuSettings::getInstance().setVoiceConfirmation(v); }
			},
			NestedEntry{
				tr::ayu_RoundConfirmation(tr::now),
				[] { return AyuSettings::getInstance().roundConfirmation(); },
				[](bool v) { AyuSettings::getInstance().setRoundConfirmation(v); }
			}
		},
		.toggledWhenAll = false,
	});
	ayu.addSettingToggle({
		.id = u"ayu/showMessageSeconds"_q,
		.altIds = { u"ayu/formatTimeWithSeconds"_q },
		.title = tr::ayu_SettingsShowMessageSeconds(),
		.getter = &AyuSettings::showMessageSeconds,
		.setter = &AyuSettings::setShowMessageSeconds,
	});

	BuildShowPeerId(builder);

	ayu.addSectionDivider();

	builder.addSubsectionTitle(rpl::single(u"Webview"_q));

	ayu.addSettingToggle({
		.id = u"ayu/spoofWebviewAsAndroid"_q,
		.title = tr::ayu_SettingsSpoofWebviewAsAndroid(),
		.getter = &AyuSettings::spoofWebviewAsAndroid,
		.setter = &AyuSettings::setSpoofWebviewAsAndroid,
	});

	ayu.addCollapsibleToggle({
		.id = u"ayu/biggerWindow"_q,
		.title = tr::ayu_SettingsBiggerWindow(),
		.checkboxes = {
			NestedEntry{
				tr::ayu_SettingsIncreaseWebviewHeight(tr::now),
				[] { return AyuSettings::getInstance().increaseWebviewHeight(); },
				[](bool v) { AyuSettings::getInstance().setIncreaseWebviewHeight(v); }
			},
			NestedEntry{
				tr::ayu_SettingsIncreaseWebviewWidth(tr::now),
				[] { return AyuSettings::getInstance().increaseWebviewWidth(); },
				[](bool v) { AyuSettings::getInstance().setIncreaseWebviewWidth(v); }
			}
		},
		.toggledWhenAll = false,
	});
}

const auto kMeta = BuildHelper({
	.id = AyuGeneral::Id(),
	.parentId = AyuMain::Id(),
	.title = &tr::ayu_CategoryGeneral,
	.icon = &st::menuIconShowAll,
}, [](SectionBuilder &builder) {
	auto ayu = AyuSectionBuilder(builder);

	builder.addSkip();
	BuildQoLToggles(builder, ayu);
	ayu.addSectionDivider();
	BuildBadge(builder, ayu);
});

} // namespace

rpl::producer<QString> AyuGeneral::title() {
	return tr::ayu_CategoryGeneral();
}

AyuGeneral::AyuGeneral(
		QWidget *parent,
		not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent();
}

void AyuGeneral::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	build(content, kMeta.build);
	Ui::ResizeFitChild(this, content);
}

Type AyuGeneralId() {
	return AyuGeneral::Id();
}

} // namespace Settings
