# T88 — Historical BGRA8 capture and HUD blend evidence
T85 15 historical joins used BGRA8. Admit exact typed BGRA8/RGBA8 UNORM
for SDR diagnostic capture, same frame/context/route. Native staging keeps
each format; CPU comparison maps logical RGB. D3D11 typed SRV returns
logical RGBA; SDR compositor always writes RGBA8 UAV. No BGRA UAV assumption,
sRGB reinterpretation or inferred alpha. Mixed typed layers allowed.
BGRA cannot begin private warp publication or submit private warp pass;
existing publishQualified still refuses BGRA. No live activation.
Tail counters by exact historical SHA 335bd390, 5983c82a, other:
draw binding and straight/premultiplied/other blend state, not pixel coverage.
Bounded diagnostic; no additional GPU readback for counters. Preserve
four-layer limit. WARP asymmetric BGRA scene/RGBA HUD test.
No NR/menu or HDR path changes. Private RTX and game verification pending.

T87 CI 49217954708: 4/5, Windows native build C2589 at nr_hdr_guard_policy.hpp:31 due to Windows max macro. Parenthesize std::max without changing the formula. BGRA no-HUD native pixel witness also tested with explicit refusal of private warp/publication. New CI pending.
