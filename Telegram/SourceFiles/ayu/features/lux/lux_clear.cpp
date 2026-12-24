// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_clear.h"

#include "apiwrap.h"
#include "ayu/data/messages_storage.h"
#include "ayu/features/lux/lux_text.h"
#include "base/call_delayed.h"
#include "base/weak_ptr.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_histories.h"
#include "data/data_peer.h"
#include "data/data_report.h"
#include "data/data_session.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/view/history_view_element.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "ui/boxes/confirm_box.h"
#include "ui/layers/generic_box.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/labels.h"
#include "window/window_session_controller.h"

#include "styles/style_boxes.h"
#include "styles/style_layers.h"

#include <QtCore/QLocale>

namespace Lux {
namespace {

constexpr auto kPage = 100;
constexpr auto kMostPasses = 3;

// So many refused messages mean that the right to delete is missing.
constexpr auto kTooManyRefused = 200;

[[nodiscard]] QString Number(int value) {
	return QLocale(QLocale::Russian).toString(value);
}

[[nodiscard]] bool Refused(const QString &error) {
	return error.contains(u"DELETE_FORBIDDEN"_q)
		|| error == u"MSG_ID_INVALID"_q
		|| error == u"MESSAGE_ID_INVALID"_q
		|| error == u"TOPIC_ID_INVALID"_q;
}

// The line that a chat begins with: Telegram never deletes it.
[[nodiscard]] bool IsRoot(const MTPMessageAction &action) {
	const auto type = action.type();
	return (type == mtpc_messageActionChannelCreate)
		|| (type == mtpc_messageActionChannelMigrateFrom)
		|| (type == mtpc_messageActionChatMigrateTo)
		|| (type == mtpc_messageActionHistoryClear);
}

struct Page {
	int total = 0;
	int count = 0;
	MsgId lowest = 0;
	std::vector<MsgId> messages;
	std::vector<MsgId> topics;
};

[[nodiscard]] Page Read(const MTPmessages_Messages &result) {
	auto page = Page();
	const auto list = result.match([](const MTPDmessages_messagesNotModified &)
			-> const QVector<MTPMessage>* {
		return nullptr;
	}, [](const auto &data) -> const QVector<MTPMessage>* {
		return &data.vmessages().v;
	});
	page.total = result.match([](const MTPDmessages_messages &data) {
		return int(data.vmessages().v.size());
	}, [](const auto &data) {
		return data.vcount().v;
	});
	if (!list) {
		return page;
	}
	page.count = int(list->size());
	for (const auto &message : *list) {
		const auto id = message.match([](const auto &data) {
			return MsgId(data.vid().v);
		});
		if (!page.lowest || id < page.lowest) {
			page.lowest = id;
		}
		message.match([&](const MTPDmessage &) {
			page.messages.push_back(id);
		}, [&](const MTPDmessageService &data) {
			if (data.vaction().type() == mtpc_messageActionTopicCreate) {
				page.topics.push_back(id);
			} else if (!IsRoot(data.vaction())) {
				page.messages.push_back(id);
			}
		}, [](const MTPDmessageEmpty &) {
		});
	}
	return page;
}

class Clearing final : public std::enable_shared_from_this<Clearing> {
public:
	Clearing(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> peer);

	void setExceptions(const std::vector<FullMsgId> &ids);
	[[nodiscard]] int exceptions() const {
		return int(_keep.size() + _keepOld.size());
	}

	void count(Fn<void(int)> done);
	void start();
	void stop();

	[[nodiscard]] rpl::producer<QString> status() const {
		return _status.value();
	}
	[[nodiscard]] rpl::producer<> finished() const {
		return _finished.events();
	}

private:
	void nextPage();
	void gotPage(Page &&page);
	void remove(std::vector<MsgId> ids, Fn<void()> then);
	void removeTopics(std::vector<MsgId> ids, Fn<void()> then);
	void removed(const std::vector<MsgId> &ids);
	void forgetDeleted(not_null<PeerData*> peer);
	void finish(const QString &error);
	void refresh();
	void toast(const QString &text);

	const base::weak_ptr<Window::SessionController> _controller;
	const not_null<PeerData*> _peer;
	const not_null<Main::Session*> _session;

