// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_update.h"

#include "ayu/features/lux/lux_text.h"
#include "ayu/features/lux/patch/lux_patch.h"
#include "base/timer.h"
#include "base/unixtime.h"
#include "base/zlib_help.h"
#include "core/application.h"
#include "core/version.h"
#include "settings.h"
#include "ui/boxes/confirm_box.h"
#include "ui/text/format_values.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QTimer>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/pem.h>

// Made by CMake from the options LUXGRAM_UPDATES and LUXGRAM_CHANNEL.
#include "lux_update_address.h"

namespace Lux::Update {
namespace {

// The number of this build. It is compared with the newest published one.
constexpr auto kBuild = 23;

constexpr auto kFirstCheck = 20 * crl::time(1000);
constexpr auto kPeriod = TimeId(12 * 60 * 60);
constexpr auto kFresh = TimeId(60);
constexpr auto kLook = 30 * 60 * crl::time(1000);
constexpr auto kTimeout = std::chrono::seconds(30);
constexpr auto kListLimit = 64 * 1024;
constexpr auto kSizeLimit = qint64(400) * 1024 * 1024;
constexpr auto kPartsLimit = 32;
constexpr auto kTries = 4;
constexpr auto kBlock = 1024 * 1024;
constexpr auto kToast = 5 * crl::time(1000);

// The other half of the key is only on the computer of the author, so nobody
// else can make an update that this program would accept.
constexpr auto kPublicKey = R"key(
-----BEGIN PUBLIC KEY-----
MIICIjANBgkqhkiG9w0BAQEFAAOCAg8AMIICCgKCAgEA2to/BeKLexMI4IHNfnF3
vVpzxKtRBlY4LsrsQg3i3+8R0BWWQGs4UBLXfY4iGwDTuqJTT5q+vb8inReLFjEs
jKeH3gEXQ6gT6fDHZAUWcIPSlO+1N2UbE3VZ9KrLHliH7VwIGNmBZcmhnUlEm3Sg
LCHBtlhgVu43pROtMVnS+ItbxQzy3lzZzFqjZAXLEZCeKW8CkfJYGCPr6Sq0tUsg
pVLb0JerkadFH5j/Qwxho+O1HxWDL9hxT+4DP7muGeON1uWTPH2ZkVSftfzTc/Mi
NtkRXp5ds8innxVgawOYxAiXsKWtBF0KefYeQZEEXVBCkcW9LC8LhEpU6Iv6/8o1
S1++Nj0K3KixjXPrdukKWsrkCORlXPItB4EMiOVY5kevnR9W4l4z9KvlW66ud0WR
wKoj0ZE5Rod5db419sLOtLuk9HH7Rc16lC1eZwW7uqT+PyocaKCUjqv2sMvFj9y0
gkbbexlXpGywGXQeTw1or2fNPJkLG4lN1ygFXugi3SV3cKqkVIwEH9Usf3mHMUfc
C7ABEovHTUi6106aY+ffgATTEDdG4befEz1ruc6/Y/cC+908WdNUc9wUM9urzc6l
2OFgBo4DwzINP3IDf0GCkjuinH7Qnx9IVOiUZ7eGOa/va827tfqu4TNnr+J/BXdp
a0/czreDRIeUSejfmB0liGUCAwEAAQ==
-----END PUBLIC KEY-----
)key";

struct File {
	QString name;
	QString sha256;
};

// What has changed since the installed version, instead of the whole program.
struct Patch {
	QString file;
	QString sha256;
	qint64 size = 0;
	std::vector<File> files;
};

struct Version {
	int build = 0;
	QString name;
	QString news;
	QString sha256;
	qint64 size = 0;
	QStringList parts;
	std::optional<Patch> patch;

