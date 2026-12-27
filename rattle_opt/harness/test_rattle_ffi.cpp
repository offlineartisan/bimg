#include <bimg/bimg.h>
#include "bimg_rattle.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

static std::vector<uint8_t> make_pattern(size_t bytes, uint32_t seed) {
	std::vector<uint8_t> v(bytes);
	uint32_t s = seed;
	for (size_t i = 0; i < bytes; ++i) {
		s = s * 1664525u + 1013904223u;
		v[i] = uint8_t(s >> 24);
	}
	return v;
}

static void ref_exact_int(
	uint8_t* dst, uint32_t w, uint32_t h,
	uint32_t srcPitch, uint32_t dstPitch, const uint8_t* src)
{
	if (w == 1 && h == 1) return;
	uint32_t dw = w > 1 ? w / 2 : 1;
	uint32_t dh = h > 1 ? h / 2 : 1;
	uint32_t xoff = w > 1 ? 4 : 0;
	uint32_t yoff = h > 1 ? srcPitch : 0;
	for (uint32_t y = 0; y < dh; ++y) {
		const uint8_t* r0 = src + uint64_t(y * 2) * srcPitch;
		const uint8_t* r1 = r0 + yoff;
		uint8_t* d = dst + uint64_t(y) * dstPitch;
		for (uint32_t x = 0; x < dw; ++x) {
			for (uint32_t c = 0; c < 4; ++c) {
				uint32_t s = uint32_t(r0[x*8 + c]) + r0[x*8 + xoff + c]
				           + r1[x*8 + c] + r1[x*8 + xoff + c];
				d[x*4 + c] = uint8_t((s + 2) >> 2);
			}
		}
	}
}

struct Case {
	const char* name;
	uint32_t w, h, srcPad, dstPad, alignOff;
};

static int run_parity() {
	const Case cases[] = {
		{"1x1",       1,    1,   0,  0, 0},
		{"1x16",      1,   16,   0,  0, 0},
		{"16x1",     16,    1,   0,  0, 0},
		{"2x2",       2,    2,   0,  0, 0},
		{"3x3",       3,    3,   0,  0, 0},
		{"7x5",       7,    5,   0,  0, 0},
		{"8x8",       8,    8,   0,  0, 0},
		{"9x9",       9,    9,   0,  0, 0},
		{"10x10",    10,   10,   0,  0, 0},
		{"14x6",     14,    6,   0,  0, 0},
		{"15x17",    15,   17,  12,  8, 0},
		{"17x15",    17,   15,   4, 16, 0},
		{"33x19_u1", 33,   19,   4,  4, 1},
		{"35x21_u3", 35,   21,   8,  8, 3},
		{"64x64",    64,   64,   0,  0, 0},
		{"256x256", 256,  256,   0,  0, 0},
		{"512x512", 512,  512,   0,  0, 0},
		{"1024x1024", 1024, 1024, 0, 0, 0},
	};

	uint32_t seed = 0x20261227u;
	size_t total_bytes = 0;

	for (const auto& tc : cases) {
		uint32_t dw = tc.w > 1 ? tc.w / 2 : 1;
		uint32_t dh = tc.h > 1 ? tc.h / 2 : 1;
		uint32_t sp = tc.w * 4 + tc.srcPad;
		uint32_t dp = dw * 4 + tc.dstPad;
		size_t src_sz = size_t(sp) * tc.h;
		size_t dst_sz = size_t(dp) * dh;

		auto src_buf = make_pattern(src_sz + tc.alignOff + 16, seed++);
		const uint8_t* src = src_buf.data() + tc.alignOff;

		std::vector<uint8_t> d_cpp(dst_sz + tc.alignOff + 16, 0xA5);
		std::vector<uint8_t> d_ref(dst_sz + tc.alignOff + 16, 0xA5);
		std::vector<uint8_t> d_rbase(dst_sz + tc.alignOff + 16, 0xA5);
		std::vector<uint8_t> d_ropt(dst_sz + tc.alignOff + 16, 0xA5);

		uint8_t* p_cpp   = d_cpp.data() + tc.alignOff;
		uint8_t* p_ref   = d_ref.data() + tc.alignOff;
		uint8_t* p_rbase = d_rbase.data() + tc.alignOff;
		uint8_t* p_ropt  = d_ropt.data() + tc.alignOff;

		bimg::imageRgba8Downsample2x2(p_cpp, tc.w, tc.h, 1, sp, dp, src, false);
		ref_exact_int(p_ref, tc.w, tc.h, sp, dp, src);
		int32_t rc0 = bimg_rattle_rgba8_linear_downsample2x2_base(src, src_sz, p_rbase, dst_sz, tc.w, tc.h, sp, dp);
		int32_t rc1 = bimg_rattle_rgba8_linear_downsample2x2_opt(src, src_sz, p_ropt, dst_sz, tc.w, tc.h, sp, dp);

		if (rc0 != 0 || rc1 != 0) {
			std::printf("FAIL: rattle returned rc0=%d rc1=%d on %s\n", rc0, rc1, tc.name);
			return 1;
		}
		if (d_cpp != d_ref || d_rbase != d_ref || d_ropt != d_ref) {
			std::printf("FAIL: parity mismatch on %s\n", tc.name);
			return 1;
		}

		// In-place test (_dst == _src)
		if (dp <= sp && !(tc.w == 1 && tc.h == 1)) {
			std::vector<uint8_t> inp = src_buf;
			uint8_t* p_inp = inp.data() + tc.alignOff;
			bimg::imageRgba8Downsample2x2(p_inp, tc.w, tc.h, 1, sp, dp, p_inp, false);
			for (uint32_t y = 0; y < dh; ++y) {
				if (std::memcmp(p_inp + size_t(y)*dp, p_ref + size_t(y)*dp, dw*4) != 0) {
					std::printf("FAIL: in-place mismatch on %s row %u\n", tc.name, y);
					return 1;
				}
			}
		}
		total_bytes += dst_sz;
	}

	// Extreme byte patterns: all-0, all-255, checkerboard 0/255, all mod-4 residues
	for (int pat = 0; pat < 4; ++pat) {
		const uint32_t w = 37, h = 19, sp = w * 4, dp = (w / 2) * 4;
		std::vector<uint8_t> src(sp * h);
		for (size_t i = 0; i < src.size(); ++i) {
			if (pat == 0) src[i] = 0;
			else if (pat == 1) src[i] = 255;
			else if (pat == 2) src[i] = ((i / 4) & 1) ? 255 : 0;
			else src[i] = uint8_t((i % 4) + ((i / 4) % 253));
		}
		std::vector<uint8_t> d_cpp(dp * (h/2), 0x5A), d_ref(dp * (h/2), 0x5A), d_ropt(dp * (h/2), 0x5A);
		bimg::imageRgba8Downsample2x2(d_cpp.data(), w, h, 1, sp, dp, src.data(), false);
		ref_exact_int(d_ref.data(), w, h, sp, dp, src.data());
		int32_t rc = bimg_rattle_rgba8_linear_downsample2x2_opt(src.data(), src.size(), d_ropt.data(), d_ropt.size(), w, h, sp, dp);
		if (rc != 0 || d_cpp != d_ref || d_ropt != d_ref) {
			std::printf("FAIL: extreme pattern %d mismatch\n", pat);
			return 1;
		}
	}

	// Verify precondition rejection in Rattle bridge
	uint8_t dummy[16]{};
	if (bimg_rattle_rgba8_linear_downsample2x2_base(dummy, 16, dummy, 16, 0, 2, 8, 4) != -1 ||
	    bimg_rattle_rgba8_linear_downsample2x2_opt(dummy, 16, dummy, 16, 2, 2, 4, 4) != -1) {
		std::printf("FAIL: precondition check did not reject invalid args\n");
		return 1;
	}

	std::printf("PASS: FFI parity clean across %zu cases + 4 extreme patterns + guard checks (%zu output bytes, 0 diffs)\n",
		sizeof(cases)/sizeof(cases[0]), total_bytes);
	return 0;
}

