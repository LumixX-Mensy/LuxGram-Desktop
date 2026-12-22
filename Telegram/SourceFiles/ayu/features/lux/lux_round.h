// This file is part of LuxGram. Licensed under GNU GPL v. 3 or later.
//
#pragma once

namespace Ui {
struct RoundVideoRecorderDescriptor;
class RoundVideoRecorder;
} // namespace Ui

namespace Lux {

// The shape, the size and the quality that the user has chosen, and the line
// about them above the video.
void PrepareRoundVideo(Ui::RoundVideoRecorderDescriptor &descriptor);

// The sliders under the video: the light, if this camera can take more or
// less of it, and the zoom.
void AddRoundVideoSliders(not_null<Ui::RoundVideoRecorder*> recorder);

// The shape for the small pictures of what was recorded.
[[nodiscard]] QImage RoundVideoMask(QSize full);

} // namespace Lux
