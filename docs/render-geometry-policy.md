# Full-frame aspect protection

The DLSS adapter now rejects disproportionate input/output dimensions before
setting options, and rechecks dimensions before frame submission. It also
requires a finite camera aspect within 1% of the output aspect and a vertical
FOV in radians strictly between 0 and pi. One percent is a conservative project
tolerance for small alignment differences, not a documented SDK limit.
A mismatched camera projection or render extent follows the existing native
fallback. Cropped/letterboxed and non-full-frame render targets remain
unsupported until explicit viewport metadata is available. This does not
correct the original game HUD, alter projection matrices, or enable DLSS.

4K Quality target 2560x1440 -> 3840x2160 is accepted. 1440x1080 -> 3840x2160
is rejected rather than stretched. Tests include rounded extents, invalid
angles, invalid aspect and non-finite inputs. A live Dunia integration is
still missing.
