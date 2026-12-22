// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

namespace Lux {

// The texts that LuxGram adds itself are kept next to the code in the two
// languages it has.
[[nodiscard]] bool Russian();
[[nodiscard]] QString Text(const char *en, const char *ru);
[[nodiscard]] rpl::producer<QString> TextValue(
	const char *en,
	const char *ru);

// All the other texts of the settings are in the language file in English.
// Their Russian versions are inside of the program, nothing is downloaded.
void KeepTextsTranslated();

} // namespace Lux
