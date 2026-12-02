#include "gate.hpp"
int main() {
    fc4native::Gate gate;
    if (gate.take()) return 1;
    gate.bind(true); gate.bind(false);
    if (gate.take() || gate.remaining()!=32) return 2;
    for (unsigned i=0;i<32;++i) {
        gate.bind(true);
        if (!gate.take() || gate.take()) return 3;
    }
    gate.bind(true);
    return gate.take() || gate.remaining()!=0 ? 4 : 0;
}