	[[nodiscard]] qint64 download() const {
		return patch ? patch->size : size;
	}
};

[[nodiscard]] QString StatePath() {
	return cWorkingDir() + u"tdata/lux_update.json"_q;
}

[[nodiscard]] QString DownloadPath(const Version &version) {
	return cWorkingDir()
		+ u"tdata/lux_update_%1.zip"_q.arg(version.build);
}

[[nodiscard]] QString PatchPath(const Version &version) {
	return cWorkingDir()
		+ u"tdata/lux_update_%1.patch"_q.arg(version.build);
}

// Next to the program, so that the files can be just renamed later.
[[nodiscard]] QString UnpackedPath() {
	return cExeDir() + u"lux-update/"_q;
}

[[nodiscard]] QString ProgramName() {
	return u"LuxGram.exe"_q;
}

[[nodiscard]] QJsonObject ReadState() {
	auto file = QFile(StatePath());
	return file.open(QIODevice::ReadOnly)
		? QJsonDocument::fromJson(file.read(kListLimit)).object()
		: QJsonObject();
}

void WriteState(const QString &key, const QJsonValue &value) {
	auto state = ReadState();
	state.insert(key, value);
	auto file = QSaveFile(StatePath());
	if (file.open(QIODevice::WriteOnly)) {
		file.write(QJsonDocument(state).toJson());
		file.commit();
	}
}

[[nodiscard]] bool SignedByAuthor(
		const QByteArray &text,
		const QByteArray &signature) {
	const auto bio = BIO_new_mem_buf(kPublicKey, -1);
	if (!bio) {
		return false;
	}
	const auto key = PEM_read_bio_PUBKEY(bio, nullptr, nullptr, nullptr);
	BIO_free(bio);
	if (!key) {
		return false;
	}
	const auto context = EVP_MD_CTX_new();
	const auto good = context
		&& (EVP_DigestVerifyInit(
			context,
			nullptr,
			EVP_sha256(),
			nullptr,
			key) == 1)
		&& (EVP_DigestVerify(
			context,
			reinterpret_cast<const unsigned char*>(signature.constData()),
			size_t(signature.size()),
			reinterpret_cast<const unsigned char*>(text.constData()),
			size_t(text.size())) == 1);
	EVP_MD_CTX_free(context);
	EVP_PKEY_free(key);
	return good;
}

// What is new in this version and in all others that came after this one.
[[nodiscard]] QString Missed(const QJsonObject &json) {
	const auto heading = [](int build) {
		return u"Windows %1:\n"_q.arg(build);
	};
	const auto latest = json.value("latest").toString().trimmed();
	auto older = QString();
	for (const auto &value : json.value("history").toArray()) {
		const auto one = value.toObject();
		const auto build = one.value("build").toInt();
		if (build > kBuild) {
			older += u"\n\n"_q
				+ heading(build)
				+ one.value("news").toString().trimmed();
		}
	}
	return older.isEmpty()
		? latest
		: ((latest.isEmpty()
			? QString()
			: (heading(json.value("build").toInt()) + latest))
			+ older).trimmed();
}

[[nodiscard]] bool GoodPath(const QString &name) {
	static const auto kGood = QRegularExpression(
		u"^(modules/)?([A-Za-z0-9_-][A-Za-z0-9._-]*/)*"_q
		+ u"[A-Za-z0-9_-][A-Za-z0-9._-]*$"_q);
	return (name == ProgramName())
		|| (name.startsWith(u"modules/"_q) && kGood.match(name).hasMatch());
}

// Without a good one the whole program is downloaded, as it always was.
[[nodiscard]] std::optional<Patch> ParsePatch(
		const QJsonObject &json,
		int build) {
	static const auto kHash = QRegularExpression(u"^[0-9a-f]{64}$"_q);
	static const auto kName = QRegularExpression(
		u"^[A-Za-z0-9_-][A-Za-z0-9._-]{0,79}$"_q);
	for (const auto &value : json.value("patches").toArray()) {
		const auto one = value.toObject();
		if (one.value("from").toInt() != kBuild) {
			continue;
		}
		auto result = Patch{
			.file = one.value("file").toString(),
			.sha256 = one.value("sha256").toString().toLower(),
			.size = one.value("size").toInteger(),
		};
		auto text = u"luxgram-pc-patch\n%1\n%2\n%3\n%4\n"_q
			.arg(build)
			.arg(kBuild)
			.arg(result.size)
			.arg(result.sha256);
		auto good = (result.size > 0)
			&& (result.size <= kSizeLimit)
			&& kName.match(result.file).hasMatch()
			&& kHash.match(result.sha256).hasMatch();
		auto program = false;
		for (const auto &entry : one.value("files").toArray()) {
			const auto object = entry.toObject();
			auto file = File{
				.name = object.value("name").toString(),
				.sha256 = object.value("sha256").toString().toLower(),
			};
			good = good
				&& GoodPath(file.name)
				&& kHash.match(file.sha256).hasMatch();
			program = program || (file.name == ProgramName());
			text += file.name + ' ' + file.sha256 + '\n';
			result.files.push_back(std::move(file));
		}
		const auto signature = QByteArray::fromBase64(
			one.value("sign").toString().toLatin1());
		if (good && program && SignedByAuthor(text.toUtf8(), signature)) {
			return result;
		}
	}
	return std::nullopt;
}

[[nodiscard]] std::optional<Version> Parse(const QByteArray &list) {
	const auto json = QJsonDocument::fromJson(list).object();
	auto result = Version{
		.build = json.value("build").toInt(),
		.name = json.value("version").toString(),
		.news = json.value("news").toString().trimmed(),
		.sha256 = json.value("sha256").toString().toLower(),
		.size = json.value("size").toInteger(),
	};
	if (const auto english = json.value("news_en").toString().trimmed()
		; !Russian() && !english.isEmpty()) {
		result.news = english;
	}
	if (json.contains("history")) {
		result.news = Missed(json);
	}
	static const auto kHash = QRegularExpression(u"^[0-9a-f]{64}$"_q);
	static const auto kName = QRegularExpression(
		u"^[A-Za-z0-9_-][A-Za-z0-9._-]{0,79}$"_q);
	for (const auto &part : json.value("parts").toArray()) {
		result.parts.push_back(part.toString());
		if (!kName.match(result.parts.back()).hasMatch()) {
			return std::nullopt;
		}
	}
	const auto text = u"luxgram-pc\n%1\n%2\n%3\n"_q
		.arg(result.build)
		.arg(result.size)
		.arg(result.sha256)
		.toUtf8();
	const auto signature = QByteArray::fromBase64(
		json.value("sign").toString().toLatin1());
	const auto good = (result.build > 0)
		&& (result.size > 0)
		&& (result.size <= kSizeLimit)
		&& !result.parts.isEmpty()
		&& (result.parts.size() <= kPartsLimit)
		&& kHash.match(result.sha256).hasMatch()
		&& SignedByAuthor(text, signature);
	if (good) {
		result.patch = ParsePatch(json, result.build);
		if (result.patch && result.patch->size >= result.size) {
			result.patch = std::nullopt;
		}
	}
	return good ? std::make_optional(std::move(result)) : std::nullopt;
}

[[nodiscard]] QString Sha256(const QString &path) {
	auto file = QFile(path);
	auto hash = QCryptographicHash(QCryptographicHash::Sha256);
	return (file.open(QIODevice::ReadOnly) && hash.addData(&file))
		? QString::fromLatin1(hash.result().toHex())
		: QString();
}

// The installed files are read, the new ones are written next to them.
[[nodiscard]] bool ApplyPatch(
		const QString &from,
		const std::vector<File> &files,
		const QString &to) {
	auto opened = std::vector<std::unique_ptr<QFile>>();
	const auto map = [&](const QString &path) {
		opened.push_back(std::make_unique<QFile>(path));
		const auto file = opened.back().get();
		const auto data = file->open(QIODevice::ReadOnly)
			? file->map(0, file->size())
			: nullptr;
		return LuxPatch::Span{ data, data ? uint64_t(file->size()) : 0 };
	};
	const auto patch = map(from);
	auto old = std::vector<LuxPatch::Span>();
	for (const auto &file : files) {
		old.push_back(map(cExeDir()
			+ (file.name == ProgramName() ? cExeName() : file.name)));
		if (!old.back().data) {
			return false;
		}
	}
	if (!patch.data) {
		return false;
	}
	auto index = -1;
	auto output = std::unique_ptr<QFile>();
	const auto good = LuxPatch::Apply(old, patch, [&](
			int now,
			const uint8_t *data,
			size_t size) {
		if (index != now) {
			if (now < 0 || now >= int(files.size())) {
				return false;
			}
			index = now;
			const auto path = to + files[now].name;
			output = std::make_unique<QFile>(path);
			if (!QDir().mkpath(QFileInfo(path).absolutePath())
				|| !output->open(QIODevice::WriteOnly)) {
				return false;
			}
		}
		return output->write(
			reinterpret_cast<const char*>(data),
			qint64(size)) == qint64(size);
	}, nullptr);
	if (!good || !output || !output->flush()) {
		return false;
	}
	output = nullptr;
	for (const auto &file : files) {
		if (Sha256(to + file.name) != file.sha256) {
			return false;
		}
	}
	return true;
}

[[nodiscard]] bool UnpackCurrent(zlib::FileToRead &zip, const QString &path) {
	auto file = QFile(path);
	if (!QDir().mkpath(QFileInfo(path).absolutePath())
		|| !file.open(QIODevice::WriteOnly)
		|| (zip.openCurrentFile() != UNZ_OK)) {
		return false;
	}
	auto block = QByteArray(kBlock, Qt::Uninitialized);
	while (true) {
		const auto read = zip.readCurrentFile(block.data(), block.size());
		if (zip.error() != UNZ_OK) {
			return false;
		} else if (!read) {
			break;
		} else if (file.write(block.constData(), read) != read) {
			return false;
		}
	}
	// It checks the control sum too.
	return (zip.closeCurrentFile() == UNZ_OK) && file.flush();
}

[[nodiscard]] bool Unpack(const QString &from, const QString &to) {
	auto source = QFile(from);
	if (!source.open(QIODevice::ReadOnly)) {
		return false;
	}
	auto zip = zlib::FileToRead(source.readAll());
	auto program = false;
	for (auto next = zip.goToFirstFile()
		; next == UNZ_OK
		; next = zip.goToNextFile()) {
		const auto name = zip.getCurrentFileName();
		if (name.endsWith('/')) {
			continue;
		} else if (!GoodPath(name) || !UnpackCurrent(zip, to + name)) {
			return false;
		}
		program = program || (name == ProgramName());
	}
	return program;
}

[[nodiscard]] bool SameFiles(const QString &a, const QString &b) {
	return (QFileInfo(a).size() == QFileInfo(b).size())
		&& (Sha256(a) == Sha256(b));
}

// Windows lets a file that is in use be renamed, but not written over.
[[nodiscard]] bool Replace(const QString &from, const QString &to) {
	if (!QFile::exists(to)) {
		return QDir().mkpath(QFileInfo(to).absolutePath())
			&& QFile::rename(from, to);
	} else if (SameFiles(from, to)) {
		return true;
	}
	const auto info = QFileInfo(to);
	const auto base = info.absolutePath()
		+ '/'
		+ info.completeBaseName()
		+ u"-old"_q;
	const auto end = info.suffix().isEmpty() ? QString() : ('.' + info.suffix());
	auto old = base + end;
	if (QFile::exists(old) && !QFile::remove(old)) {
		old = base + QString::number(base::unixtime::now()) + end;
	}
	if (!QFile::rename(to, old)) {
		return false;
	} else if (!QFile::rename(from, to)) {
		QFile::rename(old, to);
		return false;
	}
	return true;
}

[[nodiscard]] bool Install() {
	const auto folder = UnpackedPath();
	auto files = QStringList();
	for (auto i = QDirIterator(
			folder,
			QDir::Files,
			QDirIterator::Subdirectories); i.hasNext();) {
		const auto name = i.next().mid(folder.size());
		if (name != ProgramName()) {
			files.push_back(name);
		}
	}
	for (const auto &name : files) {
		if (!Replace(folder + name, cExeDir() + name)) {
			return false;
		}
	}
	return Replace(folder + ProgramName(), cExeDir() + cExeName());
}

void Say(const QString &text) {
	if (const auto window = Core::App().activeWindow()) {
		window->showToast(text, kToast);
	}
}

class Updater final {
public:
	Updater();
	~Updater();

