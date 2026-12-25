// a2dp_vendor_test — LDAC / aptX / aptX HD from the first six bytes of the
// transport Configuration blob (little-endian vendor id + codec id).
#undef NDEBUG
#include <cassert>
#include "os/a2dp_vendor.hh"

int main() {
    using namespace a2dpvendor;
    const uint8_t ldac[]   = {0x2D, 0x01, 0x00, 0x00, 0xAA, 0x00, 0x20, 0x01};  // Sony, LDAC, + caps
    const uint8_t aptx[]   = {0x4F, 0x00, 0x00, 0x00, 0x01, 0x00, 0xFF};
    const uint8_t aptxhd[] = {0xD7, 0x00, 0x00, 0x00, 0x24, 0x00, 0xFF};
    assert(classify(ldac, sizeof ldac) == Vendor::Ldac);
    assert(classify(aptx, sizeof aptx) == Vendor::AptX);
    assert(classify(aptxhd, sizeof aptxhd) == Vendor::AptXHd);

    const uint8_t other[]  = {0x2D, 0x01, 0x00, 0x00, 0xAB, 0x00};   // Sony, another codec id
    const uint8_t wrongv[] = {0x2E, 0x01, 0x00, 0x00, 0xAA, 0x00};   // right codec id, wrong vendor
    const uint8_t shortb[] = {0x2D, 0x01, 0x00, 0x00, 0xAA};         // five bytes
    assert(classify(other, sizeof other) == Vendor::Unknown);
    assert(classify(wrongv, sizeof wrongv) == Vendor::Unknown);
    assert(classify(shortb, sizeof shortb) == Vendor::Unknown);
    assert(classify(nullptr, 0) == Vendor::Unknown);
    return 0;
}
