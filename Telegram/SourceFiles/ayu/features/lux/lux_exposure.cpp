// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#include "ayu/features/lux/lux_exposure.h"

#ifdef Q_OS_WIN
#include <windows.h>
#include <ocidl.h>
#include <strmif.h>
#include <wrl/client.h>
#endif // Q_OS_WIN

namespace Lux {
namespace {

#ifdef Q_OS_WIN

using Microsoft::WRL::ComPtr;

constexpr auto kDeviceEnumerator = CLSID{
	0x62BE5D10,
	0x60EB,
	0x11D0,
	{ 0xBD, 0x3B, 0x00, 0xA0, 0xC9, 0x11, 0xCE, 0x86 },
};
constexpr auto kVideoDevices = CLSID{
	0x860BB310,
	0x5D01,
	0x11D0,
	{ 0xBD, 0x3B, 0x00, 0xA0, 0xC9, 0x11, 0xCE, 0x86 },
};

// It is 1/32 of a second. With a longer one there are less than 30 frames.
constexpr auto kLongestExposure = long(-5);

// The sensitivity goes from the lowest to the highest in so many stops.
constexpr auto kGainStops = 6;

[[nodiscard]] QString DevicePath(const ComPtr<IMoniker> &device) {
	auto bag = ComPtr<IPropertyBag>();
	if (FAILED(device->BindToStorage(nullptr, nullptr, IID_PPV_ARGS(&bag)))) {
		return QString();
	}
	auto value = VARIANT();
	VariantInit(&value);
	auto result = QString();
	if (SUCCEEDED(bag->Read(L"DevicePath", &value, nullptr))
		&& value.vt == VT_BSTR) {
		result = QString::fromWCharArray(value.bstrVal);
	}
	VariantClear(&value);
	return result;
}

#endif // Q_OS_WIN

} // namespace

class CameraExposure::Device final {
public:
	Device(
		crl::weak_on_thread<Device> weak,
		const QString &id,
		Fn<void()> ready);
	~Device();

	void set(int stops);

private:
#ifdef Q_OS_WIN
	[[nodiscard]] bool open(const QString &id);
	void setAutomatic();

	ComPtr<IAMCameraControl> _camera;
	ComPtr<IAMVideoProcAmp> _picture;
	long _exposure = 0;
	long _exposureFrom = 0;
	long _exposureTill = 0;
	long _gain = 0;
	long _gainFrom = 0;
	long _gainTill = 0;
	bool _manual = false;
	bool _initialized = false;
#endif // Q_OS_WIN

};

#ifdef Q_OS_WIN

CameraExposure::Device::Device(
	crl::weak_on_thread<Device> weak,
	const QString &id,
	Fn<void()> ready)
: _initialized(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
	if (_initialized && open(id)) {
		crl::on_main(std::move(ready));
	}
}

CameraExposure::Device::~Device() {
	setAutomatic();
	_camera = nullptr;
	_picture = nullptr;
	if (_initialized) {
		CoUninitialize();
	}
}

bool CameraExposure::Device::open(const QString &id) {
	auto devices = ComPtr<ICreateDevEnum>();
	auto list = ComPtr<IEnumMoniker>();
	if (FAILED(CoCreateInstance(
			kDeviceEnumerator,
			nullptr,
			CLSCTX_INPROC_SERVER,
			IID_PPV_ARGS(&devices)))
		|| (devices->CreateClassEnumerator(kVideoDevices, &list, 0)
			!= S_OK)) {
		return false;
	}
	// Without a chosen camera the first one is taken, as the calls do it.
	auto chosen = ComPtr<IMoniker>();
	auto device = ComPtr<IMoniker>();
	while (list->Next(1, device.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
		const auto found = (DevicePath(device) == id);
		if (!chosen || found) {
			chosen = device;
		}
		if (found) {
			break;
		}
	}
	auto filter = ComPtr<IBaseFilter>();
	if (!chosen
		|| FAILED(chosen->BindToObject(
			nullptr,
			nullptr,
			IID_PPV_ARGS(&filter)))
		|| FAILED(filter.As(&_camera))) {
		return false;
	}
	auto step = long();
	auto standard = long();
	auto flags = long();
	constexpr auto kNeeded = CameraControl_Flags_Manual
		| CameraControl_Flags_Auto;
	if (FAILED(_camera->GetRange(
			CameraControl_Exposure,
			&_exposureFrom,
			&_exposureTill,
			&step,
			&standard,
			&flags))
		|| ((flags & kNeeded) != kNeeded)
		|| (_exposureFrom >= _exposureTill)) {
		_camera = nullptr;
		return false;
	}
	if (SUCCEEDED(filter.As(&_picture))
		&& (FAILED(_picture->GetRange(
			VideoProcAmp_Gain,
			&_gainFrom,
			&_gainTill,
			&step,
			&standard,
			&flags))
			|| (_gainFrom >= _gainTill))) {
		_picture = nullptr;
	}
	return true;
}

void CameraExposure::Device::setAutomatic() {
	if (!_manual) {
		return;
	}
	_manual = false;
	if (_picture) {
		_picture->Set(VideoProcAmp_Gain, _gain, VideoProcAmp_Flags_Auto);
	}
	_camera->Set(
		CameraControl_Exposure,
		_exposure,
		CameraControl_Flags_Auto);
}

void CameraExposure::Device::set(int stops) {
	if (!_camera) {
		return;
	} else if (!stops) {
		setAutomatic();
		return;
	} else if (!_manual) {
		// The middle of the slider is what the camera has chosen itself.
		auto flags = long();
		if (FAILED(_camera->Get(
				CameraControl_Exposure,
				&_exposure,
				&flags))) {
			return;
		} else if (_picture
			&& FAILED(_picture->Get(VideoProcAmp_Gain, &_gain, &flags))) {
			_picture = nullptr;
		}
		_manual = true;
	}
	const auto highest = std::max(
		_exposure,
		std::min(_exposureTill, kLongestExposure));
	const auto exposure = std::clamp(
		_exposure + stops,
		_exposureFrom,
		std::max(highest, _exposureFrom));
	_camera->Set(
		CameraControl_Exposure,
		exposure,
		CameraControl_Flags_Manual);
	if (_picture) {
		const auto rest = stops - (exposure - _exposure);
		const auto step = (_gainTill - _gainFrom) / kGainStops;
		_picture->Set(
			VideoProcAmp_Gain,
			std::clamp(_gain + rest * step, _gainFrom, _gainTill),
			VideoProcAmp_Flags_Manual);
	}
}

#else // Q_OS_WIN

CameraExposure::Device::Device(
	crl::weak_on_thread<Device> weak,
	const QString &id,
	Fn<void()> ready) {
}

CameraExposure::Device::~Device() = default;

void CameraExposure::Device::set(int stops) {
}

#endif // Q_OS_WIN

CameraExposure::CameraExposure(const QString &deviceId, Fn<void()> ready)
: _device(deviceId, std::move(ready)) {
}

CameraExposure::~CameraExposure() = default;

void CameraExposure::set(int stops) {
	_device.with([=](Device &that) {
		that.set(stops);
	});
}

} // namespace Lux
