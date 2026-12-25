// headphone_state_test — the pure decoder of os/headphone_state.hh, fed with the
// frames the WH-1000XM4 really sent (captured sessions in doc-sony-headphones,
// book/17_xm4Capabilities.tex). No Bluetooth, no hardware.
#undef NDEBUG
#include <cassert>
#include "os/headphone_state.hh"

using namespace headphones;

int main() {
    State s;
    // 05 01 0A "WH-1000XM4" -> model
    const uint8_t model[] = {0x05, 0x01, 0x0A, 'W','H','-','1','0','0','0','X','M','4'};
    assert(applyPayload(s, model, sizeof model) && s.model == "WH-1000XM4");
    const uint8_t fw[] = {0x05, 0x02, 0x05, '2','.','5','.','1'};
    assert(applyPayload(s, fw, sizeof fw) && s.firmware == "2.5.1");
    // 11 00 64 00 -> battery 100 %, not charging
    const uint8_t bat[] = {0x11, 0x00, 0x64, 0x00};
    assert(applyPayload(s, bat, sizeof bat) && s.battery == 100 && !s.charging);
    // 67 02 01 02 02 01 00 00 -> noise cancelling (dual)
    const uint8_t nc[] = {0x67, 0x02, 0x01, 0x02, 0x02, 0x01, 0x00, 0x00};
    assert(applyPayload(s, nc, sizeof nc) && s.noise == NoiseMode::NoiseCancelling);
    // ambient on, level 10 (the layout our builder sends)
    const uint8_t amb[] = {0x67, 0x02, 0x11, 0x01, 0x00, 0x01, 0x00, 0x0A};
    assert(applyPayload(s, amb, sizeof amb) && s.noise == NoiseMode::Ambient && s.ambientLevel == 10);
    const uint8_t off[] = {0x67, 0x02, 0x00, 0x02, 0x00, 0x01, 0x00, 0x00};
    assert(applyPayload(s, off, sizeof off) && s.noise == NoiseMode::Off && s.ambientLevel == -1);
    // 57 01 00 06 0A*6 -> equaliser preset 0 (off)
    const uint8_t eq[] = {0x57, 0x01, 0x00, 0x06, 10, 10, 10, 10, 10, 10};
    assert(applyPayload(s, eq, sizeof eq) && s.eqPreset == 0);
    // 19 00 00 -> codec indicator byte
    const uint8_t codec[] = {0x19, 0x00, 0x00};
    assert(applyPayload(s, codec, sizeof codec) && s.codecIndicator == 0);

    // Rejects: truncated, unknown id, wrong length. State must not move.
    State before = s;
    const uint8_t trunc[] = {0x11, 0x00, 0x64};
    assert(!applyPayload(s, trunc, sizeof trunc));
    const uint8_t unknown[] = {0x7E, 0x00, 0x01};
    assert(!applyPayload(s, unknown, sizeof unknown));
    assert(!applyPayload(s, nullptr, 0));
    assert(s.battery == before.battery && s.noise == before.noise);

    // The initial requests are reads only (even ids in table 1: GET).
    size_t n = 0;
    const Request* r = initialRequests(&n);
    assert(n > 0);
    for (size_t i = 0; i < n; ++i) assert((r[i].bytes[0] & 1) == 0);
    return 0;
}