	// First the chat, then what it was before it became a supergroup.
	not_null<PeerData*> _part;
	MsgId _offset = 0;
	int _pass = 0;
	int _total = 0;
	int _removed = 0;
	int _removedBefore = 0;
	int _refused = 0;
	bool _stopped = false;

	// What stays in this chat and in the group it was before, the topics
	// these messages are in and when those were written that others have
	// deleted already and that only this computer still has.
	bool _keepsSome = false;
	base::flat_set<MsgId> _keep;
	base::flat_set<MsgId> _keepOld;
	base::flat_set<MsgId> _keepTopics;
	base::flat_map<not_null<PeerData*>, base::flat_set<TimeId>> _keepDates;

	rpl::variable<QString> _status;
	rpl::event_stream<> _finished;

};

base::flat_map<not_null<PeerData*>, std::weak_ptr<Clearing>> Running;

Clearing::Clearing(
	not_null<Window::SessionController*> controller,
	not_null<PeerData*> peer)
: _controller(base::make_weak(controller))
, _peer(peer)
, _session(&peer->session())
, _part(peer) {
	refresh();
}

void Clearing::setExceptions(const std::vector<FullMsgId> &ids) {
	_keepsSome = true;
	for (const auto &id : ids) {
		((id.peer == _peer->id) ? _keep : _keepOld).emplace(id.msg);
		if (const auto item = _session->data().message(id)) {
			_keepTopics.emplace(item->topicRootId());
			if (item->isDeleted()) {
				_keepDates[item->history()->peer].emplace(item->date());
			}
		}
	}
}

void Clearing::count(Fn<void(int)> done) {
	const auto self = shared_from_this();
	_session->api().request(MTPmessages_GetHistory(
		_peer->input(),
		MTP_int(0), // offset_id
		MTP_int(0), // offset_date
		MTP_int(0), // add_offset
		MTP_int(1), // limit
		MTP_int(0), // max_id
		MTP_int(0), // min_id
		MTP_long(0) // hash
	)).done([=](const MTPmessages_Messages &result) {
		self->_total = std::max(
			Read(result).total - int(self->_keep.size()),
			0);
		self->refresh();
		done(self->_total);
	}).fail([=](const MTP::Error &error) {
		self->toast(Text("Telegram answered: ", "Telegram ответил: ")
			+ error.type());
	}).send();
}

void Clearing::start() {
	const auto self = shared_from_this();
	Running[_peer] = self;

	const auto channel = _peer->asChannel();
	if (!channel || !channel->amCreator() || _keepsSome) {
		nextPage();
		return;
	}
	// Telegram does it at once for a chat that is not too large. Whatever is
	// left goes in parts.
	using Flag = MTPchannels_DeleteHistory::Flag;
	_session->api().request(MTPchannels_DeleteHistory(
		MTP_flags(Flag::f_for_everyone),
		channel->inputChannel(),
		MTP_int(std::numeric_limits<int32>::max())
	)).done([=](const MTPUpdates &result) {
		self->_session->api().applyUpdates(result);
		self->nextPage();
	}).fail([=] {
		self->nextPage();
	}).send();
}

void Clearing::nextPage() {
	if (_stopped) {
		return;
	}
	const auto self = shared_from_this();
	_session->api().request(MTPmessages_GetHistory(
		_part->input(),
		MTP_int(_offset.bare),
		MTP_int(0), // offset_date
		MTP_int(0), // add_offset
		MTP_int(kPage),
		MTP_int(0), // max_id
		MTP_int(0), // min_id
		MTP_long(0) // hash
	)).done([=](const MTPmessages_Messages &result) {
		self->gotPage(Read(result));
	}).fail([=](const MTP::Error &error) {
		// The part from before the group became a supergroup can be out of
		// reach.
		self->finish((self->_part == self->_peer)
			? error.type()
			: QString());
	}).send();
}

void Clearing::gotPage(Page &&page) {
	if (_stopped) {
		return;
	} else if (!page.count) {
		++_pass;
		const auto migrated = _peer->migrateFrom();
		if (_offset && _removed > _removedBefore && _pass < kMostPasses) {
			// Something could be written meanwhile.
			_offset = 0;
			_removedBefore = _removed;
			nextPage();
		} else if (migrated && _part == _peer) {
			_part = migrated;
			_offset = 0;
			_pass = 0;
			_removedBefore = _removed;
			nextPage();
		} else {
			finish(QString());
		}
		return;
	}
	_offset = page.lowest;
	const auto &keep = (_part == _peer) ? _keep : _keepOld;
	page.messages.erase(
		ranges::remove_if(page.messages, [&](MsgId id) {
			return keep.contains(id);
		}),
		end(page.messages));
	page.topics.erase(
		ranges::remove_if(page.topics, [&](MsgId id) {
			return _keepTopics.contains(id);
		}),
		end(page.topics));
	const auto self = shared_from_this();
	const auto topics = std::move(page.topics);
	remove(std::move(page.messages), [=] {
		self->removeTopics(topics, [=] {
			self->nextPage();
		});
	});
}

void Clearing::remove(std::vector<MsgId> ids, Fn<void()> then) {
	if (_stopped) {
		return;
	} else if (ids.empty()) {
		then();
		return;
	}
	const auto self = shared_from_this();
	const auto part = _part;
	const auto done = [=](const MTPmessages_AffectedMessages &result) {
		self->_session->api().applyAffectedMessages(part, result);
		self->removed(ids);
		then();
	};
	const auto fail = [=](const MTP::Error &error) {
		if (!Refused(error.type())) {
			self->finish(error.type());
		} else if (ids.size() > 1) {
			// One of them can't be deleted, the others can.
			const auto middle = begin(ids) + (ids.size() / 2);
			const auto second = std::vector<MsgId>(middle, end(ids));
			self->remove({ begin(ids), middle }, [=] {
				self->remove(second, then);
			});
		} else if (++self->_refused > kTooManyRefused) {
			self->finish(error.type());
		} else {
			then();
		}
	};
	auto list = QVector<MTPint>();
	list.reserve(ids.size());
	for (const auto &id : ids) {
		list.push_back(MTP_int(id.bare));
	}
	if (const auto channel = part->asChannel()) {
		_session->api().request(MTPchannels_DeleteMessages(
			channel->inputChannel(),
			MTP_vector<MTPint>(list)
		)).done(done).fail(fail).send();
	} else {
		using Flag = MTPmessages_DeleteMessages::Flag;
		_session->api().request(MTPmessages_DeleteMessages(
			MTP_flags(Flag::f_revoke),
			MTP_vector<MTPint>(list)
		)).done(done).fail(fail).send();
	}
}

void Clearing::removeTopics(std::vector<MsgId> ids, Fn<void()> then) {
	if (_stopped) {
		return;
	} else if (ids.empty()) {
		then();
		return;
	}
	const auto self = shared_from_this();
	const auto part = _part;
	const auto id = ids.back();
	auto rest = ids;
	rest.pop_back();
	_session->api().request(MTPmessages_DeleteTopicHistory(
		part->input(),
		MTP_int(id.bare)
	)).done([=](const MTPmessages_AffectedHistory &result) {
		const auto left = self->_session->api().applyAffectedHistory(
			part,
			result);
		if (left > 0) {
			self->removeTopics(ids, then);
			return;
		}
		self->removed({ id });
		self->removeTopics(rest, then);
	}).fail([=](const MTP::Error &error) {
		if (++self->_refused > kTooManyRefused) {
			self->finish(error.type());
		} else {
			self->removeTopics(rest, then);
		}
	}).send();
}

void Clearing::removed(const std::vector<MsgId> &ids) {
	_removed += int(ids.size());
	refresh();

	auto items = std::vector<not_null<HistoryItem*>>();
	for (const auto &id : ids) {
		if (const auto item = _session->data().message(_part, id)) {
			items.push_back(item);
		}
	}
	if (items.empty()) {
		return;
	}
	_session->data().notifyItemsAboutToBeDestroyed(items);
	for (const auto &item : items) {
		item->destroy();
	}
	_session->data().history(_part)->requestChatListMessage();
}

// What others had deleted before and this computer has kept goes too, except
// what was marked.
void Clearing::forgetDeleted(not_null<PeerData*> peer) {
	auto after = TimeId();
	for (const auto &date : _keepDates[peer]) {
		AyuMessages::clearDeletedMessagesByDates(peer, after, date);
		after = date;
	}
	AyuMessages::clearDeletedMessagesByDates(
		peer,
		after,
		std::numeric_limits<TimeId>::max());

	const auto &keep = (peer == _peer) ? _keep : _keepOld;
	const auto history = _session->data().history(peer);
	auto items = std::vector<not_null<HistoryItem*>>();
	for (const auto &block : history->blocks) {
		for (const auto &view : block->messages) {
			const auto item = view->data();
			if (item->isDeleted() && !keep.contains(item->id)) {
				items.push_back(item);
			}
		}
	}
	if (!items.empty()) {
		_session->data().notifyItemsAboutToBeDestroyed(items);
		for (const auto &item : items) {
			item->destroy();
		}
	}
	_session->data().histories().requestDialogEntry(history);
}

void Clearing::finish(const QString &error) {
	if (_stopped) {
		return;
	}
	_stopped = true;
	Running.remove(_peer);
	if (error.isEmpty() && _keepsSome) {
		if (const auto migrated = _peer->migrateFrom()) {
			forgetDeleted(migrated);
		}
		forgetDeleted(_peer);
		toast(Text(
			"Cleared for everyone, exceptions: ",
			"Очищено у всех, исключения остались: ")
			+ Number(exceptions())
			+ (_refused
				? (Text(
					". Telegram refused to delete ",
					". Telegram не дал удалить ")
					+ Number(_refused))
				: QString()));
	} else if (error.isEmpty()) {
		// What this computer keeps goes too, also the messages that others
		// had deleted before.
		const auto clear = [&](not_null<PeerData*> peer) {
			AyuMessages::clearDeletedMessages(peer, 0);
			const auto history = _session->data().history(peer);
			history->clear(History::ClearType::ClearHistory);
			_session->data().histories().requestDialogEntry(history);
		};
		if (const auto migrated = _peer->migrateFrom()) {
			clear(migrated);
		}
		clear(_peer);
		toast(_refused
			? (Text(
				"Cleared for everyone. Telegram refused to delete ",
				"Очищено у всех. Telegram не дал удалить ")
				+ Number(_refused))
			: Text(
				"The history is cleared for everyone",
				"История очищена у всех"));
	} else {
		toast(Text("Stopped at ", "Остановилось на ")
			+ Number(_removed)
			+ Text(". Telegram answered: ", ". Telegram ответил: ")
			+ error);
	}
	_finished.fire({});
}

void Clearing::stop() {
	if (_stopped) {
		return;
	}
	_stopped = true;
	Running.remove(_peer);
	toast(Text("Stopped. Deleted: ", "Остановлено. Удалено: ")
		+ Number(_removed));
	_finished.fire({});
}

void Clearing::refresh() {
	_status = Text("Deleted ", "Удалено ")
		+ Number(_removed)
		+ Text(" of about ", " примерно из ")
		+ Number(std::max(_total, _removed))
		+ Text(
			".\n\nDon't close LuxGram until it is done.",
			".\n\nНе закрывай LuxGram, пока не закончится.");
}

void Clearing::toast(const QString &text) {
	if (const auto controller = _controller.get()) {
		controller->showToast(text);
	}
}

void ProgressBox(
		not_null<Ui::GenericBox*> box,
		std::shared_ptr<Clearing> work) {
	box->setTitle(TextValue("Clearing for everyone", "Очищаю у всех"));
	box->setWidth(st::boxWidth);
	box->setCloseByOutsideClick(false);
	box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		work->status(),
		st::boxLabel));
	work->finished() | rpl::on_next([=] {
		box->closeBox();
	}, box->lifetime());
	box->addButton(TextValue("Hide", "Скрыть"), [=] {
		box->closeBox();
	});
	box->addLeftButton(TextValue("Stop", "Остановить"), [=] {
		work->stop();
	}, st::attentionBoxButton);
}

