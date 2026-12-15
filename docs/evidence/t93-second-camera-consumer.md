# T93 — Second historical main-camera consumer
Owner test.zip camera CSVs, v0.51 and v0.53 main_aa_off_subresolution.
Both SHA-256 79df77a96ab80b1af5b9df89c96079a8047dea9b46cc7dd6e30848f255396586
and 196845743eaf42c213bb7811b97f8a67c6ac9438b6b3d68ed35807792804ebe0
appear four times per version: 16 observations in total, 8 each.
Slot 0, offset 480, physical 960 bytes, first constant 0, range 4096,
layout kind 1, main depth 2560x1440, sample count 1, viewport index 1.
In v0.53 every same-interval pair is consecutive in command ordinal,
has identical full_words_hex (mask 8191), and identical depth consumer
ordinal. This corroborates shared layout and camera values, NOT shared
buffer identity or independent input consumption.
Admit both exact SHA identities through existing live reflection of four
matrix fields/928-byte layout; same main depth, buffer range, no GS/HS/DS,
query epoch and context checks remain. Role mask and last consumer logged.
A later upload consumed by either exact shader folds into rendered state,
rather than being misidentified as a late pose. Distinct resources still
reject the frame. WARP regression covers both roles, changed digest,
same-buffer repeated draw and distinct-resource refusal.
No copied raw camera data, native address, viewmodel mask, live warp or
menu/NR changes. Camera producer and viewmodel ownership remain unproved.
