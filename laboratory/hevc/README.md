# HEVC hardware benchmark (B9)
Install only the separate VitaPlus-HEVC-Lab.vpk. Title ID PVHEV0009.
No network calls, no account access, no Sony authorization, no private data.
Press Cross once; Circle cancels. Log: ux0:data/VitaPlus-HEVC-B9.log.
Six resolutions x two clip rates x three slice-thread counts x two output
paths = 72 cases. The CPU mode measures decode plus CPU scaling into a
960x544 scratch surface, screen mode also uses the production scanout API.
Frames are submitted as fast as possible, not paced. fps denotes input clip
cadence, not achieved FPS. Compute throughput from decoded/elapsed; 30/60
FPS requires sustained frame times below 33.33/16.67ms with headroom for
audio, network and input. No end-to-end or optical latency is measured.
A case exceeding 30 seconds or failing to decode every frame is marked
failed; a hardware freeze can still interrupt the run. Do not infer live
cloud compatibility. Preserve the log before a rerun. No automatic upload.
