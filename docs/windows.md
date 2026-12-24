# The Windows (MSVC) build: what differs and what was measured

The Windows section of [README.en.md](../README.en.md) says how to build and use it. These are the records of this fork.

## Windows x64 with AVX2 (2026-12-12)

Windows 11 Pro, Core i9-14900K (8 P cores with SMT, 16 E cores), AVX2, FMA, F16C, AVX-VNNI and no AVX-512.
Booted 2026-12-11 about 21:26 JST by system uptime. Windows has no Linux steal counter. MSVC 19.44 x64
Release, local changes to 9f0f631 on windows-avx2. All precisions read Q8_0. A worker loaded a voice made
from a 42.6 s mono reference at 48 kHz. Each request ran from writing JSON to reading the end line including
decoding base64, excluding load and WAV writes. The common set was two short Japanese sentences (21 and 22
characters, seeds 0 and 1) and a longer one (86 characters, seed 2), 24.44 s of speech. Each row is one pass,
total audio divided by total time. RSS is the peak working set in GiB. Sampling and codec show their share of
the 32-thread peak from peak.exe on this boot (1,168 GFLOPS FMA for f32 and bf16, 4,257 GOPS AVX-VNNI for
int8, reads 26.3 GB/s). The int8 stage also includes scaling and float operations.

| Model, steps | Precision | RTFx | Short | Long | RSS | Sampling | Codec |
|---|---|---|---|---|---|---|---|
| Small-MF, 4 | f32 | 2.047 | 1.968 | 2.097 | 3.62 | 31.6% | 30.1% |
| Small-MF, 4 | bf16 | 1.502 | 1.431 | 1.548 | 3.76 | 27.6% | 20.1% |
| Small-MF, 4 | int8 | 2.223 | 2.111 | 2.297 | 3.27 | 11.4% | 8.3% |
| Small, 16 | f32 | 0.701 | 0.649 | 0.735 | 3.66 | 35.4% | 30.4% |
| Small, 16 | bf16 | 0.536 | 0.503 | 0.557 | 3.80 | 28.2% | 20.1% |
| Small, 16 | int8 | 0.841 | 0.776 | 0.885 | 3.30 | 12.4% | 8.2% |
| Small, 40 | f32 | 0.323 | 0.302 | 0.338 | 3.67 | 35.1% | 30.7% |
| Small, 40 | bf16 | 0.271 | 0.255 | 0.281 | 3.81 | 30.3% | 19.9% |
| Small, 40 | int8 | 0.421 | 0.387 | 0.445 | 3.31 | 13.0% | 8.5% |

The default stays at 32 logical threads. On the short pair the median Small-MF f32 RTFx in three rounds
was 1.263, 1.795, 1.853 and 1.974 with 8, 16, 24 and 32 threads, without affinity. Small at 16 steps and
int8 gave 0.739, 0.770 and 0.787 with 16, 24 and 32 in one pass. In three alternating runs at 8 threads,
reusing the Windows pool cut the 21-character request's median from 4.283 to 3.833 s (Small-MF f32).
BF16 rounding and widening on AVX2 cost time in all three configurations.

On the same 21-character request at 8 threads, Small-MF f32, alternating plain and AVX2 three times on
the final build gave median RTFx 0.03150 and 1.242 (39.4 times). The plain products are serial. Both
produced 216,960 PCM16 samples, 87.32 dB apart with a peak difference of 3 units. The kernel check
passed all 60 comparisons with and without AVX-VNNI. All 16 int8 cases matched exactly. This compares
with plain on the same machine. The official stage dumps and an AVX-512 machine were unavailable here.

## Windows x64, Small-MF at 8 steps (2026-12-12)

On the same Core i9-14900K and boot as above, 32 threads without affinity, MSVC 19.44 x64 Release,
Q8_0 and a voice file, seed 1. Each worker read 116 Japanese characters (20.68 s of audio), then 25
(3.84 s), so the second request reused the time modulations. Alternating 017eb9e and the Windows
changes three times per precision, medians in seconds from the request through the end line including
base64 decoding, excluding load and WAV writes. The columns have independent medians. RSS is the
largest peak working set across the three workers in GiB. The last two columns give useful sampling
and codec operations as percentages of this run's 32-thread peak (1,112 GFLOPS FMA, 3,651 GOPS
AVX-VNNI, reads 24.9 GB/s). Recomputing the overlap of codec tiles adds no useful operations.