	[[nodiscard]] State state() const {
		return _state;
	}
	[[nodiscard]] const Version &version() const {
		return _version;
	}
	[[nodiscard]] int percent() const {
		return int(_ready * 100 / std::max(_size, qint64(1)));
	}

	void check(Fn<void(bool known)> done);
	void fresh(Fn<void()> done);
	void download();
	void cancel();
	void installAndRestart();
	void installOnQuit();

private:
	void look();
	void change(State state);
	void failed(const QString &text);
	void received(const QByteArray &list, bool good);
	void nextPart();
	void partFinished();
	void begin();
	void changeWhole();
	void unpack();
	void applyPatch();
	[[nodiscard]] QNetworkReply *get(const QString &name);

	QNetworkAccessManager _network;
	base::Timer _timer;
	State _state = State::Latest;
	Version _version;
	std::vector<Fn<void(bool known)>> _waiting;
	bool _checking = false;
	bool _installed = false;
	TimeId _looked = 0;
	TimeId _answered = 0;

	QFile _file;
	QNetworkReply *_reply = nullptr;
	int _part = 0;
	int _tries = 0;
	int _shown = 0;
	bool _patching = false;
	QStringList _parts;
	qint64 _size = 0;
	qint64 _partStart = 0;
	qint64 _ready = 0;

};

std::unique_ptr<Updater> Instance;

[[nodiscard]] rpl::event_stream<> &ChangesStream() {
	static auto result = rpl::event_stream<>();
	return result;
}

Updater::Updater() : _timer([=] { look(); }) {
	// What is left from the last update.
	crl::async([
			unpacked = UnpackedPath(),
			data = cWorkingDir() + u"tdata"_q] {
		if (QFileInfo::exists(unpacked)) {
			QDir(unpacked).removeRecursively();
		}
		const auto left = QDir(data).entryList(
			{ u"lux_update_*.zip"_q, u"lux_update_*.patch"_q },
			QDir::Files);
		for (const auto &name : left) {
			QFile::remove(data + '/' + name);
		}
	});
	_timer.callOnce(kFirstCheck);
}

Updater::~Updater() {
	if (const auto reply = base::take(_reply)) {
		reply->disconnect();
		reply->abort();
	}
}

void Updater::look() {
	// What was found the last time is not kept, so the first look after a
	// start is always made.
	const auto now = base::unixtime::now();
	if (Automatic() && (!_looked || std::abs(now - _looked) >= kPeriod)) {
		_looked = now;
		check(nullptr);
	}
	_timer.callOnce(kLook);
}

QNetworkReply *Updater::get(const QString &name) {
	auto request = QNetworkRequest(
		QUrl(QString::fromLatin1(LUXGRAM_UPDATES) + name));
	request.setAttribute(
		QNetworkRequest::RedirectPolicyAttribute,
		QNetworkRequest::NoLessSafeRedirectPolicy);
	request.setAttribute(
		QNetworkRequest::CacheLoadControlAttribute,
		QNetworkRequest::AlwaysNetwork);
	request.setTransferTimeout(kTimeout);
	return _network.get(request);
}

void Updater::change(State state) {
	_state = state;
	ChangesStream().fire({});
}

void Updater::check(Fn<void(bool known)> done) {
	if (done) {
		_waiting.push_back(std::move(done));
	}
	if (_checking) {
		return;
	}
	_checking = true;
	const auto reply = get(u"update.json"_q);
	QObject::connect(reply, &QNetworkReply::finished, &_network, [=] {
		reply->deleteLater();
		const auto good = (reply->error() == QNetworkReply::NoError);
		received(good ? reply->read(kListLimit) : QByteArray(), good);
	});
}

// What was found some hours ago may be not the newest any more, and nobody
// wants to update twice in a row. Without an answer it goes on as it is.
void Updater::fresh(Fn<void()> done) {
	if (std::abs(base::unixtime::now() - _answered) < kFresh) {
		done();
	} else {
		check([=](bool) { done(); });
	}
}

void Updater::received(const QByteArray &list, bool good) {
	_checking = false;
	auto version = good ? Parse(list) : std::nullopt;
	if (version) {
		_answered = base::unixtime::now();
		const auto date = QJsonDocument::fromJson(list).object().value(
			"date").toInteger();
		if (date > 0) {
			WriteState(u"released"_q, date);
			ChangesStream().fire({});
		}
		const auto replaces = (_state == State::Ready)
			&& !_installed
			&& (version->build > _version.build);
		if (version->build <= kBuild) {
			if (_state == State::Found) {
				change(State::Latest);
			}
		} else if (_state == State::Latest
			|| _state == State::Found
			|| replaces) {
			_version = std::move(*version);
			change(State::Found);
			if (replaces) {
				// The user has already agreed to the update.
				download();
			}
		}
	} else {
		LOG(("LuxGram: could not check for updates."));
	}
	const auto known = version.has_value();
	for (const auto &callback : base::take(_waiting)) {
		callback(known);
	}
}

void Updater::download() {
	if (_state != State::Found) {
		return;
	}
	_patching = _version.patch.has_value();
	begin();
}

void Updater::begin() {
	_parts = _patching ? QStringList{ _version.patch->file } : _version.parts;
	_size = _patching ? _version.patch->size : _version.size;
	_file.setFileName(_patching
		? PatchPath(_version)
		: DownloadPath(_version));
	if (!_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		failed(Text(
			"The update could not be written to the disk.",
			"Не получилось записать обновление на диск."));
		return;
	}
	_part = _tries = _shown = 0;
	_partStart = _ready = 0;
	change(State::Loading);
	nextPart();
}

void Updater::nextPart() {
	_file.resize(_partStart);
	_file.seek(_partStart);
	_ready = _partStart;
	const auto reply = _reply = get(_parts[_part]);
	QObject::connect(reply, &QNetworkReply::readyRead, &_network, [=] {
		if (_reply != reply) {
			return;
		}
		const auto bytes = reply->readAll();
		if (_ready + bytes.size() > _size
			|| _file.write(bytes) != bytes.size()) {
			reply->abort();
			return;
		}
		_ready += bytes.size();
		if (const auto now = percent(); _shown != now) {
			_shown = now;
			ChangesStream().fire({});
		}
	});
	QObject::connect(reply, &QNetworkReply::finished, &_network, [=] {
		reply->deleteLater();
		if (_reply == reply) {
			partFinished();
		}
	});
}

void Updater::partFinished() {
	const auto reply = base::take(_reply);
	if (reply->error() != QNetworkReply::NoError) {
		if (++_tries < kTries) {
			const auto part = _part;
			QTimer::singleShot(2000 * _tries, &_network, [=] {
				if (_state == State::Loading && !_reply && _part == part) {
					nextPart();
				}
			});
		} else if (_patching) {
			changeWhole();
		} else {
			failed(Text(
				"The update could not be downloaded. Try again later.",
				"Не получилось скачать обновление. Попробуй позже."));
		}
		return;
	}
	_tries = 0;
	_partStart = _ready;
	if (++_part < _parts.size()) {
		nextPart();
	} else if (_patching) {
		applyPatch();
	} else {
		unpack();
	}
}

// When anything at all goes wrong with the small update.
void Updater::changeWhole() {
	LOG(("LuxGram: the small update did not work, taking the whole one."));
	_file.close();
	_file.remove();
	_patching = false;
	begin();
}

void Updater::applyPatch() {
	_file.close();
	change(State::Unpacking);
	crl::async([
			from = _file.fileName(),
			to = UnpackedPath(),
			patch = *_version.patch] {
		QDir(to).removeRecursively();
		const auto good = (QFileInfo(from).size() == patch.size)
			&& (Sha256(from) == patch.sha256)
			&& ApplyPatch(from, patch.files, to);
		QFile::remove(from);
		if (!good) {
			QDir(to).removeRecursively();
		}
		crl::on_main([=] {
			if (!Instance) {
				return;
			} else if (good) {
				Instance->change(State::Ready);
			} else {
				Instance->changeWhole();
			}
		});
	});
}

void Updater::unpack() {
	_file.close();
	change(State::Unpacking);
	crl::async([
			from = _file.fileName(),
			to = UnpackedPath(),
			size = _version.size,
			sha256 = _version.sha256] {
		const auto whole = (QFileInfo(from).size() == size)
			&& (Sha256(from) == sha256);
		QDir(to).removeRecursively();
		const auto good = whole && Unpack(from, to);
		QFile::remove(from);
		if (!good) {
			QDir(to).removeRecursively();
		}
		crl::on_main([=] {
			if (!Instance) {
				return;
			} else if (good) {
				Instance->change(State::Ready);
			} else if (whole) {
				Instance->failed(Text(
					"LuxGram cannot write to its folder. Download the new "
					"version yourself.",
					"LuxGram не может писать в свою папку. Скачай новую версию "
					"вручную."));
			} else {
				Instance->failed(Text(
					"The update arrived damaged. Try again.",
					"Обновление пришло повреждённым. Попробуй ещё раз."));
			}
		});
	});
}

void Updater::failed(const QString &text) {
	_file.close();
	if (!_file.fileName().isEmpty()) {
		_file.remove();
	}
	// The files go away when the next version is published.
	_answered = 0;
	change(State::Found);
	Say(text);
}

void Updater::cancel() {
	if (_state != State::Loading) {
		return;
	}
	if (const auto reply = base::take(_reply)) {
		reply->abort();
	}
	_file.close();
	_file.remove();
	change(State::Found);
}

void Updater::installAndRestart() {
	if (_state != State::Ready) {
		return;
	} else if (!_installed && !Install()) {
		failed(Text(
			"The files of LuxGram could not be replaced. Is another copy "
			"running?",
			"Не получилось заменить файлы LuxGram. Может быть, запущена ещё "
			"одна копия?"));
		return;
	}
	// A call or an upload can keep the program open for some more time.
	_installed = true;
	cSetRestarting(true);
	Core::Quit();
}

void Updater::installOnQuit() {
	if (_state == State::Ready && !_installed) {
		_installed = Install();
	}
}

} // namespace

