// This file is part of LuxGram, based on AyuGram Desktop.
//
// It is licensed under the same terms: GNU GPL v. 3 with OpenSSL exception.
#include "ayu/data/raw_message.h"

namespace AyuMessages {

QByteArray SerializeRawMessage(const MTPMessage &message) {
	auto buffer = mtpBuffer();
	message.write(buffer);
	return QByteArray(
		reinterpret_cast<const char*>(buffer.constData()),
		buffer.size() * sizeof(mtpPrime));
}

std::optional<MTPMessage> ParseRawMessage(const std::vector<char> &bytes) {
	if (bytes.empty() || (bytes.size() % sizeof(mtpPrime))) {
		return std::nullopt;
	}
	auto buffer = mtpBuffer(bytes.size() / sizeof(mtpPrime));
	memcpy(buffer.data(), bytes.data(), bytes.size());
	auto from = buffer.constData();
	const auto end = from + buffer.size();
	auto result = MTPMessage();
	if (!result.read(from, end) || (from != end)) {
		return std::nullopt;
	}
	return result;
}

} // namespace AyuMessages
