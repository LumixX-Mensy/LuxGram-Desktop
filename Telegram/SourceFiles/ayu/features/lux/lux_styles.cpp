// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_styles.h"

#include "ayu/ayu_settings.h"
#include "ayu/features/lux/lux_chats.h"
#include "ayu/features/lux/lux_motion.h"
#include "ayu/features/lux/lux_snow.h"
#include "ayu/features/lux/lux_text.h"
#include "base/timer.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "data/data_wall_paper.h"
#include "ui/chat/chat_theme.h"
#include "ui/image/image_prepare.h"
#include "ui/style/style_palette_colorizer.h"
#include "ui/style/style_scene.h"
#include "ui/ui_utility.h"
#include "window/themes/window_theme.h"
#include "window/themes/window_themes_embedded.h"
#include "window/window_controller.h"
#include "styles/palette.h"
#include "styles/style_window.h"

#include <QtGui/QBackingStore>
#include <QtGui/QPainter>
#include <QtWidgets/QApplication>
#include <QtWidgets/QWidget>

namespace Lux {
namespace {

using namespace Window::Theme;

// Saved together with a theme, so a new version makes the theme anew.
constexpr auto kContentVersion = 2;
constexpr auto kContentPrefix = "// LuxGram style: "_cs;
constexpr auto kPathPrefix = ":/lux/"_cs;
constexpr auto kDarkBase = ":/gui/night-green.tdesktop-theme"_cs;
constexpr auto kLightBase = ":/gui/day-blue.tdesktop-theme"_cs;

constexpr auto kResizeDelay = crl::time(220);
constexpr auto kSizeReserve = 128;
constexpr auto kBlurPart = 8;
constexpr auto kBlurRadius = 5;
constexpr auto kSameLight = 40.;

struct Shown {
	const Style *style = nullptr;
	QColor hue; // Of the glass.
	QSize size;
	QImage blurred;
	QBrush page;
	QBrush card;
	QBrush over;
	QBrush active;
	QBrush menu; // Of the panels inside of the window.
	QBrush popup; // Of the menus: what is really under them.
};

class Watcher final : public QObject {
public:
	Watcher();

	void watch(not_null<QWidget*> window);
	[[nodiscard]] QSize neededSize() const;

protected:
	bool eventFilter(QObject *object, QEvent *e) override;

private:
	void fit();