void AskAgain(
		not_null<Window::SessionController*> controller,
		std::shared_ptr<Clearing> work,
		int total) {
	const auto weak = base::make_weak(controller);
	controller->show(Ui::MakeConfirmBox({
		.text = Text("About ", "Будет удалено примерно ")
			+ Number(total)
			+ Text(
				" messages will be deleted. They can't be brought back.",
				" сообщений. Вернуть их нельзя.")
			+ (work->exceptions()
				? (Text("\n\nExceptions: ", "\n\nИсключения: ")
					+ Number(work->exceptions())
					+ Text(
						". They will not be deleted.",
						". Они не удалятся."))
				: QString()),
		.confirmed = [=](Fn<void()> &&close) {
			close();
			work->start();
			if (const auto strong = weak.get()) {
				strong->show(Box(ProgressBox, work));
			}
		},
		.confirmText = tr::lng_box_delete(),
		.confirmStyle = &st::attentionBoxButton,
		.title = Text("Delete for everyone?", "Точно удалить у всех?"),
	}));
}

// Opens the chat so that the messages which stay can be marked in it.
void ChooseExceptions(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> peer) {
	const auto weak = base::make_weak(controller);
	auto input = Data::ReportInput();
	input.optionId = "lux_exceptions"_q;
	input.optionText = Text("Exceptions", "Исключения");
	input.exceptions = [=](std::vector<FullMsgId> ids) {
		const auto strong = weak.get();
		if (!strong || ids.empty()) {
			return;
		}
		const auto work = std::make_shared<Clearing>(strong, peer);
		work->setExceptions(ids);
		work->count([=](int total) {
			if (const auto strong = weak.get()) {
				AskAgain(strong, work, total);
			}
		});
	};
	// Without a callback the choosing is over before it begins.
	controller->showChooseReportMessages(
		peer,
		std::move(input),
		[](std::vector<MsgId>) {});
}

} // namespace

