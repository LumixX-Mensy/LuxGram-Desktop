// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

#include <crl/crl_object_on_thread.h>

namespace Lux {

// How much light the camera takes while a video message is recorded.
// When this is destroyed the camera decides itself again.
class CameraExposure final {
public:
	// Every stop is twice more or twice less light.
	static constexpr auto kStops = 4;

	// Calls ready() on the main thread, and only if this camera can do it.
	CameraExposure(const QString &deviceId, Fn<void()> ready);
	~CameraExposure();

	void set(int stops); // From -kStops to kStops, zero is automatic.

private:
	class Device;

	crl::object_on_thread<Device> _device;

};

} // namespace Lux
