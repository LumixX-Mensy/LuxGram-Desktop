// LuxGram: speaks with another voice. The same two files are used on Android, on the computer and on the iPhone.
//
// Nothing of the recorded sound goes into the result. The speech is taken apart into what is being said (a rough shape of
// the spectrum, loud or quiet, voiced or not, where the melody goes up or down), and is then spoken anew by an artificial
// source. The own pitch, the average colour of the voice and everything between the rough steps are thrown away, and the
// rest is moved by random amounts which are not kept anywhere. So there is nothing to turn back: unlike a moved pitch,
// the own voice cannot be computed from the result. The words, the accent and the manner of speaking stay.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace lux {

enum class Voice {
	Own = 0,
	Child = 1,
	Girl = 2,
	Man = 3,
	Rough = 4,
	Demon = 5,
};
constexpr int kVoices = 6;

class VoiceChanger final {
public:
	// One channel, 16000 to 48000 samples a second. A recording that goes on after a pause gets the character of the
	// part before it, so the voice stays the same person; otherwise everybody and every recording gets a new one.
	VoiceChanger(Voice voice, int rate, const std::vector<float> &character = {});
	~VoiceChanger();

	// Sample number N that comes out belongs to sample number N that went in, it only comes about 60 ms later.
	void push(const int16_t *samples, size_t count);
	void finish(); // gives out the rest, then exactly as much has come out as went in
	[[nodiscard]] size_t ready() const;
	size_t pull(int16_t *to, size_t count);
	[[nodiscard]] std::vector<float> character() const; // only for the memory, never for a file

private:
	struct Private;
	const std::unique_ptr<Private> _private;

};

} // namespace lux
