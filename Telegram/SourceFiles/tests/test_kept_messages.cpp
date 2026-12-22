// This file is part of LuxGram, based on AyuGram Desktop.
//
// It is licensed under the same terms: GNU GPL v. 3 with OpenSSL exception.
// Run it twice in an empty folder: "write" and then "read". The second run is
// a new process, so it sees only what would survive a restart of the program.
#include "ayu/data/ayu_database.h"
#include "ayu/data/raw_message.h"

#include <cstdio>

// The scheme library refers to it, only debug logs use it.
namespace MTP::details {

struct DumpToTextBuffer;

bool DumpToTextCore(
		DumpToTextBuffer &to,
		const mtpPrime *&from,
		const mtpPrime *end,
		mtpTypeId cons,
		uint32 level,
		mtpPrime vcons) {
	return false;
}

} // namespace MTP::details

namespace {

constexpr auto kUser = ID(777000);
constexpr auto kDialog = ID(4242);

auto Failed = 0;

void Check(bool condition, const char *name) {
	std::printf("%s: %s\n", condition ? "ok" : "FAILED", name);
	if (!condition) {
		++Failed;
	}
}

[[nodiscard]] MTPMessage MakeMessage(int id, bool withPhoto) {
	using Flag = MTPDmessage::Flag;
	const auto flags = Flag::f_from_id
		| Flag::f_entities
		| Flag::f_ttl_period
		| (withPhoto ? (Flag::f_media | Flag::f_grouped_id) : Flag());
	const auto photo = MTP_messageMediaPhoto(
		MTP_flags(MTPDmessageMediaPhoto::Flag::f_photo),
		MTP_photo(
			MTP_flags(0),
			MTP_long(5000000000 + id),
			MTP_long(99),
			MTP_bytes(QByteArray("reference")),
			MTP_int(1700000000),
			MTP_vector<MTPPhotoSize>(1, MTP_photoSize(
				MTP_string("x"),
				MTP_int(800),
				MTP_int(600),
				MTP_int(12345))),
			MTPVector<MTPVideoSize>(),
			MTP_int(2)),
		MTPint(),
		MTPDocument());
	// Absent fields are left empty, just like the program does itself
	// for the short form in which the server sends most private messages.
	return MTP_message(
		MTP_flags(flags),
		MTP_int(id),
		MTP_peerUser(MTP_long(kDialog)),
		MTPint(), // from_boosts_applied
		MTPstring(), // from_rank
		MTP_peerUser(MTP_long(kDialog)),
		MTPPeer(), // saved_peer_id
		MTPMessageFwdHeader(),
		MTPlong(), // via_bot_id
		MTPlong(), // via_business_bot_id
		MTPPeer(), // guestchat_via_from
		MTPMessageReplyHeader(),
		MTP_int(1700000000 + id),
		MTP_string(withPhoto ? QString() : u"Привет, 👋"_q),
		withPhoto ? photo : MTP_messageMediaEmpty(),
		MTPReplyMarkup(),
		MTP_vector<MTPMessageEntity>(
			1,
			MTP_messageEntityBold(MTP_int(0), MTP_int(6))),
		MTPint(), // views
		MTPint(), // forwards
		MTPMessageReplies(),
		MTPint(), // edit_date
		MTPstring(),
		MTP_long(withPhoto ? 31337 : 0),
		MTPMessageReactions(),
		MTPVector<MTPRestrictionReason>(),
		MTP_int(86400),
		MTPint(), // quick_reply_shortcut_id
		MTPlong(), // effect
		MTPFactCheck(),
		MTPint(), // report_delivery_until_date
		MTPlong(), // paid_message_stars
		MTPSuggestedPost(),
		MTPint(), // schedule_repeat_period
		MTPstring(), // summary_from_language
		MTPRichMessage());
}

void Write() {
	for (const auto id : { 10, 11, 12, 13, 14 }) {
		const auto raw = AyuMessages::SerializeRawMessage(
			MakeMessage(id, id % 2));
		auto row = DeletedMessage();
		row.userId = kUser;
		row.dialogId = (id == 14) ? (kDialog + 1) : kDialog;
		row.messageId = id;
		row.date = 1700000000 + id;
		row.text = (id % 2) ? "" : "text";
		row.documentType = kDocumentTypeRawMessage;
		row.documentSerialized = { raw.begin(), raw.end() };
		AyuDatabase::addDeletedMessage(row);
	}
	Check(AyuDatabase::hasDeletedMessages(kUser, kDialog, 0), "stored");
}

void Read() {
	const auto rows = AyuDatabase::getDeletedMessages(
		kUser,
		kDialog,
		0,
		0,
		0,
		100);
	Check(rows.size() == 4, "all messages of the chat are here after restart");
	Check(!rows.empty() && rows.front().messageId == 13, "newest is the first");
	for (const auto &row : rows) {
		const auto raw = AyuMessages::ParseRawMessage(row.documentSerialized);
		Check(raw.has_value(), "message can be read");
		if (!raw) {
			continue;
		}
		const auto expected = MakeMessage(row.messageId, row.messageId % 2);
		Check(AyuMessages::SerializeRawMessage(*raw)
			== AyuMessages::SerializeRawMessage(expected), "nothing is lost");
		const auto &data = raw->c_message();
		Check(data.vid().v == row.messageId, "id");
		if (row.messageId % 2) {
			const auto media = data.vmedia();
			Check(media
				&& media->type() == mtpc_messageMediaPhoto
				&& media->c_messageMediaPhoto().vphoto()
				&& (media->c_messageMediaPhoto().vphoto()->c_photo().vid().v
					== 5000000000ULL + row.messageId), "photo without text");
		} else {
			Check(qs(data.vmessage()) == u"Привет, 👋"_q, "text");
		}
	}
	const auto between = AyuDatabase::getDeletedMessages(
		kUser,
		kDialog,
		0,
		10,
		13,
		100);
	Check(between.size() == 2, "both bounds are exclusive");

	auto broken = rows.front().documentSerialized;
	broken[0] ^= 0x55;
	Check(!AyuMessages::ParseRawMessage(broken), "unknown format is refused");
	broken = rows.front().documentSerialized;
	broken.resize(broken.size() - 8);
	Check(!AyuMessages::ParseRawMessage(broken), "cut message is refused");

	AyuDatabase::removeDeletedMessage(kUser, kDialog, 12);
	AyuDatabase::clearDeletedMessagesByDates(
		kUser,
		kDialog,
		1700000010,
		1700000012);
	const auto left = AyuDatabase::getDeletedMessages(
		kUser,
		kDialog,
		0,
		0,
		0,
		100);
	Check(left.size() == 2
		&& left[0].messageId == 13
		&& left[1].messageId == 10, "removed by the user stays removed");
	AyuDatabase::clearDeletedMessages(kUser, kDialog, 0);
	Check(!AyuDatabase::hasDeletedMessages(kUser, kDialog, 0), "cleared");
	Check(AyuDatabase::hasDeletedMessages(kUser, kDialog + 1, 0),
		"other chat is not touched");
}

} // namespace

namespace base {

void LogWriteMain(const QString &message) {
	std::printf("log: %s\n", message.toUtf8().constData());
}

void LogWriteDebug(const QString &message, const char *file, int line) {
}

bool LogSkipDebug() {
	return true;
}

QString LogProfilePrefix() {
	return QString();
}

} // namespace base

namespace base::assertion {

void log(const char *message, const char *file, int line) {
	std::printf("assertion: %s (%s:%d)\n", message, file, line);
}

} // namespace base::assertion

int main(int argc, char *argv[]) {
	const auto mode = std::string((argc > 1) ? argv[1] : "");
	if (mode != "write" && mode != "read") {
		std::printf("usage: test_kept_messages write|read\n");
		return 2;
	}
	QDir().mkpath("tdata");
	AyuDatabase::initialize();
	if (mode == "write") {
		Write();
	} else {
		Read();
	}
	std::printf(Failed ? "%d FAILED\n" : "all passed\n", Failed);
	return Failed ? 1 : 0;
}
