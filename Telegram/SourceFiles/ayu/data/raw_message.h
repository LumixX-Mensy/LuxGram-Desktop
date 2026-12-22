// This file is part of LuxGram, based on AyuGram Desktop.
//
// It is licensed under the same terms: GNU GPL v. 3 with OpenSSL exception.
#pragma once

#include <QtCore/QByteArray>

#include <optional>
#include <vector>

namespace AyuMessages {

// The whole message in the form the server sent it.
[[nodiscard]] QByteArray SerializeRawMessage(const MTPMessage &message);

// Nothing if the format was changed by an update since it was stored.
[[nodiscard]] std::optional<MTPMessage> ParseRawMessage(
	const std::vector<char> &bytes);

} // namespace AyuMessages
