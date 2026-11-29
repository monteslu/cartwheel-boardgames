// The composer's test script: a stand-in capture (an ffmpeg test pattern with a tone, made by test/standin.mjs) and a
// hand-made sidecar in which one target moves across the screen. Not a game: test/standin.mjs runs it.
export const meta = { game: 'tutorial-fixture', title: 'Fixture', tagline: 'The tutorial tools, end to end', voice: 'af_heart' };

export const captures = { main: { app: 'none' } };

export const targets = {
  mover: { track: 'mover' }, // the sidecar's name for it (capture.mjs records it from a `source`)
  corner: { box: [1500, 120, 300, 200] },
};

export const scenes = [
  { id: 'title', card: 'title', lines: [{ text: 'This is the title card.' }] },
  { id: 'play', clip: { capture: 'main', from: 1 }, lines: [
    { text: 'A ring follows the moving box.', ring: 'mover' },
    { text: 'Then an arrow points at it.', arrow: 'mover' },
    { text: 'Now the view eases in on the corner.', zoom: 'corner', ring: 'corner', caption: 'top' },
  ] },
  { id: 'end', card: 'end', lines: [{ text: 'Have fun!' }] },
];
