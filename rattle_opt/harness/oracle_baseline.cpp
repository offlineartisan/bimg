#include <bimg/bimg.h>
#include <bx/math.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

// Minimal standalone SHA-256 for deterministic oracle digest freezing (no external deps).
struct Sha256 {
	uint32_t h[8] = {
		0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
		0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
	};
	uint64_t total = 0;
	uint8_t buf[64]{};
	size_t buf_len = 0;

	static inline uint32_t rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }

	void compress(const uint8_t blk[64]) {
		static constexpr uint32_t k[64] = {
			0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
			0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
			0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
			0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
			0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
			0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
			0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
			0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
		};
		uint32_t w[64];
		for (int i = 0; i < 16; ++i) {
			w[i] = (uint32_t(blk[4*i]) << 24) | (uint32_t(blk[4*i+1]) << 16)
			     | (uint32_t(blk[4*i+2]) << 8) | uint32_t(blk[4*i+3]);
		}
		for (int i = 16; i < 64; ++i) {
			uint32_t s0 = rotr(w[i-15], 7) ^ rotr(w[i-15], 18) ^ (w[i-15] >> 3);
			uint32_t s1 = rotr(w[i-2], 17) ^ rotr(w[i-2], 19) ^ (w[i-2] >> 10);
			w[i] = w[i-16] + s0 + w[i-7] + s1;
		}
		uint32_t a=h[0], b=h[1], c=h[2], d=h[3], e=h[4], f=h[5], g=h[6], hh=h[7];
		for (int i = 0; i < 64; ++i) {
			uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
			uint32_t ch = (e & f) ^ ((~e) & g);
			uint32_t t1 = hh + S1 + ch + k[i] + w[i];
			uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
			uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
			uint32_t t2 = S0 + maj;
			hh = g; g = f; f = e; e = d + t1;
			d = c; c = b; b = a; a = t1 + t2;
		}
		h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hh;
	}

	void update(const uint8_t* data, size_t len) {
		total += len;
		size_t i = 0;
		if (buf_len > 0) {
			while (i < len && buf_len < 64) buf[buf_len++] = data[i++];
			if (buf_len == 64) { compress(buf); buf_len = 0; }
		}
		while (i + 64 <= len) { compress(data + i); i += 64; }
		while (i < len) buf[buf_len++] = data[i++];
	}

	void finish(char hex[65]) {
		uint64_t bits = total * 8;
		uint8_t pad = 0x80;
		update(&pad, 1);
		uint8_t z = 0;
		while (buf_len != 56) update(&z, 1);
		uint8_t lenb[8];
		for (int i = 0; i < 8; ++i) lenb[i] = uint8_t((bits >> (56 - 8*i)) & 0xffu);
		update(lenb, 8);
		for (int i = 0; i < 8; ++i) std::snprintf(hex + 8*i, 9, "%08x", h[i]);
		hex[64] = '\0';
	}
};

static std::vector<uint8_t> make_pattern(size_t bytes, uint32_t seed) {
	std::vector<uint8_t> v(bytes);
	uint32_t s = seed;
	for (size_t i = 0; i < bytes; ++i) {
		s = s * 1664525u + 1013904223u;
		v[i] = uint8_t(s >> 24);
	}
	return v;
}

static void ref_exact_int(uint8_t* dst, uint32_t w, uint32_t h, uint32_t srcPitch, uint32_t dstPitch, const uint8_t* src) {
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
	uint32_t w, h, srcPad, dstPad;
};

int main() {
	const Case cases[] = {
		{"1x1",       1,    1,   0,  0},
		{"1x16",      1,   16,   0,  0},
		{"16x1",     16,    1,   0,  0},
		{"2x2",       2,    2,   0,  0},
		{"3x3",       3,    3,   0,  0},
		{"7x5",       7,    5,   0,  0},
		{"8x8",       8,    8,   0,  0},
		{"9x9",       9,    9,   0,  0},
		{"15x17",    15,   17,  12,  8},
		{"17x15",    17,   15,   4, 16},
		{"64x64",    64,   64,   0,  0},
		{"256x256", 256,  256,   0,  0},
		{"512x512", 512,  512,   0,  0},
		{"1024x1024", 1024, 1024, 0, 0},
	};

	uint32_t seed = 0x20261227u;
	for (const auto& tc : cases) {
		uint32_t dw = tc.w > 1 ? tc.w / 2 : 1;
		uint32_t dh = tc.h > 1 ? tc.h / 2 : 1;
		uint32_t sp = tc.w * 4 + tc.srcPad;
		uint32_t dp = dw * 4 + tc.dstPad;
		auto src = make_pattern(size_t(sp) * tc.h, seed++);
		std::vector<uint8_t> dst_up(size_t(dp) * dh, 0xA5);
		std::vector<uint8_t> dst_ref(size_t(dp) * dh, 0xA5);

		bimg::imageRgba8Downsample2x2(dst_up.data(), tc.w, tc.h, 1, sp, dp, src.data(), false);
		ref_exact_int(dst_ref.data(), tc.w, tc.h, sp, dp, src.data());

		if (dst_up != dst_ref) {
			std::printf("ORACLE MISMATCH on %s!\n", tc.name);
			return 1;
		}

		// Also verify in-place (_dst == _src) when dp <= sp (skip 1x1 no-op where dst is untouched)
		if (dp <= sp && !(tc.w == 1 && tc.h == 1)) {
			std::vector<uint8_t> inplace = src;
			bimg::imageRgba8Downsample2x2(inplace.data(), tc.w, tc.h, 1, sp, dp, inplace.data(), false);
			for (uint32_t y = 0; y < dh; ++y) {
				if (std::memcmp(inplace.data() + size_t(y)*dp, dst_up.data() + size_t(y)*dp, dw*4) != 0) {
					std::printf("IN-PLACE MISMATCH on %s row %u!\n", tc.name, y);
					return 1;
				}
			}
		}

		Sha256 h;
		h.update(dst_up.data(), dst_up.size());
		char hex[65];
		h.finish(hex);
		std::printf("ORACLE %-10s (%4ux%-4u sp=%4u dp=%4u) sha256=%s [0 diffs vs exact int]\n",
			tc.name, tc.w, tc.h, sp, dp, hex);
	}

	// Shipped baseline timings pinned to CPU 0
	const uint32_t sizes[] = {256, 512, 1024, 2048};
	for (uint32_t sz : sizes) {
		auto src = make_pattern(size_t(sz) * sz * 4, 0xCAFE0000u + sz);
		std::vector<uint8_t> dst(size_t(sz/2) * (sz/2) * 4);
		for (int i = 0; i < 5; ++i)
			bimg::imageRgba8Downsample2x2(dst.data(), sz, sz, 1, sz*4, (sz/2)*4, src.data(), false);
		std::vector<double> us;
		for (int i = 0; i < 30; ++i) {
			auto t0 = std::chrono::steady_clock::now();
			bimg::imageRgba8Downsample2x2(dst.data(), sz, sz, 1, sz*4, (sz/2)*4, src.data(), false);
			auto t1 = std::chrono::steady_clock::now();
			us.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
		}
		std::sort(us.begin(), us.end());
		std::printf("BASELINE %4ux%-4u median=%.2f us (min=%.2f, max=%.2f)\n",
			sz, sz, us[us.size()/2], us.front(), us.back());
	}
	return 0;
}
