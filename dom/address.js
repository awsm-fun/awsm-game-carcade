// address.js — where the game finds other players. These are for playing on your own
// computer, with `task dev` or `task lobby:dev`; `task build` writes the public ones
// (taskfile/config.yml has both).

export const LOBBY = 'ws://127.0.0.1:8787/lobby';

// They tell a browser how it looks from the outside, so that two behind different
// routers can find each other. On one computer nobody needs them.
export const STUN = [];
