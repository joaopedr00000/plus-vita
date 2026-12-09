# VitaPlus Modern — native redesign preview
Base: B13 UI experiment 22431a613fb7b3422d71c6a3f07276a0a47c4c56.

Implemented in this branch: four-card native home, midnight navy palette and existing custom colors, actual CC0 Kenney controller button PNGs embedded and decoded once, 240 ms menu fades (outgoing snapshot and incoming fade for idle transitions, fade-in fallback for busy transitions), home settings and library routes. Existing QR login, account vault, cloud streaming, and remote handoff untouched. No public release.

Remaining visual work: user-supplied logo in all branding assets; full cloud catalogue grid, actual artwork; Remote Play component console cards with actual photos, consistent button PNGs and fades; settings color swatches and exact spacing; comparison against approved mockup on hardware. No claim of 95% fidelity yet.

## Console photo candidates (not yet integrated)
- PS3 Slim: Evan-Amos, public domain, https://commons.wikimedia.org/wiki/File:PS3-slim-console.png
- PS4: Evan-Amos, public domain, https://commons.wikimedia.org/wiki/File:PS4-Console-wDS4.png
- PS5: Osh33m, background removal by Soberian, CC BY-SA 4.0, https://commons.wikimedia.org/wiki/File:PlayStation_5_and_DualSense_with_transparent_background.png
- Button assets: Kenney Input Prompts, CC0-1.0, https://kenney.nl/assets/input-prompts.

## Validation
Build workflow produces an experimental artifact only. Inspect the run, check original QR login, actual catalogue/remote sessions, settings persistence, touch/pad focus, animation performance and RAM on Vita before any release.
