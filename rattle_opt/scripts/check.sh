#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
: "${RATTLE_DSP:?Set RATTLE_DSP to the rattlecage checkout with its built toolchain}"
b=rattle_opt/build
mkdir -p "$b"
(
 cd rattle_opt
 opts=(--jobs=2 --disk_cache="${RATTLE_BAZEL_DISK_CACHE:-$HOME/.cache/rattle-bazel-disk-cache}" --override_module=rattle="$RATTLE_DSP/rattle" --override_module=rattle_dsp_proofs="$RATTLE_DSP/proofs")
 bazel test "${opts[@]}" --nocache_test_results @rattle_dsp_proofs//dsp_core:dsp_core_test //base:bimg_base_test //opt:bimg_opt_test
 bazel build "${opts[@]}" //:bimg_bridge //:libbimg_rattle.so
 cp bazel-bin/libbimg_rattle.so build/
)
make -j2 linux-gcc-release64
git show a5c0eb2f4fbbdc65f9e985231c6c2b5329cebf39:src/image.cpp > "$b/up.cpp"
git show a52b4396cfd7ac928756eebbd1ea95892619473a:src/image.cpp > "$b/opt.cpp"
flags=(-std=c++20 -O3 -mfpmath=sse -msse4.2 -fno-rtti -fno-exceptions -fPIC -DNDEBUG -DASTCENC_F16C=0 -DASTCENC_NEON=0 -DBX_CONFIG_DEBUG=0 -I../bx/include/compat/linux -Iinclude -I3rdparty/astc-encoder/include -I../bx/include -Isrc -Irattle_opt/include)
for cc in gcc clang; do
 cxx=g++
 if [ "$cc" = clang ]; then cxx=clang++; fi
 for v in up opt; do
  so="$b/libbimg_${v}_$cc.so"
  "$cxx" "${flags[@]}" -shared -Wl,-z,defs "$b/$v.cpp" -L.build/linux64_gcc/bin -lbimgRelease -lbxRelease -o "$so"
  for test in pairs test_rattle_ffi; do
   "$cxx" "${flags[@]}" "rattle_opt/harness/$test.cpp" "$so" -L$b -lbimg_rattle -Wl,-rpath,"$PWD/$b" -o "$b/$test"
   "$b/$test"
  done
 done
done
g++ -O3 -std=c++20 -Irattle_opt/include rattle_opt/harness/bench.cpp -L$b -lbimg_rattle -ldl -Wl,-rpath,"$PWD/$b" -o "$b/bench"
echo 'Run taskset -c 0 rattle_opt/build/bench from the repository root to time all four implementations.'
