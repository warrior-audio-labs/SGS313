#include "plugin.hpp"
#include "EnvelopeTracker.hpp"
#include "LowpassGate.hpp"
#include "SpringReverb.hpp"
#include "Waveshaper.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <random>

static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float sanitizef(float v) { return std::isfinite(v) ? v : 0.f; }

static const char* NOTE_NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

static float polyblep(float t, float dt) {
	if (t < dt) {
		t /= dt;
		return t + t - t * t - 1.f;
	}
	if (t > 1.f - dt) {
		t = (t - 1.f) / dt;
		return t * t + t + t + 1.f;
	}
	return 0.f;
}

static float coreWaveform(float phase, int shape, float dt) {
	switch (shape) {
		case 0: return std::sin(2.f * (float)M_PI * phase);
		case 1: {
			float y = phase < 0.5f ? 1.f : -1.f;
			y += polyblep(phase, dt);
			y -= polyblep(std::fmod(phase + 0.5f, 1.f), dt);
			return clampf(y, -1.f, 1.f);
		}
		case 3: {
			float y = 2.f * phase - 1.f;
			y -= polyblep(phase, dt);
			return clampf(y, -1.f, 1.f);
		}
		default: return phase < 0.5f ? (4.f * phase - 1.f) : (3.f - 4.f * phase);
	}
}

struct SeqStage313 {
	float cvPos = 0.f;
	bool pulse = false;
};

struct SGS313 : Module {
	enum ParamId {
		C_FREQ, C_FINE, C_AUDIO_AMT, C_PITCH_ATTEN, C_WAVE, C_TIMBRE, C_TIMBRE_ATTEN,
		M_FREQ, M_FINE, M_RANGE, M_WAVE, M_AUDIO_AMT, M_PITCH_ATTEN, MOD_PITCH_SW, MOD_AMP_SW, MOD_INDEX_AMT, MOD_INDEX_ATTEN, SYNC_MODE,
		PULSER_DUR, PULSER_ATTEN, PULSER_SRC,
		ENV_ATK, ENV_ATK_ATTEN, ENV_DUR, ENV_DUR_ATTEN, ENV_DEC, ENV_DEC_ATTEN, ENV_MODE, ENV_SRC,
		SEQ_SEL, SEQ_CV, SEQ_PULSE, SEQ_CLOCK_SRC,
		RAND_CLOCK_SRC,
		GATE1_CV_SRC, GATE1_MODE, GATE1_OFFSET,
		GATE2_CV_SRC, GATE2_AUDIO_SRC, GATE2_MODE, GATE2_OFFSET,
		BAL_AMOUNT,
		FOL_GAIN, FOL_RELEASE,
		SPR_MIX, SPR_DWELL, SPR_TONE,
		PARAMS_LEN
	};
	enum InputId {
		C_PITCH_CV, C_AUDIO_FM, TIMBRE_CV,
		M_PITCH_CV, M_AUDIO_FM, INDEX_CV,
		PULSER_DUR_CV,
		ENV_ATK_CV, ENV_DUR_CV, ENV_DEC_CV,
		GATE1_AUDIO, GATE1_CV,
		GATE2_AUDIO, GATE2_CV,
		BAL_SIGNAL, BAL_MOD,
		FOL_AUDIO,
		SYNC_TRIG,
		SHARED_TRIG,
		INPUTS_LEN
	};
	enum OutputId {
		C_OUT, M_OUT,
		PULSER_OUT, PULSER_INV_OUT,
		ENV_OUT,
		SEQ_CV_OUT, SEQ_PULSE_OUT, SEQ_ADV_OUT,
		RAND_OUT1, RAND_OUT2, RAND_OUT3, RAND_OUT4,
		GATE1_OUT, GATE2_OUT,
		BAL_OUT,
		FOL_ENV_OUT,
		SPR_WET_OUT, MAIN_OUT,
		OUTPUTS_LEN
	};
	enum LightId { LIGHTS_LEN };

	SeqStage313 seqStages[5];
	int lastSeqSel = -1;

	float complexPhase = 0.f;
	float modPhase = 0.f;
	bool prevSyncTrig = false;
	float principalDisplaySemi = -24.f;

	// Pulser state
	float pulserTimer = 0.f;
	bool pulserRunning = false;
	dsp::PulseGenerator pulserPulse;
	float effPulserDur = 0.5f;

	// Envelope state
	enum EnvPhase { ENV_IDLE = 0, ENV_ATTACK = 1, ENV_HOLD_DUR = 2, ENV_HOLD_SUS = 3, ENV_DECAY = 4 };
	int envPhase = ENV_IDLE;
	float envVoltage = 0.f;
	float envDurTimer = 0.f;
	bool prevSharedTrig = false;
	float effEnvSec[3] = {0.005f, 0.25f, 0.5f};

	// Sequencer / random state
	int seqStage = 0;
	bool seqStarted = false;
	dsp::PulseGenerator seqPulseGen, seqAdvGen;
	float randomOut[4] = {0.f, 0.f, 0.f, 0.f};
	std::mt19937 rng;

	LowpassGateChannel gates[2];
	EnvelopeTracker follower;
	SpringReverb spring;
	float lastSpringSr = 0.f;

	int intParam(int id, int lo, int hi) {
		return clamp((int)std::round(sanitizef(params[id].getValue())), lo, hi);
	}
	float floatParam(int id, float lo, float hi) { return clampf(sanitizef(params[id].getValue()), lo, hi); }
	float bipolarParam(int id) { return clampf(sanitizef(params[id].getValue()), -1.f, 1.f); }
	bool switchOn(int id) { return sanitizef(params[id].getValue()) > 0.5f; }
	float drawU01() { return (float)(rng() >> 8) * (1.f / 16777216.f); }

