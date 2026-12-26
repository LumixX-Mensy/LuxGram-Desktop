#include "lux_voice.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <random>
#include <vector>

namespace lux {
namespace {

using Complex = std::complex<float>;

constexpr auto kPi = 3.14159265358979f;
constexpr auto kTop = 12000.f; // nothing above it is looked at
constexpr auto kBands = 72;
constexpr auto kKnown = 26; // so many numbers of the average shape are known
constexpr auto kShape = 46; // so many numbers are left of the spectrum
constexpr auto kGrid = 320;
constexpr auto kKnots = 4; // places in the spectrum which move on their own
constexpr auto kParts = 6; // of the spectrum, each is as much a tone or a hiss as it was in the speech
constexpr float kPartAt[kParts] = { 500.f, 1500.f, 2700.f, 4200.f, 6500.f, 9500.f };
constexpr float kKnotAt[kKnots] = { 500.f, 1300.f, 2600.f, 5000.f };

// The average shape of speech and how much it moves, every voice is brought to it: kNeutral, kNeutralSpread.
#include "lux_voice_neutral.inc"
constexpr auto kNeutralMelody = .19f; // of an octave
constexpr auto kRoomRise = 1.0035f; // 3 dB a second
constexpr auto kRoomOver = 1.7f; // the smallest power of a noise is less than its usual one
constexpr auto kRoomLeast = .1f;
constexpr auto kAirFrom = .15f;

struct Kind {
	float pitch; // Hz
	float melody; // 1: as lively as it was
	float size; // where the formants are, 1: between a man and a woman
	float breath; // more noise in the voice
	float jitter; // uneven steps of the voice
	float shimmer; // uneven strength of the steps
	float tilt; // dB for an octave above 1 kHz
	float low; // dB below 300 Hz
	float gain; // dB
	float presence; // dB around 3 kHz, where words are understood
	float crisp; // how sharp the formants are, 1: as they were heard
	float half; // every second step is weaker: a growl
	float second; // strength of a second voice
	float secondPitch;
	float secondSize;
	float whisper; // strength of a whisper with the size of the second voice
	float drive; // overload
	float hall;
};

constexpr Kind kKinds[kVoices] = {
	{},
	//pitch mel   size   breath jitter shim  tilt  low  gain pres  crisp half second pitch size whisper drive hall
	{ 255.f, 1.10f, 1.20f, .02f, .003f, .02f, .3f, -3.f, 0.f, 3.f, 1.20f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f }, // Child
	{ 204.f, 1.05f, 1.07f, .03f, .003f, .02f, .2f, 0.f, 0.f, 2.f, 1.20f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f }, // Girl
	{ 100.f, .90f, .92f, .01f, .003f, .02f, 0.f, 2.f, 0.f, 3.f, 1.20f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f }, // Man
	{ 84.f, .75f, .87f, .02f, .010f, .07f, .2f, 3.f, -1.f, 4.f, 1.20f, .08f, .35f, .5f, 1.f, 0.f, .08f, 0.f }, // Rough
	{ 78.f, .60f, .82f, .02f, .006f, .04f, .3f, 3.f, -2.f, 5.f, 1.20f, .06f, .80f, .5f, 1.f, .06f, .15f, .10f }, // Demon: the words stay clear, the growl lies an octave below them
};

// ChaCha20 with a key from the system: nobody can work out by what amounts the voice was moved.
class Random final {
public:
	Random() {
		auto device = std::random_device();
		constexpr uint32_t head[4] = { 0x61707865, 0x3320646e, 0x79622d32, 0x6b206574 };
		for (auto i = 0; i != 16; ++i) {
			_state[i] = (i < 4) ? head[i] : (i == 12 || i == 13) ? 0 : uint32_t(device());
		}
	}
	~Random() {
		for (volatile auto &value : _state) {
			value = 0;
		}
	}
	[[nodiscard]] float flat() { // -1 .. 1
		return float(int32_t(next())) / 2147483648.f;
	}
	[[nodiscard]] float bell() {
		return (flat() + flat() + flat() + flat()) * .8660254f;
	}

private:
	uint32_t next() {
		if (_at == 16) {
			auto x = _state;
			const auto turn = [&](int a, int b, int c, int d) {
				const auto roll = [](uint32_t v, int n) { return (v << n) | (v >> (32 - n)); };
				x[a] += x[b]; x[d] = roll(x[d] ^ x[a], 16);
				x[c] += x[d]; x[b] = roll(x[b] ^ x[c], 12);
				x[a] += x[b]; x[d] = roll(x[d] ^ x[a], 8);
				x[c] += x[d]; x[b] = roll(x[b] ^ x[c], 7);
			};
			for (auto i = 0; i != 10; ++i) {
				turn(0, 4, 8, 12); turn(1, 5, 9, 13); turn(2, 6, 10, 14); turn(3, 7, 11, 15);
				turn(0, 5, 10, 15); turn(1, 6, 11, 12); turn(2, 7, 8, 13); turn(3, 4, 9, 14);
			}
			for (auto i = 0; i != 16; ++i) {
				_block[i] = x[i] + _state[i];
			}
			if (!++_state[12]) {
				++_state[13];
			}
			_at = 0;
		}
		return _block[_at++];
	}

