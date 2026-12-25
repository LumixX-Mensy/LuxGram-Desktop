// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

namespace AyuAssets {

const auto DEFAULT_ICON = u"default"_q;

// The ghosts in all their colors, the default one is the first. Of the foxes
// only the names: a fox with its background is called "spy-blue".
[[nodiscard]] const std::vector<QString> &allIcons();

struct FoxColor {
	const char *name = nullptr;
	QRgb from = 0;
	QRgb to = 0;
	const char *en = nullptr;
	const char *ru = nullptr;
};
[[nodiscard]] const std::vector<FoxColor> &foxColors();
[[nodiscard]] QString foxOf(const QString &icon); // Empty for a ghost.
[[nodiscard]] QString foxIcon(const QString &fox, int color);
[[nodiscard]] int foxColorOf(const QString &icon);
[[nodiscard]] bool isKnownIcon(const QString &icon);

void loadAppIco();
[[nodiscard]] QString appIcoPath();

[[nodiscard]] QImage loadPreview(const QString &name);

[[nodiscard]] QString currentAppLogoName();
[[nodiscard]] QImage currentAppLogo();
[[nodiscard]] QImage currentAppLogoPad();

} // namespace AyuAssets