	struct PrincipalFreqQuantity : ParamQuantity {
		float baseHz() {
			float v = clamp01(sanitizef(getValue()));
			return 27.f * std::pow(7040.f / 27.f, v);
		}
		float displaySemi() {
			auto* m = dynamic_cast<SGS313*>(module);
			return m ? m->principalDisplaySemi : 12.f * std::log2(baseHz() / 440.f);
		}
		std::string getDisplayValueString() override {
			float semi = sanitizef(displaySemi());
			float midiF = 69.f + semi;
			int nearest = (int)std::floor(midiF + 0.5f);
			int cents = (int)std::round((midiF - (float)nearest) * 100.f);
			int nn = ((nearest % 12) + 12) % 12;
			int oct = (int)std::floor((float)nearest / 12.f) - 1;
			float hz = 440.f * std::pow(2.f, semi / 12.f);
			if (cents == 0)
				return string::f("%s%d %.3g Hz", NOTE_NAMES[nn], oct, (double)hz);
			return string::f("%s%d %+d cents %.3g Hz", NOTE_NAMES[nn], oct, cents, (double)hz);
		}
		float getDisplayValue() override { return 440.f * std::pow(2.f, sanitizef(displaySemi()) / 12.f); }
		void setDisplayValue(float hz) override {
			float h = clampf(sanitizef(hz), 27.f, 7040.f);
			setValue(clampf(std::log(h / 27.f) / std::log(7040.f / 27.f), 0.f, 1.f));
		}
	};

	struct ModFreqQuantity : ParamQuantity {
		float baseHz() {
			float v = clamp01(sanitizef(getValue()));
			auto* m = dynamic_cast<SGS313*>(module);
			int r = m ? m->intParam(M_RANGE, 0, 1) : 0;
			return (r == 0) ? 0.25f * std::pow(256.f, v) : 27.f * std::pow(7040.f / 27.f, v);
		}
		std::string getDisplayValueString() override {
			return string::f("%.3g Hz", (double)baseHz());
		}
		float getDisplayValue() override { return baseHz(); }
		void setDisplayValue(float hz) override {
			auto* m = dynamic_cast<SGS313*>(module);
			int r = m ? m->intParam(M_RANGE, 0, 1) : 0;
			float lo = (r == 0) ? 0.25f : 27.f;
			float hi = (r == 0) ? 64.f : 7040.f;
			float h = clampf(sanitizef(hz), lo, hi);
			setValue(clampf(std::log(h / lo) / std::log(hi / lo), 0.f, 1.f));
		}
	};

	struct LogTimeQuantity : ParamQuantity {
		// paramId selects snapshots: Pulser duration uses effPulserDur,
		// envelope segments use effEnvSec[0..2], follower release is base only.
		float rangeLo() { return (paramId == PULSER_DUR) ? 0.01f : (paramId == FOL_RELEASE ? 0.001f : 0.001f); }
		float rangeHi() { return (paramId == PULSER_DUR) ? 10.f : (paramId == FOL_RELEASE ? 5.f : 10.f); }
		float baseSec() {
			float v = clamp01(sanitizef(getValue()));
			float lo = rangeLo(), hi = rangeHi();
			return lo * std::pow(hi / lo, v);
		}
		float effSec() {
			auto* m = dynamic_cast<SGS313*>(module);
			if (!m)
				return baseSec();
			if (paramId == PULSER_DUR)
				return m->inputs[PULSER_DUR_CV].isConnected() ? m->effPulserDur : baseSec();
			if (paramId == ENV_ATK) return m->inputs[ENV_ATK_CV].isConnected() ? m->effEnvSec[0] : baseSec();
			if (paramId == ENV_DUR) return m->inputs[ENV_DUR_CV].isConnected() ? m->effEnvSec[1] : baseSec();
			if (paramId == ENV_DEC) return m->inputs[ENV_DEC_CV].isConnected() ? m->effEnvSec[2] : baseSec();
			return baseSec();
		}
		std::string getDisplayValueString() override {
			float t = effSec();
			if (t < 1.f)
				return string::f("%.3g ms", (double)(t * 1000.f));
			return string::f("%.3g s", (double)t);
		}
		float getDisplayValue() override { return effSec(); }
		void setDisplayValue(float sec) override {
			float lo = rangeLo(), hi = rangeHi();
			float s = clampf(sanitizef(sec), lo, hi);
			setValue(clampf(std::log(s / lo) / std::log(hi / lo), 0.f, 1.f));
		}
	};

