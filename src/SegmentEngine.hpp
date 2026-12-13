#pragma once

// Rack-free trapezoid segment engine for SGS 302 (and later reuse by
// SGS 313). One instance models one function generator channel:
// fixed slew-rate attack/decay ramps between 0 and 10 volts, three
// modes (Transient, Sustained, Cyclic), retriggering from the current
// voltage, and a peak event for Quadrature linkage.
//
// Implementation notes (see docs/SGS302-Design.md §§8-10):
// - Attack/decay times are supplied per sample in seconds (already
//   effective values after knob/CV/range processing in the module).
// - Gate inputs are booleans already thresholded by the caller
//   (external >= 1 V, manual toggle state).
// - process() returns an event bitmask:
//     1 = peak event (attack reached 10 V with peakPending set)
//     2 = end-of-decay event (decay reached 0 V)
//   The module glue decides what a peak event means (Quadrature).
// - At most one phase transition plus one integration step happens
//   per call, except that entering Attack from Decay integrates in
//   the same call (resumed climb). This keeps timing deterministic
//   to within one sample.

struct SegmentEngine {
	enum Mode { MODE_TRANSIENT = 0, MODE_SUSTAINED = 1, MODE_CYCLIC = 2 };
	enum Phase { PHASE_IDLE = 0, PHASE_ATTACK = 1, PHASE_HOLD = 2, PHASE_DECAY = 3 };
	enum Event { EVENT_PEAK = 1, EVENT_END_OF_DECAY = 2 };

	float voltage = 0.f;
	int phase = PHASE_IDLE;
	int mode = MODE_TRANSIENT;
	bool peakPending = false;
	bool prevExtGate = false;
	bool prevManualGate = false;

	void reset() {
		voltage = 0.f;
		phase = PHASE_IDLE;
		peakPending = false;
		prevExtGate = false;
		prevManualGate = false;
	}

	// External Quadrature trigger: start (or restart) the attack from
	// the current voltage. A follower sitting at the peak in Hold is
	// unaffected. Used only by the module glue when Quadrature is on
	// and (for a Cyclic follower) its cycling is enabled.
	void triggerFromQuadrature() {
		if (phase == PHASE_HOLD)
			return;
		phase = PHASE_ATTACK;
		peakPending = voltage < 10.f;
	}

	void enterAttack() {
		phase = PHASE_ATTACK;
		peakPending = voltage < 10.f;
	}

	int process(float dt, float attackSec, float decaySec, bool extGate, bool manualGate, bool cycleEnabled) {
		if (!(dt > 0.f))
			dt = 0.f;
		if (!(attackSec > 0.f))
			attackSec = 0.001f;
		if (!(decaySec > 0.f))
			decaySec = 0.001f;

		const bool gateLevel = extGate || manualGate;
		const bool extEdge = extGate && !prevExtGate;
		const bool manEdge = manualGate && !prevManualGate;
		prevExtGate = extGate;
		prevManualGate = manualGate;

		int events = 0;
		const float attackRate = 10.f / attackSec;
		const float decayRate = 10.f / decaySec;

		switch (phase) {
			case PHASE_IDLE: {
				bool start = false;
				if (mode == MODE_TRANSIENT)
					start = extEdge || manEdge;
				else if (mode == MODE_SUSTAINED)
					start = gateLevel;
				else if (mode == MODE_CYCLIC)
					start = cycleEnabled;
				if (start)
					enterAttack();
				break;
			}
			case PHASE_ATTACK: {
				if (mode == MODE_SUSTAINED && !gateLevel) {
					// Mid-attack release reverses into decay.
					phase = PHASE_DECAY;
					break;
				}
				voltage += attackRate * dt;
				if (voltage >= 10.f) {
					voltage = 10.f;
					if (peakPending) {
						events |= EVENT_PEAK;
						peakPending = false;
					}
					if (mode == MODE_SUSTAINED)
						phase = gateLevel ? PHASE_HOLD : PHASE_DECAY;
					else
						phase = PHASE_DECAY;
				}
				break;
			}
			case PHASE_HOLD: {
				if (mode != MODE_SUSTAINED || !gateLevel)
					phase = PHASE_DECAY;
				break;
			}
			case PHASE_DECAY: {
				bool resume = (mode == MODE_SUSTAINED && gateLevel) ||
				              (mode == MODE_TRANSIENT && (extEdge || manEdge));
				if (resume) {
					enterAttack();
					voltage += attackRate * dt;
					if (voltage >= 10.f) {
						// Only possible with very short attack times
						// relative to dt; still report the peak.
						voltage = 10.f;
						if (peakPending) {
							events |= EVENT_PEAK;
							peakPending = false;
						}
						phase = (mode == MODE_SUSTAINED && gateLevel) ? PHASE_HOLD : PHASE_DECAY;
						if (mode == MODE_TRANSIENT)
							phase = PHASE_DECAY;
					}
				} else {
					voltage -= decayRate * dt;
					if (voltage <= 0.f) {
						voltage = 0.f;
						events |= EVENT_END_OF_DECAY;
						phase = PHASE_IDLE;
						peakPending = false;
					}
				}
				break;
			}
			default:
				phase = PHASE_IDLE;
				break;
		}
		if (voltage < 0.f)
			voltage = 0.f;
		if (voltage > 10.f)
			voltage = 10.f;
		return events;
	}
};
