// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_text.h"

#include "lang/lang_instance.h"
#include "lang/lang_keys.h"

#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

namespace Lux {
namespace {

void Translate() {
	if (!Russian()) {
		return;
	}
	auto file = QFile(u":/langs/lux_ru.json"_q);
	if (!file.open(QIODevice::ReadOnly)) {
		LOG(("Lux: no Russian texts."));
		return;
	}
	auto &lang = Lang::GetInstance();
	const auto texts = QJsonDocument::fromJson(file.readAll()).object();
	for (auto i = texts.begin(); i != texts.end(); ++i) {
		lang.applyValue(i.key().toUtf8(), i.value().toString().toUtf8());
	}
	lang.updatePluralRules();
}

} // namespace

bool Russian() {
	const auto &lang = Lang::GetInstance();
	return lang.id().startsWith(u"ru"_q)
		|| lang.baseId().startsWith(u"ru"_q);
}

void KeepTextsTranslated() {
	static auto lifetime = rpl::lifetime();
	Translate();
	Lang::GetInstance().idChanges() | rpl::on_next([](const QString &) {
		Translate();
	}, lifetime);
}

QString Text(const char *en, const char *ru) {
	return QString::fromUtf8(Russian() ? ru : en);
}

rpl::producer<QString> TextValue(const char *en, const char *ru) {
	return rpl::single(rpl::empty) | rpl::then(
		Lang::Updated()
	) | rpl::map([=] {
		return Text(en, ru);
	});
}

} // namespace Lux