	std::array<uint32_t, 16> _state = {};
	std::array<uint32_t, 16> _block = {};
	int _at = 16;

};

class Fourier final {
public:
	explicit Fourier(int size) : _size(size), _turn(size / 2), _place(size) {
		for (auto i = 0; i != size / 2; ++i) {
			_turn[i] = std::polar(1.f, -2.f * kPi * float(i) / float(size));
		}
		auto bits = 0;
		while ((1 << bits) < size) {
			++bits;
		}
		for (auto i = 0; i != size; ++i) {
			auto to = 0;
			for (auto bit = 0; bit != bits; ++bit) {
				to |= ((i >> bit) & 1) << (bits - 1 - bit);
			}
			_place[i] = to;
		}
	}
	[[nodiscard]] int size() const {
		return _size;
	}
	void forward(std::vector<Complex> &x) const {
		for (auto i = 0; i != _size; ++i) {
			if (i < _place[i]) {
				std::swap(x[i], x[_place[i]]);
			}
		}
		for (auto half = 1; half != _size; half *= 2) {
			const auto step = _size / (half * 2);
			for (auto from = 0; from != _size; from += half * 2) {
				for (auto i = 0; i != half; ++i) {
					const auto w = _turn[i * step];
					auto &a = x[from + i];
					auto &b = x[from + i + half];
					const auto t = Complex(
						b.real() * w.real() - b.imag() * w.imag(),
						b.real() * w.imag() + b.imag() * w.real());
					b = a - t;
					a += t;
				}
			}
		}
	}

private:
	const int _size;
	std::vector<Complex> _turn;
	std::vector<int> _place;

};

[[nodiscard]] float Mel(float hz) {
	return 1127.01048f * std::log(1.f + hz / 700.f);
}
[[nodiscard]] float Hz(float mel) {
	return 700.f * (std::exp(mel / 1127.01048f) - 1.f);
}
[[nodiscard]] float Limit(float value, float from, float till) {
	return std::min(std::max(value, from), till);
}
[[nodiscard]] float Mix(float a, float b, float part) {
	return a + (b - a) * part;
}
[[nodiscard]] float Db(float db) { // to a logarithm of power
	return db * .2302585f;
}
[[nodiscard]] float Step(float x) { // 0 .. 1, softly
	x = Limit(x, 0.f, 1.f);
	return x * x * (3.f - 2.f * x);
}

// A value that wanders between random points, one in 0.15 - 0.4 seconds.
class Wander final {
public:
	explicit Wander(float reach) : _reach(reach) {
	}
	float next(Random &random, float seconds) {
		_left -= seconds;
		if (_left <= 0.f) {
			_from = _till;
			_till = random.flat() * _reach;
			_whole = _left = 2.6f + .9f * random.flat(); // a third of a second was heard as a yo-yo
		}
		return Mix(_from, _till, Step(1.f - _left / _whole));
	}

private:
	const float _reach;
	float _from = 0.f;
	float _till = 0.f;
	float _left = 0.f;
	float _whole = 1.f;

};

struct Pitch {
	float hz = 0.f;
	float noise = 1.f; // 0: a clear tone
	float loud = -100.f; // dB
};

struct Frame {
	float hz = 100.f; // of the new voice
	float voiced = 0.f;
	std::array<float, kParts> air = {}; // 0: a clear tone there, 1: only noise
	std::vector<Complex> first; // logarithm of the filter that makes this sound, for every step of the spectrum
	std::vector<Complex> second;
};

struct Layer {
	double at = 0.;
	bool odd = false;
	float factor = 1.f;
	float gain = 1.f;
	bool second = false;
	bool whisper = false;
};

} // namespace

struct VoiceChanger::Private {
	Private(Voice voice, int rate)
	: kind(kKinds[std::min(std::max(int(voice), 1), kVoices - 1)])
	, rate(rate)
	, hop(rate / 200)
	, thin(std::max((rate + 3000) / 6000, 1))
	, thinRate(float(rate) / thin)
	, look(rate > 24000 ? 2048 : 1024)
	, speak(look.size()) // long enough for the sound to fade away
	, reach(look.size() / 2 + thin * 8 + 8)
	, early(rate / 1500 + 16)
	, pitchDrift(.08f / 12.f) // more than that sounds as if it swam
	, sizeDrift(.006f)
	, knotDrift({ Wander(.008f), Wander(.008f), Wander(.008f), Wander(.008f) }) {
		const auto taps = thin * 16 + 1;
		soft.resize(taps);
		auto sum = 0.f;
		for (auto i = 0; i != taps; ++i) {
			const auto x = float(i - taps / 2);
			const auto cut = 1000.f / rate;
			const auto sinc = x ? std::sin(2.f * kPi * cut * x) / (kPi * x) : (2.f * cut);
			soft[i] = sinc * (.5f + .5f * std::cos(2.f * kPi * x / (taps + 1)));
			sum += soft[i];
		}
		for (auto &value : soft) {
			value /= sum;
		}
		const auto top = Mel(kTop);
		for (auto i = 0; i != kBands; ++i) {
			bandAt[i] = Hz(top * (i + .5f) / kBands);
			for (auto j = 0; j != kShape; ++j) {
				toShape[j][i] = std::cos(kPi * j * (i + .5f) / kBands) * (j ? 2.f : 1.f) / kBands;
			}
		}
		for (auto i = 0; i != kGrid; ++i) {
			for (auto j = 0; j != kShape; ++j) {
				fromShape[i][j] = std::cos(kPi * j * i / (kGrid - 1));
			}
		}
		for (auto j = 0; j != kShape; ++j) {
			meanSum[j] = (j < kKnown) ? kNeutral[j] * meanCount : 0.f;
			spreadSum[j] = (j < kKnown) ? kNeutralSpread[j] * kNeutralSpread[j] * meanCount : 0.f;
			// Every recording gets a colour of its own, so two of them cannot be compared.
			colour[j] = j ? Limit(random.bell(), -2.f, 2.f) * (j < 3 ? .20f : j < 12 ? .11f : j < kKnown ? .03f : 0.f) : 0.f;
			lively[j] = std::exp(.05f * Limit(random.bell(), -2.f, 2.f));
		}
		sizeOwn = std::exp(.02f * Limit(random.bell(), -2.f, 2.f));
		melodyOwn = 1.f + .12f * random.flat();
		layers.push_back(Layer());
		if (kind.second > 0.f) {
			auto more = Layer();
			more.factor = kind.secondPitch;
			more.gain = kind.second;
			more.second = true;
			layers.push_back(more);
		}
		if (kind.whisper > 0.f) {
			auto more = Layer();
			more.gain = kind.whisper;
			more.second = more.whisper = true;
			layers.push_back(more);
		}
		if (kind.hall > 0.f) {
			for (const auto ms : { 31.7f, 43.1f, 53.9f, 67.3f }) {
				hall.push_back(std::vector<float>(size_t(ms * rate / 1000.f), 0.f));
				hallAt.push_back(0);
				hallSoft.push_back(0.f);
			}
		}
		work.resize(look.size());
		sound.resize(speak.size());
		noise.resize(speak.size());
		log.resize(speak.size() / 2 + 1);
	}

