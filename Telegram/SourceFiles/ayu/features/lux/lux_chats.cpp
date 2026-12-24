// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_chats.h"

#include "ayu/ayu_settings.h"
#include "ayu/features/lux/lux_text.h"
#include "base/openssl_help.h"
#include "base/random.h"
#include "base/unixtime.h"
#include "core/application.h"
#include "data/data_channel.h"
#include "data/data_forum.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "data/data_thread.h"
#include "history/history.h"
#include "history/view/history_view_chat_section.h"
#include "history/view/history_view_scheduled_section.h"
#include "info/info_content_widget.h"
#include "info/info_controller.h"
#include "info/info_memento.h"
#include "lang/lang_keys.h"
#include "main/main_domain.h"
#include "main/main_account.h"
#include "main/main_session.h"
#include "ui/layers/generic_box.h"
#include "ui/ui_utility.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/fields/password_input.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_controller.h"
#include "window/window_separate_id.h"
#include "window/window_session_controller.h"

#include "settings/settings_common.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSaveFile>
#include <QtGui/QtEvents>
#include <QtWidgets/QWidget>

namespace Lux {
namespace {

constexpr auto kRounds = 200'000;
constexpr auto kMostRounds = 10'000'000;
constexpr auto kSaltSize = 16;
constexpr auto kShortest = 4;
constexpr auto kFreeTries = 5;
constexpr auto kFirstPause = 30;
constexpr auto kLongestPause = 30 * 60;

struct Rule {
	ChatGhost ghost = ChatGhost::Common;
	QByteArray salt;
	QByteArray hash;
	int rounds = 0;
	int failed = 0;
	TimeId until = 0;
	bool open = false; // Never saved.

	[[nodiscard]] bool password() const {
		return !hash.isEmpty();
	}
	[[nodiscard]] bool empty() const {
		return (ghost == ChatGhost::Common) && !password();
	}
};

// The account and the chat.
using Key = std::pair<uint64, uint64>;

[[nodiscard]] QString FilePath() {
	return cWorkingDir() + u"tdata/lux_chats.json"_q;
}

class Rules final {
public:
	[[nodiscard]] static Rules &Instance() {
		static auto result = Rules();
		return result;
	}

	[[nodiscard]] const Rule *find(const Key &key) const {
		const auto i = _map.find(key);
		return (i != end(_map)) ? &i->second : nullptr;
	}

	template <typename Change>
	void change(const Key &key, Change &&change) {
		auto &rule = _map[key];
		change(rule);
		if (rule.empty()) {
			_map.remove(key);
		}
		save();
	}

	void setOpen(const Key &key) {
		const auto i = _map.find(key);
		if (i != end(_map)) {
			i->second.open = true;
		}
	}

	// Returns false when all of them were closed already.
	[[nodiscard]] bool closeAll() {
		auto result = false;
		for (auto &[key, rule] : _map) {
			if (rule.open) {
				rule.open = false;
				result = true;
			}
		}
		return result;
	}

	[[nodiscard]] const base::flat_map<Key, Rule> &all() const {
		return _map;
	}

	rpl::event_stream<> closed;

private:
	Rules() {
		load();
	}

	void load();
	void save() const;

