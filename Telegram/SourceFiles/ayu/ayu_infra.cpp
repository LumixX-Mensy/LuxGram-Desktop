// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ayu_infra.h"

#include "ayu/data/ayu_database.h"
#include "ayu/features/translator/ayu_translator.h"
#include "ayu/ui/ayu_logo.h"
#include "ayu/features/lux/lux_text.h"
#include "ayu/features/lux/lux_renew.h"
#include "ayu/features/lux/lux_update.h"
#include "ayu/ayu_settings.h"
#include "ayu/ayu_ui_settings.h"
#include "ayu/ayu_worker.h"
#include "ui/chat/chat_style_radius.h"

#ifdef Q_OS_WIN
#include "ayu/utils/windows_utils.h"
#endif // Q_OS_WIN

namespace AyuInfra {
namespace {

void InitUiSettings() {
	const auto &settings = AyuSettings::getInstance();

	AyuUiSettings::setMonoFont(settings.monoFont());
	AyuUiSettings::setWideMultiplier(settings.wideMultiplier());
	AyuUiSettings::setMaterialSwitches(settings.materialSwitches());
	AyuUiSettings::setAvatarCorners(settings.avatarCorners());
	Ui::SetAppliedBubbleRadius(settings.messageBubbleRadius());
}

void InitDatabase() {
	AyuDatabase::initialize();
}

void InitWorker() {
	AyuWorker::initialize();
}

void InitTranslator() {
	Ayu::Translator::TranslateManager::init();
}

void InitIcon() {
#ifdef Q_OS_WIN
	AyuAssets::loadAppIco();
	reloadAppIconFromTaskBar();
#endif
}

} // namespace

void init() {
	Lux::KeepTextsTranslated();
	InitDatabase();
	InitUiSettings();
	InitIcon();
	InitWorker();
	InitTranslator();
	Lux::Update::Start();
	Lux::WatchOwnProgram();
}

} // namespace AyuInfra