	struct StageCvQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float volts = clamp01(sanitizef(getValue())) * 10.f;
			float semi = volts * 10.f;
			int nearest = (int)std::floor(semi + 0.5f);
			int nn = ((nearest % 12) + 12) % 12;
			int oct = (int)std::floor((float)nearest / 12.f) - 1;
			return string::f("%.3g V, %s%d", (double)volts, NOTE_NAMES[nn], oct);
		}
		float getDisplayValue() override { return clamp01(sanitizef(getValue())) * 10.f; }
		void setDisplayValue(float volts) override { setValue(clampf(sanitizef(volts) / 10.f, 0.f, 1.f)); }
	};

	int seqSelStage() { return intParam(SEQ_SEL, 0, 4); }
	void syncSeqEditor() {
		int s = seqSelStage();
		params[SEQ_CV].setValue(seqStages[s].cvPos);
		params[SEQ_PULSE].setValue(seqStages[s].pulse ? 1.f : 0.f);
		lastSeqSel = s;
	}
	void applySeqEditor() {
		int s = seqSelStage();
		seqStages[s].cvPos = clamp01(sanitizef(params[SEQ_CV].getValue()));
		seqStages[s].pulse = switchOn(SEQ_PULSE);
	}

	SGS313() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		rng.seed((uint32_t)(random::uniform() * 4294967295.f) + 1u);
		spring.init(48000.f);
		lastSpringSr = 48000.f;

		configParam<PrincipalFreqQuantity>(C_FREQ, 0.f, 1.f, 0.2523f, "Complex frequency");
		configParam(C_FINE, -100.f, 100.f, 0.f, "Complex fine tune", " cents");
		configParam(C_AUDIO_AMT, -1.f, 1.f, 0.f, "Complex audio FM amount", "%", -100.f, 100.f);
		configParam(C_PITCH_ATTEN, -1.f, 1.f, 1.f, "Complex pitch CV attenuverter", "%", -100.f, 100.f);
		configSwitch(C_WAVE, 0.f, 3.f, 0.f, "Complex waveshape", {"Sine", "Triangle", "Sawtooth", "Square"});
		configParam(C_TIMBRE, 0.f, 1.f, 0.f, "Timbre amount", "%", 0.f, 100.f);
		configParam(C_TIMBRE_ATTEN, -1.f, 1.f, 1.f, "Timbre CV attenuverter", "%", -100.f, 100.f);
		paramQuantities[C_WAVE]->randomizeEnabled = false;

		configParam<ModFreqQuantity>(M_FREQ, 0.f, 1.f, 0.5f, "Modulation frequency");
		configParam(M_FINE, -100.f, 100.f, 0.f, "Modulation fine tune", " cents");
		configSwitch(M_RANGE, 0.f, 1.f, 0.f, "Modulation range", {"Low", "High"});
		configSwitch(M_WAVE, 0.f, 3.f, 0.f, "Modulation waveshape", {"Sine", "Triangle", "Sawtooth", "Square"});
		configParam(M_AUDIO_AMT, -1.f, 1.f, 0.f, "Modulation audio FM amount", "%", -100.f, 100.f);
		configParam(M_PITCH_ATTEN, -1.f, 1.f, 1.f, "Modulation pitch CV attenuverter", "%", -100.f, 100.f);
		configSwitch(MOD_PITCH_SW, 0.f, 1.f, 0.f, "Mod pitch", {"Off", "On"});
		configSwitch(MOD_AMP_SW, 0.f, 1.f, 0.f, "Mod amplitude", {"Off", "On"});
		configParam(MOD_INDEX_AMT, 0.f, 1.f, 0.f, "Mod index amount", "%", 0.f, 100.f);
		configParam(MOD_INDEX_ATTEN, -1.f, 1.f, 1.f, "Mod index CV attenuverter", "%", -100.f, 100.f);
		configSwitch(SYNC_MODE, 0.f, 2.f, 0.f, "Sync mode", {"Off", "Soft", "Hard"});
		paramQuantities[SYNC_MODE]->randomizeEnabled = false;
		paramQuantities[M_RANGE]->randomizeEnabled = false;
		paramQuantities[M_WAVE]->randomizeEnabled = false;
		paramQuantities[MOD_PITCH_SW]->randomizeEnabled = false;
		paramQuantities[MOD_AMP_SW]->randomizeEnabled = false;

		configParam<LogTimeQuantity>(PULSER_DUR, 0.f, 1.f, 0.5663f, "Pulser duration");
		configParam(PULSER_ATTEN, -1.f, 1.f, 1.f, "Pulser duration CV attenuverter", "%", -100.f, 100.f);
		configSwitch(PULSER_SRC, 0.f, 1.f, 0.f, "Pulser trigger source", {"Internal", "External"});
		paramQuantities[PULSER_SRC]->randomizeEnabled = false;

		configParam<LogTimeQuantity>(ENV_ATK, 0.f, 1.f, 0.1747f, "Envelope attack time");
		configParam(ENV_ATK_ATTEN, -1.f, 1.f, 1.f, "Envelope attack CV attenuverter", "%", -100.f, 100.f);
		configParam<LogTimeQuantity>(ENV_DUR, 0.f, 1.f, 0.5995f, "Envelope duration time");
		configParam(ENV_DUR_ATTEN, -1.f, 1.f, 1.f, "Envelope duration CV attenuverter", "%", -100.f, 100.f);
		configParam<LogTimeQuantity>(ENV_DEC, 0.f, 1.f, 0.6747f, "Envelope decay time");
		configParam(ENV_DEC_ATTEN, -1.f, 1.f, 1.f, "Envelope decay CV attenuverter", "%", -100.f, 100.f);
		configSwitch(ENV_MODE, 0.f, 2.f, 0.f, "Envelope mode", {"Timed ASD", "Sustained", "Cyclic"});
		configSwitch(ENV_SRC, 0.f, 2.f, 0.f, "Envelope trigger source", {"External", "Pulser", "Off"});
		paramQuantities[ENV_MODE]->randomizeEnabled = false;
		paramQuantities[ENV_SRC]->randomizeEnabled = false;

		configParam(SEQ_SEL, 0.f, 4.f, 0.f, "Sequencer stage selector");
		if (auto* pq = getParamQuantity(SEQ_SEL)) { pq->snapEnabled = true; pq->displayOffset = 1.f; }
		configParam<StageCvQuantity>(SEQ_CV, 0.f, 1.f, 0.f, "Stage CV");
		configSwitch(SEQ_PULSE, 0.f, 1.f, 0.f, "Stage pulse", {"Off", "On"});
		configSwitch(SEQ_CLOCK_SRC, 0.f, 2.f, 0.f, "Sequencer clock source", {"Pulser", "External", "Off"});
		paramQuantities[SEQ_SEL]->randomizeEnabled = false;
		paramQuantities[SEQ_PULSE]->randomizeEnabled = false;
		paramQuantities[SEQ_CLOCK_SRC]->randomizeEnabled = false;
		configSwitch(RAND_CLOCK_SRC, 0.f, 2.f, 0.f, "Random clock source", {"Pulser", "External", "Off"});
		paramQuantities[RAND_CLOCK_SRC]->randomizeEnabled = false;

		configSwitch(GATE1_CV_SRC, 0.f, 2.f, 0.f, "Gate 1 CV source", {"Envelope", "Pulser", "External"});
		configSwitch(GATE1_MODE, 0.f, 2.f, 2.f, "Gate 1 mode", {"Amplitude", "Frequency", "Combined"});
		configParam(GATE1_OFFSET, -120.f, 3.f, -120.f, "Gate 1 offset", " dB");
		configSwitch(GATE2_CV_SRC, 0.f, 2.f, 1.f, "Gate 2 CV source", {"Envelope", "Pulser", "External"});
		configSwitch(GATE2_AUDIO_SRC, 0.f, 1.f, 0.f, "Gate 2 audio source", {"Audio input", "White noise"});
		configSwitch(GATE2_MODE, 0.f, 2.f, 2.f, "Gate 2 mode", {"Amplitude", "Frequency", "Combined"});
		configParam(GATE2_OFFSET, -120.f, 3.f, -120.f, "Gate 2 offset", " dB");
		const int gateStruct[] = {GATE1_CV_SRC, GATE1_MODE, GATE2_CV_SRC, GATE2_AUDIO_SRC, GATE2_MODE};
		for (int id : gateStruct)
			paramQuantities[id]->randomizeEnabled = false;

		configParam(BAL_AMOUNT, 0.f, 1.f, 0.f, "Balanced modulator amount", "%", 0.f, 100.f);
		configParam(FOL_GAIN, -20.f, 60.f, 0.f, "Follower gain", " dB");
		configParam<LogTimeQuantity>(FOL_RELEASE, 0.f, 1.f, 0.729f, "Follower release");
		configParam(SPR_MIX, 0.f, 1.f, 0.25f, "Spring mix", "%", 0.f, 100.f);
		configParam(SPR_DWELL, 0.f, 1.f, 0.5f, "Spring dwell", "%", 0.f, 100.f);
		configParam(SPR_TONE, 0.f, 1.f, 0.5f, "Spring tone", "%", 0.f, 100.f);

		configInput(C_PITCH_CV, "Complex pitch CV input, 1 volt per octave");
		configInput(C_AUDIO_FM, "Complex audio FM input");
		configInput(TIMBRE_CV, "Timbre CV input");
		configInput(M_PITCH_CV, "Modulation pitch CV input, 1 volt per octave");
		configInput(M_AUDIO_FM, "Modulation audio FM input");
		configInput(INDEX_CV, "Mod index CV input");
		configInput(PULSER_DUR_CV, "Pulser duration CV input");
		configInput(ENV_ATK_CV, "Envelope attack CV input");
		configInput(ENV_DUR_CV, "Envelope duration CV input");
		configInput(ENV_DEC_CV, "Envelope decay CV input");
		configInput(GATE1_AUDIO, "Gate 1 audio input");
		configInput(GATE1_CV, "Gate 1 CV input");
		configInput(GATE2_AUDIO, "Gate 2 audio input");
		configInput(GATE2_CV, "Gate 2 CV input");
		configInput(BAL_SIGNAL, "Balanced modulator signal input");
		configInput(BAL_MOD, "Balanced modulator modulator input");
		configInput(FOL_AUDIO, "External audio input");
		configInput(SYNC_TRIG, "Sync trigger input");
		configInput(SHARED_TRIG, "Shared trigger/gate input");

		configOutput(C_OUT, "Complex oscillator output");
		configOutput(M_OUT, "Modulation oscillator output");
		configOutput(PULSER_OUT, "Pulser pulse output");
		configOutput(PULSER_INV_OUT, "Pulser inverted pulse output");
		configOutput(ENV_OUT, "Envelope CV output");
		configOutput(SEQ_CV_OUT, "Sequencer CV output");
		configOutput(SEQ_PULSE_OUT, "Sequencer pulse output");
		configOutput(SEQ_ADV_OUT, "Stage advance pulse output");
		configOutput(RAND_OUT1, "Random CV output 1");
		configOutput(RAND_OUT2, "Random CV output 2");
		configOutput(RAND_OUT3, "Random CV output 3");
		configOutput(RAND_OUT4, "Random CV output 4");
		configOutput(GATE1_OUT, "Gate 1 output");
		configOutput(GATE2_OUT, "Gate 2 output");
		configOutput(BAL_OUT, "Balanced modulator output");
		configOutput(FOL_ENV_OUT, "Follower envelope CV output");
		configOutput(SPR_WET_OUT, "Spring wet output");
		configOutput(MAIN_OUT, "Main output");

		syncSeqEditor();
	}

	void onReset(const Module::ResetEvent& e) override {
		Module::onReset(e);
		for (auto& s : seqStages)
			s = SeqStage313();
		complexPhase = 0.f;
		modPhase = 0.f;
		prevSyncTrig = false;
		principalDisplaySemi = -24.f;
		pulserTimer = 0.f;
		pulserRunning = false;
		pulserPulse.reset();
		envPhase = ENV_IDLE;
		envVoltage = 0.f;
		envDurTimer = 0.f;
		prevSharedTrig = false;
		seqStage = 0;
		seqStarted = false;
		seqPulseGen.reset();
		seqAdvGen.reset();
		for (float& v : randomOut)
			v = 0.f;
		for (auto& g : gates)
			g.reset();
		follower.reset();
		spring.reset();
		lastSeqSel = -1;
		syncSeqEditor();
	}

	float effLogTime(int paramId, float lo, float hi, int cvInput, int attenParam) {
		float v = clamp01(sanitizef(params[paramId].getValue()));
		if (inputs[cvInput].isConnected()) {
			float att = clampf(sanitizef(params[attenParam].getValue()), -1.f, 1.f);
			v = clamp01(v + att * clampf(sanitizef(inputs[cvInput].getVoltage()), -10.f, 10.f) / 10.f);
		}
		return lo * std::pow(hi / lo, v);
	}

	void process(const ProcessArgs& args) override {
		float dt = sanitizef(args.sampleTime);
		if (dt < 0.f)
			dt = 0.f;
		float srArg = sanitizef(args.sampleRate);
		if (srArg > 0.f && srArg != lastSpringSr) {
			spring.init(srArg);
			lastSpringSr = srArg;
		}

		if (seqSelStage() != lastSeqSel)
			syncSeqEditor();
		else
			applySeqEditor();

		bool sharedGate = sanitizef(inputs[SHARED_TRIG].getVoltage()) >= 1.f;
		bool sharedEdge = sharedGate && !prevSharedTrig;

		float indexEff = clamp01(clampf(sanitizef(params[MOD_INDEX_AMT].getValue()), 0.f, 1.f) +
			(inputs[INDEX_CV].isConnected() ? bipolarParam(MOD_INDEX_ATTEN) * clampf(sanitizef(inputs[INDEX_CV].getVoltage()), -10.f, 10.f) / 10.f : 0.f));
		int modShape = intParam(M_WAVE, 0, 3);
		float modNormPrev = coreWaveform(modPhase, modShape, (dt > 0.f ? 1.f / 48000.f : 0.f));

		// Complex pitch (SGS 301 formulas).
		float cFreqV = clamp01(sanitizef(params[C_FREQ].getValue()));
		float cBaseSemi = 12.f * std::log2((27.f * std::pow(7040.f / 27.f, cFreqV)) / 440.f);
		float cFineSemi = clampf(sanitizef(params[C_FINE].getValue()), -100.f, 100.f) / 100.f;
		float cPitchSemi = inputs[C_PITCH_CV].isConnected()
			? bipolarParam(C_PITCH_ATTEN) * clampf(sanitizef(inputs[C_PITCH_CV].getVoltage()), -10.f, 10.f) * 12.f : 0.f;
		float cAudioSemi = bipolarParam(C_AUDIO_AMT) * clampf(sanitizef(inputs[C_AUDIO_FM].getVoltage()) / 10.f, -1.f, 1.f) * 24.f;
		principalDisplaySemi = cBaseSemi + cFineSemi + cPitchSemi;
		float internalPitchSemi = switchOn(MOD_PITCH_SW) ? indexEff * modNormPrev * 12.f : 0.f;
		float cFreq = 440.f * std::pow(2.f, (principalDisplaySemi + cAudioSemi + internalPitchSemi) / 12.f);
		if (!std::isfinite(cFreq) || cFreq < 0.f)
			cFreq = 0.f;
		float prevComplexPhase = complexPhase;
		complexPhase += cFreq * dt;
		bool complexWrapped = complexPhase >= 1.f;
		complexPhase -= std::floor(complexPhase);

		// Modulation oscillator pitch (Low/High only on this module).
		float mFreqV = clamp01(sanitizef(params[M_FREQ].getValue()));
		float mFineSemi = clampf(sanitizef(params[M_FINE].getValue()), -100.f, 100.f) / 100.f;
		int mRange = intParam(M_RANGE, 0, 1);
		float mBaseHz = (mRange == 0) ? 0.25f * std::pow(256.f, mFreqV) : 27.f * std::pow(7040.f / 27.f, mFreqV);
		float mSemi = 12.f * std::log2(mBaseHz / 440.f) + mFineSemi;
		if (inputs[M_PITCH_CV].isConnected())
			mSemi += bipolarParam(M_PITCH_ATTEN) * clampf(sanitizef(inputs[M_PITCH_CV].getVoltage()), -10.f, 10.f) * 12.f;
		mSemi += bipolarParam(M_AUDIO_AMT) * clampf(sanitizef(inputs[M_AUDIO_FM].getVoltage()) / 10.f, -1.f, 1.f) * 24.f;
		float mFreq = 440.f * std::pow(2.f, mSemi / 12.f);
		if (!std::isfinite(mFreq) || mFreq < 0.f)
			mFreq = 0.f;

		// Sync uses the previous principal phase for Soft pull.
		bool syncTrigGateNow = sanitizef(inputs[SYNC_TRIG].getVoltage()) >= 1.f;
		bool syncEdge = syncTrigGateNow && !prevSyncTrig;
		prevSyncTrig = syncTrigGateNow;
		int syncMode = intParam(SYNC_MODE, 0, 2);
		if (syncMode == 1) {
			float err = prevComplexPhase - modPhase;
			err -= std::floor(err + 0.5f);
			float k = 1.f - std::exp(-dt / 0.02f);
			modPhase += err * k;
			modPhase -= std::floor(modPhase);
		}
		modPhase += mFreq * dt;
		modPhase -= std::floor(modPhase);
		if (syncMode == 2 && (complexWrapped || syncEdge))
			modPhase = 0.f;
		float modNorm = coreWaveform(modPhase, modShape, (dt > 0.f ? 1.f / 48000.f : 0.f));
		outputs[M_OUT].setVoltage(clampf(modNorm * 5.f, -10.f, 10.f));

		prevSharedTrig = sharedGate;

		// Complex timbre folder.
		float timbreDrive = clamp01(clampf(sanitizef(params[C_TIMBRE].getValue()), 0.f, 1.f) +
			(inputs[TIMBRE_CV].isConnected() ? bipolarParam(C_TIMBRE_ATTEN) * clampf(sanitizef(inputs[TIMBRE_CV].getVoltage()), -10.f, 10.f) / 10.f : 0.f));
		float core = coreWaveform(complexPhase, intParam(C_WAVE, 0, 3), (dt > 0.f ? 1.f / 48000.f : 0.f));
		float folded = folderTransform(core, timbreDrive);
		if (switchOn(MOD_AMP_SW))
			folded *= ((1.f - indexEff) + indexEff * modNorm);
		float complexOut = clampf(folded * 5.f, -10.f, 10.f);
		outputs[C_OUT].setVoltage(complexOut);

		// Pulser.
		effPulserDur = effLogTime(PULSER_DUR, 0.01f, 10.f, PULSER_DUR_CV, PULSER_ATTEN);
		bool pulserEvent = false;
		int pulserSrc = intParam(PULSER_SRC, 0, 1);
		if (pulserSrc == 0) {
			pulserTimer += dt;
			if (pulserTimer >= effPulserDur) {
				pulserTimer = std::fmod(pulserTimer, std::max(effPulserDur, 1e-6f));
				pulserEvent = true;
			}
		} else {
			if (sharedEdge) {
				pulserTimer = 0.f;
				pulserRunning = true;
			}
			if (pulserRunning) {
				pulserTimer += dt;
				if (pulserTimer >= effPulserDur) {
					pulserRunning = false;
					pulserEvent = true;
				}
			}
		}
		if (pulserEvent)
			pulserPulse.trigger(0.001f);
		bool pulserActive = pulserPulse.process(dt);
		outputs[PULSER_OUT].setVoltage(pulserActive ? 10.f : 0.f);
		outputs[PULSER_INV_OUT].setVoltage(pulserActive ? 0.f : 10.f);

		// Envelope segment times.
		effEnvSec[0] = effLogTime(ENV_ATK, 0.001f, 10.f, ENV_ATK_CV, ENV_ATK_ATTEN);
		effEnvSec[1] = effLogTime(ENV_DUR, 0.001f, 10.f, ENV_DUR_CV, ENV_DUR_ATTEN);
		effEnvSec[2] = effLogTime(ENV_DEC, 0.001f, 10.f, ENV_DEC_CV, ENV_DEC_ATTEN);
		int envSrc = intParam(ENV_SRC, 0, 2);
		bool envLevel = (envSrc == 0) ? sharedGate : (envSrc == 1 ? pulserActive : false);
		bool envTrigger = (envSrc == 0) ? sharedEdge : (envSrc == 1 ? pulserEvent : false);
		int envMode = intParam(ENV_MODE, 0, 2);
		{
			float atkRate = 10.f / std::max(effEnvSec[0], 1e-6f);
			float decRate = 10.f / std::max(effEnvSec[2], 1e-6f);
			switch (envPhase) {
				case ENV_IDLE:
					if (envTrigger || (envMode == 1 && envLevel) || (envMode == 2 && envLevel))
						envPhase = ENV_ATTACK;
					break;
				case ENV_ATTACK:
					if (envMode == 1 && !envLevel) {
						envPhase = ENV_DECAY;
						break;
					}
					envVoltage += atkRate * dt;
					if (envVoltage >= 10.f) {
						envVoltage = 10.f;
						envPhase = (envMode == 1) ? ENV_HOLD_SUS : ENV_HOLD_DUR;
						envDurTimer = 0.f;
					}
					break;
				case ENV_HOLD_DUR:
					envDurTimer += dt;
					if (envDurTimer >= effEnvSec[1])
						envPhase = ENV_DECAY;
					break;
				case ENV_HOLD_SUS:
					if (!envLevel)
						envPhase = ENV_DECAY;
					break;
				case ENV_DECAY:
					envVoltage -= decRate * dt;
					if (envVoltage <= 0.f) {
						envVoltage = 0.f;
						if (envMode == 2 && (envSrc == 1 || envLevel))
							envPhase = ENV_ATTACK;
						else if (envMode == 2 && envTrigger)
							envPhase = ENV_ATTACK;
						else
							envPhase = ENV_IDLE;
					}
					break;
				default:
					envPhase = ENV_IDLE;
					break;
			}
		}
		outputs[ENV_OUT].setVoltage(clampf(envVoltage, 0.f, 10.f));

		// Sequencer.
		{
			int src = intParam(SEQ_CLOCK_SRC, 0, 2);
			bool clockEvent = (src == 0) ? pulserEvent : (src == 1 ? sharedEdge : false);
			if (clockEvent) {
				if (!seqStarted) {
					seqStarted = true;
					seqStage = 0;
				} else {
					seqStage = (seqStage + 1) % 5;
				}
				if (seqStages[seqStage].pulse)
					seqPulseGen.trigger(0.001f);
				seqAdvGen.trigger(0.001f);
			}
			outputs[SEQ_CV_OUT].setVoltage(clampf(seqStages[seqStage].cvPos * 10.f, 0.f, 10.f));
			outputs[SEQ_PULSE_OUT].setVoltage(seqPulseGen.process(dt) ? 10.f : 0.f);
			outputs[SEQ_ADV_OUT].setVoltage(seqAdvGen.process(dt) ? 10.f : 0.f);
		}

		// Random section.
		{
			int src = intParam(RAND_CLOCK_SRC, 0, 2);
			bool clockEvent = (src == 0) ? pulserEvent : (src == 1 ? sharedEdge : false);
			if (clockEvent) {
				for (float& v : randomOut)
					v = drawU01() * 10.f;
			}
			outputs[RAND_OUT1].setVoltage(randomOut[0]);
			outputs[RAND_OUT2].setVoltage(randomOut[1]);
			outputs[RAND_OUT3].setVoltage(randomOut[2]);
			outputs[RAND_OUT4].setVoltage(randomOut[3]);
		}

		// Gates.
		float gateOutVal[2];
		for (int g = 0; g < 2; g++) {
			int cvSrcParam = (g == 0) ? GATE1_CV_SRC : GATE2_CV_SRC;
			int modeParam = (g == 0) ? GATE1_MODE : GATE2_MODE;
			int offParam = (g == 0) ? GATE1_OFFSET : GATE2_OFFSET;
			int cvSrc = intParam(cvSrcParam, 0, 2);
			float srcCv = (cvSrc == 0) ? envVoltage : (cvSrc == 1 ? (pulserActive ? 10.f : 0.f)
				: clampf(sanitizef(inputs[g == 0 ? GATE1_CV : GATE2_CV].getVoltage()), -10.f, 10.f));
			float offsetDb = clampf(sanitizef(params[offParam].getValue()), -120.f, 3.f);
			float target = clamp01((offsetDb + 120.f) / 123.f + srcCv / 10.f);
			float audio;
			if (g == 1 && intParam(GATE2_AUDIO_SRC, 0, 1) == 1) {
				audio = (drawU01() * 2.f - 1.f) * 5.f;
			} else {
				audio = clampf(sanitizef(inputs[g == 0 ? GATE1_AUDIO : GATE2_AUDIO].getVoltage()), -10.f, 10.f);
			}
			int mode = intParam(modeParam, 0, 2);
			gateOutVal[g] = gates[g].process(dt, audio, target, mode, 0.015f, 0.25f);
			outputs[g == 0 ? GATE1_OUT : GATE2_OUT].setVoltage(gateOutVal[g]);
		}

		// Balanced modulator (Amount only, no CV on this module).
		{
			float sig = clampf(sanitizef(inputs[BAL_SIGNAL].getVoltage()), -10.f, 10.f);
			float modN = clampf(sanitizef(inputs[BAL_MOD].getVoltage()) / 5.f, -2.f, 2.f);
			float a = clamp01(sanitizef(params[BAL_AMOUNT].getValue()));
			float varOut = (1.f - a) * sig + a * (sig * modN);
			outputs[BAL_OUT].setVoltage(clampf(varOut, -10.f, 10.f));
		}

		// Envelope follower.
		{
			float gainDb = clampf(sanitizef(params[FOL_GAIN].getValue()), -20.f, 60.f);
			float gainAmp = std::pow(10.f, gainDb / 20.f);
			float in = clampf(sanitizef(inputs[FOL_AUDIO].getVoltage()), -10.f, 10.f) * gainAmp;
			float relV = clamp01(sanitizef(params[FOL_RELEASE].getValue()));
			float relSec = 0.001f * std::pow(5000.f, relV);
			float env = follower.processEnv(dt, std::fabs(in), relSec);
			outputs[FOL_ENV_OUT].setVoltage(clampf(env, 0.f, 10.f));
		}

		// Spring + mixer.
		{
			float dry = clampf(gateOutVal[0] + gateOutVal[1], -10.f, 10.f);
			float dwell = clamp01(sanitizef(params[SPR_DWELL].getValue()));
			float tone = clamp01(sanitizef(params[SPR_TONE].getValue()));
			float mix = clamp01(sanitizef(params[SPR_MIX].getValue()));
			float wet = spring.process(dt, dry, dwell, tone);
			outputs[SPR_WET_OUT].setVoltage(clampf(wet, -10.f, 10.f));
			outputs[MAIN_OUT].setVoltage(clampf(dry + wet * mix, -10.f, 10.f));
		}
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_t* stagesJ = json_array();
		for (int i = 0; i < 5; i++) {
			json_t* o = json_object();
			json_object_set_new(o, "cvPos", json_real(seqStages[i].cvPos));
			json_object_set_new(o, "pulse", json_boolean(seqStages[i].pulse));
			json_array_append_new(stagesJ, o);
		}
		json_object_set_new(rootJ, "stages", stagesJ);
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		if (!rootJ)
			return;
		json_t* stagesJ = json_object_get(rootJ, "stages");
		if (stagesJ && json_is_array(stagesJ)) {
			size_t n = std::min((size_t)5, json_array_size(stagesJ));
			for (size_t i = 0; i < n; i++) {
				json_t* o = json_array_get(stagesJ, i);
				if (!o || !json_is_object(o))
					continue;
				json_t* v = json_object_get(o, "cvPos");
				if (v && (json_is_real(v) || json_is_integer(v)))
					seqStages[i].cvPos = clamp01((float)json_number_value(v));
				v = json_object_get(o, "pulse");
				if (v && json_is_boolean(v))
					seqStages[i].pulse = json_boolean_value(v);
			}
		}
		seqStage = 0;
		seqStarted = false;
		lastSeqSel = -1;
		syncSeqEditor();
	}
};