	base::flat_map<Key, Rule> _map;

};

void Rules::load() {
	auto file = QFile(FilePath());
	if (!file.open(QIODevice::ReadOnly)) {
		return;
	}
	const auto list = QJsonDocument::fromJson(file.readAll()).array();
	for (const auto &value : list) {
		const auto object = value.toObject();
		const auto key = Key(
			object["account"].toString().toULongLong(),
			object["chat"].toString().toULongLong());
		if (!key.first || !key.second) {
			continue;
		}
		auto rule = Rule();
		const auto ghost = object["ghost"].toInt();
		if (ghost == int(ChatGhost::Always)
			|| ghost == int(ChatGhost::Never)) {
			rule.ghost = ChatGhost(ghost);
		}
		rule.salt = QByteArray::fromBase64(
			object["salt"].toString().toLatin1());
		rule.hash = QByteArray::fromBase64(
			object["hash"].toString().toLatin1());
		rule.rounds = std::clamp(object["rounds"].toInt(), 1, kMostRounds);
		rule.failed = std::max(object["failed"].toInt(), 0);
		rule.until = object["until"].toInt();
		if (!rule.empty()) {
			_map.emplace(key, std::move(rule));
		}
	}
}

void Rules::save() const {
	auto list = QJsonArray();
	for (const auto &[key, rule] : _map) {
		auto object = QJsonObject{
			{ "account", QString::number(key.first) },
			{ "chat", QString::number(key.second) },
			{ "ghost", int(rule.ghost) },
		};
		if (rule.password()) {
			object["salt"] = QString::fromLatin1(rule.salt.toBase64());
			object["hash"] = QString::fromLatin1(rule.hash.toBase64());
			object["rounds"] = rule.rounds;
			object["failed"] = rule.failed;
			object["until"] = int(rule.until);
		}
		list.push_back(object);
	}
	auto file = QSaveFile(FilePath());
	if (!file.open(QIODevice::WriteOnly)) {
		LOG(("Lux: could not save the rules of the chats."));
		return;
	}
	file.write(QJsonDocument(list).toJson());
	if (!file.commit()) {
		LOG(("Lux: could not save the rules of the chats."));
	}
}

// A group that became a supergroup keeps its rules.
[[nodiscard]] not_null<const PeerData*> Newest(
		not_null<const PeerData*> peer) {
	const auto migrated = peer->migrateTo();
	return migrated ? not_null<const PeerData*>(migrated) : peer;
}

[[nodiscard]] Key KeyOf(not_null<const PeerData*> peer) {
	return Key(
		peer->session().userId().bare,
		uint64(Newest(peer)->id.value));
}

[[nodiscard]] const Rule *Find(not_null<const PeerData*> peer) {
	return Rules::Instance().find(KeyOf(peer));
}

[[nodiscard]] QByteArray Hash(
		const QString &password,
		const QByteArray &salt,
		int rounds) {
	const auto utf = password.toUtf8();
	const auto result = openssl::Pbkdf2Sha512(
		bytes::make_span(utf),
		bytes::make_span(salt),
		rounds);
	return QByteArray(
		reinterpret_cast<const char*>(result.data()),
		int(result.size()));
}

[[nodiscard]] bool Same(const QByteArray &a, const QByteArray &b) {
	if (a.size() != b.size()) {
		return false;
	}
	auto difference = 0;
	for (auto i = 0; i != int(a.size()); ++i) {
		difference |= uchar(a[i]) ^ uchar(b[i]);
	}
	return !difference;
}

void RefreshRow(not_null<const PeerData*> peer) {
	const auto newest = Newest(peer);
	if (const auto history = newest->owner().historyLoaded(newest->id)) {
		history->updateChatListEntry();
	}
}

void SetPassword(
		not_null<const PeerData*> peer,
		const QString &password) {
	auto salt = QByteArray(kSaltSize, Qt::Uninitialized);
	base::RandomFill(bytes::make_detached_span(salt));
	auto hash = Hash(password, salt, kRounds);
	Rules::Instance().change(KeyOf(peer), [&](Rule &rule) {
		rule.salt = std::move(salt);
		rule.hash = std::move(hash);
		rule.rounds = kRounds;
		rule.failed = 0;
		rule.until = 0;
		rule.open = true; // Until LuxGram is hidden.
	});
	RefreshRow(peer);
}

void RemovePassword(not_null<const PeerData*> peer) {
	Rules::Instance().change(KeyOf(peer), [](Rule &rule) {
		const auto ghost = rule.ghost;
		rule = Rule();
		rule.ghost = ghost;
	});
	RefreshRow(peer);
}

// An empty string when the password is right, otherwise what is wrong.
[[nodiscard]] QString Try(
		not_null<const PeerData*> peer,
		const QString &password) {
	const auto rule = Find(peer);
	if (!rule || !rule->password()) {
		return QString();
	}
	const auto pause = [](int seconds) {
		return (seconds >= 120)
			? Text("Too many tries. Wait %1 min.", "Много попыток. Подожди %1 мин.").arg((seconds + 59) / 60)
			: Text("Too many tries. Wait %1 sec.", "Много попыток. Подожди %1 сек.").arg(seconds);
	};
	const auto now = base::unixtime::now();
	const auto left = std::min(rule->until - now, kLongestPause);
	if (left > 0) {
		return pause(left);
	}
	const auto key = KeyOf(peer);
	if (Same(Hash(password, rule->salt, rule->rounds), rule->hash)) {
		if (rule->failed || rule->until) {
			Rules::Instance().change(key, [](Rule &rule) {
				rule.failed = 0;
				rule.until = 0;
			});
		}
		Rules::Instance().setOpen(key);
		RefreshRow(peer);
		return QString();
	}
	const auto failed = rule->failed + 1;
	const auto wait = (failed < kFreeTries)
		? 0
		: std::min(
			kFirstPause << std::min(failed - kFreeTries, 10),
			kLongestPause);
	Rules::Instance().change(key, [&](Rule &rule) {
		rule.failed = failed;
		rule.until = wait ? (now + wait) : 0;
	});
	return wait
		? pause(wait)
		: Text("Wrong password", "Неверный пароль");
}

struct PasswordBoxArgs {
	rpl::producer<QString> title;
	QString about;
	rpl::producer<QString> button;
	bool twice = false;
	Fn<QString(const QString &)> check; // Returns what is wrong.
	Fn<void()> done;
};

void PasswordBox(not_null<Ui::GenericBox*> box, PasswordBoxArgs &&args) {
	box->setTitle(std::move(args.title));
	box->setWidth(st::boxWidth);
	if (!args.about.isEmpty()) {
		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			args.about,
			st::boxLabel));
	}
	const auto add = [&](rpl::producer<QString> placeholder) {
		const auto &st = st::defaultInputField;
		const auto row = box->addRow(object_ptr<Ui::RpWidget>(box));
		row->resize(row->width(), st.heightMin);
		const auto field = Ui::CreateChild<Ui::PasswordInput>(
			row,
			st,
			std::move(placeholder));
		row->widthValue() | rpl::on_next([=](int width) {
			field->resize(width, field->height());
			field->moveToLeft(0, 0, width);
		}, row->lifetime());
		return field;
	};
	const auto first = add(TextValue("Password", "Пароль"));
	auto second = (Ui::PasswordInput*)nullptr;
	if (args.twice) {
		second = add(TextValue("Once more", "Ещё раз"));
	}
	const auto error = box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		QString(),
		st::settingLocalPasscodeError));
	error->hide();

	const auto wrong = [=](not_null<Ui::PasswordInput*> field, QString text) {
		error->setText(text);
		error->show();
		field->selectAll();
		field->showError();
	};
	const auto check = args.check;
	const auto done = args.done;
	const auto submit = [=] {
		const auto password = first->getLastText();
		if (password.isEmpty()) {
			first->showError();
			return;
		} else if (second) {
			if (password.size() < kShortest) {
				wrong(first, Text(
					"At least 4 characters",
					"Не меньше 4 символов"));
				return;
			} else if (second->getLastText() != password) {
				wrong(second, Text(
					"The passwords are different",
					"Пароли не совпадают"));
				return;
			}
		}
		const auto problem = check(password);
		if (!problem.isEmpty()) {
			wrong(first, problem);
			return;
		}
		const auto next = done; // This box may be gone after that.
		box->closeBox();
		if (next) {
			next();
		}
	};
	QObject::connect(first, &Ui::MaskedInputField::submitted, [=] {
		if (second && second->getLastText().isEmpty()) {
			second->setFocus();
		} else {
			submit();
		}
	});
	if (second) {
		QObject::connect(second, &Ui::MaskedInputField::submitted, submit);
	}
	const auto hide = [=] {
		error->hide();
	};
	QObject::connect(first, &Ui::MaskedInputField::changed, hide);
	if (second) {
		QObject::connect(second, &Ui::MaskedInputField::changed, hide);
	}
	box->setFocusCallback([=] {
		first->setFocusFast();
	});
	box->addButton(std::move(args.button), submit);
	box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
}