	const Kind kind;
	const int rate;
	const int hop;
	const int thin;
	const float thinRate;
	const Fourier look;
	const Fourier speak;
	const int reach; // so many samples after a frame are needed for it
	const int early; // a stroke begins softly so many samples before its place

	Random random;
	float sizeOwn = 1.f;
	float melodyOwn = 1.f;
	Wander pitchDrift;
	Wander sizeDrift;
	std::array<Wander, kKnots> knotDrift;

	std::vector<float> soft;
	std::array<float, kBands> bandAt = {};
	float toShape[kShape][kBands] = {};
	float fromShape[kGrid][kShape] = {};

	// What came in.
	std::vector<float> in;
	int64_t inFrom = 0;
	int64_t inTill = 0;
	int64_t given = 0; // without the silence that is added at the end
	float dcIn = 0.f;
	float dcOut = 0.f;
	bool finished = false;

	// What is known about it.
	std::vector<Pitch> pitches;
	int64_t pitchFrom = 0; // number of the first one that is kept
	int64_t shaped = 0; // so many frames are ready
	float lastHz = 0.f;
	float floor = -55.f;
	float pitchSum = 0.f;
	float pitchCount = 0.f;
	float pitchSpread = kNeutralMelody * kNeutralMelody * 60.f;
	std::array<float, kShape> meanSum = {};
	std::array<float, kShape> spreadSum = {};
	std::array<float, kShape> colour = {};
	std::array<float, kShape> lively = {};
	float meanCount = 160.f; // 0.8 seconds of the neutral shape
	float holdHz = 0.f;
	Frame before;
	Frame after;

	// What goes out.
	std::vector<Layer> layers;
	std::vector<float> out;
	int64_t outFrom = 0;
	int64_t outDone = 0; // everything before it is final
	int64_t outTaken = 0;
	std::vector<int16_t> result;
	size_t resultAt = 0;
	std::vector<std::vector<float>> hall;
	std::vector<size_t> hallAt;
	std::vector<float> hallSoft; // the walls swallow the high tones

	template <typename What>
	void eachOfCharacter(What &&what) {
		what(sizeOwn);
		what(melodyOwn);
		what(floor);
		what(pitchSum);
		what(pitchCount);
		what(pitchSpread);
		what(meanCount);
		for (auto j = 0; j != kShape; ++j) {
			what(meanSum[j]);
			what(spreadSum[j]);
			what(colour[j]);
			what(lively[j]);
		}
	}