bool Available() {
	return (sizeof(LUXGRAM_UPDATES) > 1);
}

void Start() {
	if (Available() && !Instance) {
		Instance = std::make_unique<Updater>();
		QObject::connect(
			QCoreApplication::instance(),
			&QCoreApplication::aboutToQuit,
			[] {
				if (Instance) {
					Instance->installOnQuit();
					Instance = nullptr;
				}
			});
	}
}

State Now() {
	return Instance ? Instance->state() : State::Latest;
}

rpl::producer<> Changes() {
	return ChangesStream().events();
}

[[nodiscard]] QString NameOf(int build) {
	return u"Windows %1"_q.arg(build);
}

QString Name() {
	return NameOf(kBuild);
}

QString Installed() {
	return u"%1 (%2)"_q.arg(Name(), QString::fromLatin1(AppVersionStr));
}

QString Released() {
	// The lists of Windows 21 and older ones have no date.
	const auto at = std::max(
		ReadState().value("released").toInteger(),
		qint64(1798305963));
	return QDateTime::fromSecsSinceEpoch(at).toString(
		u"dd.MM.yyyy, HH:mm"_q);
}

QString ButtonText() {
	switch (Now()) {
	case State::Loading:
		return Text("Downloading ", "Загрузка ")
			+ QString::number(Instance->percent())
			+ u" %"_q;
	case State::Unpacking:
		return Text("Unpacking…", "Распаковка…");
	case State::Ready:
		return Text("Restart and update", "Перезапустить и обновить");
	default:
		return Instance
			? (Text("Update to ", "Обновить до ")
				+ NameOf(Instance->version().build))
			: Text("Update LuxGram", "Обновить LuxGram");
	}
}