void RulesBox(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> peer) {
	box->setTitle(TextValue("Ghost and password", "Призрак и пароль"));
	box->setWidth(st::boxWideWidth);

	const auto layout = box->verticalLayout();
	Ui::AddSubsectionTitle(
		layout,
		TextValue("Ghost mode in this chat", "Призрак в этом чате"));
	const auto group = std::make_shared<Ui::RadioenumGroup<ChatGhost>>(
		GhostIn(peer));
	const auto option = [&](ChatGhost value, const QString &text) {
		layout->add(
			object_ptr<Ui::Radioenum<ChatGhost>>(
				layout,
				group,
				value,
				text,
				st::settingsSendType),
			st::settingsSendTypePadding);
	};
	option(
		ChatGhost::Common,
		Text("As in the settings", "Как в настройках"));
	option(
		ChatGhost::Always,
		Text("Always a ghost here", "Всегда призрак"));
	option(
		ChatGhost::Never,
		Text("Never a ghost here", "Без призрака"));
	group->setChangedCallback([=](ChatGhost value) {
		SetGhostIn(peer, value);
	});
	Ui::AddSkip(layout);
	Ui::AddDividerText(layout, TextValue(
		"A ghost is not seen reading, typing and watching stories. “Online” "
		"can only be hidden from everybody at once.",
		"У призрака не видно, что он прочитал, что печатает и что смотрит "
		"истории. «В сети» скрывается только сразу от всех."));
	Ui::AddSkip(layout);

	const auto has = ChatHasPassword(peer);
	const auto button = Settings::AddButtonWithIcon(
		layout,
		(has
			? TextValue("Remove the password", "Убрать пароль")
			: TextValue("Set a password", "Поставить пароль")),
		st::settingsButton,
		{ &st::menuIconLock });
	button->setClickedCallback([=] {
		const auto show = controller->uiShow();
		box->closeBox();
		if (has) {
			show->show(Box(PasswordBox, PasswordBoxArgs{
				.title = TextValue("Remove the password", "Убрать пароль"),
				.button = TextValue("Remove", "Убрать"),
				.check = [=](const QString &password) {
					return Try(peer, password);
				},
				.done = [=] {
					RemovePassword(peer);
					show->showToast(Text(
						"The password is removed",
						"Пароль убран"));
				},
			}));
		} else {
			show->show(Box(PasswordBox, PasswordBoxArgs{
				.title = TextValue(
					"Password for this chat",
					"Пароль на этот чат"),
				.about = Text(
					"In this LuxGram the chat will open only with it. Don't "
					"forget it: it can't be restored.",
					"В этом LuxGram чат будет открываться только с ним. Не "
					"забудь его: восстановить нельзя."),
				.button = TextValue("Set", "Поставить"),
				.twice = true,
				.check = [=](const QString &password) {
					SetPassword(peer, password);
					return QString();
				},
				.done = [=] {
					show->showToast(Text(
						"The password is set. The chat closes when you hide "
						"LuxGram.",
						"Пароль стоит. Чат закроется, когда свернёшь "
						"LuxGram."));
				},
			}));
		}
	});
	Ui::AddSkip(layout);
	Ui::AddDividerText(layout, TextValue(
		"The list of chats and notifications show no text of its messages. "
		"This keeps curious people away, the files of LuxGram on the disk "
		"are not encrypted with this password.",
		"В списке чатов и уведомлениях не будет текста сообщений. Это защита "
		"от любопытных: файлы LuxGram на диске этим паролем не шифруются."));

	box->addButton(tr::lng_box_ok(), [=] { box->closeBox(); });
}

