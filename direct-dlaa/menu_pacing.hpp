#pragma once
// Pass 290: frame cap for menus and loading screens only.
// FC4 renders its menus at ~1100 fps (0.9 ms per frame, trial 2026-12-15),
// which keeps the GPU and one CPU core at full load for nothing. Gameplay at
// 4K never comes close to 400 fps, so a frame whose work (time since the
// previous Present returned) stays under kFastMs for kEnterFrames frames in a
// row is a menu frame: Present is then delayed to kCapMs per frame (240 fps).
// One slower frame leaves the cap at once. Portable: times in milliseconds.
namespace fc4pace {
class MenuCap {
public:
    static constexpr double kFastMs = 2.5, kCapMs = 1000.0 / 240.0;
    static constexpr unsigned kEnterFrames = 60;
    // workMs: time spent since the previous Present returned (our wait
    // excluded). Returns how long to wait before this Present (0: none).
    double wait(double workMs) noexcept {
        if (!(workMs >= 0.0) || workMs >= kFastMs) { fast_ = 0; capped_ = false; return 0.0; }
        if (fast_ < kEnterFrames) ++fast_;
        if (fast_ >= kEnterFrames && !capped_) { capped_ = true; ++entries_; }
        return capped_ ? kCapMs - workMs : 0.0;
    }
    bool capped() const noexcept { return capped_; }
    unsigned entries() const noexcept { return entries_; }
private:
    unsigned fast_{}, entries_{};
    bool capped_{};
};
}
