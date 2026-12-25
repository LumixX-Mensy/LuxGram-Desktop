// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/components/icon_picker.h"

#include "ayu/ui/ayu_logo.h"
#include "ayu/ayu_settings.h"
#include "ayu/features/lux/lux_text.h"
#include "core/application.h"
#include "main/main_domain.h"
#include "tray.h"
#include "ui/painter.h"
#include "window/main_window.h"

#include "styles/style_ayu_styles.h"
#include "styles/style_basic.h"

#ifdef Q_OS_WIN
#include "ayu/utils/windows_utils.h"
#endif // Q_OS_WIN

namespace {

constexpr auto kSelectDuration = crl::time(200);

const auto &kIcons = AyuAssets::allIcons();

const auto kRows = int(kIcons.size()) / IconPicker::kColumns
	+ std::min(1, int(kIcons.size()) % IconPicker::kColumns);

void ApplyIcon() {
#ifdef Q_OS_WIN
	AyuAssets::loadAppIco();
	reloadAppIconFromTaskBar();
#endif // Q_OS_WIN

	Window::OverrideApplicationIcon(AyuAssets::currentAppLogo());
	Core::App().refreshApplicationIcon();
	Core::App().tray().updateIconCounters();
	Core::App().domain().notifyUnreadBadgeChanged();
}

[[nodiscard]] int ColumnsInRow(int row) {
	return std::min(
		IconPicker::kColumns,
		int(kIcons.size()) - row * IconPicker::kColumns);
}

} // namespace

IconPicker::IconPicker(QWidget *parent)
: RpWidget(parent) {
	const auto now = AyuSettings::getInstance().appIcon();
	if (const auto fox = AyuAssets::foxOf(now); !fox.isEmpty()) {
		_foxes[fox] = now;
	}
	widthValue() | rpl::on_next([=] {
		updateHeight();
	}, lifetime());
}

void IconPicker::updateHeight() {
	const auto fox = AyuAssets::foxOf(AyuSettings::getInstance().appIcon());
	resize(width(), colorsTop() + (fox.isEmpty()
		? 0
		: (style::ConvertScale(58) + st::normalFont->height)));
}

int IconPicker::colorsTop() const {
	const auto cell = cellWidth();
	const auto content = st::iconPickerIconSize
		+ st::iconPickerImagePadding * 2;
	return kRows * cell - (cell - content);
}

float64 IconPicker::colorStep() const {
	return std::min(
		style::ConvertScaleExact(44.),
		width() / float64(AyuAssets::foxColors().size()));
}

int IconPicker::colorAt(QPoint position) const {
	const auto top = position.y() - colorsTop();
	const auto fox = AyuAssets::foxOf(AyuSettings::getInstance().appIcon());
	const auto count = int(AyuAssets::foxColors().size());
	const auto left = (width() - colorStep() * count) / 2.;
	const auto index = int(std::floor((position.x() - left) / colorStep()));
	return (!fox.isEmpty()
		&& top >= style::ConvertScale(6)
		&& top < style::ConvertScale(48)
		&& index >= 0
		&& index < count) ? index : -1;
}

QString IconPicker::shownIcon(int index) const {
	const auto &name = kIcons[index];
	if (AyuAssets::foxOf(name).isEmpty()) {
		return name;
	}
	const auto i = _foxes.find(name);
	return (i != _foxes.end())
		? i->second
		: AyuAssets::foxIcon(name, AyuAssets::foxColorOf(name));
}

void IconPicker::paintColors(QPainter &p) {
	const auto now = AyuSettings::getInstance().appIcon();
	if (AyuAssets::foxOf(now).isEmpty()) {
		return;
	}
	auto hq = PainterHighQualityEnabler(p);
	const auto &colors = AyuAssets::foxColors();
	const auto chosen = AyuAssets::foxColorOf(now);
	const auto step = colorStep();
	const auto left = (width() - step * colors.size()) / 2.;
	const auto radius = style::ConvertScaleExact(12.);
	const auto top = colorsTop() + style::ConvertScaleExact(27.);
	p.setBrushOrigin(0, 0);
	for (auto i = 0; i != int(colors.size()); ++i) {
		const auto center = QPointF(left + step * (i + 0.5), top);
		const auto corner = QPointF(radius, radius);
		auto gradient = QLinearGradient(center - corner, center + corner);
		gradient.setColorAt(0., QColor(colors[i].from));
		gradient.setColorAt(1., QColor(colors[i].to));
		p.setPen(QPen(st::windowSubTextFg->c, style::ConvertScaleExact(0.5)));
		p.setBrush(gradient);
		p.drawEllipse(center, radius, radius);
		if (i == chosen) {
			const auto ring = radius + style::ConvertScaleExact(3.5);
			p.setBrush(Qt::NoBrush);
			p.setPen(QPen(
				st::windowActiveTextFg,
				style::ConvertScaleExact(2.)));
			p.drawEllipse(center, ring, ring);
		}
	}
	p.setFont(st::normalFont);
	p.setPen(st::windowSubTextFg);
	p.drawText(
		QRect(
			0,
			colorsTop() + style::ConvertScale(50),
			width(),
			st::normalFont->height),
		Lux::Text("Background: ", "Фон: ")
			+ Lux::Text(colors[chosen].en, colors[chosen].ru).toLower(),
		style::al_top);
}