void CloseChats() {
	if (!Core::IsAppLaunched() || Core::Quitting()) {
		return;
	}
	auto &rules = Rules::Instance();
	if (!rules.closeAll()) {
		return;
	}
	Core::App().hideMediaView();
	for (const auto &[index, account] : Core::App().domain().accounts()) {
		if (const auto session = account->maybeSession()) {
			for (const auto &[key, rule] : rules.all()) {
				if (key.first != session->userId().bare) {
					continue;
				} else if (const auto history = session->data().historyLoaded(
						PeerId(PeerIdHelper{ key.second }))) {
					history->updateChatListEntry();
				}
			}
		}
	}
	rules.closed.fire({});
}

class Watcher final : public QObject {
public:
	explicit Watcher(not_null<QWidget*> window) : QObject(window) {
		All().push_back(window.get());
		window->installEventFilter(this);
		Core::App().passcodeLockChanges(
		) | rpl::on_next([](bool locked) {
			if (locked) {
				CloseChats();
			}
		}, _lifetime);
	}

protected:
	bool eventFilter(QObject *object, QEvent *e) override {
		if (e->type() == QEvent::Hide
			|| e->type() == QEvent::WindowStateChange) {
			Ui::PostponeCall(this, [] { Check(); });
		}
		return QObject::eventFilter(object, e);
	}

private:
	[[nodiscard]] static std::vector<QPointer<QWidget>> &All() {
		static auto result = std::vector<QPointer<QWidget>>();
		return result;
	}

