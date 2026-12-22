// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/settings/settings_other.h"

#include "lang_auto.h"
#include "ayu/features/lux/lux_text.h"
#include "ayu/features/lux/lux_update.h"
#include "ayu/ui/settings/ayu_builder.h"
#include "ayu/ui/settings/settings_ayu_utils.h"
#include "ayu/ui/settings/settings_main.h"
#include "ayu/ayu_settings.h"
#include "boxes/abstract_box.h"
#include "core/application.h"
#include "core/file_utilities.h"
#include "lang/lang_text_entity.h"
#include "mainwindow.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "ui/boxes/confirm_box.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/buttons.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/vertical_list.h"
#include "window/window_session_controller.h"

#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

#include <QtCore/QFile>
#include <QtCore/QSaveFile>

namespace Settings {

using namespace Builder;
using namespace AyuBuilder;

namespace {

constexpr auto kMaxFileSize = 1024 * 1024;

[[nodiscard]] QString FileFilter() {
	return Lux::Text("LuxGram settings", "Настройки LuxGram")
		+ u" (*.json)"_q;
}

void SaveSettings(not_null<Window::SessionController*> controller) {
	const auto weak = base::make_weak(controller);
	FileDialog::GetWritePath(
		controller->widget().get(),
		Lux::Text("Save settings to a file", "Сохранить настройки в файл"),
		FileFilter(),
		u"LuxGram-settings.json"_q,
		[=](QString &&path) {
			const auto strong = weak.get();
			if (!strong || path.isEmpty()) {
				return;
			}
			const auto content = AyuSettings::exportOptions();
			auto file = QSaveFile(path);
			const auto saved = file.open(QIODevice::WriteOnly)
				&& (file.write(content) == content.size())
				&& file.commit();
			strong->showToast(saved
				? Lux::Text("Saved", "Сохранено")
				: Lux::Text(
					"This file could not be written",
					"Не получилось записать этот файл"));
		});
}

void LoadSettings(not_null<Window::SessionController*> controller) {
	const auto weak = base::make_weak(controller);
	const auto chosen = [=](FileDialog::OpenResult &&result) {
		const auto strong = weak.get();
		if (!strong || (result.paths.isEmpty() && result.remoteContent.isEmpty())) {
			return;
		}
		auto content = result.remoteContent;
		if (content.isEmpty()) {
			auto file = QFile(result.paths.front());
			if (file.open(QIODevice::ReadOnly)) {
				content = file.read(kMaxFileSize + 1);
			}
		}
		if (content.size() > kMaxFileSize || !AyuSettings::canImport(content)) {
			strong->showToast(Lux::Text(
				"There are no settings of LuxGram for a computer in this file",
				"В этом файле нет настроек LuxGram для компьютера"));
			return;
		}
		strong->show(Ui::MakeConfirmBox({
			.text = Lux::Text(
				"Your settings of LuxGram will be replaced with the ones from "
				"the file. Accounts and chats don't change. LuxGram will "
				"restart.",
				"Твои настройки LuxGram заменятся на те, что в файле. Аккаунты и "
				"переписка не изменятся. LuxGram перезапустится."),
			.confirmed = [=](Fn<void()> &&close) {
				close();
				AyuSettings::importOptions(content);
				Core::Restart();
			},
			.confirmText = Lux::Text("Apply", "Применить"),
			.title = Lux::Text(
				"Apply these settings?",
				"Применить настройки из файла?"),
		}));
	};
	FileDialog::GetOpenPath(
		controller->widget().get(),
		Lux::Text("Load settings from a file", "Загрузить настройки из файла"),
		FileFilter(),
		chosen);
}

void BuildReduceNetworkActivity(
		SectionBuilder &builder,
		AyuSectionBuilder &ayu) {
	ayu.addSettingToggle({
		.id = u"ayu/reduceNetworkActivity"_q,
		.title = tr::ayu_ReduceNetworkActivity(),
		.getter = &AyuSettings::reduceNetworkActivity,
		.setter = &AyuSettings::setReduceNetworkActivity,
		.icon = { &st::menuIconNetwork },
	});
	builder.addSkip();
	builder.add([](const BuildContext &ctx) {
		v::match(ctx, [&](const WidgetContext &wctx) {
			AddDividerText(
				wctx.container,
				tr::ayu_ReduceNetworkActivityDescription(
					lt_translator,
					tr::ayu_ReduceNetworkActivityTranslator(tr::url(
						u"tg://ayusettings?s=translationProvider"_q)),
					tr::marked));
		}, [](const SearchContext &) {
		});
	});
}

void BuildUpdates(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	if (!Lux::Update::Available()) {
		return;
	}
	const auto controller = builder.controller();

	builder.addSkip();
	builder.addSubsectionTitle(
		Lux::TextValue("New versions", "Новые версии"));
	builder.addButton({
		.id = u"ayu/checkUpdates"_q,
		.title = Lux::TextValue("Check now", "Проверить сейчас"),
		.icon = { &st::menuIconRestore },
		.label = rpl::single(Lux::Update::Installed()),
		.onClick = [=] {
			if (Lux::Update::Now() != Lux::Update::State::Latest) {
				Lux::Update::Press(controller);
				return;
			}
			const auto weak = base::make_weak(controller);
			Lux::Update::Check([=](bool known) {
				const auto strong = weak.get();
				if (!strong) {
					return;
				} else if (!known) {
					strong->showToast(Lux::Text(
						"Could not check. Try again later.",
						"Не получилось проверить. Попробуй позже."));
				} else if (Lux::Update::Now()
					== Lux::Update::State::Latest) {
					strong->showToast(Lux::Text(
						"You have the newest LuxGram",
						"У тебя самый новый LuxGram"));
				} else {
					Lux::Update::Press(strong);
				}
			});
		},
	});
	ayu.addToggle({
		.id = u"ayu/automaticUpdates"_q,
		.title = Lux::TextValue(
			"Check automatically",
			"Проверять автоматически"),
		.getter = [] { return Lux::Update::Automatic(); },
		.setter = [](bool value) { Lux::Update::SetAutomatic(value); },
		.icon = { &st::menuIconDownload },
	});
	builder.addSkip();
	builder.addDividerText(Lux::TextValue(
		"Twice a day LuxGram asks its page on GitHub whether there is a new "
		"version. Nothing is installed without your button.",
		"Два раза в день LuxGram спрашивает свою страницу на GitHub, нет ли "
		"новой версии. Без твоей кнопки ничего не ставится."));
}

void BuildOtherThings(SectionBuilder &builder) {
	const auto controller = builder.controller();

	builder.addSkip();
	builder.addButton({
		.id = u"ayu/saveSettings"_q,
		.title = Lux::TextValue(
			"Save settings to a file",
			"Сохранить настройки в файл"),
		.icon = { &st::menuIconExport },
		.onClick = [=] { SaveSettings(controller); },
	});
	builder.addButton({
		.id = u"ayu/loadSettings"_q,
		.title = Lux::TextValue(
			"Load settings from a file",
			"Загрузить настройки из файла"),
		.icon = { &st::menuIconDownload },
		.onClick = [=] { LoadSettings(controller); },
	});
	builder.addButton({
		.id = u"ayu/registerUrlScheme"_q,
		.title = tr::ayu_RegisterURLScheme(),
		.icon = { &st::menuIconLink },
		.onClick = [=] {
			Core::Application::RegisterUrlScheme();
			controller->showToast(tr::lng_box_done(tr::now));
		},
	});
	builder.addButton({
		.id = u"ayu/resetSettings"_q,
		.title = tr::ayu_ResetSettings(),
		.icon = { &st::menuIconRestore },
		.onClick = [=] {
			controller->show(Ui::MakeConfirmBox({
				.text = tr::ayu_ResetSettingsConfirmation(tr::rich),
				.confirmed = [=](Fn<void()> &&close) {
					AyuSettings::reset();
					controller->showToast(tr::lng_box_done(tr::now));
					close();
				},
				.confirmText = tr::lng_box_yes(),
			}));
		},
	});
	builder.addSkip();
}

const auto kMeta = BuildHelper({
	.id = AyuOther::Id(),
	.parentId = AyuMain::Id(),
	.title = &tr::ayu_CategoryOther,
	.icon = &st::menuIconFave,
}, [](SectionBuilder &builder) {
	auto ayu = AyuSectionBuilder(builder);

	builder.addSkip();
	builder.addSubsectionTitle(tr::ayu_CategoryOther());
	BuildReduceNetworkActivity(builder, ayu);
	BuildUpdates(builder, ayu);
	BuildOtherThings(builder);
});

} // namespace

rpl::producer<QString> AyuOther::title() {
	return tr::ayu_CategoryOther();
}

AyuOther::AyuOther(
		QWidget *parent,
		not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent();
}

void AyuOther::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	build(content, kMeta.build);
	Ui::ResizeFitChild(this, content);
}

Type AyuOtherId() {
	return AyuOther::Id();
}

} // namespace Settings