	std::vector<Complex> work;
	std::vector<Complex> sound;
	std::vector<Complex> noise;
	std::vector<float> log;
	std::vector<float> sums;

	// The sound of the room: how loud every band is when nobody speaks.
	std::array<float, kBands> room = {};
	std::array<float, kBands> roomSoft = {};
	int roomFrames = 0;

	[[nodiscard]] float at(int64_t i) const {
		return (i >= inFrom && i < inTill) ? in[size_t(i - inFrom)] : 0.f;
	}

	void add(const int16_t *samples, size_t count) {
		in.reserve(in.size() + count);
		for (size_t i = 0; i != count; ++i) {
			const auto x = samples ? samples[i] / 32768.f : 0.f;
			dcOut = x - dcIn + dcOut * (1.f - 2.f * kPi * 45.f / rate); // without the rumble
			dcIn = x;
			in.push_back(dcOut);
		}
		inTill += int64_t(count);
		go();
	}

	void go() {
		while ((pitchFrom + int64_t(pitches.size())) * hop + reach <= inTill) {
			pitches.push_back(listen((pitchFrom + int64_t(pitches.size())) * hop));
			// The neighbours on both sides decide together.
			if (pitchFrom + int64_t(pitches.size()) > shaped + 3) {
				before = std::move(after);
				after = shape(shaped);
				if (shaped++) {
					say((shaped - 2) * hop);
				}
			}
			if (pitches.size() > 64) {
				pitches.erase(pitches.begin(), pitches.begin() + 32);
				pitchFrom += 32;
			}
		}
		const auto keep = std::max<int64_t>(shaped * hop - reach * 2, inFrom);
		if (keep - inFrom > rate / 4) {
			in.erase(in.begin(), in.begin() + ptrdiff_t(keep - inFrom));
			inFrom = keep;
		}
	}

	[[nodiscard]] Pitch listen(int64_t center) {
		constexpr auto kWindow = 160;
		const auto low = int(thinRate / 600.f);
		const auto high = int(thinRate / 55.f);
		auto x = std::array<float, 512>();
		const auto length = kWindow + high + 2;
		auto power = 0.f;
		for (auto i = 0; i != length; ++i) {
			const auto from = center + int64_t(i - length / 2) * thin - int64_t(soft.size() / 2);
			auto sum = 0.f;
			if (from >= inFrom && from + int64_t(soft.size()) <= inTill) {
				const auto data = in.data() + (from - inFrom);
				for (size_t j = 0; j != soft.size(); ++j) {
					sum += data[j] * soft[j];
				}
			} else {
				for (size_t j = 0; j != soft.size(); ++j) {
					sum += at(from + int64_t(j)) * soft[j];
				}
			}
			x[i] = sum;
		}
		for (auto i = -hop; i != hop; ++i) {
			const auto value = at(center + i);
			power += value * value;
		}
		auto result = Pitch();
		result.loud = 10.f * std::log10(power / (hop * 2) + 1e-10f);

		auto d = std::array<float, 256>();
		auto running = 0.f;
		for (auto lag = 1; lag <= high; ++lag) {
			const auto from = (high - lag) / 2;
			auto sum = 0.f;
			for (auto i = from; i != from + kWindow; ++i) {
				const auto delta = x[i] - x[i + lag];
				sum += delta * delta;
			}
			running += sum;
			d[lag] = (running > 0.f) ? (sum * lag / running) : 1.f;
		}
		const auto dip = [&](int lag) {
			return d[lag] <= d[lag - 1] && d[lag] <= d[std::min(lag + 1, high)];
		};
		auto best = low;
		for (auto lag = low; lag != high; ++lag) {
			if (d[lag] < .16f && dip(lag)) {
				best = lag;
				break;
			} else if (d[lag] < d[best]) {
				best = lag;
			}
		}
		if (lastHz > 0.f && std::abs(std::log2(thinRate / best / lastHz)) > .6f) {
			// Rather stay near the last one than jump an octave.
			const auto expected = thinRate / lastHz;
			auto near = 0;
			for (auto lag = std::max(int(expected * .8f), low); lag < std::min(int(expected * 1.25f) + 1, high); ++lag) {
				if (dip(lag) && (!near || d[lag] < d[near])) {
					near = lag;
				}
			}
			if (near && d[near] < d[best] + .12f) {
				best = near;
			}
		}
		const auto a = d[best - 1], b = d[best], c = d[best + 1];
		const auto bend = a - 2.f * b + c;
		const auto exact = best + ((bend > 1e-9f) ? Limit(.5f * (a - c) / bend, -.5f, .5f) : 0.f);
		result.hz = thinRate / exact;
		result.noise = b;
		if (b < .2f) {
			lastHz = result.hz;
		}
		return result;
	}

