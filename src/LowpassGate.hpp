#pragma once
#include <cmath>

// Rack-free lowpass gate channel for SGS 310 (and reuse pattern for
// SGS 313). One instance models one channel: a single smoothed
// control level (the vactrol model) drives both a VCA gain and a
// one-pole lowpass cutoff. Modes select which path(s) the smoothed
// control drives. All inputs are assumed sanitised by the caller;
// non-finite values are treated as 0 here as a safety net.

static inline float softLimitMix(float x) {
	if (!std::isfinite(x))
		return 0.f;
	float ax = std::fabs(x);
	if (ax <= 8.f)
		return x;
	float y = 8.f + 2.f * std::tanh((ax - 8.f) / 2.f);
	return x < 0.f ? -y : y;
}

struct LowpassGateChannel {
	enum Mode { MODE_VCA = 0, MODE_LOWPASS = 1, MODE_COMBINED = 2 };

	float smooth = 0.f;   // smoothed control level 0..1
	float lpState = 0.f;  // one-pole lowpass state

	void reset() {
		smooth = 0.f;
		lpState = 0.f;
	}

	// controlTarget is the clamped 0..1 control sum (offset + CVs).
	// attackTau/releaseTau are the vactrol one-pole time constants.
	float process(float dt, float input, float controlTarget, int mode, float attackTau, float releaseTau) {
		if (!std::isfinite(dt) || dt < 0.f)
			dt = 0.f;
		if (!std::isfinite(input))
			input = 0.f;
		float target = std::isfinite(controlTarget) ? controlTarget : 0.f;
		target = target < 0.f ? 0.f : (target > 1.f ? 1.f : target);
		if (!(attackTau > 0.f))
			attackTau = 0.015f;
		if (!(releaseTau > 0.f))
			releaseTau = 0.25f;

		float tau = (target >= smooth) ? attackTau : releaseTau;
		float coeff = 1.f - std::exp(-dt / tau);
		smooth += coeff * (target - smooth);
		if (smooth < 0.f)
			smooth = 0.f;
		if (smooth > 1.f)
			smooth = 1.f;

		float gainDb = -120.f + 123.f * smooth;
		float gainAmp = std::pow(10.f, gainDb / 20.f);
		float cutoff = 100.f * std::pow(200.f, smooth); // 100 Hz .. 20 kHz
		float w = 2.f * (float)M_PI * cutoff;
		float lpCoeff = 1.f - std::exp(-w * dt);
		lpState += lpCoeff * (input - lpState);

		float out;
		if (mode == MODE_VCA) {
			lpState = input; // track input so leaving VCA mode never reveals a stale filter state
			out = input * gainAmp;
		} else if (mode == MODE_LOWPASS) {
			out = lpState;
		} else {
			out = lpState * gainAmp;
		}
		if (!std::isfinite(out))
			return 0.f;
		return out < -10.f ? -10.f : (out > 10.f ? 10.f : out);
	}
};