| Characters | Precision | Build | Sampling | Codec | Total | RTFx | RSS | Sampling | Codec |
|---|---|---|---|---|---|---|---|---|---|
| 116 | f32 | 017eb9e | 5.642 | 5.891 | 11.809 | 1.751 | 3.99 | 38.7% | 34.6% |
| 116 | f32 | tiled | 4.007 | 2.505 | 6.738 | 3.069 | 3.08 | 54.5% | 81.4% |
| 116 | int8 | 017eb9e | 4.641 | 6.222 | 11.263 | 1.836 | 3.67 | 14.3% | 10.0% |
| 116 | int8 | tiled | 2.890 | 1.516 | 4.684 | 4.415 | 2.66 | 23.0% | 41.0% |
| 25 | f32 | 017eb9e | 1.413 | 1.132 | 2.693 | 1.426 | 3.99 | 27.3% | 33.5% |
| 25 | f32 | tiled | 1.251 | 0.567 | 1.979 | 1.941 | 3.08 | 30.9% | 66.8% |
| 25 | int8 | 017eb9e | 1.046 | 1.200 | 2.422 | 1.585 | 3.67 | 11.2% | 9.6% |
| 25 | int8 | tiled | 0.932 | 0.432 | 1.503 | 2.555 | 2.66 | 12.6% | 26.7% |

In a separate instrumented run of 017eb9e on the long request, the last two decoder blocks took
80% of codec time at f32 and 82% at int8. Each held 95.3 million floats. Output allocation and
zeroing took 2.00 s at f32 and 2.01 s at int8, copies and residual adds 1.37 and 1.21 s. The two
kinds of convolution together fell from 1.97 to 1.10 s at int8, offset by 0.93 s preparing inputs.
The AVX2 snake already used vector polynomials (0.46 and 0.45 s). Sampling spent 1.07 and 1.06 s
allocating projection outputs. Replaying empty pool submissions for sampling and codec took 71 and
116 ms. Tiles now keep the residual units on the same worker, the DiT reuses projection storage and
AVX2 shares packed keys and values between query ranges. The int8 input buffers reuse storage only,
with fresh quantization for each product.

PCM16 matched 017eb9e byte for byte in all four cases. The 21-character, 4-step f32 comparison with
plain above still gave 87.32 dB. At 8 steps on the 25-character sentence it was 52.99 dB both before
and after, with the largest difference at 0.482 s. Both int8 transcripts were unchanged with
faster-whisper small on the CPU. On generated latents of 1, 2, 4, 13 and 26 frames, all decoder
stage and output hashes matched 017eb9e at f32, bf16 and int8, including the final tile with and
without a stage callback. Both kernel selections passed all 60 comparisons.

## Windows x64, integration of 0.1.7 (2026-12-15)

Windows 11 Pro, Core i9-14900K (8 P cores with SMT, 16 E cores), AVX2/FMA/F16C/AVX-VNNI, no AVX-512.
Booted 2026-12-11 about 21:26 JST by uptime. Windows has no Linux steal counter. MSVC 19.44, Release x64,
static CRT. Compared d1805b9 with the working tree merging 01b1f31 on windows-avx2-017. Small-MF Q8_0,
the same voice file and seed 1, 32 threads without affinity. Separate workers per precision and step count.
Each worker read the short text twice, then the long text twice. Only the second reading of each was timed.
The builds alternated three times. Independent medians in seconds include base64 decoding and exclude load
and file writes. Peak is the largest process peak working set through that request in GiB. The two texts
yielded 3.84 and 20.68 seconds throughout. Kernels were `avx2+avx-vnni` at int8 and `avx2` at f32.
The 32-thread peak measured here was 1,237.8 GFLOPS FMA, 3,953.7 GOPS AVX-VNNI and 25.0 GB/s reads.
For the long 8-step text, useful sampling and codec operations divided by time and peak rose at f32 from
50.6% and 73.7% to 64.7% and 83.2%, and at int8 (the fast default, the rows measured again below) from
about 21% and 33% to 37% and 65%.
These are whole-stage rates including non-product time. The sampling count includes float attention.