	// The spectrum: smoothed so much that the own pitch isn't seen any more, then only a few numbers of it.
	[[nodiscard]] std::array<float, kShape> rough(int64_t center, float spacing) {
		const auto half = std::min(int(1.5f * rate / spacing), look.size() / 2 - 1);
		auto window = 0.f;
		std::fill(work.begin(), work.end(), Complex());
		for (auto i = -half; i <= half; ++i) {
			const auto w = .5f + .5f * std::cos(kPi * i / (half + 1));
			work[size_t(i + half)] = at(center + i) * w;
			window += w * w;
		}
		look.forward(work);
		const auto bins = look.size() / 2 + 1;
		const auto bin = float(rate) / look.size();
		sums.assign(size_t(bins) + 1, 0.f);
		for (auto i = 0; i != bins; ++i) {
			sums[i + 1] = sums[i] + std::norm(work[i]) / window;
		}
		withoutRoom(spacing);

		auto bands = std::array<float, kBands>();
		for (auto i = 0; i != kBands; ++i) {
			const auto space = (i ? bandAt[i] - bandAt[i - 1] : bandAt[1] - bandAt[0]);
			const auto wide = std::max(spacing, space) * .5f;
			const auto middle = std::min(bandAt[i], rate * .5f - wide);
			bands[i] = std::log((until(middle + wide) - until(middle - wide)) / (2.f * wide / bin) + 1e-10f);
		}
		auto shape = std::array<float, kShape>();
		for (auto j = 0; j != kShape; ++j) {
			for (auto i = 0; i != kBands; ++i) {
				shape[j] += toShape[j][i] * bands[i];
			}
		}
		return shape;
	}
	// The fan, the street and the hiss of the microphone go away before the speech is looked at: spoken anew they were
	// a second voice that muttered over the words.
	void withoutRoom(float spacing) {
		const auto bins = look.size() / 2 + 1;
		const auto bin = float(rate) / look.size();
		auto gain = std::array<float, kBands>();
		const auto begun = roomFrames++;
		for (auto i = 0; i != kBands; ++i) {
			const auto space = (i ? bandAt[i] - bandAt[i - 1] : bandAt[1] - bandAt[0]);
			const auto wide = std::max(spacing, space * 1.5f) * .5f;
			const auto middle = std::min(bandAt[i], rate * .5f - wide);
			const auto power = (until(middle + wide) - until(middle - wide)) / (2.f * wide / bin) + 1e-12f;
			roomSoft[i] = begun ? Mix(roomSoft[i], power, .12f) : power;
			// It follows down at once and up slowly, so words don't count as the room.
			room[i] = (!begun || roomSoft[i] < room[i]) ? roomSoft[i] : (room[i] * kRoomRise);
			const auto noisy = kRoomOver * room[i];
			gain[i] = Limit(1.f - noisy / power, (begun < 40) ? .25f : kRoomLeast, 1.f);
		}
		auto was = 0.f;
		auto sum = 0.f;
		auto band = 0;
		for (auto i = 0; i != bins; ++i) {
			const auto hz = i * bin;
			while (band < kBands - 2 && bandAt[band + 1] < hz) {
				++band;
			}
			const auto part = Limit((hz - bandAt[band]) / (bandAt[band + 1] - bandAt[band]), 0.f, 1.f);
			const auto now = sums[i + 1];
			const auto left = Mix(gain[band], gain[band + 1], part);
			work[i] *= std::sqrt(left);
			sum += (now - was) * left;
			was = now;
			sums[i + 1] = sum;
		}
	}

	// How much of each part of the spectrum repeats with every step of the voice.
	[[nodiscard]] std::array<float, kParts> airs(float hz) const {
		constexpr float kFrom[kParts + 1] = { 80.f, 1000.f, 2000.f, 3400.f, 5200.f, 8000.f, 12000.f };
		constexpr auto kSame = .471f; // a clear tone seen through a window of three steps
		const auto bin = float(rate) / look.size();
		auto result = std::array<float, kParts>();
		for (auto part = 0; part != kParts; ++part) {
			auto same = 0.f;
			auto all = 1e-12f;
			const auto till = std::min(int(kFrom[part + 1] / bin), look.size() / 2);
			for (auto i = int(kFrom[part] / bin); i < till; ++i) {
				const auto power = std::norm(work[i]);
				same += power * std::cos(2.f * kPi * i * bin / hz);
				all += power;
			}
			result[part] = 1.f - Limit(same / all / kSame, 0.f, 1.f);
		}
		return result;
	}

	[[nodiscard]] float until(float hz) const { // power from zero to there, of the last spectrum
		const auto bins = look.size() / 2 + 1;
		const auto bin = float(rate) / look.size();
		const auto x = Limit(std::abs(hz) / bin + .5f, 0.f, float(bins) - .001f);
		const auto i = int(x);
		const auto value = Mix(sums[i], sums[i + 1], x - i) - sums[1] * .5f;
		return (hz < 0.f) ? -value : value;
	}

