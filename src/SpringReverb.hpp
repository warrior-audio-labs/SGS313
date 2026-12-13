#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

// Rack-free spring reverb engine for SGS 314 (design §6), shared
// verbatim (frozen copy) with SGS 313. Four parallel modulated
// delay lines with allpass dispersion and a tone lowpass inside
// the feedback loop; feedback is soft-limited with tanh so the
// network stays bounded at Dwell 100%.

struct SpringReverb {
	static constexpr int LINES = 4;
	float baseDelaysSec[LINES] = {0.0193f, 0.0237f, 0.0291f, 0.0349f};
	float lfoRates[LINES] = {0.13f, 0.17f, 0.23f, 0.29f};

	std::vector<float> bufs[LINES];
	float apState[LINES] = {0.f, 0.f, 0.f, 0.f};
	float toneState[LINES] = {0.f, 0.f, 0.f, 0.f};
	float lfoPhase[LINES] = {0.f, 0.f, 0.f, 0.f};
	int writePos = 0;
	float sampleRate = 48000.f;
	bool initialized = false;

	void init(float sr) {
		if (!std::isfinite(sr) || sr <= 0.f)
			sr = 48000.f;
		sampleRate = sr;
		int need = (int)std::ceil((0.0349f + 0.0004f + 0.002f) * sr) + 4;
		for (int i = 0; i < LINES; i++) {
			bufs[i].assign((size_t)need, 0.f);
		}
		reset();
		initialized = true;
	}

	void reset() {
		for (int i = 0; i < LINES; i++) {
			std::fill(bufs[i].begin(), bufs[i].end(), 0.f);
			apState[i] = 0.f;
			toneState[i] = 0.f;
			lfoPhase[i] = 0.f;
		}
		writePos = 0;
	}

	float readInterp(int line, float delaySamples) {
		int n = (int)bufs[line].size();
		if (n <= 0)
			return 0.f;
		float pos = (float)writePos - delaySamples;
		int i0 = (int)std::floor(pos);
		float frac = pos - (float)i0;
		int a = ((i0 % n) + n) % n;
		int b = (a + 1) % n;
		return bufs[line][a] * (1.f - frac) + bufs[line][b] * frac;
	}

	// dryIn is sanitised/clamped by the caller. Returns wet signal.
	float process(float dt, float dryIn, float dwell, float tone) {
		if (!initialized)
			init(48000.f);
		if (!std::isfinite(dt) || dt < 0.f)
			dt = 0.f;
		float input = std::isfinite(dryIn) ? dryIn : 0.f;
		input = input < -10.f ? -10.f : (input > 10.f ? 10.f : input);
		float dw = dwell < 0.f ? 0.f : (dwell > 1.f ? 1.f : dwell);
		float tn = tone < 0.f ? 0.f : (tone > 1.f ? 1.f : tone);
		float feedbackGain = dw * 0.92f;
		float toneHz = 200.f * std::pow(40.f, tn);
		float toneCoeff = 1.f - std::exp(-2.f * (float)M_PI * toneHz * dt);
		float wetSum = 0.f;
		for (int i = 0; i < LINES; i++) {
			float fb = std::tanh(toneState[i]) * feedbackGain;
			bufs[i][(size_t)writePos] = input * 0.25f + fb;
			lfoPhase[i] += lfoRates[i] * dt;
			lfoPhase[i] -= std::floor(lfoPhase[i]);
			float modSec = 0.0004f * std::sin(2.f * (float)M_PI * lfoPhase[i]);
			float delaySamples = (baseDelaysSec[i] + modSec) * sampleRate;
			float y = readInterp(i, delaySamples);
			// Allpass dispersion, a = 0.5 (normative form, design §6).
			float apOut = 0.5f * y + apState[i];
			apState[i] = y - 0.5f * apOut;
			toneState[i] += toneCoeff * (apOut - toneState[i]);
			wetSum += toneState[i];
		}
		writePos++;
		int n = (int)bufs[0].size();
		if (writePos >= n)
			writePos = 0;
		float wet = 10.f * std::tanh(wetSum / 10.f);
		if (!std::isfinite(wet))
			return 0.f;
		return wet < -10.f ? -10.f : (wet > 10.f ? 10.f : wet);
	}
};
