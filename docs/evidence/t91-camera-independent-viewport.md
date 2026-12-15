# T91 — Independent camera diagnostic and multi-viewport historical join
T90 CI 49220556611 5/5. Re-read owner test.zip: all 15 consecutive
130fccec -> 1f572a8b events from v0.47/.49/.50/.51/.53 active reports
record viewport_count=5 on both producer and consumer. Compose RT0
2560x1440 BGRA8 plus R8 MRT; counts do not establish viewport selection.
Use real full viewport array, require full-size viewport zero and depth
range, allow multi-viewport diagnostic join only. Multi-viewport Final
Blit capture explicitly cannot publish or dispatch private live warp.
T89 HDR reference promotion still requires single viewport; do not
assume VS viewport index or full coverage. Log observed count.
Camera diagnostic previously depended on a successful SDR capture and
shared color attempt budget. Independently seal observed camera buffer
on the exact owner chain Present and query epoch, record color_paired=0
if unavailable, never export that observation as a live pose. Keep
existing strict seal and currentCpuObservation contract. Historical
instruction comparison may now run for observed camera alone. No
native getter, input-consumption proof, inferred viewmodel mask or
Frame Warp activation. WARP regression checks camera-only CPU/GPU
evidence, multi-viewport admission and publication refusal.
No menu/NR changes; actual game evidence and CI pending.