	[[nodiscard]] Frame shape(int64_t index) {
		const auto seconds = float(hop) / rate;
		const auto &own = pitches[size_t(index - pitchFrom)];

		floor = std::min(floor + 3.f * seconds, std::max(own.loud, -90.f));
		const auto over = own.loud - floor;

		auto votes = 0;
		auto near = std::array<float, 7>();
		auto count = 0;
		for (auto i = -3; i <= 3; ++i) {
			const auto at = index + i;
			if (at < pitchFrom || at >= pitchFrom + int64_t(pitches.size())) {
				continue;
			}
			const auto &pitch = pitches[size_t(at - pitchFrom)];
			if (pitch.noise < .32f && pitch.loud > floor + 5.f) {
				votes += (i >= -1 && i <= 1) ? 1 : 0;
				near[count++] = std::log2(pitch.hz);
			}
		}
		const auto voiced = (votes >= 2);
		auto tone = 0.f;
		if (count) {
			std::sort(near.begin(), near.begin() + count);
			tone = near[count / 2];
		}

		auto result = Frame();
		result.voiced = voiced ? 1.f : 0.f;

		// The melody goes around the pitch of the new voice, the own pitch is only a point to measure from.
		if (voiced) {
			pitchSum += tone;
			pitchCount += 1.f;
			const auto off = Limit(tone - pitchSum / pitchCount, -1.f, 1.f);
			pitchSpread += off * off;
			const auto range = std::sqrt(pitchSpread / (pitchCount + 60.f));
			const auto away = off * Limit(kNeutralMelody / range, .5f, 1.8f);
			const auto hz = kind.pitch * std::exp2(away * kind.melody * melodyOwn);
			holdHz = (holdHz > 0.f) ? Mix(holdHz, hz, .45f) : hz;
		}
		result.hz = ((holdHz > 0.f) ? holdHz : kind.pitch) * std::exp2(pitchDrift.next(random, seconds));

		const auto spacing = voiced ? std::max(std::exp2(tone), 70.f) : 220.f;
		auto shape = rough(index * hop, spacing);
		if (over > 14.f) { // speech
			for (auto j = 0; j != kShape; ++j) {
				meanSum[j] += shape[j];
				const auto off = shape[j] - meanSum[j] / (meanCount + 1.f);
				spreadSum[j] += off * off;
			}
			meanCount += 1.f;
		}
		for (auto j = 1; j != kShape; ++j) {
			const auto off = (shape[j] - meanSum[j] / meanCount) * lively[j];
			const auto spread = std::sqrt(spreadSum[j] / meanCount);
			shape[j] = colour[j] + ((j < kKnown)
				? (kNeutral[j] + off * Limit(kNeutralSpread[j] / spread, .75f, 1.3f))
				: off) * ((j > 2) ? kind.crisp : 1.f);
		}
		auto grid = std::array<float, kGrid>();
		for (auto i = 0; i != kGrid; ++i) {
			for (auto j = 0; j != kShape; ++j) {
				grid[i] += fromShape[i][j] * shape[j];
			}
		}

		if (voiced) {
			result.air = airs(std::exp2(tone));
			for (auto &value : result.air) {
				value = Step((value - kAirFrom) / (1.f - kAirFrom));
			}
		} else {
			result.air.fill(1.f);
		}

		const auto wasSize = pitchCount ? Limit(std::pow(std::exp2(pitchSum / pitchCount) / 160.f, .28f), .88f, 1.17f) : 1.f;
		const auto size = kind.size * sizeOwn / wasSize * std::exp(sizeDrift.next(random, seconds));
		auto knots = std::array<float, kKnots>();
		for (auto i = 0; i != kKnots; ++i) {
			knots[i] = knotDrift[i].next(random, seconds);
		}
		const auto wasPower = until(kTop) - until(60.f);
		result.first = move(grid, size, knots, wasPower);
		if (kind.second > 0.f) {
			result.second = move(grid, size * kind.secondSize, knots, wasPower, kind.secondPitch < 1.f);
		}
		return result;
	}

