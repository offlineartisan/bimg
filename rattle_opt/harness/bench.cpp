#include "bimg_rattle.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <vector>

using DownsampleFn = void (*)(void*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, const void*, bool);

static std::vector<uint8_t> make_pattern(size_t bytes, uint32_t seed) {
	std::vector<uint8_t> v(bytes);
	uint32_t s = seed;
	for (size_t i = 0; i < bytes; ++i) { s = s * 1664525u + 1013904223u; v[i] = uint8_t(s >> 24); }
	return v;
}

static void run_suite(const char* label, const char* up_so, const char* opt_so) {
	void* h_up  = dlopen(up_so, RTLD_NOW | RTLD_LOCAL);
	void* h_opt = dlopen(opt_so, RTLD_NOW | RTLD_LOCAL);
	if (!h_up || !h_opt) { std::fprintf(stderr, "dlopen failed: %s\n", dlerror()); std::exit(1); }
	auto fn_up  = reinterpret_cast<DownsampleFn>(dlsym(h_up,  "_ZN4bimg23imageRgba8Downsample2x2EPvjjjjjPKvb"));
	auto fn_opt = reinterpret_cast<DownsampleFn>(dlsym(h_opt, "_ZN4bimg23imageRgba8Downsample2x2EPvjjjjjPKvb"));
	if (!fn_up || !fn_opt) { std::fprintf(stderr, "dlsym failed\n"); std::exit(1); }

	std::printf("\n--- %s ---\n", label);
	const uint32_t sizes[] = {256, 512, 1024, 2048};
	const int WARMUP = 5, ROUNDS = 40;

	for (uint32_t sz : sizes) {
		auto src = make_pattern(size_t(sz) * sz * 4, 0xCAFE0000u + sz);
		std::vector<uint8_t> d0(size_t(sz/2)*(sz/2)*4), d1(d0), d2(d0), d3(d0);
		fn_up(d0.data(), sz, sz, 1, sz*4, (sz/2)*4, src.data(), false);
		fn_opt(d1.data(), sz, sz, 1, sz*4, (sz/2)*4, src.data(), false);
		bimg_rattle_rgba8_linear_downsample2x2_base(src.data(), src.size(), d2.data(), d2.size(), sz, sz, sz*4, (sz/2)*4);
		bimg_rattle_rgba8_linear_downsample2x2_opt(src.data(), src.size(), d3.data(), d3.size(), sz, sz, sz*4, (sz/2)*4);
		if (d0 != d1 || d0 != d2 || d0 != d3) { std::fprintf(stderr, "MISMATCH at %u!\n", sz); std::exit(1); }

		for (int i = 0; i < WARMUP; ++i) {
			fn_up(d0.data(), sz, sz, 1, sz*4, (sz/2)*4, src.data(), false);
			fn_opt(d1.data(), sz, sz, 1, sz*4, (sz/2)*4, src.data(), false);
			bimg_rattle_rgba8_linear_downsample2x2_base(src.data(), src.size(), d2.data(), d2.size(), sz, sz, sz*4, (sz/2)*4);
			bimg_rattle_rgba8_linear_downsample2x2_opt(src.data(), src.size(), d3.data(), d3.size(), sz, sz, sz*4, (sz/2)*4);
		}
		std::vector<double> t[4];
		for (int r = 0; r < ROUNDS; ++r) {
			double v[4] = {};
			for (int k = 0; k < 4; ++k) {
				int a = (r + k) % 4;
				auto t0 = std::chrono::steady_clock::now();
				if (a == 0) fn_up(d0.data(), sz, sz, 1, sz*4, (sz/2)*4, src.data(), false);
				else if (a == 1) fn_opt(d1.data(), sz, sz, 1, sz*4, (sz/2)*4, src.data(), false);
				else if (a == 2) bimg_rattle_rgba8_linear_downsample2x2_base(src.data(), src.size(), d2.data(), d2.size(), sz, sz, sz*4, (sz/2)*4);
				else bimg_rattle_rgba8_linear_downsample2x2_opt(src.data(), src.size(), d3.data(), d3.size(), sz, sz, sz*4, (sz/2)*4);
				auto t1 = std::chrono::steady_clock::now();
				v[a] = std::chrono::duration<double, std::micro>(t1 - t0).count();
			}
			for (int a = 0; a < 4; ++a) t[a].push_back(v[a]);
		}
		for (int a = 0; a < 4; ++a) std::sort(t[a].begin(), t[a].end());
		double m0 = t[0][ROUNDS/2], m1 = t[1][ROUNDS/2], m2 = t[2][ROUNDS/2], m3 = t[3][ROUNDS/2];
		std::printf("%4ux%-4u | up=%8.2f us | backport=%7.2f us (%5.2fx) | r_base=%7.2f us (%5.2fx) | r_opt=%7.2f us (%5.2fx) | min(up/bp)=%.2f/%.2f\n",
			sz, sz, m0, m1, m0/m1, m2, m0/m2, m3, m0/m3, t[0].front(), t[1].front());
	}

	// Full 11-level mip chain (2048x2048 -> 1x1, in-place)
	const uint32_t W0 = 2048;
	auto mip0 = make_pattern(size_t(W0)*W0*4, 0x99887766u);
	std::vector<uint8_t> buf0(mip0.size()), buf1(mip0.size());
	auto run_chain = [&](DownsampleFn fn, std::vector<uint8_t>& buf) {
		std::memcpy(buf.data(), mip0.data(), mip0.size());
		uint32_t w = W0, h = W0;
		while (w > 1 || h > 1) {
			uint32_t nw = w > 1 ? w/2 : 1, nh = h > 1 ? h/2 : 1;
			fn(buf.data(), w, h, 1, w*4, nw*4, buf.data(), false);
			w = nw; h = nh;
		}
	};
	run_chain(fn_up, buf0); run_chain(fn_opt, buf1);
	if (std::memcmp(buf0.data(), buf1.data(), 4) != 0) { std::fprintf(stderr, "MIPCHAIN MISMATCH!\n"); std::exit(1); }

	// Time downsample-only (excluding memcpy) across 11 mip levels into separate level buffers
	std::vector<std::vector<uint8_t>> mips_up(12), mips_opt(12);
	mips_up[0] = mip0; mips_opt[0] = mip0;
	for (int l = 1; l <= 11; ++l) {
		uint32_t s = W0 >> l;
		mips_up[l].resize(size_t(s)*s*4);
		mips_opt[l].resize(size_t(s)*s*4);
	}
	auto chain_oop = [&](DownsampleFn fn, std::vector<std::vector<uint8_t>>& m) {
		for (int l = 0; l < 11; ++l) {
			uint32_t s = W0 >> l, ns = s >> 1;
			fn(m[l+1].data(), s, s, 1, s*4, ns*4, m[l].data(), false);
		}
	};
	for (int i = 0; i < 5; ++i) { chain_oop(fn_up, mips_up); chain_oop(fn_opt, mips_opt); }
	std::vector<double> tc0, tc1;
	for (int r = 0; r < ROUNDS; ++r) {
		double a = 0, b = 0;
		for (int k = 0; k < 2; ++k) {
			int arm = (r + k) % 2;
			auto t0 = std::chrono::steady_clock::now();
			if (arm == 0) chain_oop(fn_up, mips_up);
			else chain_oop(fn_opt, mips_opt);
			auto t1 = std::chrono::steady_clock::now();
			double d = std::chrono::duration<double, std::micro>(t1 - t0).count();
			if (arm == 0) a = d; else b = d;
		}
		tc0.push_back(a); tc1.push_back(b);
	}
	std::sort(tc0.begin(), tc0.end()); std::sort(tc1.begin(), tc1.end());
	std::printf("MipChain2048 (11 lvls) | up=%8.2f us | backport=%7.2f us (%5.2fx) | min=%.2f/%.2f\n",
		tc0[ROUNDS/2], tc1[ROUNDS/2], tc0[ROUNDS/2]/tc1[ROUNDS/2], tc0.front(), tc1.front());

	dlclose(h_up); dlclose(h_opt);
}

int main() {
	run_suite("GCC 16.2.1 (-O3 -std=c++20 -mfpmath=sse -msse4.2)",
		"./rattle_opt/build/libbimg_up_gcc.so", "./rattle_opt/build/libbimg_opt_gcc.so");
	run_suite("Clang 23.1.5 (-O3 -std=c++20 -mfpmath=sse -msse4.2)",
		"./rattle_opt/build/libbimg_up_clang.so", "./rattle_opt/build/libbimg_opt_clang.so");
	return 0;
}
