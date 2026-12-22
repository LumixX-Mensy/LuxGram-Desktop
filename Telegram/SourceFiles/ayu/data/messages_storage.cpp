// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/data/messages_storage.h"

#include "ayu/data/ayu_database.h"
#include "ayu/data/raw_message.h"
#include "ayu/utils/ayu_mapper.h"
#include "ayu/utils/telegram_helpers.h"
#include "api/api_text_entities.h"
#include "base/unixtime.h"
#include "data/data_channel.h"
#include "data/data_forum_topic.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "main/main_session.h"

namespace AyuMessages {
namespace {

// Enough for any real gap between two loaded messages, but a chat with an
// enormous one still opens. All of them are in the "View Deleted" list.
constexpr auto kRestoreLimit = 2000;

constexpr auto kPeersVersion = qint32(1);

template <typename DerivedMessage>
[[nodiscard]] std::vector<AyuMessageBase> ConvertToBase(
		const std::vector<DerivedMessage> &messages) {
	auto based = std::vector<AyuMessageBase>();
	based.reserve(messages.size());
	for (const auto &msg : messages) {
		based.push_back(static_cast<AyuMessageBase>(msg));
	}
	return based;
}

[[nodiscard]] ID SessionUserId(not_null<Main::Session*> session) {
	return ID(session->userId().bare & PeerId::kChatTypeMask);
}

void Map(not_null<HistoryItem*> item, AyuMessageBase &message) {
	const auto userId = SessionUserId(&item->history()->session());

	message.userId = userId;
	message.dialogId = getDialogIdFromPeer(item->history()->peer);
	message.groupedId = item->groupId().raw();
	message.peerId = item->history()->peer->id.value & PeerId::kChatTypeMask;
	message.fromId = item->from()->id.value & PeerId::kChatTypeMask;
	if (item->topic()) {
		message.topicId = item->topicRootId().bare;
	} else {
		message.topicId = 0;
	}
	message.messageId = item->id.bare;
	message.date = item->date();
	message.flags = AyuMapper::mapItemFlagsToMTPFlags(item);

	if (const auto edited = item->Get<HistoryMessageEdited>()) {
		message.editDate = edited->date;
	} else {
		message.editDate = base::unixtime::now();
	}

	message.views = item->viewsCount();
	message.fwdFlags = 0;
	message.fwdFromId = 0;
	// message.fwdName
	message.fwdDate = 0;
	// message.fwdPostAuthor
	if (const auto msgsigned = item->Get<HistoryMessageSigned>()) {
		message.postAuthor = msgsigned->author.toStdString();
	}
	message.replyFlags = 0;
	message.replyMessageId = 0;
	message.replyPeerId = 0;
	message.replyTopId = item->replyToTop().bare;
	message.replyForumTopic = false;
	// message.replySerialized
	// message.replyMarkupSerialized
	message.entityCreateDate = base::unixtime::now();

	auto serializedText = AyuMapper::serializeTextWithEntities(item);
	message.text = std::move(serializedText.first);
	message.textEntities = std::move(serializedText.second);

	// todo: implement mapping
	message.mediaPath = "/";
	// message.hqThumbPath
	message.documentType = 0; // document type none
	// message.documentSerialized
	// message.thumbsSerialized
	// message.documentAttributesSerialized
	// message.mimeType
}

[[nodiscard]] std::vector<char> ToVector(const QByteArray &bytes) {
	return std::vector<char>(bytes.begin(), bytes.end());
}

[[nodiscard]] std::vector<char> SerializePeers(not_null<HistoryItem*> item) {
	auto peers = std::vector<not_null<PeerData*>>();
	const auto add = [&](PeerData *peer) {
		if (peer
			&& peer->isLoaded()
			&& !peer->isSelf()
			&& (peer != item->history()->peer)
			&& (peer->isUser() || peer->isChannel())
			&& !ranges::contains(peers, not_null(peer))) {
			peers.push_back(peer);
		}
	};
	add(item->from());
	add(item->viaBot());
	if (const auto forwarded = item->Get<HistoryMessageForwarded>()) {
		add(forwarded->originalSender);
	}

	auto result = QByteArray();
	auto stream = QDataStream(&result, QIODevice::WriteOnly);
	stream.setVersion(QDataStream::Qt_5_1);
	stream << kPeersVersion << qint32(peers.size());
	for (const auto &peer : peers) {
		const auto user = peer->asUser();
		stream
			<< quint64(peer->id.value)
			<< quint64(user
				? user->accessHash()
				: peer->asChannel()->accessHash())
			<< (user ? user->firstName : peer->name())
			<< (user ? user->lastName : QString())
			<< peer->username();
	}
	return ToVector(result);
}

// The message can't be read in its original form, for example because the
// format was changed by an update. The text is stored separately, show it.
[[nodiscard]] HistoryItem *RestoreFromText(
		not_null<History*> history,
		const DeletedMessage &message) {
	if (message.text.empty()) {
		return nullptr;
	}
	const auto owner = &history->owner();
	const auto from = [&]() -> PeerData* {
		if (const auto user = owner->userLoaded(message.fromId)) {
			return user;
		} else if (const auto channel = owner->channelLoaded(message.fromId)) {
			return channel;
		}
		return nullptr;
	}();
	auto flags = MessageFlags();
	if (from) {
		flags |= MessageFlag::HasFromId;
		if (from->isSelf() && !history->peer->isSelf()) {
			flags |= MessageFlag::Outgoing;
		}
	}
	if (history->peer->isBroadcast()) {
		flags |= MessageFlag::Post;
	}
	if (!message.postAuthor.empty()) {
		flags |= MessageFlag::HasPostAuthor;
	}
	auto text = TextWithEntities{ QString::fromStdString(message.text) };
	text.entities = Api::EntitiesFromMTP(
		&history->session(),
		AyuMapper::deserializeTextWithEntities(message.textEntities).v);
	return history->makeMessage({
		.id = MsgId(message.messageId),
		.flags = flags,
		.from = from ? from->id : history->peer->id,
		.date = message.date,
		.postAuthor = QString::fromStdString(message.postAuthor),
	}, std::move(text), MTP_messageMediaEmpty());
}

[[nodiscard]] HistoryItem *Restore(
		not_null<History*> history,
		const DeletedMessage &message) {
	const auto id = MsgId(message.messageId);
	const auto owner = &history->owner();
	auto result = owner->message(history->peer, id);
	if (!result) {
		restorePeers(owner, message);
		if (const auto raw = rawMessage(message)) {
			if (IdFromMessage(*raw) == id
				&& PeerFromMessage(*raw) == history->peer->id) {
				result = history->createItem(id, *raw, MessageFlags());
			}
		}
		if (!result) {
			result = RestoreFromText(history, message);
		}
	}
	if (result && !result->isDeleted()) {
		result->setDeletedRestored();
	}
	return result;
}

} // namespace

void addEditedMessage(not_null<HistoryItem*> item) {
	auto message = EditedMessage();
	Map(item, message);

	if (message.text.empty()) {
		return;
	}

	AyuDatabase::addEditedMessage(message);
}

std::vector<AyuMessageBase> getEditedMessages(
		not_null<HistoryItem*> item,
		ID minId,
		ID maxId,
		int totalLimit) {
	const auto userId = SessionUserId(&item->history()->session());
	const auto dialogId = getDialogIdFromPeer(item->history()->peer);
	const auto msgId = item->id.bare;

	return ConvertToBase(AyuDatabase::getEditedMessages(
		userId,
		dialogId,
		msgId,
		minId,
		maxId,
		totalLimit));
}

bool hasRevisions(not_null<HistoryItem*> item) {
	const auto userId = SessionUserId(&item->history()->session());
	const auto dialogId = getDialogIdFromPeer(item->history()->peer);
	const auto msgId = item->id.bare;

	return AyuDatabase::hasRevisions(userId, dialogId, msgId);
}

void removeEditedMessage(ID fakeId) {
	AyuDatabase::removeEditedMessage(fakeId);
}

void rememberRaw(not_null<HistoryItem*> item, const MTPMessage &message) {
	if (!item->isRegular()
		|| (message.type() == mtpc_messageEmpty)
		|| !isMessageSavable(item)) {
		return;
	}
	item->setRawMessage(SerializeRawMessage(message));
}

void rememberRaw(
		not_null<Data::Session*> owner,
		const MTPMessage &message) {
	const auto id = IdFromMessage(message);
	if (const auto item = owner->message(PeerFromMessage(message), id)) {
		rememberRaw(item, message);
	}
}

std::optional<MTPMessage> rawMessage(const AyuMessageBase &message) {
	if (message.documentType != kDocumentTypeRawMessage) {
		return std::nullopt;
	}
	auto result = ParseRawMessage(message.documentSerialized);
	if (!result) {
		LOG(("Kept message %1 has an outdated format.").arg(message.messageId));
	}
	return result;
}

void restorePeers(
		not_null<Data::Session*> owner,
		const AyuMessageBase &message) {
	if (message.documentType != kDocumentTypeRawMessage) {
		return;
	}
	const auto &bytes = message.thumbsSerialized;
	const auto data = QByteArray(bytes.data(), bytes.size());
	auto stream = QDataStream(data);
	stream.setVersion(QDataStream::Qt_5_1);
	auto version = qint32();
	auto count = qint32();
	stream >> version >> count;
	if (version != kPeersVersion) {
		return;
	}
	for (auto i = 0; i != count; ++i) {
		auto id = quint64();
		auto accessHash = quint64();
		auto first = QString();
		auto last = QString();
		auto username = QString();
		stream >> id >> accessHash >> first >> last >> username;
		if (stream.status() != QDataStream::Ok) {
			return;
		}
		const auto peerId = PeerId(PeerIdHelper{ id });
		if (owner->peerLoaded(peerId)
			|| (!peerIsUser(peerId) && !peerIsChannel(peerId))) {
			continue;
		}
		const auto peer = owner->peer(peerId);
		if (const auto user = peer->asUser()) {
			user->setName(first, last, QString(), username);
			user->setAccessHash(accessHash);
		} else if (const auto channel = peer->asChannel()) {
			channel->setName(first, username);
			channel->setAccessHash(accessHash);
		}
		peer->setLoadedStatus(PeerData::LoadedStatus::Minimal);
	}
}

std::vector<not_null<HistoryItem*>> restoreDeletedMessages(
		not_null<History*> history,
		MsgId after,
		MsgId before,
		MsgId threadRootId) {
	const auto peer = history->peer;
	auto rows = AyuDatabase::getDeletedMessages(
		SessionUserId(&peer->session()),
		getDialogIdFromPeer(peer),
		0,
		after.bare,
		before.bare,
		kRestoreLimit);
	auto result = std::vector<not_null<HistoryItem*>>();
	result.reserve(rows.size());
	for (const auto &row : ranges::views::reverse(rows)) {
		const auto id = MsgId(row.messageId);
		if (!IsServerMsgId(id)
			|| (!result.empty() && result.back()->id == id)
			|| (threadRootId
				&& row.topicId != threadRootId.bare
				&& row.replyTopId != threadRootId.bare)) {
			continue;
		}
		if (const auto item = Restore(history, row)) {
			result.push_back(item);
		}
	}
	return result;
}

void addDeletedMessage(not_null<HistoryItem*> item) {
	auto message = DeletedMessage();
	Map(item, message);

	if (const auto &raw = item->rawMessage(); !raw.isEmpty()) {
		message.documentType = kDocumentTypeRawMessage;
		message.documentSerialized = ToVector(raw);
		message.thumbsSerialized = SerializePeers(item);
	} else if (message.text.empty()) {
		return;
	}

	AyuDatabase::addDeletedMessage(message);
}

std::vector<AyuMessageBase> getDeletedMessages(
		not_null<PeerData*> peer,
		ID topicId,
		ID minId,
		ID maxId,
		int totalLimit,
		const QString &searchQuery) {
	const auto userId = SessionUserId(&peer->session());
	return ConvertToBase(AyuDatabase::getDeletedMessages(
		userId,
		getDialogIdFromPeer(peer),
		topicId,
		minId,
		maxId,
		totalLimit,
		searchQuery.toStdString()));
}

bool hasDeletedMessages(not_null<PeerData*> peer, ID topicId) {
	const auto userId = SessionUserId(&peer->session());
	return AyuDatabase::hasDeletedMessages(userId, getDialogIdFromPeer(peer), topicId);
}

void removeDeletedMessage(not_null<HistoryItem*> item) {
	removeDeletedMessage(item->history()->peer, item->id.bare);
}

void removeDeletedMessage(not_null<PeerData*> peer, ID messageId) {
	const auto userId = SessionUserId(&peer->session());
	AyuDatabase::removeDeletedMessage(userId, getDialogIdFromPeer(peer), messageId);
}

void clearDeletedMessages(not_null<PeerData*> peer, ID topicId) {
	const auto userId = SessionUserId(&peer->session());
	AyuDatabase::clearDeletedMessages(userId, getDialogIdFromPeer(peer), topicId);
}

void clearDeletedMessagesByDates(
		not_null<PeerData*> peer,
		TimeId minDate,
		TimeId maxDate) {
	AyuDatabase::clearDeletedMessagesByDates(
		SessionUserId(&peer->session()),
		getDialogIdFromPeer(peer),
		minDate,
		maxDate);
}

} // namespace AyuMessages