	std::vector<QPointer<QWidget>> _windows;
	base::Timer _timer;

};

Shown Current;

[[nodiscard]] QColor C(uint32 argb) {
	return QColor::fromRgba(argb);
}

[[nodiscard]] QColor WithAlpha(QColor color, int alpha) {
	color.setAlpha(alpha);
	return color;
}

[[nodiscard]] QColor Blend(const QColor &a, const QColor &b, float64 part) {
	const auto mix = [&](int from, int to) {
		return std::clamp(int(base::SafeRound(from + (to - from) * part)), 0, 255);
	};
	return QColor(
		mix(a.red(), b.red()),
		mix(a.green(), b.green()),
		mix(a.blue(), b.blue()),
		a.alpha());
}

[[nodiscard]] QColor Over(const QColor &top, const QColor &bottom) {
	return WithAlpha(Blend(bottom, WithAlpha(top, 255), top.alphaF()), 255);
}

[[nodiscard]] float64 Luma(const QColor &color) {
	return 0.299 * color.red() + 0.587 * color.green() + 0.114 * color.blue();
}

[[nodiscard]] std::vector<Style> MakeStyles() {
	const auto path = [](const char *name) {
		return kPathPrefix.utf16() + QString::fromLatin1(name);
	};
	auto result = std::vector<Style>();
	const auto add = [&](
			const char *en,
			const char *ru,
			QString path,
			bool night,
			uint32 out1,
			uint32 out2,
			uint32 in,
			std::vector<uint32> background) -> Style& {
		auto &style = result.emplace_back();
		style.en = en;
		style.ru = ru;
		style.path = std::move(path);
		style.night = night;
		style.out1 = C(out1);
		style.out2 = C(out2);
		style.in = C(in);
		for (const auto color : background) {
			style.background.push_back(C(color));
		}
		return style;
	};
	const auto own = [](
			Style &style,
			uint32 accent,
			uint32 fill,
			float64 hue,
			float64 dark,
			float64 light,
			uint32 page,
			uint32 card) {
		style.accent = C(accent);
		style.fill = C(fill);
		style.hue = hue;
		style.dark = dark;
		style.light = light;
		style.page = C(page);
		style.card = C(card);
	};
	const auto scene = [](
			Style &style,
			Scene scene,
			uint32 edge,
			float64 lift) {
		style.scene = scene;
		style.edge = C(edge);
		style.lift = lift;
	};

	add("Classic", "Классика", QString(), false,
		0xFFE3FEE0, 0xFFE3FEE0, 0xFFFFFFFF,
		{ 0xFFDBDDBB, 0xFF6BA587, 0xFFD5D88D, 0xFF88B884 });
	add("Bright day", "Светлый день", kLightBase.utf16(), false,
		0xFF5CA0F0, 0xFF4C91DF, 0xFFEBEEF4,
		{ 0xFFFFFFFF, 0xFFFFFFFF });
	auto &night = add("Night", "Ночь", path("night"), true,
		0xFF258DE5, 0xFF8146D7, 0xFF2A2D31,
		{ 0xFF0D0E17, 0xFF181C28 });
	own(night, 0xFF6EA8FF, 0xFF3F7DF2, 226., 0.16, 0.02,
		0xFF0F1014, 0xFF1B1C21);
	add("Dark blue", "Тёмно-синий", u":/gui/night.tdesktop-theme"_q, true,
		0xFF3E6FA8, 0xFF3E6FA8, 0xFF223040,
		{ 0xFF0E141A, 0xFF172431 });
	auto &arctic = add("Arctic", "Арктика", path("arctic"), false,
		0xFF6CA1EB, 0xFF6CA1EB, 0xFFFFFFFF,
		{ 0xFFE0E7ED, 0xFFBED7F3 });
	own(arctic, 0xFF2F7FD6, 0xFF4B8FE4, 210., 0.30, 0.03,
		0xFFE4EBF2, 0xFFFFFFFF);

	auto &hacker = add("Hacker", "Хакер", path("hacker"), true,
		0xFF0A5A1E, 0xFF0F8A32, 0xFF0C1F10,
		{ 0xFF010401, 0xFF052410, 0xFF000000, 0xFF04160A });
	own(hacker, 0xFF22E05A, 0xFF0F8A32, 132., 0.62, 0.42,
		0xFF030A05, 0xC4051108);
	scene(hacker, Scene::Matrix, 0x6622E05A, 0.10);

	auto &snow = add("Snowfall", "Снежок", path("snow"), true,
		0xFF3E86D8, 0xFF5CB8F2, 0xFF1D3A5A,
		{ 0xFF0A1B33, 0xFF143458, 0xFF2A5E8E, 0xFF5B93C2 });
	own(snow, 0xFF6CC2FF, 0xFF3E86D8, 212., 0.52, 0.06,
		0xFF15304F, 0x940E2745);
	scene(snow, Scene::Winter, 0x73CFE8FF, 0.35);

	auto &sunset = add("Sunset", "Закат", path("sunset"), false,
		0xFFFF8A3D, 0xFFEE3F78, 0xFFFFF6EE,
		{ 0xFFFFD3A6, 0xFFFFA98C, 0xFFFFE7BF, 0xFFF58FA6 });
	own(sunset, 0xFFE8551C, 0xFFE8551C, 24., 0.50, 0.065,
		0xFFFFDDC4, 0xC7FFF8F1);
	scene(sunset, Scene::Sunset, 0xF2FFFFFF, 0.);

	auto &vice = add("GTA 6", "GTA 6", path("vice"), true,
		0xFFFF3D8F, 0xFFFF8A45, 0xFF35124F,
		{ 0xFF180A3A, 0xFF6B1F78, 0xFFB02A86, 0xFFFF5E78 });
	own(vice, 0xFFFF7ABB, 0xFFFF3D8F, 284., 0.58, 0.10,
		0xFF2A0F45, 0xA61A0833);
	scene(vice, Scene::Vice, 0x80FF9ACB, 0.40);

	auto &glass = add("Liquid glass", "Жидкое стекло", path("glass"), true,
		0xFF2FA4FF, 0xFF0A74FF, 0xFF4A4470,
		{ 0xFF0B2A6B, 0xFF5B1F63, 0xFF33217A, 0xFF2A1748 });
	own(glass, 0xFFA9DAFF, 0xFF0A74FF, 248., 0.34, 0.02,
		0xFF2C2557, 0x1FFFFFFF);
	scene(glass, Scene::Glass, 0x99FFFFFF, 0.62);
	return result;
}

[[nodiscard]] const Style *FindOwn(const QString &path) {
	if (!IsStylePath(path)) {
		return nullptr;
	}
	const auto &list = Styles();
	const auto i = ranges::find(list, path, &Style::path);
	return (i != end(list)) ? &*i : nullptr;
}

// Gives the tone of the style to everything grey.
[[nodiscard]] QColor Toned(const Style &style, const QColor &color) {
	const auto [min, max] = std::minmax({
		color.red(),
		color.green(),
		color.blue(),
	});
	if (!color.alpha() || max - min > 30) {
		return color; // A real color.
	}
	const auto value = max / 255.;
	const auto lightness = std::clamp((value - 0.35) / 0.45, 0., 1.);
	const auto toned = QColor::fromHsvF(
		style.hue / 360.,
		style.dark + (style.light - style.dark) * lightness,
		value);

	// A tone takes light away: grey text on a dark background gets it back,
	// or it could not be read. Over a picture it has to be lighter still.
	const auto keep = style.night
		? std::clamp(
			std::min((value - 0.2) / 0.15, (0.9 - value) / 0.25),
			0.,
			1.)
		: 0.;
	const auto before = Luma(color);
	const auto after = Luma(toned);
	const auto white = QColor(255, 255, 255);
	const auto even = (keep == 0. || after >= before)
		? toned
		: Blend(toned, white, keep * (before - after) / (255. - after));
	return WithAlpha(Blend(even, white, keep * style.lift), color.alpha());
}

[[nodiscard]] bool KeepsColor(QLatin1String name) {
	constexpr const char *kStarts[] = {
		"mediaview",
		"groupCall",
		"wallet",
		"premium",
		"credits",
		"currency",
		"statistics",
		"settingsIcon",
		"historyPeer",
		"introCover",
		"trayCounter",
		"imageBg",
		"photo",
		"callBg",
		"callIcon",
		"callName",
		"callStatus",
		"callHangup",
		"callCancel",
		"callFingerprint",
		"callMute",
	};
	return ranges::any_of(kStarts, [&](const char *start) {
		return name.startsWith(QLatin1String(start));
	});
}

[[nodiscard]] QByteArray Hex(const QColor &color) {
	auto result = '#' + color.name(QColor::HexRgb).mid(1).toLatin1();
	if (color.alpha() < 255) {
		result += QByteArray::number(color.alpha(), 16).rightJustified(2, '0');
	}
	return result;
}

using Put = Fn<void(QColor, std::initializer_list<const char*>)>;

void PutStyleColors(const Style &style, const Put &put) {
	const auto white = QColor(255, 255, 255);
	const auto none = QColor(0, 0, 0, 0);
	const auto dim = style.night ? white : QColor(0, 0, 0);
	const auto solid = style.solid();
	const auto over = Blend(solid, dim, style.night ? 0.08 : 0.05);
	const auto ripple = WithAlpha(dim, style.night ? 0x20 : 0x16);
	const auto fill = style.fill;
	const auto accent = style.accent;
	const auto line = (style.scene == Scene::None)
		? WithAlpha(dim, style.night ? 0x14 : 0x18)
		: style.night
		? WithAlpha(style.edge, style.edge.alpha() / 3)
		: QColor(0x7A, 0x38, 0x10, 0x26);

	// The ground.
	put(solid, {
		"windowBg", "menuBg", "boxBg", "boxSearchBg", "contactsBg", "introBg",
		"dialogsBg", "topBarBg", "emojiPanBg", "emojiPanCategories",
		"emojiPanHeaderBg", "historyComposeAreaBg", "historyPinnedBg",
		"historyReplyBg", "historyComposeButtonBg", "mainMenuBg",
		"mediaPlayerBg", "notificationBg", "lightButtonBg", "outlineButtonBg",
		"titleBg", "titleBgActive", "titleButtonBg", "titleButtonBgActive",
		"titleButtonCloseBg", "titleButtonCloseBgActive", "sideBarBg",
		"tooltipBg", "historyToDownBg", "historyUnreadBarBg", "reportSpamBg",
	});
	put(over, {
		"windowBgOver", "contactsBgOver", "dialogsBgOver", "lightButtonBgOver",
		"outlineButtonBgOver", "historyComposeButtonBgOver",
		"titleButtonBgOver", "titleButtonBgActiveOver", "searchedBarBg",
		"sideBarBgActive", "historyToDownBgOver",
	});
	put(style.page, { "boxDividerBg" });
	put(ripple, {
		"menuBgOver", "windowBgRipple", "menuBgRipple", "lightButtonBgRipple",
		"outlineButtonBgRipple", "dialogsRippleBg",
		"historyComposeButtonBgRipple", "sideBarBgRipple",
		"historyToDownBgRipple",
	});
	put(WithAlpha(dim, style.night ? 0x1C : 0x10), {
		"filterInputInactiveBg", "filterInputActiveBg", "botKbBg",
	});
	put(WithAlpha(dim, style.night ? 0x34 : 0x20), { "botKbDownBg" });
	put(line, { "shadowFg", "menuSeparatorFg", "tooltipBorderFg" });
	put(WithAlpha(dim, style.night ? 0x40 : 0x30), {
		"inputBorderFg", "sliderBgInactive", "mediaPlayerInactiveFg",
	});
	put(WithAlpha(dim, 0x4C), { "scrollBarBg", "historyScrollBarBg" });
	put(WithAlpha(dim, 0x70), { "scrollBarBgOver", "historyScrollBarBgOver" });
	put(WithAlpha(dim, 0x12), { "scrollBg", "historyScrollBg" });
	put(WithAlpha(dim, 0x20), { "scrollBgOver", "historyScrollBgOver" });

	// The accent.
	put(fill, {
		"windowBgActive", "activeButtonBg", "dialogsBgActive",
		"dialogsUnreadBg", "dialogsUnreadBgOver", "dialogsVerifiedIconBg",
		"dialogsVerifiedIconBgOver", "profileVerifiedCheckBg",
		"overviewCheckBgActive", "sideBarBadgeBg", "mainMenuCoverBg",
		"msgFileInBg", "msgFileInBgOver",
	});
	put(Blend(fill, white, 0.08), { "activeButtonBgOver" });
	put(Blend(fill, white, 0.22), {
		"activeButtonBgRipple", "dialogsRippleBgActive", "mainMenuCloudBg",
	});
	put(accent, {
		"windowActiveTextFg", "activeLineFg", "lightButtonFg",
		"lightButtonFgOver", "outlineButtonOutlineFg", "filterInputBorderFg",
		"contactsStatusFgOnline", "historyLinkInFg", "historyLinkInFgSelected",
		"msgInServiceFg", "msgInServiceFgSelected", "msgInReplyBarColor",
		"msgInReplyBarSelColor", "msgFileThumbLinkInFg",
		"msgFileThumbLinkInFgSelected", "historyUnreadBarFg",
		"historySendIconFg", "historySendIconFgOver", "historyReplyIconFg",
		"emojiIconFgActive", "mediaPlayerActiveFg", "sliderBgActive",
		"msgWaveformInActive", "profileAdminStartFg", "sideBarTextFgActive",
		"sideBarIconFgActive", "dialogsSentIconFg", "dialogsSentIconFgOver",
		"dialogsTextFgService", "dialogsTextFgServiceOver", "msgInMonoFg",
		"msgInMonoFgSelected",
	});
	if (style.night && style.scene != Scene::None) {
		// The red of a plain background is too dark over a picture.
		put(C(0xFFFF9AA0), { "attentionButtonFg", "attentionButtonFgOver" });
	}
	put(white, {
		"windowFgActive", "activeButtonFg", "activeButtonFgOver",
		"dialogsVerifiedIconFg", "dialogsVerifiedIconFgOver",
		"dialogsUnreadFg", "dialogsUnreadFgOver", "overviewCheckFgActive",
		"profileVerifiedCheckFg", "historyFileInIconFg",
		"historyFileInRadialFg", "sideBarBadgeFg", "dialogsNameFgActive",
		"dialogsTextFgActive", "dialogsDateFgActive",
		"dialogsUnreadBgActive", "dialogsSentIconFgActive",
		"dialogsVerifiedIconBgActive", "dialogsOnlineBadgeFgActive",
	});
	put(fill, { "dialogsUnreadFgActive", "dialogsVerifiedIconFgActive" });
	put(WithAlpha(white, 0xC8), {
		"activeButtonSecondaryFg", "activeButtonSecondaryFgOver",
		"dialogsDraftFgActive", "dialogsUnreadBgMutedActive",
		"dialogsSendingIconFgActive",
	});
	put(Blend(solid, dim, style.night ? 0.72 : 0.62), {
		"titleFg", "titleFgActive", "titleButtonFg", "titleButtonFgActive",
		"sideBarTextFg", "sideBarIconFg",
	});
	put(Blend(solid, dim, 0.92), {
		"titleButtonFgOver", "titleButtonFgActiveOver", "tooltipFg",
	});
	put(Blend(solid, dim, style.night ? 0.36 : 0.30), {
		"dialogsUnreadBgMuted", "dialogsUnreadBgMutedOver",
		"sideBarBadgeBgMuted",
	});

	// Their bubbles, they may be see-through too.
	const auto in = (style.scene == Scene::Glass)
		? C(0xA62B2650)
		: style.in;
	put(in, { "msgInBg" });
	put(Blend(in, accent, 0.30), { "msgInBgSelected" });
	put(none, {
		"msgInShadow", "msgInShadowSelected", "msgOutShadow",
		"msgOutShadowSelected",
	});
	put(Blend(style.night ? white : QColor(0, 0, 0), in, 0.55), {
		"msgInDateFg", "msgInDateFgSelected",
	});

	// Mine are a gradient with white text.
	const auto out = Blend(style.out1, style.out2, 0.5);
	put(out, {
		"msgOutBg", "historyFileOutIconFg", "historyFileOutIconFgSelected",
		"historyFileOutRadialFg", "historyFileOutRadialFgSelected",
	});
	put(Blend(out, white, 0.22), { "msgOutBgSelected" });
	put(white, {
		"historyTextOutFg", "historyTextOutFgSelected", "historyLinkOutFg",
		"historyLinkOutFgSelected", "historyFileNameOutFg",
		"historyFileNameOutFgSelected", "historyOutIconFg",
		"historyOutIconFgSelected", "historyCallArrowOutFg",
		"historyCallArrowOutFgSelected", "msgOutServiceFg",
		"msgOutServiceFgSelected", "msgOutReplyBarColor",
		"msgOutReplyBarSelColor", "msgOutMonoFg", "msgOutMonoFgSelected",
		"msgFileThumbLinkOutFg", "msgFileThumbLinkOutFgSelected",
		"msgFileOutBg", "msgFileOutBgOver", "msgFileOutBgSelected",
		"msgWaveformOutActive", "msgWaveformOutActiveSelected",
	});
	put(WithAlpha(white, 0xC4), {
		"msgOutDateFg", "msgOutDateFgSelected", "mediaOutFg",
		"mediaOutFgSelected", "historySendingOutIconFg",
	});
	put(WithAlpha(white, 0x74), {
		"msgWaveformOutInactive", "msgWaveformOutInactiveSelected",
	});
	if (style.scene != Scene::None) {
		put(QColor(0, 0, 0, style.night ? 0x66 : 0x4C), { "msgServiceBg" });
	}
}

[[nodiscard]] QByteArray MakeContent(const Style &style) {
	const auto base = style.night ? kDarkBase.utf16() : kLightBase.utf16();
	const auto source = ReadPaletteContent(base);
	const auto schemes = EmbeddedThemes();
	const auto scheme = ranges::find(schemes, base, &EmbeddedScheme::path);
	if (!source || scheme == end(schemes)) {
		LOG(("Theme Error: Could not read the base of a LuxGram style."));
		return QByteArray();
	}
	const auto colorizer = ColorizerFrom(*scheme, style.fill);

	auto order = std::vector<QByteArray>();
	auto values = base::flat_map<QByteArray, QByteArray>();
	const auto set = [&](const QByteArray &name, QByteArray value) {
		if (!values.contains(name)) {
			order.push_back(name);
		}
		values[name] = std::move(value);
	};
	ReadPaletteValues(*source, [&](
			QLatin1String name,
			QLatin1String value) {
		const auto key = QByteArray(name.data(), name.size());
		const auto length = value.size();
		if (value.data()[0] != '#' || (length != 7 && length != 9)) {
			set(key, QByteArray(value.data(), length));
			return true;
		}
		const auto part = [&](int index) {
			return uchar(QByteArray(
				value.data() + 1 + 2 * index,
				2).toUInt(nullptr, 16));
		};
		auto r = part(0);
		auto g = part(1);
		auto b = part(2);
		const auto a = (length == 9) ? part(3) : uchar(255);
		if (!KeepsColor(name)) {
			style::colorize(name, r, g, b, colorizer);
			set(key, Hex(Toned(style, QColor(r, g, b, a))));
		} else {
			set(key, Hex(QColor(r, g, b, a)));
		}
		return true;
	});
	PutStyleColors(style, [&](
			QColor color,
			std::initializer_list<const char*> names) {
		for (const auto name : names) {
			set(name, Hex(color));
		}
	});

	auto result = kContentPrefix.utf8()
		+ style.path.toLatin1()
		+ ' '
		+ QByteArray::number(kContentVersion)
		+ '\n';
	for (const auto &name : order) {
		result += name + ": " + values[name] + ";\n";
	}
	return result;
}

[[nodiscard]] QBrush Texture(QImage image) {
	const auto ratio = style::DevicePixelRatio();
	image.setDevicePixelRatio(1.);
	auto result = QBrush(std::move(image));
	if (ratio != 1) {
		result.setTransform(QTransform::fromScale(1. / ratio, 1. / ratio));
	}
	return result;
}

[[nodiscard]] QImage Tinted(QImage image, const QColor &color) {
	auto p = QPainter(&image);
	p.fillRect(QRectF(QPointF(), image.size()), color);
	p.end();
	return image;
}

[[nodiscard]] QImage SmallBlurred(const QImage &image) {
	const auto size = QSize(
		std::max(image.width() / kBlurPart, 1),
		std::max(image.height() / kBlurPart, 1));
	return Images::BlurLargeImage(
		image.scaled(
			size,
			Qt::IgnoreAspectRatio,
			Qt::SmoothTransformation
		).convertToFormat(QImage::Format_RGB32),
		kBlurRadius);
}

// Not valid for a clear glass and where there is no glass.
[[nodiscard]] QColor GlassHue(const Style &style) {
	const auto &settings = AyuSettings::getInstance();
	const auto index = settings.luxGlassTint();
	const auto &list = GlassTints();
	return ((style.scene == Scene::Glass || settings.luxGlass())
		&& index > 0
		&& index < int(list.size()))
		? list[index].color
		: QColor();
}

[[nodiscard]] QColor MenuTint(const Style &style) {
	const auto result = WithAlpha(
		style.solid(),
		(style.scene == Scene::Glass) ? 0x80 : 0xC4);
	const auto hue = GlassHue(style);
	return hue.isValid()
		? Blend(result, hue, style.night ? 0.22 : 0.14)
		: result;
}

[[nodiscard]] QColor RimColor(const Style &style) {
	const auto hue = GlassHue(style);
	return hue.isValid() ? Blend(style.edge, hue, 0.38) : style.edge;
}

void Render(not_null<const Style*> style, QSize size) {
	const auto pixels = size * style::DevicePixelRatio();
	auto page = QImage(pixels, QImage::Format_RGB32);
	page.fill(style->page);
	{
		auto p = QPainter(&page);
		PaintScene(p, *style, page.size());
	}
	const auto dim = style->night ? QColor(255, 255, 255) : QColor(0, 0, 0);
	const auto hue = GlassHue(*style);
	auto card = Tinted(page, style->card);
	if (hue.isValid()) {
		card = Tinted(
			std::move(card),
			WithAlpha(hue, style->night ? 0x30 : 0x22));
	}
	auto blurred = SmallBlurred(page).scaled(
		pixels,
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation);

	Current.style = style;
	Current.hue = hue;
	Current.size = size;
	Current.over = Texture(
		Tinted(card, WithAlpha(dim, style->night ? 0x18 : 0x0E)));
	Current.active = Texture(Tinted(card, WithAlpha(style->fill, 0xB8)));
	Current.menu = Texture(Tinted(blurred, MenuTint(*style)));
	Current.popup = Current.menu;
	Current.card = Texture(card);
	Current.page = Texture(std::move(page));
	Current.blurred = std::move(blurred);
}

void Lay(
		const QBrush &brush,
		std::initializer_list<style::color> colors) {
	for (const auto &color : colors) {
		color->b = brush;
	}
}

template <typename Method>
void ForEachSeeThrough(Method &&lay) {
	lay(Current.card, {
		st::windowBg, st::boxBg, st::boxSearchBg, st::contactsBg, st::introBg,
		st::dialogsBg, st::topBarBg, st::historyComposeAreaBg,
		st::historyPinnedBg, st::historyReplyBg, st::historyComposeButtonBg,
		st::mainMenuBg, st::mediaPlayerBg, st::lightButtonBg, st::titleBg,
		st::titleBgActive, st::titleButtonBg, st::titleButtonBgActive,
		st::titleButtonCloseBg, st::titleButtonCloseBgActive, st::sideBarBg,
	});
	lay(Current.over, {
		st::windowBgOver, st::contactsBgOver, st::dialogsBgOver,
		st::lightButtonBgOver, st::historyComposeButtonBgOver,
		st::titleButtonBgOver, st::titleButtonBgActiveOver, st::searchedBarBg,
		st::sideBarBgActive,
	});
	lay(Current.page, { st::boxDividerBg });
	lay(Current.active, { st::dialogsBgActive });
	lay(Current.menu, {
		st::emojiPanBg, st::emojiPanCategories, st::emojiPanHeaderBg,
	});
	lay(Current.popup, { st::menuBg });
}

void Install() {
	const auto any = (Current.style->scene == Scene::Light);
	ForEachSeeThrough([&](
			const QBrush &brush,
			std::initializer_list<style::color> colors) {
		// A theme that was not made for this may have a dark panel in a light
		// window, its text would be lost on a glass of the other kind.
		const auto main = Luma((*colors.begin())->c);
		for (const auto &color : colors) {
			if (!any || std::abs(Luma(color->c) - main) < kSameLight) {
				color->b = brush;
			}
		}
	});
}

// Gives the plain colors back without a change of the palette.
void Uninstall() {
	ForEachSeeThrough([](
			const QBrush &brush,
			std::initializer_list<style::color> colors) {
		for (const auto &color : colors) {
			color->b = QBrush(color->c);
		}
	});
}

// Liquid glass over a theme without a picture of its own: the colors stay,
// but soft lights lie behind the window and shine through a little.
[[nodiscard]] const Style *GlassOver(bool *changed) {
	static auto result = Style();
	const auto plain = WithAlpha(st::windowBg->c, 255);
	const auto night = (Luma(plain) < 128.);
	const auto page = Blend(plain, QColor(0, 0, 0), night ? 0.30 : 0.05);
	const auto card = night
		? WithAlpha(Blend(plain, QColor(255, 255, 255), 0.05), 0x9C)
		: WithAlpha(plain, 0xA8);
	const auto fill = WithAlpha(st::windowBgActive->c, 255);
	if (result.page != page || result.card != card || result.fill != fill) {
		result.scene = Scene::Light;
		result.night = night;
		result.page = page;
		result.card = card;
		result.fill = fill;
		result.edge = night ? C(0x66FFFFFF) : C(0xF2FFFFFF);
		*changed = true;
	}
	return &result;
}

void RepaintAll() {
	for (const auto widget : QApplication::topLevelWidgets()) {
		if (widget->isVisible()) {
			Ui::ForceFullRepaint(widget);
		}
	}
}

[[nodiscard]] Watcher &Windows() {
	static const auto result = new Watcher();
	return *result;
}

void Refit(QSize size) {
	if (!Current.style || size.isEmpty() || Current.size == size) {
		return;
	}
	Render(Current.style, size);
	Install();
	style::SetSceneSize(size);
	RepaintAll();
}

void PreparePopup(not_null<QWidget*> window) {
	if (!Current.style) {
		return;
	}
	const auto store = window->backingStore();
	if (!store || store->size().isEmpty() || !window->isVisible()) {
		return;
	}
	const auto device = store->paintDevice();
	if (!device || device->devType() != QInternal::Image) {
		return;
	}
	const auto &shown = *static_cast<QImage*>(device);
	const auto ratio = style::DevicePixelRatio();
	if (shown.isNull()) {
		return;
	}
	const auto blurred = SmallBlurred(shown);
	auto image = Current.blurred.copy();
	auto p = QPainter(&image);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	p.drawImage(
		QRect(
			style::SceneOffset(window->size()) * ratio,
			window->size() * ratio),
		blurred);
	p.fillRect(image.rect(), MenuTint(*Current.style));
	p.end();
	Current.popup = Texture(std::move(image));
	Lay(Current.popup, { st::menuBg });
}

Watcher::Watcher() : _timer([=] { fit(); }) {
	style::SetSceneCallbacks({
		.grow = [=](QSize) {
			// The window is being resized, some reserve for the next steps.
			// Only our own windows count: an open photo fills the screen, and
			// if the picture grew for it, fit() would make it small again and
			// everything behind the photo would jump there and back.
			const auto needed = neededSize();
			if (needed.width() > Current.size.width()
				|| needed.height() > Current.size.height()) {
				Refit(needed + QSize(kSizeReserve, kSizeReserve));
				_timer.callOnce(kResizeDelay);
			}
		},
		.menu = PreparePopup,
	});
}

void Watcher::watch(not_null<QWidget*> window) {
	_windows.erase(
		ranges::remove_if(_windows, [](const QPointer<QWidget> &window) {
			return window.isNull();
		}),
		end(_windows));
	_windows.push_back(window.get());
	window->installEventFilter(this);
	if (_windows.size() == 1) {
		style::SetSceneHost(window);
	}
}

QSize Watcher::neededSize() const {
	auto result = QSize();
	for (const auto &window : _windows) {
		if (window && !window->isMinimized() && !window->isHidden()) {
			result = result.expandedTo(window->size());
		}
	}
	return result;
}

bool Watcher::eventFilter(QObject *object, QEvent *e) {
	switch (e->type()) {
	case QEvent::Resize:
	case QEvent::Show:
		if (Current.style) {
			_timer.callOnce(kResizeDelay);
		}
		break;
	case QEvent::WindowActivate:
		style::SetSceneHost(static_cast<QWidget*>(object));
		break;
	default: break;
	}
	return QObject::eventFilter(object, e);
}

void Watcher::fit() {
	const auto size = neededSize();
	const auto delta = Current.size - size;
	if (!size.isEmpty()
		&& (std::abs(delta.width()) > 8 || std::abs(delta.height()) > 8)) {
		Refit(size);
	}
}

[[nodiscard]] QSize FirstSize() {
	const auto needed = Windows().neededSize();
	if (!needed.isEmpty()) {
		return needed;
	}
	const auto &position = Core::App().settings().windowPosition();
	return QSize(
		std::max(position.w, st::windowDefaultWidth),
		std::max(position.h, st::windowDefaultHeight));
}

} // namespace

QString Style::name() const {
	return Text(en, ru);
}

QColor Style::solid() const {
	return Over(card, page);
}

const std::vector<Style> &Styles() {
	static const auto result = MakeStyles();
	return result;
}

int CurrentStyle() {
	const auto path = CurrentThemePath();
	if (!path) {
		return -1;
	}
	const auto &list = Styles();
	const auto i = ranges::find(list, *path, &Style::path);
	return (i != end(list)) ? int(i - begin(list)) : -1;
}

void ApplyStyle(not_null<Window::Controller*> window, int index) {
	const auto &list = Styles();
	Expects(index >= 0 && index < list.size());

	const auto style = &list[index];
	if (IsNightMode() == style->night) {
		ApplyDefaultWithPath(style->path);
		KeepApplied();
		return;
	}
	if (!Background()->nightModeChangeAllowed()) {
		// The chosen style stands above the day and night of the system.
		Core::App().settings().setSystemDarkModeEnabled(false);
		Core::App().saveSettingsDelayed();
		window->showToast(Text(
			"The style no longer follows the system.",
			"Стиль больше не меняется вместе с темой Windows."));
	}
	ToggleNightMode(style->path);
	KeepApplied();
}

bool IsStylePath(const QString &path) {
	return path.startsWith(kPathPrefix.utf16());
}

QByteArray StyleThemeContent(const QString &path) {
	const auto style = FindOwn(path);
	return style ? MakeContent(*style) : QByteArray();
}

QImage StyleThemeBackground(const QByteArray &content) {
	const auto prefix = kContentPrefix.utf8();
	if (!content.startsWith(prefix)) {
		return QImage();
	}
	const auto from = prefix.size();
	const auto till = content.indexOf(' ', from);
	const auto style = FindOwn(
		QString::fromLatin1(content.mid(from, till - from)));
	if (!style) {
		return QImage();
	}
	auto result = QImage(960, 600, QImage::Format_ARGB32_Premultiplied);
	result.fill(style->page);
	auto p = QPainter(&result);
	PaintScene(p, *style, result.size());
	p.end();
	return result;
}

void Dress() {
	const auto path = CurrentThemePath();
	auto style = path ? FindOwn(*path) : nullptr;
	auto changed = false;
	if ((!style || style->scene == Scene::None)
		&& AyuSettings::getInstance().luxGlass()) {
		style = GlassOver(&changed);
	}
	if (style && style->scene != Scene::None) {
		if (Current.style != style
			|| changed
			|| Current.hue != GlassHue(*style)) {
			Render(
				style,
				Current.size.isEmpty() ? FirstSize() : Current.size);
		}
		Install();
		style::SetSceneBar((style->scene == Scene::Glass)
			|| AyuSettings::getInstance().luxGlass());
		style::SetSceneRim(RimColor(*style));
		style::SetSceneSize(Current.size);
	} else if (Current.style) {
		Current = Shown();
		style::SetSceneRim(QColor());
		style::SetSceneBar(false);
		style::SetSceneSize(QSize());
	}
	RefreshSnow();
}

void RefreshGlass() {
	const auto before = Current.style;
	const auto hue = Current.hue;
	const auto bar = style::SceneBarShown();
	Dress();
	if (Current.style == before
		&& Current.hue == hue
		&& style::SceneBarShown() == bar) {
		return; // The style has a picture of its own.
	} else if (!Current.style) {
		Uninstall();
	}
	style::NotifyPaletteChanged();
	RepaintAll();
}

const std::vector<GlassTint> &GlassTints() {
	static const auto result = std::vector<GlassTint>{
		{ "Clear", "Прозрачное", QColor() },
		{ "Green", "Зелёное", QColor(0x22, 0xC5, 0x5E) },
		{ "Blue", "Синее", QColor(0x2F, 0x86, 0xFF) },
		{ "Red", "Красное", QColor(0xFF, 0x33, 0x47) },
		{ "Purple", "Фиолетовое", QColor(0x92, 0x50, 0xFF) },
		{ "Pink", "Розовое", QColor(0xFF, 0x5C, 0xAB) },
		{ "Amber", "Янтарное", QColor(0xFF, 0xA2, 0x1F) },
		{ "Turquoise", "Бирюзовое", QColor(0x12, 0xC4, 0xC9) },
	};
	return result;
}

bool GlassShown() {
	return style::SceneBarShown();
}

void WatchWindow(not_null<QWidget*> window) {
	Windows().watch(window);
	AttachSnow(window);
	AttachMotion(window);
	WatchChats(window);
}

bool PaintChatScene(
		QPainter &p,
		not_null<Ui::ChatTheme*> theme,
		QRect clip) {
	if (!Current.style
		|| (Current.style->scene == Scene::Light) // The wallpaper stays.
		|| !style::SceneShown()
		|| theme->key()) {
		return false;
	}
	const auto &paper = Background()->paper();
	if (!Data::IsThemeWallPaper(paper)
		&& !Data::details::IsTestingThemeWallPaper(paper)) {
		return false;
	}
	style::PinScene(p);
	p.fillRect(clip, Current.page);
	return true;
}

QImage BubblesBackground() {
	const auto path = CurrentThemePath();
	const auto style = path ? FindOwn(*path) : nullptr;
	return style
		? Ui::PrepareBubblesBackground({
			.colors = { style->out1, style->out2 },
		})
		: QImage();
}

bool SnowsNow() {
	return Current.style && (Current.style->scene == Scene::Winter);
}

} // namespace Lux
