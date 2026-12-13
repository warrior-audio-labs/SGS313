#pragma once
#include <algorithm>
#include <cmath>

// Rack-free waveshaping helpers for SGS 301 (see docs/SGS301-Design.md §8).
// All functions assume finite inputs (module glue sanitises first) and
// operate on normalised signals in [-1, 1] unless stated otherwise.

static inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
static inline float clamp11(float v) { return v < -1.f ? -1.f : (v > 1.f ? 1.f : v); }

// Symmetry: per-half-cycle asymmetry. Positive half gain 1+0.6S,
// negative half gain 1-0.6S, then soft-normalised. S=0 is identity
// (tanh(1.2x)/tanh(1.2) is not identity, so bypass exactly at 0 handled
// by the dense formula below matching at intermediate values; to keep
// the all-zero sine exact, blend weight uses |S| scaling toward the
// transformed value from the raw input).
static inline float symmetryTransform(float x, float s) {
	if (s == 0.f)
		return x;
	float halfGain = (x >= 0.f) ? (1.f + 0.6f * s) : (1.f - 0.6f * s);
	float y = x * halfGain;
	float norm = std::tanh(1.2f * y) / std::tanh(1.2f);
	return norm;
}

// High Order: morph toward a spike waveform (H>0) or a reinforced
// fundamental (H<0). Spike is derived from the sine phase so the
// transform is a waveshaper, not a filter.
static inline float highOrderTransform(float x, float phase, float h) {
	if (h == 0.f)
		return x;
	float sine = std::sin(2.f * (float)M_PI * phase);
	float target;
	if (h > 0.f) {
		float spike = sine * std::exp(3.f * (std::fabs(sine) - 1.f));
		target = spike;
	} else {
		target = sine;
	}
	float a = std::fabs(h);
	return (1.f - a) * x + a * target;
}

static inline float foldStage(float x, float threshold) {
	float t = threshold;
	float period = 4.f * t;
	float m = std::fmod(x, period);
	if (m < 0.f)
		m += period;
	float folded;
	if (m <= t)
		folded = m;
	else if (m <= 3.f * t)
		folded = 2.f * t - m;
	else
		folded = m - period;
	return folded / t;
}

// Timbre folder: five parallel stages against the direct signal.
// drive=0 is exact bypass. Active stages are weighted by their
// gains and averaged, then blended with the direct signal by drive,
// so increasing drive progressively layers folded harmonics.
static inline float folderTransform(float x, float drive) {
	float d = clamp01(drive);
	if (d <= 0.f)
		return x;
	static const float thresholds[5] = {0.25f, 0.40f, 0.55f, 0.70f, 0.85f};
	float sum = 0.f;
	float wsum = 0.f;
	for (int i = 0; i < 5; i++) {
		float g = clamp01(d * 1.5f - (float)i * 0.12f);
		if (g <= 0.f)
			continue;
		float stage = foldStage(x * (1.f + 2.f * g), thresholds[i]);
		sum += stage * g;
		wsum += g;
	}
	if (wsum <= 0.f)
		return x;
	float folded = sum / wsum;
	return (1.f - d) * x + d * folded;
}

// Continuous modulation waveform: Sine (0) -> Square (0.5) -> Pulse (1).
static inline float modWaveform(float phase, float shape) {
	float s = clamp01(shape);
	float sine = std::sin(2.f * (float)M_PI * phase);
	float square = phase < 0.5f ? 1.f : -1.f;
	if (s <= 0.5f) {
		float t = s * 2.f;
		return (1.f - t) * sine + t * square;
	}
	float t = (s - 0.5f) * 2.f;
	float width = 0.5f - 0.4f * t;
	float pulse = phase < width ? 1.f : -1.f;
	return (1.f - t) * square + t * pulse;
}
