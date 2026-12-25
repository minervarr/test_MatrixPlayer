// pipewire_codec_test — the pure half of os/pipewire_codec.hh: list parsing, ranking and the card
// name. The sample lists follow the format string PipeWire's pulse module prints
// ({"name":"..","description":".."}); no card and no process is involved.
#undef NDEBUG
#include <cassert>
#include "os/pipewire_codec.hh"

int main() {
    using namespace pwcodec;
    assert(cardNameFromMac("88:C9:E8:97:82:FD") == "bluez_card.88_C9_E8_97_82_FD");
    assert(cardNameFromMac("88:c9:e8:97:82:fd") == "bluez_card.88_C9_E8_97_82_FD");
    assert(cardNameFromMac("").empty());
    assert(cardNameFromMac("88:C9:E8:97:82").empty());
    assert(cardNameFromMac("88-C9-E8-97-82-FD").empty());
    assert(cardNameFromMac("ZZ:C9:E8:97:82:FD").empty());

    const std::string list = "[ {\"name\":\"1\",\"description\":\"SBC\"}, "
                             "{\"name\":\"2\",\"description\":\"AAC\"}, "
                             "{\"name\":\"7\",\"description\":\"LDAC\"}, "
                             "{ \"name\" : \"5\", \"description\" : \"aptX HD\" } ]";
    auto v = parseCodecList(list);
    assert(v.size() == 4 && v[0].name == "1" && v[2].description == "LDAC" && v[3].name == "5");
    const Entry* best = pickBest(v);
    assert(best && best->name == "7" && best->description == "LDAC");   // LDAC wins

    auto noLdac = parseCodecList("[{\"name\":\"1\",\"description\":\"SBC\"},{\"name\":\"4\",\"description\":\"aptX\"},"
                                 "{\"name\":\"6\",\"description\":\"aptX HD\"}]");
    assert(pickBest(noLdac)->name == "6");                              // aptX HD over aptX over SBC

    assert(parseCodecList("").empty());
    assert(parseCodecList("not json").empty());
    assert(parseCodecList("[{\"name\":\"1\"}]").empty());                // description missing: dropped
    assert(pickBest(parseCodecList("[{\"name\":\"9\",\"description\":\"Mystery\"}]")) == nullptr);
    assert(pickBest({}) == nullptr);

    assert(parseCurrent("\"7\"") == "7");
    assert(parseCurrent("  7 \n") == "7");
    assert(parseCurrent("").empty());
    return 0;
}
