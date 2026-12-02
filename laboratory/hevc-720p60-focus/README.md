# VitaPlus HEVC 720p60 Focus Lab (7.1)
Standalone PVHEV0017. Only eight cases, all 1280x720, 60 fps input, nominal 2 Mbps, FRAME4, NEON, four-core affinity. Based on Ultimate Lab 7 measured profile 7: 59.987 fps, 240/240 displayed, no pacing, no hash, no clear, 500/222/222 MHz. Profile 9 reference reached 59.079 fps with pacing and hash. Neither proves sustained 60 fps.
## Test plan
| ID | Frames | Profile | Comparison |
|---|---:|---|---|
| 0 | 240 | FRAME4 BASELINE | Reproduce Ultimate P7 |
| 1 | 240 | FRAME4 PACED HASH | Reproduce Ultimate P9 |
| 2 | 3600 | FRAME4 BASELINE | Same P7, sustained throughput and RAM preload |
| 3 | 3600 | FRAME4 PACED NO CLEAR HASH | Paced integrity reference |
| 4 | 3600 | FRAME4 PACED NO CLEAR | Remove hash overhead |
| 5 | 3600 | FRAME4 STORAGE | Compare per-packet storage reads |
| 6 | 3600 | FRAME4 BUFFERED IO | Explicit 256 KiB stdio buffer |
| 7 | 3600 | FRAME4 TRIPLE | Three textures vs two |
No forced frequency changes, no async producer, no scaling, no lower resolutions, no other bitrates. User's actual clocks are logged; configure desired existing clocks before launch. Preload limit 24 MiB. Short clip uses same generator parameters as Lab 7; long clip uses same 60-second fixture configuration (periodic IDR every 120 frames). Long runs draw a tiny progress HUD; HUD cost logged separately and included in elapsed time. Short references do not draw HUD. Green bar is current clip; blue is completed/previously quarantined cases; inter-case screen shows current profile and count.
## Use
Install separately, press X or Triangle to start/resume. Circle cancels, L retries quarantined cases (avoid repeatedly retrying a crash). 45-second no-main-progress watchdog and append-only journal. Eight cases include six 60-second clips; actual runtime depends on decode speed and preload. No PSN or network. Logs ux0:data/VitaPlus-HEVC-720p60-Focus.log and .state, optional -watchdog.log. Preserve previous Ultimate logs. Send these files. Run analyze.py on the log for a compact report.
## Interpretation
Case 2 tests throughput without artificial input pacing; cases 3-7 test paced arrival and actual submitted presentation cadence. Verify no corrupt/missing frames, all 3600 outputs and compare latency and cadence. Hash only on reference cases, so faster no-hash configurations are not independently hash-verified. 59.4+ fps, <=1% cadence gaps above 25ms and P95 arrival latency <=100ms are candidate thresholds, not a real streaming guarantee. Host CI has no Vita GPU. The exact baseline uses no overlay; long results include overlay overhead. No new zero-copy, custom GPU allocator, or assembly changes. The measured SDL return is not physical scanout.