QString ExceptionsHint() {
	return Text("Mark what will not be deleted", "Отметь, что не удалится");
}

QString ExceptionsButton(int count) {
	return count
		? (Text("Clear, except ", "Очистить, кроме ") + Number(count))
		: Text("Clear, except…", "Очистить, кроме…");
}

bool CanClearForAll(not_null<PeerData*> peer) {
	if (const auto channel = peer->asChannel()) {
		return !channel->isMonoforum()
			&& channel->amIn()
			&& channel->canDeleteMessages();
	} else if (const auto chat = peer->asChat()) {
		return chat->amIn() && chat->canDeleteMessages();
	}
	return false;
}

void AskClearForAll(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> peer) {
	if (const auto i = Running.find(peer); i != end(Running)) {
		if (const auto work = i->second.lock()) {
			controller->show(Box(ProgressBox, work));
			return;
		}
		Running.erase(i);
	}
	const auto channel = peer->asChannel();
	const auto broadcast = channel && !channel->isMegagroup();
	const auto onlyMe = !channel || (!broadcast && !channel->isPublic());
	const auto weak = base::make_weak(controller);
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(TextValue("Clear history", "Очистить историю"));
		box->setWidth(st::boxWidth);
		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			(broadcast
				? Text(
					"Delete all posts of “%1” for all subscribers?\n\n"
					"The channel itself, its subscribers, admins, rights and"
					" link stay.",
					"Удалить все посты в канале «%1» у всех подписчиков?\n\n"
					"Сам канал, подписчики, админы, права и ссылка"
					" останутся.")
				: Text(
					"Delete all messages of “%1” for all members?\n\n"
					"The group itself, its members, admins, rights and link"
					" stay.",
					"Удалить все сообщения в группе «%1» у всех"
					" участников?\n\n"
					"Сама группа, участники, админы, права и ссылка"
					" останутся.")).arg(peer->name()),
			st::boxLabel));
		const auto except = box->addRow(object_ptr<Ui::RoundButton>(
			box,
			rpl::single(ExceptionsButton(0)),
			st::defaultLightButton),
			// The text of the button stands under the text above it.
			style::margins(
				st::boxRowPadding.left() + st::defaultLightButton.width / 2,
				st::boxRowPadding.top(),
				st::boxRowPadding.right(),
				st::boxRowPadding.bottom()));
		except->setClickedCallback([=] {
			box->closeBox();
			if (const auto strong = weak.get()) {
				ChooseExceptions(strong, peer);
			}
		});
		box->addButton(TextValue("For everyone", "У всех"), [=] {
			const auto strong = weak.get();
			box->closeBox();
			if (!strong) {
				return;
			}
			const auto work = std::make_shared<Clearing>(strong, peer);
			work->count([=](int total) {
				if (const auto strong = weak.get()) {
					AskAgain(strong, work, total);
				}
			});
		}, st::attentionBoxButton);
		box->addButton(tr::lng_cancel(), [=] {
			box->closeBox();
		});
		if (onlyMe) {
			box->addLeftButton(TextValue("Only for me", "Только у меня"), [=] {
				box->closeBox();
				peer->session().api().clearHistory(peer, false);
			});
		}
	}));
}

} // namespace Lux
