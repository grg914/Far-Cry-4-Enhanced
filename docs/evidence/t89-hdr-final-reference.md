# T89 — Final Blit HDR reference with bounded failed-presenter diagnostic
T88 CI 49218841220 5/5. Existing HDR presenter rejects a compose reference
smaller than the output; old traces have 15 exact consecutive compose RT0
to Final Blit t0 joins. Within explicit latewarp capture opt-in, retain
the existing compose reference and optionally copy the actual selected
backbuffer immediately after a matching Final Blit (separate slot 3).
Requires same completed chain/frame stamp, actual compose source identity,
strictly larger reference, matching typed UNORM views, full viewport,
single RT, no DSV/predication/active queries, observed overwrite blend
and raster states, no GS/HS/DS, consecutive draw and query epoch. No
SubResolution path change; existing native enlarge route separate.
Presenter may select slot 3 for its existing SDR difference heuristic;
this is not proof of full raster coverage or independent HUD alpha,
and not permission to invoke Latewarp. No new HDR curve or NGX call.
If the presenter fails to start, collect up to 8 eligible source frames
with capture opt-in, without setting gHdrCapture or changing final post.
Skip failed-presenter probe when final post is requested. Log actual
reference format/dimensions and final_blit_ref. No new swapchain/retry.
Pure admission regressions run before optional WARP presentation skip.
Actual E_ACCESSDENIED cause and native late pose/viewmodel remain open.
No menu/NR changes; Windows/private/game test pending.