static void run_bench() {
	const uint32_t sizes[] = {256, 512, 1024, 2048};
	const int WARMUP = 5;
	const int ROUNDS = 40;

	for (uint32_t sz : sizes) {
		auto src = make_pattern(size_t(sz) * sz * 4, 0xBEEF0000u + sz);
		std::vector<uint8_t> d_cpp(size_t(sz/2) * (sz/2) * 4);
		std::vector<uint8_t> d_rb(size_t(sz/2) * (sz/2) * 4);
		std::vector<uint8_t> d_ro(size_t(sz/2) * (sz/2) * 4);

		for (int i = 0; i < WARMUP; ++i) {
			bimg::imageRgba8Downsample2x2(d_cpp.data(), sz, sz, 1, sz*4, (sz/2)*4, src.data(), false);
			bimg_rattle_rgba8_linear_downsample2x2_base(src.data(), src.size(), d_rb.data(), d_rb.size(), sz, sz, sz*4, (sz/2)*4);
			bimg_rattle_rgba8_linear_downsample2x2_opt(src.data(), src.size(), d_ro.data(), d_ro.size(), sz, sz, sz*4, (sz/2)*4);
		}

		std::vector<double> t_cpp, t_rb, t_ro;
		for (int r = 0; r < ROUNDS; ++r) {
			auto measure = [](auto fn) {
				auto t0 = std::chrono::steady_clock::now();
				fn();
				auto t1 = std::chrono::steady_clock::now();
				return std::chrono::duration<double, std::micro>(t1 - t0).count();
			};
			// Interleave arms with rotating order to cancel drift/jitter
			double a = 0, b = 0, c = 0;
			int ord = r % 3;
			for (int k = 0; k < 3; ++k) {
				int arm = (ord + k) % 3;
				if (arm == 0) a = measure([&]{ bimg::imageRgba8Downsample2x2(d_cpp.data(), sz, sz, 1, sz*4, (sz/2)*4, src.data(), false); });
				else if (arm == 1) b = measure([&]{ bimg_rattle_rgba8_linear_downsample2x2_base(src.data(), src.size(), d_rb.data(), d_rb.size(), sz, sz, sz*4, (sz/2)*4); });
				else c = measure([&]{ bimg_rattle_rgba8_linear_downsample2x2_opt(src.data(), src.size(), d_ro.data(), d_ro.size(), sz, sz, sz*4, (sz/2)*4); });
			}
			t_cpp.push_back(a);
			t_rb.push_back(b);
			t_ro.push_back(c);
		}
		std::sort(t_cpp.begin(), t_cpp.end());
		std::sort(t_rb.begin(), t_rb.end());
		std::sort(t_ro.begin(), t_ro.end());
		std::printf("BENCH %4ux%-4u | cpp=%8.2f us (min=%7.2f) | rattle_base=%8.2f us (min=%7.2f) | rattle_opt=%8.2f us (min=%7.2f)\n",
			sz, sz,
			t_cpp[ROUNDS/2], t_cpp.front(),
			t_rb[ROUNDS/2], t_rb.front(),
			t_ro[ROUNDS/2], t_ro.front());
	}
}

int main(int argc, char** argv) {
	if (run_parity() != 0) return 1;
	if (argc > 1 && std::strcmp(argv[1], "--bench") == 0) {
		run_bench();
	}
	return 0;
}