	static void Check() {
		for (const auto &window : All()) {
			if (window && window->isVisible() && !window->isMinimized()) {
				return;
			}
		}
		CloseChats();
	}

	rpl::lifetime _lifetime;

};

} // namespace

ChatGhost GhostIn(not_null<const PeerData*> peer) {
	const auto rule = Find(peer);
	return rule ? rule->ghost : ChatGhost::Common;
}

void SetGhostIn(not_null<const PeerData*> peer, ChatGhost ghost) {
	if (GhostIn(peer) != ghost) {
		Rules::Instance().change(KeyOf(peer), [&](Rule &rule) {
			rule.ghost = ghost;
		});
	}
}

bool SendsRead(not_null<const PeerData*> peer) {
	const auto ghost = GhostIn(peer);
	return (ghost == ChatGhost::Common)
		? AyuSettings::ghost(&peer->session()).sendReadMessages()
		: (ghost == ChatGhost::Never);
}

bool SendsTyping(not_null<const PeerData*> peer) {
	const auto ghost = GhostIn(peer);
	return (ghost == ChatGhost::Common)
		? AyuSettings::ghost(&peer->session()).sendUploadProgress()
		: (ghost == ChatGhost::Never);
}

bool SendsStoryViews(not_null<const PeerData*> peer) {
	const auto ghost = GhostIn(peer);
	return (ghost == ChatGhost::Common)
		? AyuSettings::ghost(&peer->session()).sendReadStories()
		: (ghost == ChatGhost::Never);
}

bool ChatHasPassword(not_null<const PeerData*> peer) {
	const auto rule = Find(peer);
	return rule && rule->password();
}

bool ChatLocked(not_null<const PeerData*> peer) {
	const auto rule = Find(peer);
	return rule && rule->password() && !rule->open;
}

QString CoveredText() {
	return Text("Closed with a password", "Закрыто паролем");
}

bool AskChatPassword(
		not_null<Window::SessionController*> controller,
		const PeerData *peer,
		Fn<void()> open) {
	if (!peer || !ChatLocked(peer)) {
		return false;
	}
	controller->uiShow()->show(Box(PasswordBox, PasswordBoxArgs{
		.title = rpl::single(Newest(peer)->name()),
		.about = Text(
			"This chat is closed with a password.",
			"Этот чат закрыт паролем."),
		.button = TextValue("Open", "Открыть"),
		.check = [=](const QString &password) {
			return Try(peer, password);
		},
		.done = crl::guard(controller, std::move(open)),
	}));
	return true;
}

PeerData *PeerOfPage(not_null<Window::SectionMemento*> page) {
	const auto raw = page.get();
	if (const auto chat = dynamic_cast<HistoryView::ChatMemento*>(raw)) {
		return chat->id().history->peer;
	} else if (const auto scheduled
		= dynamic_cast<HistoryView::ScheduledMemento*>(raw)) {
		return scheduled->getHistory()->peer;
	} else if (const auto info = dynamic_cast<Info::Memento*>(raw)) {
		return info->stackSize() ? info->content()->peer() : nullptr;
	}
	return nullptr;
}

void ShowChatRules(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> peer) {
	const auto show = [=] {
		controller->show(Box(RulesBox, controller, peer));
	};
	if (!AskChatPassword(controller, peer, show)) {
		show();
	}
}

void WatchChats(not_null<QWidget*> window) {
	new Watcher(window);
}

void LeaveLockedChats(
		not_null<Window::SessionController*> controller,
		rpl::lifetime &lifetime) {
	Rules::Instance().closed.events(
	) | rpl::on_next([=] {
		const auto locked = [](PeerData *peer) {
			return peer && ChatLocked(peer);
		};
		const auto thread = controller->windowId().thread;
		if (thread && locked(thread->owningHistory()->peer)) {
			crl::on_main(controller, [=] {
				Core::App().closeWindow(&controller->window());
			});
			return;
		}
		const auto active = controller->activeChatCurrent();
		const auto forum = controller->shownForum().current();
		controller->window().hideSettingsAndLayer(anim::type::instant);
		if (locked(active.peer())
			|| (active.owningHistory()
				&& locked(active.owningHistory()->peer))) {
			controller->clearSectionStack(Window::SectionShow(
				Window::SectionShow::Way::ClearStack,
				anim::type::instant));
		}
		if (forum && locked(forum->peer())) {
			controller->closeForum();
		}
	}, lifetime);
}

} // namespace Lux
