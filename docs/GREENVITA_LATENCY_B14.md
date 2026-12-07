# B14 GreenVita latency lab
Reference: GreenVita B429 (e4853be6b2e137ce3b09c67d192a84e2895167d1), docs/releases/v0.3.9-rc1-b429.md and B426 notes. Independently implemented policies; no Rust or MPL source copied.

Cloud: observe repeated nominal 60 Hz first-packet spacing; extend queue recovery threshold to eight AUs only with catch-up enabled and measured cadence. Skip only decoded presentation when oldest pending AU is at least one period late; first/recovery and 50ms display safeguard remain. Existing 30fps/unknown cadence policy stays unchanged.

Remote Play: eight occupied ring slots at requested 60 FPS, three at 30 FPS; physical storage nine slots, +1.25 MiB vs B13. Preserve the in-flight consumer slot, existing bounded producer wait, reference recovery and latest decoded rendering. No prefill. Existing B13 audio targets and input/render paths retained. This is not a direct copy of the GreenVita feed scheduler; the protocols differ and these paths already decode without its fixed feed floor.

No private AVCDEC APIs, no HEVC changes, no changes to PS3 support, authentication, network protocol, or official releases. B13 rollback VPK remains available. Test same games/network/quality for 5 min and 30 min at 30/60 FPS in cloud and local PS4/PS5 modes. Compare queue peaks, IDR recovery, skips, stalls, audio underruns, input lag and physical button-to-photon latency. A successful build is not a hardware latency measurement.