| Characters | Steps | Precision | Build | Sampling | Codec | Total | RTFx | Peak GiB |
|---|---|---|---|---|---|---|---|---|
| 116 | 8 | int8 | d1805b9 | 2.861 | 1.762 | 5.045 | 4.099 | 2.67 |
| 116 | 8 | int8 | 0.1.7 | 1.649 | 0.876 | 2.755 | 7.505 | 1.42 |
| 25 | 8 | int8 | d1805b9 | 0.898 | 0.426 | 1.464 | 2.623 | 2.30 |
| 25 | 8 | int8 | 0.1.7 | 0.458 | 0.190 | 0.768 | 4.999 | 1.35 |
| 116 | 8 | f32 | d1805b9 | 3.880 | 2.486 | 6.667 | 3.102 | 3.08 |
| 116 | 8 | f32 | 0.1.7 | 3.031 | 2.200 | 5.403 | 3.828 | 1.95 |
| 25 | 8 | f32 | d1805b9 | 1.193 | 0.577 | 1.926 | 1.993 | 2.72 |
| 25 | 8 | f32 | 0.1.7 | 0.724 | 0.433 | 1.282 | 2.996 | 1.81 |
| 116 | 4 | int8 | d1805b9 | 1.398 | 1.645 | 3.317 | 6.234 | 2.66 |
| 116 | 4 | int8 | 0.1.7 | 0.794 | 0.908 | 1.938 | 10.672 | 1.41 |
| 25 | 4 | int8 | d1805b9 | 0.433 | 0.406 | 0.975 | 3.938 | 2.29 |
| 25 | 4 | int8 | 0.1.7 | 0.218 | 0.167 | 0.514 | 7.468 | 1.35 |

The int8 rows were measured again on the same boot after int8 was given the fast float arithmetic by default
(below): d1805b9, the default and `IRODORI_EXACT=1` alternated three times at 8 steps, d1805b9 and the default
three times at 4 steps, the same texts, voice and seed. At 8 steps `IRODORI_EXACT=1` took 1.674 and 1.134 s
in the long text's sampling and codec (3.073 s in all) and 0.875 s for the short text, where the default took
2.755 and 0.768 s: the CRT's sin in the snakes had cost the codec a fifth of its time. The f32 rows are
those of the first comparison; f32 runs the same code either way.

Earlier trials rotated five builds three times on this boot. One single-thread plain reference ran alongside
the trials. The final comparison above ran separately. With the system pool and 8-step int8, a 6 by 16
tile took 2.057 s in long-text sampling and 0.608 s on the short text, against 2.099 and 0.641 for 4 by 16.
MSVC kept all twelve vpdpbusd accumulators in YMM registers. With the same 6 by 16 products, the tiled
Windows decoder took 1.638 and 0.406 s against 1.138 and 0.259 for the upstream time chunks with fused
residual units. Changing just the pool from Windows callbacks to persistent threads took the totals from
3.534 and 1.013 to 3.080 and 0.824 s. Trimming mapped pages alone cut peak from 2.35 to 1.41 GiB
at 3.540 s for the long text. All five builds gave the same PCM16 per text.

In a separate stage-profile run at int8 with the exact arithmetic (517 frames, synthetic conditions, 3
repeats), attention took 65.73 ms of a 185.76 ms step. Grouped projections reached 2,934 to 3,091 GOPS. Under `IRODORI_EXACT=1`, int8 runs follow
plain's float arithmetic: the AVX2 encoders use eight independent float sums in plain's order, and the
nonlinear operations use CRT float sin, exp and tanh on individual lanes, without FMA. By default int8
takes f32's vector polynomials and FMA instead. No kernel points to a plain entry.
With or without AVX-VNNI, all 26 int8 product comparisons matched bit for bit, including transposed taps.
The 21-character 4-step request at seed 0 matched plain in all 216,960 int8 PCM16 samples on both paths
under `IRODORI_EXACT=1`. By default it gave another take of the same length (SNR 3.34 dB against plain,
with and without AVX-VNNI alike), as rounding the activations to int8 turns a last-bit difference into
another path of the sampling; kernels-check passes both ways. The default's 8-step long and short texts
transcribed to the full text, and repeated runs gave the same PCM.
The f32 SNR was 87.12 dB with a maximum difference of 4. The whole and chunked decoders gave bitwise
equal float samples for 1, 2, 7, 33 and 97 synthetic latent frames at all three precisions. With faster-whisper
small on CPU, 8-step int8 transcripts agreed except for punctuation. Both builds had word discrepancies
on the long 4-step text. The official dumps, AVX-512 and Linux were not tested on this machine.

## Windows x64, integration of 0.2.0 (2026-12-17)

v0.2.0 (76a4b65) merged into windows-avx2 at 6071b6c. The fork's own AVX2 kernels (`src/kernels/avx2/`, written for
0.1.7's interface), `IRODORI_EXACT` and the Windows system pool (`IRODORI_WINDOWS_POOL`, `src/parallel-win.cpp`) are
gone: upstream's `avx-vnni` and `avx2` sets hold every kernel of 0.2.0's interface, none handed to the plain set, and
`src/parallel.cpp` is the only pool. What Windows keeps of its own: the MSVC build (static runtime, no `/arch:AVX512`
for any file, `/arch:AVX2` for the AVX2 sets' files, `src/kernels/cpu.h` for CPUID, `src/msvc-compat.h` for
`__builtin_clz` and `__builtin_ctz`, `bench/peak-win.cpp` for peak), the worker's binary UTF-8 streams, paths in UTF-8,
`run_at_full_speed()`, the pages released by VirtualUnlock, curl for `pull`, and `update` refused. `serve` is refused
too (`tools/http.cpp` listens on POSIX sockets; `tools/http-win.cpp` stands in for it), and `opus-check` and
`audio-check`, which fork and wait, are not built.

