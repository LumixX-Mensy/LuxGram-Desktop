// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/ayu_logo.h"

#include "ayu/ayu_settings.h"
#include "ui/rect.h"

#include "styles/style_ayu_styles.h"

#include <QtCore/QBuffer>
#include <QtCore/QDataStream>
#include <QtCore/QSaveFile>
#include <QSvgRenderer>

namespace AyuAssets {
namespace {

constexpr auto kLogoSize = 256;
constexpr auto kLogoPadding = 12;

QString LastLoadedName;
QImage LastLoaded;
QImage LastLoadedPad;

[[nodiscard]] const std::vector<QString> &Foxes() {
	static const auto result = std::vector<QString>{
		u"spy"_q,
		u"bandit"_q,
		u"sign"_q,
	};
	return result;
}

// The background has the same shape as the one of the ghosts.
[[nodiscard]] QImage FoxImage(const QString &icon, int size) {
	const auto fox = foxOf(icon);
	const auto &color = foxColors()[foxColorOf(icon)];
	const auto rect = QRect(0, 0, size, size);
	const auto load = [&](const QString &path) {
		return QImage(path).scaled(
			size,
			size,
			Qt::IgnoreAspectRatio,
			Qt::SmoothTransformation).convertToFormat(
				QImage::Format_ARGB32_Premultiplied);
	};
	auto face = load(u":/gui/art/ayu/fox/%1.png"_q.arg(fox));
	if (fox == u"sign"_q && qRed(color.from) == 0xFF && qBlue(color.from) == 0xFF) {
		// The white sign cannot be seen on white.
		auto p = QPainter(&face);
		auto violet = QLinearGradient(0, 0, size, size);
		violet.setColorAt(0., QColor(0x9B, 0x5C, 0xFF));
		violet.setColorAt(1., QColor(0x4B, 0x1B, 0xB8));
		p.setCompositionMode(QPainter::CompositionMode_SourceIn);
		p.fillRect(rect, violet);
	}
	auto result = QImage(rect.size(), QImage::Format_ARGB32_Premultiplied);
	result.fill(Qt::transparent);
	auto p = QPainter(&result);
	auto gradient = QLinearGradient(0, 0, size, size);
	gradient.setColorAt(0., QColor(color.from));
	gradient.setColorAt(1., QColor(color.to));
	p.fillRect(rect, gradient);
	p.drawImage(0, 0, face);
	p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
	p.drawImage(0, 0, load(u":/gui/art/ayu/blue/app.png"_q));
	p.end();
	return result;
}

[[nodiscard]] QByteArray FoxIco(const QString &icon) {
	const auto full = FoxImage(icon, 256);
	const auto sizes = std::vector<int>{ 16, 20, 24, 32, 40, 48, 64, 128, 256 };
	auto pictures = std::vector<QByteArray>();
	for (const auto size : sizes) {
		auto bytes = QByteArray();
		auto buffer = QBuffer(&bytes);
		buffer.open(QIODevice::WriteOnly);
		full.scaled(
			size,
			size,
			Qt::IgnoreAspectRatio,
			Qt::SmoothTransformation).convertToFormat(
				QImage::Format_ARGB32).save(&buffer, "PNG");
		pictures.push_back(std::move(bytes));
	}
	auto result = QByteArray();
	auto stream = QDataStream(&result, QIODevice::WriteOnly);
	stream.setByteOrder(QDataStream::LittleEndian);
	stream << quint16(0) << quint16(1) << quint16(sizes.size());
	auto offset = quint32(6 + 16 * sizes.size());
	for (auto i = 0; i != int(sizes.size()); ++i) {
		const auto side = quint8(sizes[i] & 0xFF); // Zero means 256.
		const auto length = quint32(pictures[i].size());
		stream << side << side << quint8(0) << quint8(0);
		stream << quint16(1) << quint16(32) << length << offset;
		offset += length;
	}
	for (const auto &picture : pictures) {
		stream.writeRawData(picture.constData(), picture.size());
	}
	return result;
}

[[nodiscard]] QImage CreateImage(
		const QString &name,
		const QSize resultImageSize,
		const int padding = 0) {
	const auto iconSize = resultImageSize.shrunkBy(
		QMargins(padding, padding, padding, padding));
	const auto iconRect = QRect(
		padding,
		padding,
		iconSize.width(),
		iconSize.height());

	if (!foxOf(name).isEmpty()) {
		const auto ratio = style::DevicePixelRatio();
		auto res = QImage(
			resultImageSize * ratio,
			QImage::Format_ARGB32_Premultiplied);
		res.setDevicePixelRatio(ratio);
		res.fill(Qt::transparent);
		auto p = QPainter(&res);
		p.setRenderHint(QPainter::SmoothPixmapTransform);
		p.drawImage(iconRect, FoxImage(name, 256).scaled(
			iconSize * ratio,
			Qt::IgnoreAspectRatio,
			Qt::SmoothTransformation));
		p.end();
		return res;
	}

	const auto pngPath = u":/gui/art/ayu/%1/app.png"_q.arg(name);
	if (QFile::exists(pngPath)) {
		const auto loaded = QImage(pngPath).scaled(
			iconSize,
			Qt::KeepAspectRatio,
			Qt::SmoothTransformation);
		auto res = QImage(
			resultImageSize * style::DevicePixelRatio(),
			QImage::Format_ARGB32_Premultiplied);
		res.setDevicePixelRatio(style::DevicePixelRatio());
		res.fill(Qt::transparent);
		{
			auto p = QPainter(&res);
			p.drawImage(iconRect, loaded);
		}
		return res;
	}

	const auto svgPath = u":/gui/art/ayu/%1/app.svg"_q.arg(name);
	if (!QFile::exists(svgPath)) {
		return {};
	}

	auto svg = QSvgRenderer(svgPath);
	auto image = QImage(
		resultImageSize * style::DevicePixelRatio(),
		QImage::Format_ARGB32_Premultiplied);
	image.setDevicePixelRatio(style::DevicePixelRatio());
	image.fill(Qt::transparent);
	{
		auto p = QPainter(&image);

		auto path = QPainterPath();
		path.addRoundedRect(
			iconRect,
			iconSize.width() / 2.0f,
			iconSize.height() / 2.0f);

		p.save();

		p.setRenderHint(QPainter::Antialiasing, true);
		p.setClipPath(path);
		p.setRenderHint(QPainter::Antialiasing, false);

		svg.render(&p, iconRect);

		p.restore();
	}
	return image;
}

void LoadIcons() {
	const auto &settings = AyuSettings::getInstance();
	if (LastLoadedName != settings.appIcon()) {
		LastLoadedName = settings.appIcon();
		LastLoaded = CreateImage(settings.appIcon(), Size(kLogoSize));
		LastLoadedPad = CreateImage(
			settings.appIcon(),
			Size(kLogoSize),
			kLogoPadding);
	}
}

} // namespace

const std::vector<QString> &allIcons() {
	static const auto result = std::vector<QString>{
		DEFAULT_ICON,
		u"plane"_q,
		u"spy"_q,
		u"bandit"_q,
		u"sign"_q,
		u"blue"_q,
		u"green"_q,
		u"pink"_q,
		u"orange"_q,
		u"red"_q,
		u"black"_q,
		u"white"_q,
	};
	return result;
}

const std::vector<FoxColor> &foxColors() {
	static const auto result = std::vector<FoxColor>{
		{ "violet", 0xFF8E54FF, 0xFF3A0F8F, "Violet", "Фиолетовый" },
		{ "night", 0xFF2C3E8F, 0xFF0D1030, "Night", "Ночь" },
		{ "blue", 0xFF45B6FF, 0xFF0B4FC4, "Blue", "Синий" },
		{ "green", 0xFF35E07C, 0xFF04693C, "Green", "Зелёный" },
		{ "pink", 0xFFFF6FB5, 0xFFB0126E, "Pink", "Розовый" },
		{ "orange", 0xFFFFB03A, 0xFFE04A0B, "Orange", "Оранжевый" },
		{ "red", 0xFFFF6A5E, 0xFFA80F1F, "Red", "Красный" },
		{ "black", 0xFF2B2D33, 0xFF0B0C0E, "Black", "Чёрный" },
		{ "white", 0xFFFFFFFF, 0xFFE7E9F1, "White", "Белый" },
	};
	return result;
}

QString foxOf(const QString &icon) {
	const auto name = icon.section('-', 0, 0);
	return ranges::contains(Foxes(), name) ? name : QString();
}

QString foxIcon(const QString &fox, int color) {
	return fox + '-' + QString::fromLatin1(foxColors()[color].name);
}

int foxColorOf(const QString &icon) {
	const auto name = icon.section('-', 1);
	const auto &list = foxColors();
	for (auto i = 0; i != int(list.size()); ++i) {
		if (name == QString::fromLatin1(list[i].name)) {
			return i;
		}
	}
	return (icon == u"bandit"_q) ? 1 : 0;
}

bool isKnownIcon(const QString &icon) {
	const auto fox = foxOf(icon);
	return fox.isEmpty()
		? ranges::contains(allIcons(), icon)
		: (icon == foxIcon(fox, foxColorOf(icon)));
}

QString appIcoPath() {
	const auto &settings = AyuSettings::getInstance();
	return cWorkingDir()
		+ u"tdata/LuxGram-"_q
		+ settings.appIcon()
		+ u".ico"_q;
}

void loadAppIco() {
	const auto &settings = AyuSettings::getInstance();
	const auto iconPath = appIcoPath();

	auto f = QFile(iconPath);
	if (f.exists()) {
		f.setPermissions(QFile::WriteOther);
		f.remove();
	}
	f.close();
	if (!foxOf(settings.appIcon()).isEmpty()) {
		auto file = QSaveFile(iconPath);
		if (file.open(QIODevice::WriteOnly)) {
			file.write(FoxIco(settings.appIcon()));
			file.commit();
		}
		return;
	}
	QFile::copy(
		u":/gui/art/ayu/%1/app_icon.ico"_q.arg(settings.appIcon()),
		iconPath);
}

QImage loadPreview(const QString &name) {
	return CreateImage(
		name,
		Size(st::iconPickerIconSize),
		st::iconPickerImagePadding);
}

QString currentAppLogoName() {
	return LastLoadedName;
}

QImage currentAppLogo() {
	LoadIcons();
	return LastLoaded;
}

QImage currentAppLogoPad() {
	LoadIcons();
	return LastLoadedPad;
}

} // namespace AyuAssets
