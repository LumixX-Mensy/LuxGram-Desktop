// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include "ayu/data/entities.h"
#include "data/data_types.h"

namespace Data {
class Session;
} // namespace Data

class History;
class HistoryItem;
class PeerData;

namespace AyuMessages {

void addEditedMessage(not_null<HistoryItem*> item);
[[nodiscard]] std::vector<AyuMessageBase> getEditedMessages(
	not_null<HistoryItem*> item,
	ID minId,
	ID maxId,
	int totalLimit);
[[nodiscard]] bool hasRevisions(not_null<HistoryItem*> item);
void removeEditedMessage(ID fakeId);

// Remembers the message in the form the server sent it, so that if it gets
// deleted, it can be shown in the chat with its media after a restart.
void rememberRaw(not_null<HistoryItem*> item, const MTPMessage &message);
void rememberRaw(
	not_null<Data::Session*> owner,
	const MTPMessage &message);

void addDeletedMessage(not_null<HistoryItem*> item);

// Kept messages with ids between 'after' and 'before', both exclusive and
// both unlimited if zero, as items of the history. Oldest first.
[[nodiscard]] std::vector<not_null<HistoryItem*>> restoreDeletedMessages(
	not_null<History*> history,
	MsgId after,
	MsgId before,
	MsgId threadRootId = 0);
[[nodiscard]] std::optional<MTPMessage> rawMessage(
	const AyuMessageBase &message);
void restorePeers(
	not_null<Data::Session*> owner,
	const AyuMessageBase &message);

[[nodiscard]] std::vector<AyuMessageBase> getDeletedMessages(
	not_null<PeerData*> peer,
	ID topicId,
	ID minId,
	ID maxId,
	int totalLimit,
	const QString &searchQuery = QString());
[[nodiscard]] bool hasDeletedMessages(not_null<PeerData*> peer, ID topicId);
void removeDeletedMessage(not_null<HistoryItem*> item);
void removeDeletedMessage(not_null<PeerData*> peer, ID messageId);
void clearDeletedMessages(not_null<PeerData*> peer, ID topicId);
void clearDeletedMessagesByDates(
	not_null<PeerData*> peer,
	TimeId minDate,
	TimeId maxDate);

} // namespace AyuMessages
