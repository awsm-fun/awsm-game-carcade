// rumble.js — what you feel in your hands: in a gamepad, or in a phone. Only what
// happens to your own car, and short.
import { CUE, EVENT } from './layout.js';

// → { strong, weak, ms }, or null when there is nothing to feel. `more` is what
// GAME_CUE_* says.
export function feel(type, value, more, me) {
  const mine = more[CUE.CAR] === me;
  const theirs = more[CUE.OTHER] === me;
  switch (type) {
    case EVENT.HURT:
      return mine && value >= 3 ? { strong: Math.min(1, value / 35), weak: Math.min(1, 0.2 + value / 50), ms: 140 } : null;
    case EVENT.WRECK:
      return mine ? { strong: 1, weak: 1, ms: 420 } : theirs ? { strong: 0.3, weak: 0.7, ms: 160 } : null;
    case EVENT.LAUNCH:
      return mine ? { strong: 0.35, weak: 0.4, ms: 110 } : null;
    case EVENT.PARRY:
      return mine && value > 0 ? { strong: 0.6, weak: 1, ms: 180 } : null;
    default:
      return null;
  }
}

export function rumble({ strong, weak, ms }, touched) {
  if (touched) {
    navigator.vibrate?.(Math.round(ms * (0.3 + 0.5 * strong)));
    return;
  }
  const pad = [...(navigator.getGamepads?.() ?? [])].find((p) => p?.connected && p.mapping === 'standard');
  pad?.vibrationActuator
    ?.playEffect?.('dual-rumble', { duration: ms, strongMagnitude: strong, weakMagnitude: weak })
    ?.catch?.(() => {});
}
