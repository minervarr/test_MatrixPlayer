// SPDX-License-Identifier: AGPL-3.0-only
// P4.5 micro-benchmark: where (if anywhere) does vk_compute beat Matrix_Player's CPU path?
// Built only when vk_compute is found (VKC_AVAILABLE). Never ships; it exists to produce the numbers in
// docs/vkc_p45.tex and TODO.md. Usage: matrix_vkc_bench [reps]
//
//   1. Album art: the real CPU path (decodeImageScaled: DCT-scaled JPEG decode + Magic Kernel Sharp
//      resample) vs. a GPU resample of the same kernel, at the grid's tile sizes.
//   2. Spectrum FFT: Matrix_Player has NO visualiser FFT today; a hypothetical 2048-point frame is timed
//      only to record what a future one would cost.
//   3. EQ convolution: Matrix_Player's EQ is an IIR biquad cascade (no FIR / convolver), so there is
//      nothing to compare; not benchmarked.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include <turbojpeg.h>

#include "img_decode.hh"
#include "vkc/blocks.hh"
#include "vkc/context.hh"

namespace {
const uint32_t kResizeH[] =
#include "resize_h.inc"
;
const uint32_t kResizeV[] =
#include "resize_v.inc"
;

using Clock = std::chrono::steady_clock;
double msSince(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

double median(std::vector<double> v) { std::sort(v.begin(), v.end()); return v[v.size() / 2]; }

template <class F>
double timeIt(int reps, F&& f) {
    std::vector<double> t;
    f();  // warm-up
    for (int i = 0; i < reps; i++) { auto t0 = Clock::now(); f(); t.push_back(msSince(t0)); }
    return median(t);
}

// Photo-like RGBA: smooth gradients + a few sinusoids + mild noise (pure noise would make a JPEG unrealistically slow).
std::vector<uint8_t> makeImage(int w, int h) {
    std::vector<uint8_t> px((size_t)w * h * 4);
    std::mt19937 rng(1);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t* p = &px[((size_t)y * w + x) * 4];
            double u = (double)x / w, v = (double)y / h;
            p[0] = (uint8_t)(127 + 90 * std::sin(u * 17 + v * 3) + (rng() % 9));
            p[1] = (uint8_t)(127 + 90 * std::sin(v * 23 - u * 5) + (rng() % 9));
            p[2] = (uint8_t)(255 * u * v + (rng() % 9));
            p[3] = 255;
        }
    return px;
}

std::vector<uint8_t> encodeJpeg(const std::vector<uint8_t>& rgba, int w, int h) {
    tjhandle tj = tjInitCompress();
    unsigned char* out = nullptr; unsigned long sz = 0;
    tjCompress2(tj, rgba.data(), w, 0, h, TJPF_RGBA, &out, &sz, TJSAMP_420, 90, 0);
    std::vector<uint8_t> v(out, out + sz);
    tjFree(out); tjDestroy(tj);
    return v;
}

struct Gpu {
    std::unique_ptr<vkc::Context> ctx;
    std::unique_ptr<vkc::Device> dev;
    std::unique_ptr<vkc::Kernel> kh, kv;
    std::string name;
    double initMs = 0, kernelColdMs = 0;
};

std::unique_ptr<vkc::Buffer> mk(vkc::Device& d, size_t bytes) {
    vkc::BufferDesc bd; bd.size = std::max<size_t>(bytes, 16);
    auto b = d.create_buffer(bd);
    return b.ok() ? std::move(b.value()) : nullptr;
}

struct GpuResize {
    double up = 0, k = 0, down = 0;
    std::vector<uint8_t> out;
};

bool gpuResize(Gpu& g, const uint8_t* src, int sw, int sh, int dw, int dh, GpuResize& r) {
    auto bs = mk(*g.dev, (size_t)sw * sh * 4), bt = mk(*g.dev, (size_t)dw * sh * 16), bd = mk(*g.dev, (size_t)dw * dh * 4);
    if (!bs || !bt || !bd) return false;
    int push[4] = {sw, sh, dw, dh};
    auto t0 = Clock::now();
    if (!g.dev->upload(*bs, src, (size_t)sw * sh * 4).ok()) return false;
    r.up = msSince(t0);
    t0 = Clock::now();
    if (!g.dev->run(*g.kh, {(uint32_t)((dw + 7) / 8), (uint32_t)((sh + 7) / 8), 1}, {bs.get(), bt.get()}, push, sizeof push).ok()) return false;
    if (!g.dev->run(*g.kv, {(uint32_t)((dw + 7) / 8), (uint32_t)((dh + 7) / 8), 1}, {bt.get(), bd.get()}, push, sizeof push).ok()) return false;
    r.k = msSince(t0);
    r.out.resize((size_t)dw * dh * 4);
    t0 = Clock::now();
    if (!g.dev->download(*bd, r.out.data(), r.out.size()).ok()) return false;
    r.down = msSince(t0);
    return true;
}

void benchGpu(int index, const vkc::Capabilities& cap, vkc::Context& ctx, int reps,
              const std::vector<uint8_t>& jpeg, const std::vector<uint8_t>& full, int W) {
    Gpu g;
    g.name = cap.name;
    std::printf("\n=== GPU %d: %s (%s) ===\n", index, cap.name.c_str(), cap.kind == vkc::DeviceKind::Discrete ? "discrete" : "integrated");
    auto t0 = Clock::now();
    vkc::DeviceRequirements req; req.force_index = index; req.need_timeline_semaphore = false; req.cache_dir = "-";
    auto dr = ctx.create_device(req);
    if (!dr.ok()) { std::printf("device failed: %s\n", dr.status().message.c_str()); return; }
    g.dev = std::move(dr.value());
    g.initMs = msSince(t0);
    auto mkSet = [](const char* n, const uint32_t* w, size_t cnt) {
        vkc::KernelSet s{n, {}};
        vkc::KernelVariant v; v.name = n; v.code = {w, cnt}; v.push_constant_bytes = 16; v.storage_buffers = 2;
        v.local_size[0] = 8; v.local_size[1] = 8; v.local_size[2] = 1;
        v.precision = vkc::Precision::Fast;
        s.variants.push_back(v); return s;
    };
    vkc::KernelOptions ko; ko.precision = vkc::Precision::Fast;
    t0 = Clock::now();
    auto kh = g.dev->create_kernel(mkSet("resize_h", kResizeH, sizeof kResizeH / 4), ko);
    auto kv = g.dev->create_kernel(mkSet("resize_v", kResizeV, sizeof kResizeV / 4), ko);
    g.kernelColdMs = msSince(t0);
    if (!kh.ok() || !kv.ok()) { std::printf("kernel failed\n"); return; }
    g.kh = std::move(kh.value()); g.kv = std::move(kv.value());
    std::printf("init: Context+Device %.1f ms (Context was created once before), pipelines (cold, no disk cache) %.1f ms\n",
                g.initMs, g.kernelColdMs);
    // first-call cost: first resize includes lazy allocation / first submit
    {
        GpuResize r; t0 = Clock::now();
        gpuResize(g, full.data(), W, W, 240, 240, r);
        std::printf("first resize call (3000->240, incl. buffer alloc, upload %.1f, kernels %.1f, download %.1f): %.1f ms\n",
                    r.up, r.k, r.down, msSince(t0));
    }
    (void)jpeg;

    std::printf("\nResample only (MKS2013, RGBA8), ms median of %d. CPU = resampleRGBA (multithreaded, as shipped).\n", reps);
    std::printf("%-14s %9s | %8s | %8s %8s %8s %8s | %s\n", "src->dst", "CPU", "GPU tot", "upload", "kernel", "download", "", "maxdiff/LSB");
    const int srcs[] = {3000, 1500, 750, 375};
    const int dsts[] = {160, 240, 320, 480};
    for (int s : srcs) {
        // source pixels: downscale the 3000 image once (cheap approximation of what DCT scaling would hand over)
        std::vector<uint8_t> src((size_t)s * s * 4);
        if (s == W) src = full; else resampleRGBA(full.data(), W, W, src.data(), s, s);
        for (int d : dsts) {
            if (d >= s) continue;
            std::vector<uint8_t> cpu((size_t)d * d * 4);
            double tc = timeIt(reps, [&] { resampleRGBA(src.data(), s, s, cpu.data(), d, d); });
            GpuResize best; double tgTot = 1e30;
            for (int i = 0; i < reps + 1; i++) {
                GpuResize r;
                if (!gpuResize(g, src.data(), s, s, d, d, r)) { std::printf("gpu resize failed\n"); return; }
                double tot = r.up + r.k + r.down;
                if (i > 0 && tot < tgTot) { tgTot = tot; best = r; }  // i==0 warm-up
            }
            int md = 0;
            for (size_t i = 0; i < cpu.size(); i++) md = std::max(md, std::abs((int)cpu[i] - (int)best.out[i]));
            std::printf("%4d->%-4d     %9.2f | %8.2f | %8.2f %8.2f %8.2f %8s | %d\n", s, d, tc, tgTot, best.up, best.k, best.down, "", md);
        }
    }

    // FFT (hypothetical visualiser frame)
    std::printf("\nFFT 2048-point complex f32, one frame (Matrix_Player has no visualiser: hypothetical)\n");
    {
        const size_t n = 2048;
        auto in = mk(*g.dev, n * 8), out = mk(*g.dev, n * 8);
        auto fft = vkc::blocks::Fft::create(*g.dev, vkc::blocks::FftPrecision::F32, n, 1, *in, *out);
        if (fft.ok()) {
            std::vector<float> a(n * 2), b(n * 2);
            for (size_t i = 0; i < n; i++) a[2 * i] = std::sin(0.1f * i);
            double tg = timeIt(reps * 20, [&] {
                g.dev->upload(*in, a.data(), a.size() * 4); fft.value()->run(); g.dev->download(*out, b.data(), b.size() * 4);
            });
            std::vector<std::complex<double>> x(n);
            double tcpu = timeIt(reps * 20, [&] {
                for (size_t i = 0; i < n; i++) x[i] = a[2 * i];
                for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(x[i], x[j]); }
                for (size_t len = 2; len <= n; len <<= 1) {
                    double ang = -2 * M_PI / len; std::complex<double> wl(std::cos(ang), std::sin(ang));
                    for (size_t i = 0; i < n; i += len) { std::complex<double> w(1); for (size_t k = 0; k < len / 2; k++) {
                        auto u = x[i + k], v = x[i + k + len / 2] * w; x[i + k] = u + v; x[i + k + len / 2] = u - v; w *= wl; } }
                }
            });
            std::printf("CPU radix-2 (double, naive, per-frame) %.4f ms | GPU upload+run+download %.4f ms | frame budget @60 Hz 16.7 ms\n", tcpu, tg);
        }
    }
}
}  // namespace