	[[nodiscard]] std::vector<Complex> move(
			const std::array<float, kGrid> &grid,
			float size,
			const std::array<float, kKnots> &knots,
			float wasPower,
			bool growl = false) {
		const auto bins = speak.size() / 2 + 1;
		const auto bin = float(rate) / speak.size();
		const auto top = Mel(kTop);
		auto &result = log;
		auto power = 0.f;
		for (auto i = 0; i != bins; ++i) {
			const auto hz = i * bin;
			auto shift = knots[0];
			if (hz >= kKnotAt[kKnots - 1]) {
				shift = knots[kKnots - 1];
			} else {
				for (auto k = 1; k != kKnots; ++k) {
					if (hz < kKnotAt[k]) {
						shift = (hz <= kKnotAt[k - 1])
							? knots[k - 1]
							: Mix(knots[k - 1], knots[k], (hz - kKnotAt[k - 1]) / (kKnotAt[k] - kKnotAt[k - 1]));
						break;
					}
				}
			}
			const auto from = hz / size * std::exp(shift);
			const auto x = Limit(Mel(from) / top * (kGrid - 1), 0.f, kGrid - 1.001f);
			const auto k = int(x);
			auto value = Mix(grid[k], grid[k + 1], x - k);
			if (from > kTop) {
				value -= Db(24.f) * (from / kTop - 1.f) * 4.f;
			}
			if (hz > 1000.f) {
				value += Db(kind.tilt) * std::log2(hz / 1000.f);
			}
			if (hz > 700.f) {
				const auto away = std::log2(hz / 3000.f) / .7f;
				value += Db(kind.presence) * std::exp(-away * away);
			}
			value += Db(kind.low) * (1.f - Step((hz - 200.f) / 250.f));
			value -= Db(30.f) * (1.f - Step(hz / 60.f));
			result[i] = value;
			power += std::exp(value);
		}
		if (growl) { // it lies under the words and not over them
			for (auto i = 0; i != bins; ++i) {
				const auto hz = i * bin;
				if (hz > 350.f) {
					result[i] -= Db(14.f) * std::log2(hz / 350.f);
				}
			}
		}
		// As loud as it was.
		const auto same = std::log((wasPower / look.size() + 1e-12f) / (power / speak.size() + 1e-12f));
		const auto change = Limit(same, -4.f, 4.f) + Db(kind.gain);

		// The filter answers as early as it can.
		const auto whole = speak.size();
		for (auto i = 0; i != bins; ++i) {
			sound[size_t(i)] = (result[size_t(i)] + change) * .5f;
			if (i && i != whole / 2) {
				sound[size_t(whole - i)] = sound[size_t(i)];
			}
		}
		speak.forward(sound);
		for (auto i = 0; i != whole; ++i) {
			const auto weight = (!i || i == whole / 2) ? 1.f : (i < whole / 2) ? 2.f : 0.f;
			sound[size_t(i)] = sound[size_t(i)].real() * weight / float(whole);
		}
		speak.forward(sound);
		return std::vector<Complex>(sound.begin(), sound.begin() + bins);
	}

	// The time between two frames.
	void say(int64_t from) {
		const auto till = from + hop;
		const auto tail = speak.size() + hop + rate / 40;
		if (outFrom + int64_t(out.size()) < till + tail) {
			out.resize(size_t(till + tail - outFrom), 0.f);
		}
		for (auto &layer : layers) {
			while (layer.at < double(till)) {
				const auto part = Limit(float((layer.at - double(from)) / hop), 0.f, 1.f);
				const auto voiced = layer.whisper ? 0.f : Mix(before.voiced, after.voiced, part);
				if (voiced <= .02f) {
					step(layer, part, 0.f, float(hop));
					layer.at += hop;
				} else {
					const auto hz = (before.voiced <= 0.f)
						? after.hz
						: (after.voiced <= 0.f)
						? before.hz
						: Mix(before.hz, after.hz, part);
					const auto uneven = 1.f + kind.jitter * Limit(random.bell(), -2.5f, 2.5f);
					const auto length = rate / (hz * layer.factor) * uneven;
					step(layer, part, voiced, length);
					layer.at += length;
				}
			}
		}
		outDone = std::max(till - early, outDone);
		give();
	}

