// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
// Removes the date, the place, the device and every other note of the camera
// from a photo or a video that is being sent. Nothing is recompressed and the
// file on the disk is not touched: only the service fields are overwritten
// while the file is read, at the same size, so that all offsets inside of it
// stay right and the picture and the sound keep every byte.
//
#pragma once

namespace Lux {

class CleanPlan final {
public:
	struct Patch {
		int64 offset = 0;
		int64 zeros = 0;
		QByteArray bytes;
	};

	CleanPlan(std::vector<Patch> patches, int64 size);

	// Of the file without what cameras add after the picture.
	[[nodiscard]] int64 size() const {
		return _size;
	}

	// A piece of the file that starts at this offset.
	void apply(int64 offset, QByteArray &piece) const;

private:
	std::vector<Patch> _patches;
	int64 _size = 0;

};

struct CleanResult {
	std::shared_ptr<const CleanPlan> plan; // Empty if there is nothing to do.
	bool damaged = false; // Such a file must not leave this computer.
};

[[nodiscard]] CleanResult PlanCleaning(const QString &path);
[[nodiscard]] bool CleanBytes(QByteArray &content);

// 20261222_014300.jpg, IMG-20261222-WA0001.jpg, 1766364180000.jpg: the name
// tells the date too.
[[nodiscard]] QString CleanName(const QString &name);

} // namespace Lux
