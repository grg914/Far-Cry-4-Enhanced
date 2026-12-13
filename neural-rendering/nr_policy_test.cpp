#include "nr_policy.hpp"
#include <cstdio>
#include <cstdint>
#include <array>
#include <limits>
using namespace fc4nr;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)
struct Mock final : Backend {
    Capability caps{true,true,true};
    int probes{}, calls{};
    bool reset{}, complete{true}, ordered{true}, written{true};
    bool wrongIdentity{}, wrongStamp{}, wrongAdapter{}, wrongExtent{};
    Status status{Status::complete};
    Capability capability() noexcept override { ++probes; return caps; }
    Result evaluate(const Frame& f, bool r) noexcept override {
        ++calls; reset = r;
        auto out = f.candidate;
        if (wrongIdentity) out.allocation = f.reference.allocation;
        if (wrongStamp) ++out.stamp.frame;
        if (wrongAdapter) ++out.adapter;
        if (wrongExtent) ++out.extent.width;
        return {complete ? status : Status::failed, out, written, ordered};
    }
};
static Frame frame(std::uint64_t n = 1, std::uint64_t epoch = 1) {
    Frame f{};
    f.stamp = {epoch,n};
    f.renderExtent = {2560,1440}; f.outputExtent = {3840,2160};
    f.reference = {1,7,f.outputExtent,f.stamp};
    f.candidate = {2,7,f.outputExtent,f.stamp};
    f.srSucceeded = f.hudFree = f.queriesSafe = f.ownershipSafe = f.inputsOrdered = true;
    return f;
}
static void disabled_and_capability() {
    Mock m; Controller off;
    for (std::uint64_t i = 0; i < 600; ++i) {
        const auto d = off.select(frame(i), &m);
        CHECK(d.reason == Reason::disabled && !d.useCandidate);
    }
    CHECK(m.probes == 0 && m.calls == 0);
    Controller missing({true});
    CHECK(missing.select(frame(), nullptr).reason == Reason::no_backend);
    CHECK(missing.select(frame(2), &m).reason == Reason::session_disabled);
    for (int i = 0; i < 3; ++i) {
        Mock b; Controller c({true});
        if (i == 0) b.caps.authorizedApi = false;
        if (i == 1) b.caps.supportedDevice = false;
        if (i == 2) b.caps.compatibleSession = false;
        CHECK(c.select(frame(), &b).reason == Reason::unavailable);
        CHECK(c.select(frame(2), &b).reason == Reason::session_disabled);
        CHECK(b.probes == 1 && b.calls == 0);
    }
}
static void frame_guards() {
    for (int i = 0; i < 17; ++i) {
        Mock m; Controller c({true}); auto f = frame();
        switch (i) {
        case 0: f.srSucceeded = false; break;
        case 1: f.hudFree = false; break;
        case 2: f.queriesSafe = false; break;
        case 3: f.ownershipSafe = false; break;
        case 4: f.inputsOrdered = false; break;
        case 5: f.stamp.epoch = 0; break;
        case 6: f.renderExtent.width = 0; break;
        case 7: f.outputExtent.height = 0; break;
        case 8: f.reference.allocation = 0; break;
        case 9: f.candidate.allocation = 0; break;
        case 10: f.candidate.allocation = f.reference.allocation; break;
        case 11: f.reference.adapter = 0; break;
        case 12: ++f.candidate.adapter; break;
        case 13: ++f.candidate.extent.height; break;
        case 14: ++f.reference.stamp.frame; break;
        case 15: ++f.candidate.stamp.frame; break;
        case 16: ++f.reference.extent.width; break;
        }
        const auto d = c.select(f,&m);
        CHECK(d.reason == Reason::unsafe_frame && !d.useCandidate);
        CHECK(m.probes == 0 && m.calls == 0);
        CHECK(c.select(frame(2),&m).resetHistory);
    }
}
static void history_and_session() {
    Mock m, other; Controller c({true});
    CHECK(c.select(frame(),&m).resetHistory && m.reset);
    for (std::uint64_t i=2; i<=600; ++i) {
        const auto d = c.select(frame(i),&m);
        CHECK(d.useCandidate && !d.resetHistory && !m.reset);
    }
    CHECK(m.probes == 1 && m.calls == 600);
    CHECK(c.select(frame(600),&m).reason == Reason::stale_frame);
    CHECK(m.calls == 600);
    CHECK(c.select(frame(601),&m).resetHistory);
    CHECK(c.select(frame(603),&m).resetHistory); // missed frame
    auto f = frame(604); f.reset = true;
    CHECK(c.select(f,&m).resetHistory);
    f = frame(605); f.renderExtent = {1920,1080};
    CHECK(c.select(f,&m).resetHistory);
    f = frame(606); f.renderExtent = {1920,1080}; f.outputExtent = {1920,1080};
    f.reference.extent = f.candidate.extent = f.outputExtent;
    const auto changedOutput = c.select(f,&m);
    CHECK(changedOutput.useCandidate && changedOutput.resetHistory && m.reset);
    // Output-only change above is legal. Invalid geometry must not submit.
    f = frame(607); f.outputExtent = {1920,1080};
    f.reference.extent = f.candidate.extent = f.outputExtent;
    const auto beforeInvalid = m.calls;
    const auto refused = c.select(f,&m);
    CHECK(refused.reason == Reason::unsafe_frame && !refused.useCandidate);
    CHECK(m.calls == beforeInvalid);
    const auto recovered = c.select(frame(607),&m);
    CHECK(recovered.useCandidate && recovered.resetHistory && m.reset);
    CHECK(c.select(frame(1,2),&m).resetHistory);
    CHECK(c.select(frame(900,1),&m).reason == Reason::stale_frame);
    CHECK(c.select(frame(2,2),&m).resetHistory);
    f = frame(3,2); f.hudFree = false;
    CHECK(!c.select(f,&m).useCandidate);
    CHECK(c.select(frame(4,2),&m).resetHistory);
    CHECK(c.select(frame(5,2),&other).reason == Reason::unavailable);
    CHECK(other.probes == 0 && other.calls == 0);
    CHECK(c.select(frame(6,2),&m).reason == Reason::session_disabled);
    Mock moved; Controller a({true});
    CHECK(a.select(frame(),&moved).useCandidate);
    f = frame(2); f.reference.adapter = f.candidate.adapter = 8;
    CHECK(a.select(f,&moved).reason == Reason::unavailable);
    CHECK(moved.probes == 1 && moved.calls == 1);
    CHECK(a.select(frame(3),&moved).reason == Reason::session_disabled);
    Mock wrap; Controller w({true});
    CHECK(w.select(frame((std::numeric_limits<std::uint64_t>::max)()),&wrap).useCandidate);
    CHECK(w.select(frame(0),&wrap).reason == Reason::stale_frame);
    CHECK(w.select(frame(0,2),&wrap).resetHistory);
}
static void failure_and_selection() {
    for (int i=0; i<8; ++i) {
        Mock m; Controller c({true});
        CHECK(c.select(frame(),&m).useCandidate);
        switch (i) {
        case 0: m.status = Status::failed; break;
        case 1: m.status = Status::pending; break;
        case 2: m.written = false; break;
        case 3: m.ordered = false; break;
        case 4: m.wrongIdentity = true; break;
        case 5: m.wrongStamp = true; break;
        case 6: m.wrongAdapter = true; break;
        case 7: m.wrongExtent = true; break;
        }
        const std::array<unsigned,4> reference{{1,2,3,4}}, candidate{{9,8,7,6}};
        const auto d = c.select(frame(2),&m);
        CHECK(!d.useCandidate && d.reason == (i < 2 ? Reason::evaluation_failed : Reason::output_unproven));
        // Synthetic selection only; actual D3D11 pixel preservation is a later gate.
        const auto& published = d.useCandidate ? candidate : reference;
        CHECK(published == reference);
        CHECK(c.select(frame(3),&m).reason == Reason::session_disabled);
        CHECK(m.calls == 2);
    }
}
static void placement_contract() {
    Mock m; Controller c({true,Placement::preSR});
    auto f=frame();
    f.preparedScene=true;
    CHECK(c.select(f,&m).reason==Reason::unsafe_frame);
    f.srSucceeded=false;
    CHECK(c.select(f,&m).reason==Reason::unsafe_frame);
    f.reference.extent=f.candidate.extent=f.renderExtent;
    f.preparedScene=false;
    CHECK(c.select(f,&m).reason==Reason::unsafe_frame);
    CHECK(m.calls==0 && m.probes==0);
    f.preparedScene=true;
    CHECK(c.select(f,&m).useCandidate && m.reset);
    f.stamp.frame=2; f.reference.stamp=f.candidate.stamp=f.stamp;
    CHECK(c.select(f,&m).useCandidate && !m.reset);
    f.stamp.frame=3; f.reference.stamp=f.candidate.stamp=f.stamp;
    f.outputExtent={1920,1080};
    CHECK(c.select(f,&m).reason==Reason::unsafe_frame);
    f.outputExtent={3840,2160};
    CHECK(c.select(f,&m).useCandidate && m.reset);
    f.stamp.frame=4; f.reference.stamp=f.candidate.stamp=f.stamp;
    m.written=false;
    CHECK(c.select(f,&m).reason==Reason::output_unproven);
    CHECK(c.select(f,&m).reason==Reason::session_disabled);
    Mock p; Controller post({true});
    f=frame(); f.preparedScene=true; f.srSucceeded=false;
    CHECK(post.select(f,&p).reason==Reason::unsafe_frame && p.calls==0);
    f.srSucceeded=true;
    CHECK(post.select(f,&p).useCandidate);
    Controller off({false,Placement::preSR});
    CHECK(off.select(f,&p).reason==Reason::disabled && p.calls==1);
    Mock invalid; Controller bad({true,static_cast<Placement>(99)});
    CHECK(bad.select(f,&invalid).reason==Reason::unsafe_frame && invalid.calls==0 && invalid.probes==0);
}
int main() {
    placement_contract();
    disabled_and_capability(); frame_guards(); history_and_session(); failure_and_selection();
    if (!failures) std::puts("NR1 policy: default-off, capability, resource, history and fallback checks passed");
    return failures ? 1 : 0;
}
