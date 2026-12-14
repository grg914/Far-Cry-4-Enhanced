// Compile/link check only. No device creation, NGX initialization or game.
#include "../direct-dlaa/hybrid_backend_factory.hpp"
int main() {
    auto* pre=fc4direct::createHybridPreBackend(false);
    auto* post=fc4direct::createHybridPostBackend(true);
    auto* sr=fc4direct::createHybridSrBackend(false);
    const bool ok=pre&&post&&sr&&pre!=post&&pre!=sr&&post!=sr;
    // These are uninitialized owners: never exercised, no GPU work.
    delete pre;delete post;delete sr;
    return ok?0:1;
}
