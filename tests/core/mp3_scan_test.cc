// The scanner indexes .mp3: ID3v2.3 / ID3v2.4 tags, an ID3v1-only file, the
// Xing/Info frame count versus the bitrate estimate, and garbage that must be
// dropped rather than crash. Every fixture is written by this test from bytes
// (MPEG-1 Layer III, 128 kbps, 44.1 kHz = header FF FB 90 64, 417-byte frames),
// so there are no binary assets and nothing to skip (the usual exit-77 for
// missing assets never applies).
#undef NDEBUG
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <unistd.h>

#include "core/library.h"

namespace stdfs = std::filesystem;
using Bytes = std::vector<unsigned char>;

namespace {

void put(Bytes& b, const std::string& s) { b.insert(b.end(), s.begin(), s.end()); }
void putBytes(Bytes& b, const Bytes& s) { b.insert(b.end(), s.begin(), s.end()); }

Bytes syncsafe(uint32_t n) {
    return {(unsigned char)((n >> 21) & 0x7F), (unsigned char)((n >> 14) & 0x7F),
            (unsigned char)((n >> 7) & 0x7F), (unsigned char)(n & 0x7F)};
}
Bytes be32(uint32_t n) {
    return {(unsigned char)(n >> 24), (unsigned char)(n >> 16),
            (unsigned char)(n >> 8), (unsigned char)n};
}

Bytes frame(const std::string& id, const Bytes& body, bool v24) {
    Bytes f;
    put(f, id);
    putBytes(f, v24 ? syncsafe((uint32_t)body.size()) : be32((uint32_t)body.size()));
    f.push_back(0); f.push_back(0);
    putBytes(f, body);
    return f;
}
Bytes textBody(unsigned char enc, const Bytes& text) {
    Bytes b{enc};
    putBytes(b, text);
    return b;
}
Bytes latin1(const std::string& s) { return Bytes(s.begin(), s.end()); }
Bytes utf16(const std::string& ascii, bool bom, bool be) {
    Bytes b;
    if (bom) { if (be) { b.push_back(0xFE); b.push_back(0xFF); } else { b.push_back(0xFF); b.push_back(0xFE); } }
    for (char c : ascii) {
        if (be) { b.push_back(0); b.push_back((unsigned char)c); }
        else    { b.push_back((unsigned char)c); b.push_back(0); }
    }
    return b;
}

Bytes id3v2(int major, const Bytes& frames, size_t padding = 0, unsigned flags = 0) {
    Bytes t{'I', 'D', '3', (unsigned char)major, 0, (unsigned char)flags};
    putBytes(t, syncsafe((uint32_t)(frames.size() + padding)));
    putBytes(t, frames);
    t.insert(t.end(), padding, 0);
    return t;
}

Bytes audioFrame() {
    Bytes f(417, 0);
    f[0] = 0xFF; f[1] = 0xFB; f[2] = 0x90; f[3] = 0x64;
    return f;
}
Bytes audio(int n) {
    Bytes a;
    for (int i = 0; i < n; i++) putBytes(a, audioFrame());
    return a;
}
Bytes xingFrame(uint32_t frames) {
    Bytes f = audioFrame();
    // MPEG-1 stereo: Xing tag sits after 4 header + 32 side-info bytes.
    f[36] = 'I'; f[37] = 'n'; f[38] = 'f'; f[39] = 'o';
    f[40] = f[41] = f[42] = 0; f[43] = 1;   // flags: frame count present
    Bytes n = be32(frames);
    for (int i = 0; i < 4; i++) f[44 + i] = n[i];
    return f;
}

void write(const stdfs::path& p, const Bytes& b) {
    stdfs::create_directories(p.parent_path());
    std::ofstream o(p, std::ios::binary);
    o.write((const char*)b.data(), (std::streamsize)b.size());
}

const Track* find(const std::vector<Album>& albums, const std::string& suffix) {
    for (const auto& a : albums)
        for (const auto& t : a.tracks)
            if (t.filePath.size() >= suffix.size() &&
                t.filePath.compare(t.filePath.size() - suffix.size(), suffix.size(), suffix) == 0)
                return &t;
    return nullptr;
}

} // namespace