QString MenuText() {
	return (Now() == State::Latest)
		? (Text("Update", "Обновить") + u" · "_q + Released())
		: ButtonText();
}

int Percent() {
	return Instance ? Instance->percent() : 0;
}

void Act(not_null<Window::SessionController*> controller) {
	const auto state = Now();
	if (state == State::Found) {
		const auto &version = Instance->version();
		auto text = u"%1 (%2), "_q.arg(NameOf(version.build), version.name)
			+ Ui::FormatSizeText(version.download());
		if (!version.news.isEmpty()) {
			text += u"\n\n"_q + version.news;
		}
		controller->show(Ui::MakeConfirmBox({
			.text = text,
			.confirmed = [](Fn<void()> &&close) {
				close();
				if (Instance) {
					Instance->download();
				}
			},
			.confirmText = Text("Download", "Скачать"),
			.title = Text("A new LuxGram is out", "Вышел новый LuxGram"),
		}));
	} else if (state == State::Loading) {
		controller->show(Ui::MakeConfirmBox({
			.text = Text("Stop the download?", "Остановить загрузку?"),
			.confirmed = [](Fn<void()> &&close) {
				close();
				if (Instance) {
					Instance->cancel();
				}
			},
			.confirmText = Text("Stop", "Остановить"),
		}));
	} else if (state == State::Ready) {
		Instance->installAndRestart();
	}
}

