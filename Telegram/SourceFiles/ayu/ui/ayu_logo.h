// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

namespace AyuAssets {

const auto DEFAULT_ICON = u"default"_q;

// The same ghost in all its colors, the default one is the first.
[[nodiscard]] const std::vector<QString> &allIcons();

void loadAppIco();
[[nodiscard]] QString appIcoPath();

[[nodiscard]] QImage loadPreview(const QString &name);

[[nodiscard]] QString currentAppLogoName();
[[nodiscard]] QImage currentAppLogo();
[[nodiscard]] QImage currentAppLogoPad();

} // namespace AyuAssets