struct SGS313Widget : ModuleWidget {
	SGS313Widget(SGS313* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/SGS313.svg")));

		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		// Panel redesign (2026-12-12, Chunk 8): stacked horizontal sections
		// (Complex -> Mod -> Pulser/Env -> Seq/Rand -> Gates -> Bal/Fol ->
		// Spring/Master). Creation order = panel order; Shared Trig sits in
		// the Pulser clock group; Main Out precedes Spring Wet in the last band.

		// Complex
		addParam(createParamCentered<RoundBlackKnob>(Vec(45.f, 52.f), module, SGS313::C_FREQ));
		addParam(createParamCentered<RoundBlackKnob>(Vec(115.f, 52.f), module, SGS313::C_FINE));
		addInput(createInputCentered<PJ301MPort>(Vec(185.f, 52.f), module, SGS313::C_PITCH_CV));
		addInput(createInputCentered<PJ301MPort>(Vec(255.f, 52.f), module, SGS313::C_AUDIO_FM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(325.f, 52.f), module, SGS313::C_AUDIO_AMT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(395.f, 52.f), module, SGS313::C_PITCH_ATTEN));
		addParam(createParamCentered<CKSS>(Vec(465.f, 52.f), module, SGS313::C_WAVE));
		addParam(createParamCentered<RoundBlackKnob>(Vec(45.f, 80.f), module, SGS313::C_TIMBRE));
		addInput(createInputCentered<PJ301MPort>(Vec(115.f, 80.f), module, SGS313::TIMBRE_CV));
		addParam(createParamCentered<RoundBlackKnob>(Vec(185.f, 80.f), module, SGS313::C_TIMBRE_ATTEN));
		addOutput(createOutputCentered<PJ301MPort>(Vec(255.f, 80.f), module, SGS313::C_OUT));

		// Mod
		addParam(createParamCentered<RoundBlackKnob>(Vec(45.f, 108.f), module, SGS313::M_FREQ));
		addParam(createParamCentered<RoundBlackKnob>(Vec(115.f, 108.f), module, SGS313::M_FINE));
		addParam(createParamCentered<CKSS>(Vec(185.f, 108.f), module, SGS313::M_RANGE));
		addParam(createParamCentered<CKSS>(Vec(255.f, 108.f), module, SGS313::M_WAVE));
		addInput(createInputCentered<PJ301MPort>(Vec(325.f, 108.f), module, SGS313::M_PITCH_CV));
		addInput(createInputCentered<PJ301MPort>(Vec(395.f, 108.f), module, SGS313::M_AUDIO_FM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(465.f, 108.f), module, SGS313::M_AUDIO_AMT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(45.f, 136.f), module, SGS313::M_PITCH_ATTEN));
		addParam(createParamCentered<CKSS>(Vec(115.f, 136.f), module, SGS313::MOD_PITCH_SW));
		addParam(createParamCentered<CKSS>(Vec(185.f, 136.f), module, SGS313::MOD_AMP_SW));
		addParam(createParamCentered<RoundBlackKnob>(Vec(255.f, 136.f), module, SGS313::MOD_INDEX_AMT));
		addInput(createInputCentered<PJ301MPort>(Vec(325.f, 136.f), module, SGS313::INDEX_CV));
		addParam(createParamCentered<RoundBlackKnob>(Vec(395.f, 136.f), module, SGS313::MOD_INDEX_ATTEN));
		addParam(createParamCentered<CKSS>(Vec(465.f, 136.f), module, SGS313::SYNC_MODE));
		addInput(createInputCentered<PJ301MPort>(Vec(45.f, 164.f), module, SGS313::SYNC_TRIG));
		addOutput(createOutputCentered<PJ301MPort>(Vec(115.f, 164.f), module, SGS313::M_OUT));

		// Pulser
		addParam(createParamCentered<RoundBlackKnob>(Vec(45.f, 192.f), module, SGS313::PULSER_DUR));
		addInput(createInputCentered<PJ301MPort>(Vec(115.f, 192.f), module, SGS313::PULSER_DUR_CV));
		addParam(createParamCentered<RoundBlackKnob>(Vec(185.f, 192.f), module, SGS313::PULSER_ATTEN));
		addParam(createParamCentered<CKSS>(Vec(255.f, 192.f), module, SGS313::PULSER_SRC));
		addOutput(createOutputCentered<PJ301MPort>(Vec(325.f, 192.f), module, SGS313::PULSER_OUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(395.f, 192.f), module, SGS313::PULSER_INV_OUT));
		addInput(createInputCentered<PJ301MPort>(Vec(465.f, 192.f), module, SGS313::SHARED_TRIG));

		// Envelope
		addParam(createParamCentered<RoundBlackKnob>(Vec(45.f, 220.f), module, SGS313::ENV_ATK));
		addInput(createInputCentered<PJ301MPort>(Vec(115.f, 220.f), module, SGS313::ENV_ATK_CV));
		addParam(createParamCentered<RoundBlackKnob>(Vec(185.f, 220.f), module, SGS313::ENV_ATK_ATTEN));
		addParam(createParamCentered<RoundBlackKnob>(Vec(255.f, 220.f), module, SGS313::ENV_DUR));
		addInput(createInputCentered<PJ301MPort>(Vec(325.f, 220.f), module, SGS313::ENV_DUR_CV));
		addParam(createParamCentered<RoundBlackKnob>(Vec(395.f, 220.f), module, SGS313::ENV_DUR_ATTEN));
		addParam(createParamCentered<RoundBlackKnob>(Vec(465.f, 220.f), module, SGS313::ENV_DEC));
		addInput(createInputCentered<PJ301MPort>(Vec(45.f, 248.f), module, SGS313::ENV_DEC_CV));
		addParam(createParamCentered<RoundBlackKnob>(Vec(115.f, 248.f), module, SGS313::ENV_DEC_ATTEN));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(185.f, 248.f), module, SGS313::ENV_MODE));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(255.f, 248.f), module, SGS313::ENV_SRC));
		addOutput(createOutputCentered<PJ301MPort>(Vec(325.f, 248.f), module, SGS313::ENV_OUT));

		// Sequencer
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(45.f, 276.f), module, SGS313::SEQ_SEL));
		addParam(createParamCentered<RoundBlackKnob>(Vec(115.f, 276.f), module, SGS313::SEQ_CV));
		addParam(createParamCentered<CKSS>(Vec(185.f, 276.f), module, SGS313::SEQ_PULSE));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(255.f, 276.f), module, SGS313::SEQ_CLOCK_SRC));
		addOutput(createOutputCentered<PJ301MPort>(Vec(325.f, 276.f), module, SGS313::SEQ_CV_OUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(395.f, 276.f), module, SGS313::SEQ_PULSE_OUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(465.f, 276.f), module, SGS313::SEQ_ADV_OUT));

		// Random
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(45.f, 304.f), module, SGS313::RAND_CLOCK_SRC));
		addOutput(createOutputCentered<PJ301MPort>(Vec(115.f, 304.f), module, SGS313::RAND_OUT1));
		addOutput(createOutputCentered<PJ301MPort>(Vec(185.f, 304.f), module, SGS313::RAND_OUT2));
		addOutput(createOutputCentered<PJ301MPort>(Vec(255.f, 304.f), module, SGS313::RAND_OUT3));
		addOutput(createOutputCentered<PJ301MPort>(Vec(325.f, 304.f), module, SGS313::RAND_OUT4));

		// Gate 1
		addInput(createInputCentered<PJ301MPort>(Vec(45.f, 332.f), module, SGS313::GATE1_AUDIO));
		addInput(createInputCentered<PJ301MPort>(Vec(115.f, 332.f), module, SGS313::GATE1_CV));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(185.f, 332.f), module, SGS313::GATE1_CV_SRC));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(255.f, 332.f), module, SGS313::GATE1_MODE));
		addParam(createParamCentered<RoundBlackKnob>(Vec(325.f, 332.f), module, SGS313::GATE1_OFFSET));
		addOutput(createOutputCentered<PJ301MPort>(Vec(395.f, 332.f), module, SGS313::GATE1_OUT));

		// Gate 2
		addInput(createInputCentered<PJ301MPort>(Vec(45.f, 360.f), module, SGS313::GATE2_AUDIO));
		addInput(createInputCentered<PJ301MPort>(Vec(115.f, 360.f), module, SGS313::GATE2_CV));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(185.f, 360.f), module, SGS313::GATE2_CV_SRC));
		addParam(createParamCentered<CKSS>(Vec(255.f, 360.f), module, SGS313::GATE2_AUDIO_SRC));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(325.f, 360.f), module, SGS313::GATE2_MODE));
		addParam(createParamCentered<RoundBlackKnob>(Vec(395.f, 360.f), module, SGS313::GATE2_OFFSET));
		addOutput(createOutputCentered<PJ301MPort>(Vec(465.f, 360.f), module, SGS313::GATE2_OUT));

		// Balanced Modulator
		addInput(createInputCentered<PJ301MPort>(Vec(45.f, 388.f), module, SGS313::BAL_SIGNAL));
		addInput(createInputCentered<PJ301MPort>(Vec(115.f, 388.f), module, SGS313::BAL_MOD));
		addParam(createParamCentered<RoundBlackKnob>(Vec(185.f, 388.f), module, SGS313::BAL_AMOUNT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(255.f, 388.f), module, SGS313::BAL_OUT));

		// Follower
		addInput(createInputCentered<PJ301MPort>(Vec(45.f, 416.f), module, SGS313::FOL_AUDIO));
		addParam(createParamCentered<RoundBlackKnob>(Vec(115.f, 416.f), module, SGS313::FOL_GAIN));
		addParam(createParamCentered<RoundBlackKnob>(Vec(185.f, 416.f), module, SGS313::FOL_RELEASE));
		addOutput(createOutputCentered<PJ301MPort>(Vec(255.f, 416.f), module, SGS313::FOL_ENV_OUT));

		// Spring / Master
		addParam(createParamCentered<RoundBlackKnob>(Vec(45.f, 444.f), module, SGS313::SPR_MIX));
		addParam(createParamCentered<RoundBlackKnob>(Vec(115.f, 444.f), module, SGS313::SPR_DWELL));
		addParam(createParamCentered<RoundBlackKnob>(Vec(185.f, 444.f), module, SGS313::SPR_TONE));
		addOutput(createOutputCentered<PJ301MPort>(Vec(255.f, 444.f), module, SGS313::MAIN_OUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(325.f, 444.f), module, SGS313::SPR_WET_OUT));
	}
};

Model* modelSGS313 = createModel<SGS313, SGS313Widget>("SGS313");