void Press(not_null<Window::SessionController*> controller) {
	static auto Asking = false;
	const auto before = Now();
	if (before == State::Found || before == State::Ready) {
		if (Asking) {
			return;
		}
		Asking = true;
		const auto weak = base::make_weak(controller);
		Instance->fresh([=] {
			Asking = false;
			const auto strong = weak.get();
			if (!Instance || !strong) {
				return;
			} else if (before == State::Ready && Now() == State::Loading) {
				Say(Text(
					"An even newer version is out, downloading it.",
					"Вышла ещё более новая версия, скачиваю её."));
			} else {
				Act(strong);
			}
		});
	} else {
		Act(controller);
	}
}

void Check(Fn<void(bool known)> done) {
	if (Instance) {
		Instance->check(std::move(done));
	} else if (done) {
		done(false);
	}
}

void PressOrCheck(not_null<Window::SessionController*> controller) {
	if (Now() != State::Latest) {
		Press(controller);
		return;
	}
	const auto weak = base::make_weak(controller);
	Check([=](bool known) {
		const auto strong = weak.get();
		if (!strong) {
			return;
		} else if (Now() != State::Latest) {
			Press(strong);
		} else {
			strong->showToast(known
				? Text(
					"You have the newest version: ",
					"Стоит самая новая версия: ") + Name()
				: Text(
					"Could not check. Is there internet?",
					"Не получилось проверить. Есть ли интернет?"));
		}
	});
}

QString ChannelLink() {
	const auto set = QString::fromLatin1(LUXGRAM_CHANNEL);
	return set.isEmpty() ? u"https://t.me/LuXGrame"_q : set;
}

bool Flag(const QString &key, bool fallback) {
	return ReadState().value(key).toBool(fallback);
}

void SetFlag(const QString &key, bool value) {
	WriteState(key, value);
}

bool Automatic() {
	return Flag(u"automatic"_q, true);
}

void SetAutomatic(bool value) {
	SetFlag(u"automatic"_q, value);
}

} // namespace Lux::Update