void IconPicker::choose(const QString &icon) {
	auto &settings = AyuSettings::getInstance();
	const auto was = settings.appIcon();
	if (was == icon) {
		return;
	}
	const auto fox = AyuAssets::foxOf(icon);
	if (!fox.isEmpty()) {
		_foxes[fox] = icon;
	}
	if (fox.isEmpty() || fox != AyuAssets::foxOf(was)) {
		_wasSelected = was;
		_animation.start(
			[=] { update(); },
			0.0,
			1.0,
			kSelectDuration,
			anim::easeOutCubic);
	} else {
		_wasSelected = QString();
	}
	settings.setAppIcon(icon);
	ApplyIcon();
	updateHeight();
	update();
}

void IconPicker::drawIcon(
		QPainter &p,
		const QImage &icon,
		int x,
		int y,
		float strokeOpacity) {
	{
		auto hq = PainterHighQualityEnabler(p);
		p.save();
		p.setPen(QPen(st::boxDividerBg, 0));
		p.setBrush(QBrush(st::boxDividerBg));
		p.setOpacity(strokeOpacity);
		p.drawRoundedRect(
			x + st::iconPickerSelectedPadding,
			y + st::iconPickerSelectedPadding,
			st::iconPickerIconSize + st::iconPickerSelectedPadding * 2,
			st::iconPickerIconSize + st::iconPickerSelectedPadding * 2,
			st::iconPickerSelectedRounding,
			st::iconPickerSelectedRounding);
		p.restore();
	}

	const auto rect = QRect(
		x + st::iconPickerImagePadding,
		y + st::iconPickerImagePadding,
		st::iconPickerIconSize,
		st::iconPickerIconSize);
	p.drawImage(rect, icon);
}

int IconPicker::cellWidth() const {
	return width() / kColumns;
}

void IconPicker::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);

	const auto cell = cellWidth();
	const auto iconSize = st::iconPickerIconSize;

	for (auto row = 0; row < kRows; ++row) {
		const auto columns = ColumnsInRow(row);
		for (auto i = 0; i < columns; ++i) {
			const auto iconName = shownIcon(i + row * kColumns);
			auto cached = _cachedIcons.find(iconName);
			if (cached == _cachedIcons.end()) {
				cached = _cachedIcons.emplace(
					iconName,
					AyuAssets::loadPreview(iconName)).first;
			}
			auto opacity = 0.0f;
			if (iconName == _wasSelected) {
				opacity = 1.0f - _animation.value(1.0f);
			} else if (iconName == AyuAssets::currentAppLogoName()) {
				opacity = _wasSelected.isEmpty()
					? 1.0f
					: _animation.value(1.0f);
			}

			const auto x = i * cell + (cell - iconSize) / 2;
			const auto y = row * cell;

			drawIcon(p, cached->second, x, y, opacity);
		}
	}
	paintColors(p);
}

void IconPicker::mousePressEvent(QMouseEvent *e) {
	if (const auto color = colorAt(e->pos()); color >= 0) {
		choose(AyuAssets::foxIcon(
			AyuAssets::foxOf(AyuSettings::getInstance().appIcon()),
			color));
		return;
	}
	const auto cell = cellWidth();
	const auto iconSize = st::iconPickerIconSize;

	for (auto row = 0; row < kRows; ++row) {
		const auto columns = ColumnsInRow(row);
		for (auto i = 0; i < columns; ++i) {
			const auto x = i * cell + (cell - iconSize) / 2;
			const auto y = row * cell;

			if (e->pos().x() >= x && e->pos().x() <= x + iconSize
				&& e->pos().y() >= y && e->pos().y() <= y + iconSize) {
				choose(shownIcon(i + row * kColumns));
				return;
			}
		}
	}
}