	// One stroke of the voice with the breath until the next one.
	void step(Layer &layer, float part, float voiced, float length) {
		const auto &a = layer.second ? before.second : before.first;
		const auto &b = layer.second ? after.second : after.first;
		if (a.empty() || b.empty()) {
			return;
		}
		const auto size = speak.size();
		const auto bins = size / 2 + 1;
		const auto bin = float(rate) / size;
		auto air = std::array<float, kParts>();
		for (auto i = 0; i != kParts; ++i) {
			air[i] = Mix((before.voiced > 0.f) ? before.air[i] : after.air[i], (after.voiced > 0.f) ? after.air[i] : before.air[i], part);
		}
		auto place = 0; // in the parts

		// The breath: noise of this length.
		std::fill(noise.begin(), noise.end(), Complex());
		const auto start = std::floor(layer.at);
		const auto shift = float(layer.at - start);
		const auto samples = std::min(int(std::floor(layer.at + length) - start), size / 2);
		for (auto i = 0; i != samples; ++i) {
			noise[size_t(early + i)] = random.bell();
		}
		speak.forward(noise);

		auto strength = std::sqrt(length) * layer.gain;
		if (voiced > 0.f) {
			strength *= 1.f + kind.shimmer * Limit(random.bell(), -2.5f, 2.5f);
			strength *= layer.odd ? (1.f - kind.half) : (1.f + kind.half * .6f);
			layer.odd = !layer.odd;
		}
		const auto spread = random.flat() * .0004f * rate; // the high part comes a little earlier or later, so it doesn't buzz
		for (auto i = 0; i != bins; ++i) {
			const auto hz = i * bin;
			const auto from = hz / kind.size;
			while (place < kParts - 2 && kPartAt[place + 1] < from) {
				++place;
			}
			const auto own = Mix(air[place], air[place + 1], Limit((from - kPartAt[place]) / (kPartAt[place + 1] - kPartAt[place]), 0.f, 1.f));
			const auto breath = Limit(own + kind.breath * Step(hz / 2500.f) * (1.f - own) + .01f, 0.f, .98f);
			const auto tone = std::sqrt(voiced * (1.f - breath));
			const auto hiss = std::sqrt(1.f - voiced * (1.f - breath)) * layer.gain;
			const auto delay = early + shift + spread * Step((hz - 1500.f) / 3000.f);
			const auto angle = -2.f * kPi * i * delay / size;
			sound[i] = std::exp(a[i] + (b[i] - a[i]) * part) * (std::polar(tone * strength, angle) + noise[i] * hiss);
		}
		sound[0] = sound[0].real();
		sound[size / 2] = sound[size / 2].real();
		for (auto i = 1; i != size / 2; ++i) {
			sound[size - i] = std::conj(sound[i]);
		}
		for (auto &value : sound) { // back into time
			value = std::conj(value);
		}
		speak.forward(sound);
		const auto first = int64_t(start) - early - outFrom;
		const auto fade = size / 8;
		for (auto i = 0; i != size; ++i) {
			const auto to = first + i;
			if (to >= 0 && to < int64_t(out.size())) {
				const auto end = (i < 8) ? (i / 8.f) : (i > size - fade) ? float(size - i) / fade : 1.f;
				out[size_t(to)] += sound[i].real() / size * end;
			}
		}
	}

	void give() {
		const auto count = size_t(outDone - outFrom);
		for (size_t i = 0; i != count; ++i) {
			auto value = out[i];
			if (kind.drive > 0.f) {
				const auto push = 1.f + kind.drive * 5.f;
				value = Mix(value, std::tanh(value * push) / std::sqrt(push), .5f + kind.drive * .25f);
			}
			if (!hall.empty()) {
				auto sum = 0.f;
				for (size_t j = 0; j != hall.size(); ++j) {
					auto &line = hall[j];
					auto &at = hallAt[j];
					const auto old = line[at];
					hallSoft[j] += (old - hallSoft[j]) * .35f;
					line[at] = value + hallSoft[j] * .68f;
					at = (at + 1) % line.size();
					sum += old;
				}
				value += sum * .25f * kind.hall;
			}
			const auto loud = std::abs(value);
			if (loud > .7f) { // never harsher than the recording can hold
				value = std::copysign(.7f + .28f * std::tanh((loud - .7f) / .28f), value);
			}
			if (outTaken < given || !finished) {
				result.push_back(int16_t(std::lrint(Limit(value, -1.f, 1.f) * 32767.f)));
				++outTaken;
			}
		}
		out.erase(out.begin(), out.begin() + ptrdiff_t(count));
		outFrom = outDone;
	}
};

VoiceChanger::VoiceChanger(Voice voice, int rate, const std::vector<float> &character)
: _private(std::make_unique<Private>(voice, std::min(std::max(rate, 16000), 48000))) {
	auto count = size_t(0);
	_private->eachOfCharacter([&](float &) { ++count; });
	if (character.size() == count) {
		auto from = character.begin();
		_private->eachOfCharacter([&](float &value) { value = *from++; });
	}
}

std::vector<float> VoiceChanger::character() const {
	auto result = std::vector<float>();
	_private->eachOfCharacter([&](float &value) { result.push_back(value); });
	return result;
}

VoiceChanger::~VoiceChanger() = default;

void VoiceChanger::push(const int16_t *samples, size_t count) {
	if (_private->finished) {
		return;
	}
	constexpr auto kPart = size_t(960);
	for (size_t i = 0; i < count; i += kPart) {
		const auto part = std::min(kPart, count - i);
		_private->given += int64_t(part);
		_private->add(samples + i, part);
	}
}

void VoiceChanger::finish() {
	if (_private->finished) {
		return;
	}
	_private->finished = true;
	while (_private->outTaken < _private->given) {
		_private->add(nullptr, 960);
	}
}

size_t VoiceChanger::ready() const {
	return _private->result.size() - _private->resultAt;
}

size_t VoiceChanger::pull(int16_t *to, size_t count) {
	auto &from = _private->result;
	auto &at = _private->resultAt;
	count = std::min(count, from.size() - at);
	std::copy_n(from.begin() + ptrdiff_t(at), count, to);
	at += count;
	if (at == from.size()) {
		from.clear();
		at = 0;
	} else if (at > 48000) {
		from.erase(from.begin(), from.begin() + ptrdiff_t(at));
		at = 0;
	}
	return count;
}

} // namespace lux