int main() {
    const stdfs::path root = stdfs::temp_directory_path() /
                             ("mp3_scan_test_" + std::to_string(getpid()));
    stdfs::remove_all(root);

    // 1. ID3v2.3, Latin-1 + UTF-16 with BOM, no Xing: duration from bitrate.
    {
        Bytes fr;
        putBytes(fr, frame("TIT2", textBody(0, latin1("Caf\xE9 Song")), false));  // e-acute
        putBytes(fr, frame("TPE1", textBody(1, utf16("Artist23", true, false)), false));
        putBytes(fr, frame("TPE2", textBody(1, utf16("AlbArtist", true, true)), false));
        putBytes(fr, frame("TALB", textBody(0, latin1("Album23")), false));
        putBytes(fr, frame("TRCK", textBody(0, latin1("3/12")), false));
        putBytes(fr, frame("TPOS", textBody(0, latin1("2/2")), false));
        putBytes(fr, frame("TYER", textBody(0, latin1("1999")), false));
        putBytes(fr, frame("TCON", textBody(0, latin1("(17)")), false));
        Bytes f = id3v2(3, fr, 64);
        putBytes(f, audio(100));
        write(root / "a/v23.mp3", f);
    }
    // 2. ID3v2.4 with UTF-8 / UTF-16BE, a big APIC to skip, extended header, Xing.
    {
        Bytes fr;
        putBytes(fr, frame("APIC", Bytes(200000, 0x41), true));  // never read
        putBytes(fr, frame("TIT2", textBody(3, latin1("Tr\xC3\xA4""ck")), true));    // UTF-8
        putBytes(fr, frame("TPE1", textBody(2, utf16("Art24", false, true)), true));
        putBytes(fr, frame("TALB", textBody(3, latin1("Alb24")), true));
        putBytes(fr, frame("TRCK", textBody(3, latin1("7")), true));
        putBytes(fr, frame("TDRC", textBody(3, latin1("2004-05-06")), true));
        putBytes(fr, frame("TCON", textBody(3, latin1("Shoegaze")), true));
        Bytes ext{0, 0, 0, 6, 1, 0};   // v2.4 extended header: syncsafe size 6
        Bytes body = ext;
        putBytes(body, fr);
        Bytes f = id3v2(4, body, 0, 0x40);
        putBytes(f, xingFrame(1000));
        putBytes(f, audio(5));
        write(root / "b/v24.mp3", f);
    }
    // 3. ID3v1 only (v1.1 track number, genre index 17 = Rock).
    {
        Bytes f = audio(20);
        Bytes v1(128, 0);
        v1[0] = 'T'; v1[1] = 'A'; v1[2] = 'G';
        auto set = [&](int off, const std::string& s) { for (size_t i = 0; i < s.size(); i++) v1[off + i] = s[i]; };
        set(3, "V1 Title"); set(33, "V1 Artist"); set(63, "V1 Album"); set(93, "1987");
        v1[125] = 0; v1[126] = 9; v1[127] = 17;
        putBytes(f, v1);
        write(root / "c/v1only.mp3", f);
    }
    // 4. Garbage and truncations: must not crash; garbage gets no sample rate.
    write(root / "d/garbage.mp3", Bytes(5000, 0x5A));
    write(root / "e/trunc_tag.mp3", Bytes{'I', 'D', '3', 4, 0, 0, 0, 0x7F, 0x7F, 0x7F, 'T', 'I', 'T', '2'});
    write(root / "f/empty.mp3", Bytes{});
    {
        Bytes fr = frame("TIT2", textBody(0, latin1("x")), true);
        Bytes f = id3v2(4, fr);
        f[8] = 0x7F;                      // tag claims far more than the file holds
        write(root / "g/lying_size.mp3", f);
    }

    const auto albums = scanLibrary(root.string());

    const Track* a = find(albums, "v23.mp3");
    assert(a);
    assert(a->title == "Caf\xC3\xA9 Song");
    assert(a->artist == "Artist23");
    assert(a->albumArtist == "AlbArtist");
    assert(a->album == "Album23");
    assert(a->trackNumber == 3 && a->discNumber == 2);
    assert(a->year == 1999);
    assert(a->genre == "Rock");
    assert(a->sampleRate == 44100 && a->channels == 2);
    assert(a->durationMs == 100 * 417 * 8 * 1000 / 128000);   // 2606

    const Track* b = find(albums, "v24.mp3");
    assert(b);
    assert(b->title == "Tr\xC3\xA4""ck");
    assert(b->artist == "Art24");
    assert(b->album == "Alb24");
    assert(b->trackNumber == 7);
    assert(b->year == 2004);
    assert(b->genre == "Shoegaze");
    assert(b->sampleRate == 44100 && b->channels == 2);
    assert(b->durationMs == 1000 * 1152 * 1000 / 44100);       // Xing, not bytes

    const Track* c = find(albums, "v1only.mp3");
    assert(c);
    assert(c->title == "V1 Title" && c->artist == "V1 Artist" && c->album == "V1 Album");
    assert(c->year == 1987 && c->trackNumber == 9 && c->genre == "Rock");
    assert(c->sampleRate == 44100);
    assert(c->durationMs == 20 * 417 * 8 * 1000 / 128000);     // v1 trailer excluded

    // Unparseable files: title falls back to the stem, nothing readable.
    const Track* g = find(albums, "garbage.mp3");
    assert(g && g->title == "garbage" && g->sampleRate == 0);
    const Track* tt = find(albums, "trunc_tag.mp3");
    assert(!tt || tt->sampleRate == 0);
    const Track* ls = find(albums, "lying_size.mp3");
    assert(!ls || ls->sampleRate == 0);

    // The parallel/incremental path drops what could not be read.
    const auto par = scanLibraryParallel(root.string());
    assert(find(par, "v23.mp3") && find(par, "v24.mp3") && find(par, "v1only.mp3"));
    assert(!find(par, "garbage.mp3") && !find(par, "empty.mp3"));

    stdfs::remove_all(root);
    std::printf("mp3_scan_test: all assertions passed\n");
    return 0;
}