Same Core i9-14900K as above, Windows 11, MSVC 19.44 x64 Release, 32 threads without affinity, v5-Small-MF Q8_0 at
int8, 8 steps, seed 1, a voice file made by each build from the same 42.6 s recording. The machine was in use, so
times moved by a few percent between runs. "0.1.7-win.1" is c2afe7c's build, as the resident engine runs it.

Upstream's kernels as MSVC builds them ran the DiT's int8 linear layers at 1,611 to 2,099 GOPS (`stage-profile`, 517
frames, 3 repeats) where 0.1.7-win.1's ran at 2,306 to 3,297; a DiT step took 219.5 ms against 173.5, and the 116
characters 3.34 s against 2.55. MSVC has no pragma that unrolls a loop (`AVX2_UNROLL` is GCC's) and kept the int8
tile's sums, `acc[R][C]` passed to `Dot::step`, in memory. `src/kernels/avx2-int8.h` now names them for MSVC, as the
fork's tiles of 0.1.7 did: 1,973 to 3,340 GOPS, the three larger layers 2,870 or more, and a DiT step of 172 to 181 ms
(0.1.7-win.1 beside it: 2,081 to 3,273 GOPS, 175 ms). The float32 and Q8_0 tiles, whose sums are
arrays of one dimension, MSVC keeps in registers (the disassembly of `tile_q8<6>`, and 957 to 993 GFLOPS at f32 where
0.1.7-win.1 gave 983 to 1,003). On vpmaddubsw (`IRODORI_KERNELS=avx2`) the layers ran at 1,416 to 1,482 GOPS where
0.1.7-win.1's 6 rows gave 1,491 to 1,549; upstream's 4 rows are kept.

The codec's conv1 through DFTs lost at 192 and 384 channels here. `stage-profile codec`, 517 frames, int8, the whole
decoder in ms with the DFT up to 384 channels, up to 96, and nowhere: 1,030, 778, 817 to 837; at f32 2,515, 1,910,
2,069; at bf16 2,500, 2,379, 2,638. Up to 384, blk.2's residual units took 13.3 s of CPU time where 9.4 s direct, and
the upsampling and conv_out that follow them in a chunk twice their time (1,650 against 882 ms, 735 against 299): the
bins of 192 channels are 1.2 MB at int8 and a thread has about 1 MB of L2 (2 MB a P core for two threads, 4 MB for four E
cores). The 116 characters' codec took 1.04 to 1.10 s, 0.76 to 0.83 s and 0.81 to 0.84 s. So `spectral_most` is 96 on
Windows (`src/codec-conv.cpp`). The upsampling by F(3, 2) changed nothing measurable (778 against 779 ms) and stays.

The chunks of the last two blocks: with at most 384, 256, 192, 128 and 96 frames the 116 characters' codec took 0.78 to
0.83, 0.75 to 0.78, 0.72 to 0.75, 0.71 to 0.74 and 0.78 to 0.80 s, and the 25 characters' 0.19, 0.18, 0.17, 0.17 and
0.16 to 0.18 s. `chunk_most` is 192 on Windows (`src/codec.cpp`). 24 threads took 2.50 to 2.52 s for the 116 characters
and 16 took 2.98 to 3.07 s where 32 took 2.37 to 2.43 s; the audio was the same sample for sample at each.

0.1.7-win.1 and this build alternately, three workers each, each reading the 25 and the 116 characters twice and timed
on the second, medians in seconds from the request to the end line with base64 decoded:

| Characters | Build | Text | Sampling | Codec | Total | First audio | RTFx | Peak working set |
|---|---|---|---|---|---|---|---|---|
| 116 (20.68 s) | 0.1.7-win.1 | 0.182 | 1.468 | 0.773 | 2.470 | 2.450 | 8.374 | 1.41 GiB |
| 116 (20.68 s) | 0.2.0 | 0.168 | 1.468 | 0.714 | 2.352 | 1.891 | 8.792 | 1.10 GiB |
| 25 (3.84 s) | 0.1.7-win.1 | 0.102 | 0.431 | 0.155 | 0.703 | 0.700 | 5.463 | 1.35 GiB |
| 25 (3.84 s) | 0.2.0 | 0.095 | 0.397 | 0.160 | 0.653 | 0.606 | 5.880 | 0.93 GiB |

1.05 and 1.08 times as fast. `voice` made the voice file in 3.01 s where 0.1.7-win.1 took 10.70 s; a voice file of
0.1.7-win.1 loads in this build. The 32-thread measurements took 6.6 minutes of the machine in all.

`kernels-check` passes for `avx-vnni` and `avx2` at the three precisions, its int8 products and spectral units equal to
plain's. The 21 characters at 4 steps and seed 0 gave 216,960 samples from each set; at int8 `avx-vnni` and `avx2` are
the same sample for sample and 7.36 dB from plain, another take, as 0.1.7-win.1's default was (3.34 dB); at f32 the
set is 85.97 dB from plain, the largest difference 5 of PCM16. Cohere Transcribe 2.0 nano heard the 25 characters with
no error from both builds and the 116 with the same one (書き出し for 描き出し, 1.6%). Not checked here: a Linux build of
this merge, the AVX-512 sets under MSVC beyond compiling, and other AVX2 CPUs.

## Windows x64, integration of 0.2.1 (2026-12-25)

v0.2.1 merged into the branch of 0.2.0 at 39ad793. The reader refuses malformed GGUF files as upstream's does and unmaps
them, `fast-24k` is fetched with Windows' curl, and paths stay in UTF-8. DeNA's four distilled decoders, which upstream
takes from the PDD files alone, are fetched from their repository for every model (`tools/models.cpp`): each published
safetensors file is checked by its SHA-256 and rewritten as a GGUF file with the names and the order the codec reads.

Same Core i9-14900K, Windows 11, MSVC 19.44 x64 Release with the static runtime, 32 threads without affinity,
v5-Small-MF Q8_0 at int8, 8 steps, seed 1. Each worker read the 25 and the 116 characters twice and was timed on the
second. Two comparisons, A and B, each of three alternating rounds; medians in seconds, the total from the request to the
end line with base64 decoded. The machine was in use, so compare within one of them.

| | Characters | Build | Sampling | Codec | Total | RTFx | Peak working set |
|---|---|---|---|---|---|---|---|
| A | 116 | 0.1.7-win.1 | 1.824 | 1.078 | 3.139 | 6.59 | 1.41 GiB |
| A | 116 | 0.2.1, `original` | 1.723 | 0.921 | 2.864 | 7.22 | 1.10 GiB |
| A | 116 | 0.2.1, `fast-24k` | 1.772 | 0.159 | 2.126 | 9.73 | 0.87 GiB |
| A | 25 | 0.1.7-win.1 | 0.486 | 0.246 | 0.851 | 4.51 | 1.35 GiB |
| A | 25 | 0.2.1, `original` | 0.446 | 0.236 | 0.796 | 4.82 | 0.93 GiB |
| A | 25 | 0.2.1, `fast-24k` | 0.467 | 0.035 | 0.614 | 6.25 | 0.80 GiB |
| B | 116 | 0.2.1, `original` | 1.781 | 0.838 | 2.797 | 7.39 | 1.10 GiB |
| B | 116 | 0.2.1, `fast-24k` | 1.663 | 0.147 | 1.983 | 10.43 | 0.87 GiB |
| B | 116 | 0.2.1, `w768-24k` | 1.820 | 0.256 | 2.290 | 9.03 | 0.97 GiB |
| B | 116 | 0.2.1, `w384-24k` | 1.734 | 0.126 | 2.059 | 10.05 | 0.89 GiB |
| B | 25 | 0.2.1, `original` | 0.417 | 0.195 | 0.713 | 5.39 | 0.93 GiB |
| B | 25 | 0.2.1, `fast-24k` | 0.449 | 0.032 | 0.585 | 6.56 | 0.80 GiB |
| B | 25 | 0.2.1, `w768-24k` | 0.447 | 0.064 | 0.615 | 6.24 | 0.87 GiB |
| B | 25 | 0.2.1, `w384-24k` | 0.420 | 0.028 | 0.555 | 6.91 | 0.82 GiB |

The worker's 24 kHz decoders include the conversion to 48 kHz. `gguf-check` and `kernels-check` pass. The original decoder
gave the PCM of the 0.2.0 merge for both texts. The four converted decoders hold the tensors of an earlier conversion with
NumPy, with which the codec at f32 had matched the official PyTorch decoder (w384-24k: 115.94 dB), and `say` gave the
same PCM with each as the build that read that conversion. In one worker, each decoder chosen per request gave the audio of
`say`: the samples of the 24 kHz ones are every other one of the worker's 48 kHz.