int main(int argc, char** argv) {
    const int reps = argc > 1 ? std::atoi(argv[1]) : 7;
    const int W = 3000;
    std::printf("Matrix_Player vk_compute benchmark (P4.5), reps=%d\n", reps);
    auto full = makeImage(W, W);
    auto jpeg = encodeJpeg(full, W, W);
    std::printf("synthetic cover: %dx%d JPEG q90 4:2:0, %.2f MB\n", W, W, jpeg.size() / 1048576.0);

    std::printf("\n--- CPU, real path end to end: decodeImageScaled (DCT-scaled decode + resample), kContain ---\n");
    for (int d : {160, 240, 320, 480}) {
        double t = timeIt(reps, [&] { auto im = decodeImageScaled(jpeg.data(), jpeg.size(), d, d, ImageFit::kContain); (void)im; });
        auto im = decodeImageScaled(jpeg.data(), jpeg.size(), d, d, ImageFit::kContain);
        std::printf("3000x3000 JPEG -> %dx%d: %.2f ms\n", im.w, im.h, t);
    }
    {
        tjhandle tj = tjInitDecompress();
        std::vector<uint8_t> o((size_t)W * W * 4);
        double t = timeIt(reps, [&] { tjDecompressHeader3(tj, jpeg.data(), jpeg.size(), (int*)&o[0], (int*)&o[4], (int*)&o[8], (int*)&o[12]);
            tjDecompress2(tj, jpeg.data(), jpeg.size(), o.data(), W, 0, W, TJPF_RGBA, 0); });
        tjDestroy(tj);
        std::printf("full-resolution 3000x3000 decode alone (what a GPU resize would need first): %.2f ms\n", t);
    }

    auto ctx = vkc::Context::create();
    if (!ctx.ok()) { std::printf("\nno Vulkan: GPU not benchmarked (%s)\n", ctx.status().message.c_str()); return 77; }
    auto caps = ctx.value()->enumerate();
    if (caps.empty()) { std::printf("\nno Vulkan device\n"); return 77; }
    for (size_t i = 0; i < caps.size(); i++) benchGpu((int)i, caps[i], *ctx.value(), reps, jpeg, full, W);
    return 0;
}
