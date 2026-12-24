<!-- Written in 2026 by willailora for irodori-cpu-win. Below the line is upstream's README of 0.2.1. -->
# irodori-cpu-win

Runs [Irodori-TTS](https://github.com/Aratako/Irodori-TTS) v5, a Japanese speech synthesis model, on Windows with the CPU alone. No GPU, no WSL and no Python.

This is [nyosegawa/irodori-cpu](https://github.com/nyosegawa/irodori-cpu) ported to Windows. The original does not plan to support Windows ([ROADMAP](https://github.com/nyosegawa/irodori-cpu/blob/main/ROADMAP.md), in Japanese), so the Windows version is published on its own. It is not official and not affiliated with the original repository. Please do not send questions about the Windows version there.

[日本語](README.md) · English

## Usage

1. Download `irodori-cpu-win-*-x64.zip` from [Releases](https://github.com/willailora/irodori-cpu-win/releases) and unzip it anywhere. There is nothing to install.
2. Open PowerShell in that folder and run this. The first run fetches the model (about 1.7 GB) and the decoder (about 37 MB).

```powershell
.\irodori-cpu.exe say irodori-tts-v5-mf --voice none --steps 8 --codec-decoder fast-24k --text "明日の東京は晴れです。" -o out.wav
```

To speak in a recorded voice, make a voice file first.

```powershell
.\irodori-cpu.exe voice me.wav me.voice.gguf
.\irodori-cpu.exe say irodori-tts-v5-mf --voice me.voice.gguf --steps 8 --codec-decoder fast-24k --text "明日の東京は晴れです。" -o out.wav
```

- We recommend `--steps 8` for longer texts. With the default 4 steps, noise appeared in the second half of a 20-second utterance.
- To use it from another program, run `worker` ([docs/worker.md](docs/worker.md), in Japanese). It keeps the model loaded and takes one sentence at a time.
- Models go into `%LOCALAPPDATA%\speech.cpp\models`; set `SPEECH_MODEL_DIR` to change that. They are fetched with the curl that comes with Windows.

## Choosing the decoder

`--codec-decoder` chooses the part that makes the audio at the end. Every decoder works with every model and is fetched at its first use. `irodori-cpu.exe pull NAME` fetches one beforehand.

| Name | Audio | Size | Long | Short | |
|---|---|---|---:|---:|---|
| `original` | 48 kHz | in the model | 2.80 s | 0.71 s | The codec's own. Keeps the highest frequencies |
| `fast-24k` | 24 kHz | 37 MB | 1.98 s | 0.59 s | Fast Decoder by Aratako, the author of Irodori-TTS |
| `w768-24k` | 24 kHz | 76 MB | 2.29 s | 0.61 s | DeNA's distilled decoder |
| `w384-24k` | 24 kHz | 25 MB | 2.06 s | 0.56 s | DeNA's distilled decoder, the smallest |

The times are for 20.68 s and 3.84 s of speech, under the conditions of "Speed" below. 24 kHz audio has nothing above 12 kHz. DeNA's 48 kHz decoders `w768-48k` and `w384-48k` can be chosen too.

The author of this port heard no difference between `fast-24k` and `w384-24k`. Use whichever you like.

## Speed

Medians of three alternating runs of the previous release, `v0.1.7-win.1`, and 0.2.1 on a Core i9-14900K on 2026-12-25: v5-Small-MF Q8_0, 8 steps, `int8`, 32 threads, without the loading time. Other programs were running on the PC.

| | 0.1.7-win.1 | 0.2.1 | 0.2.1 with `fast-24k` |
|---|---:|---:|---:|
| Long (20.68 s of speech) | 3.14 s | 2.86 s | 2.13 s |
| Short (3.84 s of speech) | 0.85 s | 0.80 s | 0.61 s |
| Peak memory (long) | 1.41 GiB | 1.10 GiB | 0.87 GiB |

[docs/windows.md](docs/windows.md) has the measurements of the earlier versions and of what was changed for Windows alone.

## Differences from irodori-cpu

- One exe built with MSVC. The Visual C++ Redistributable is not needed.
- It needs a 64-bit CPU with AVX2, FMA and F16C, and uses AVX-VNNI for `int8` where there is one.
- DeNA's four distilled decoders work with every model, not only with PDD.
- `serve` and `update` are not available. Use `worker` and `say`, and take new versions from Releases.
- A process without a window is kept out of Windows 11's efficiency mode, which made it slower.
- The work is split a little differently, so the same seed gives a different take than on Linux.
- **Tested on a single machine: an i9-14900K on Windows 11.** Other AVX2 CPUs and CPUs with AVX-512 have not been tested.

## Building it yourself

Run these two lines with the Visual Studio 2022 C++ build tools and CMake:

```powershell
cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
cmake --build build-win --config Release
```

The code is under the Apache License 2.0 ([LICENSE](LICENSE)). See the page of each model and decoder for its terms.

---

**Below is the README of the original irodori-cpu 0.2.1.** Its installation and Muse sections are for Linux and macOS; on Windows, follow the instructions above. The commands and options are the same except for `serve` and `update`.

<p align="center"><img src="docs/images/banner.png" alt="irodori-cpu" width="768"></p>

<p align="center">
  A fast runtime for Irodori-TTS that runs on the CPU alone. It works on Muse too
</p>

<p align="center">
  <a href="#install">Install</a> ·
  <a href="#quick-start">Quick start</a> ·
  <a href="#on-muse">On Muse</a> ·
  <a href="#models">Models</a> ·
  <a href="#commands">Commands</a> ·
  <a href="#accuracy-and-speed">Accuracy and speed</a> ·
  <a href="#documentation">Documentation</a>
</p>

<p align="center">
  <a href="README.md">日本語</a> · English
</p>

<p align="center">
  <a href="https://github.com/nyosegawa/irodori-cpu/actions/workflows/build.yml"><img src="https://img.shields.io/github/actions/workflow/status/nyosegawa/irodori-cpu/build.yml?branch=main&style=flat-square&label=CI" alt="CI"></a>
  <a href="https://github.com/nyosegawa/irodori-cpu/releases/latest"><img src="https://img.shields.io/github/v/release/nyosegawa/irodori-cpu?style=flat-square" alt="Latest release"></a>
  <img src="https://img.shields.io/badge/CPU-Linux%20x64%20%C2%B7%20arm64%20%C2%B7%20macOS-lightgrey?style=flat-square" alt="CPU on Linux x64 and arm64, and macOS">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache--2.0-green?style=flat-square" alt="Apache License 2.0"></a>
</p>

irodori-cpu runs v5-Small and v5-Small-MF of [Irodori-TTS](https://github.com/Aratako/Irodori-TTS), a Japanese speech synthesis model, and DeNA's two PDD distillations of v5-Small, on computers without a GPU. It speaks in the voice of a recorded person, or in a voice and a way of speaking described in words.

- **Fast on the CPU alone.** On four AMD EPYC 9R45 cores, MF makes 23 seconds of speech per second with the original decoder and 42 with `--codec-decoder fast-24k`.
- **One binary.** No Python and no CUDA. A model is fetched the first time it is used.
- **A stand-in for speech.cpp's worker.** It speaks the JSON Lines of `speech worker`, and shares its model files and voice files.
- **Checked against the official code.** Every stage, from the text's normalization to the audio, is compared with the official implementation.

One request makes up to 60 s of speech. A longer text is read a sentence at a time, joined with 0.3 s of silence. Given preceding speech and its words, it continues them in the same voice and manner ([worker](docs/worker.md#前の音声の続きを話す), [serve](docs/serve.md#前の音声の続きを話す)).

> To an agent: given this repository and asked to read text aloud or make a voice, read [skills/irodori-cpu/SKILL.md](skills/irodori-cpu/SKILL.md) and follow it.

## Install

On x86-64 or arm64 Linux (glibc 2.34 or later) or a Mac with Apple silicon (macOS 11 or later), this installs it as `~/.local/bin/irodori-cpu`. Linux arm64 and the Mac are supported from 0.2.0.

```sh
curl -fsSL https://raw.githubusercontent.com/nyosegawa/irodori-cpu/main/install.sh | sh
```

When a new release is out, `irodori-cpu update` installs it. Releases are signed, and `update` checks the signature before it replaces anything; when it does not hold, it stops and changes nothing. install.sh checks the same signature when the system has ssh-keygen. The keys' fingerprints are `SHA256:mfIC586dgdUuOLNQMfOnF/NOy8XO02q46goF0rZiaec` and `SHA256:PrBMLwe/C4OGxpxhO4sX1BF+S9xDHpIAVZ/Al79tFgI`. From 0.1.3 or earlier, run `update` once; the updates after it check the signature.

On ARM it runs on kernels written for each CPU's instructions, fastest on an Apple M4 or later, which has SME2. On an x86 CPU without AVX-512 it runs on kernels written for AVX2: on two cores of a Zen 3, v5-Small-MF made about 2 seconds of speech a second at `int8`. It runs without AVX2 too, about 10 times slower. To build from source, run `cmake -B build && cmake --build build -j` with CMake and a C++17 compiler.

## Quick start

```sh
# Fetch the model (about 1.7 GB; say and the others fetch it too when given its name and it is missing)
irodori-cpu pull irodori-tts-v5-mf

# Make a voice file from a reference recording
irodori-cpu voice me.wav me.voice.gguf

# Speak in that voice; [笑い] is one of v5's tags
irodori-cpu say irodori-tts-v5-mf --voice me.voice.gguf --text "[笑い]明日の東京は晴れです。" -o out.wav

# Describe the voice and the way of speaking in words (v5-Small and PDD)
irodori-cpu say irodori-tts-v5 --voice none --voice-caption "落ち着いた低い男性の声" \
  --instructions "ゆっくり話す" --text "明日の東京は晴れです。" -o out.wav

# Serve OpenAI's speech API at http://127.0.0.1:8080/v1
irodori-cpu serve irodori-tts-v5-mf
```

[docs/serve.md](docs/serve.md) shows how to use it from OpenAI's clients. To talk to it as to speech.cpp's worker, start `irodori-cpu worker` ([docs/worker.md](docs/worker.md)).

By default it runs a thread for each physical core, and no more than a cgroup's CPU quota allows. Where the cap cannot be seen, as on Muse, fewer `--threads` run faster.

## On Muse

Give Muse's agent this repository's URL and what you want:

```text
Speak 「今日はいい天気ですね。」 with https://github.com/nyosegawa/irodori-cpu.
```

The agent installs irodori-cpu, speaks the text and gives you the file. The speech and voices it makes are kept in `/home/hatch/irodori/`, so a replaced VM does not lose them.

For everyday reading the agent uses MF with Fast Decoder. Ask for high quality to keep the original 48 kHz sound, or for the shortest generation time to use PDD2 with Fast Decoder on short sentences. Asking to speak faster changes the pace of speech.

You can also ask for these. Start each request with this repository's URL.

- **Speak in your own voice.** Attach a WAVE recording of one person speaking for a few seconds to a few tens of seconds, and ask "keep the voice of this recording as 'my voice'". After that, ask "read this in 'my voice'".
- **Make a voice from words.** Ask "make a calm, low male voice", and the agent makes five candidates; listen and choose one. Making them takes a few minutes.
- **Read a long text.** Attach the text and ask "read this aloud".

Do not imitate another person's voice without their consent.

Muse's VM has 4 vCPUs and about 1.5 CPUs of work. On an AMD EPYC 9D25, MF with the original decoder made 3.6 seconds of speech per second (0.2.0, 20 sentences, `int8`, 2 threads, 2026-12-17). Fast Decoder has yet to be measured on Muse.

## Models

| Name | Model | Default steps | Voice caption | File (q8_0 / f16) |
|---|---|---|---|---|
| `irodori-tts-v5-mf` | [Aratako/Irodori-TTS-v5-Small-MF](https://huggingface.co/Aratako/Irodori-TTS-v5-Small-MF) | 4 | no | 1.65 / 2.73 GB |
| `irodori-tts-v5` | [Aratako/Irodori-TTS-v5-Small](https://huggingface.co/Aratako/Irodori-TTS-v5-Small) | 40 (guided) | yes | 1.66 / 2.75 GB |
| `irodori-tts-v5-pdd4` | [dena-ai/Irodori-TTS-v5-Small-PDD-4step](https://huggingface.co/dena-ai/Irodori-TTS-v5-Small-PDD-4step) | 4 (fixed) | yes | 1.76 / 2.85 GB |
| `irodori-tts-v5-pdd2` | [dena-ai/Irodori-TTS-v5-Small-PDD-2step](https://huggingface.co/dena-ai/Irodori-TTS-v5-Small-PDD-2step) | 2 (fixed) | yes | 1.76 / 2.85 GB |

Every model takes a reference's voice, `--voice none` (the model chooses the voice), instructions on the way of speaking (`--instructions`) and v5's tags. The two PDD models are DeNA's distillations of v5-Small into 4 and 2 steps.

- Use the faster v5-Small-MF unless you need more. Use v5-Small to make a voice from a voice caption, or to tune the steps and the guidance.
- PDD4 runs no faster than MF. It is here for its accuracy when it continues a long text, and for voice captions, not for speed. Asked by speech.cpp to speak a paragraph of 30 sentences, each continuing the speech before it, PDD4 was heard at a CER of 5.61% and MF at 6.89%.
- PDD2 runs about 1.3 times as fast as MF. It sounds slightly less natural, though, and slurs words when it continues long speech (a CER of 19.9% on the same paragraph). Use it for a short text that should come sooner.
- The PDD files also hold two distilled, smaller decoders of the codec. `--codec-decoder w768-48k` or `w384-48k` turns the latent into audio faster. `w768-48k` sounds as the original decoder does; `w384-48k` slightly less natural.
- On the command line, all four models can use [Aratako's Fast Decoder](https://huggingface.co/Aratako/Semantic-DACVAE-Japanese-32dim-Fast-Decoder) with `--codec-decoder fast-24k`. The first use downloads about 37 MB. `say` writes a 24 kHz WAVE file. Keep the default 48 kHz decoder to preserve higher frequencies.
- To use a voice made with v5-Small or PDD on MF, make a voice file from speech made in it.
- A name alone uses the Q8_0 file; `:f16`, as in `irodori-tts-v5-mf:f16`, uses the F16 one.
- The model files are kept in speech.cpp's folder, so speech.cpp can share them.

## Commands

| Command | What it does |
|---|---|
| `irodori-cpu say MODEL --text TEXT -o OUT.wav` | speaks a text into a WAVE file |
| `irodori-cpu worker MODEL` | answers JSON Lines on stdin (as speech.cpp's `speech worker` does) |
| `irodori-cpu serve MODEL [MODEL]` | serves OpenAI's speech API (`/v1/audio/speech`) over HTTP |
| `irodori-cpu voice REF.wav... OUT.voice.gguf` | makes a voice file from reference recordings |
| `irodori-cpu options MODEL [--json]` | lists the options a model takes, with their types, ranges and defaults |
| `irodori-cpu pull NAME[:TYPE]...` | fetches models or `fast-24k` and prints their paths |
| `irodori-cpu update [--check]` | updates to the latest release once its signature holds; `--check` only says whether one is out |

`say` and `worker` take speech.cpp's options by its names (`--steps`, `--seed`, `--speed` and others). [docs/options.md](docs/options.md) lists them (in Japanese).

## Accuracy and speed

RTFx is the number of seconds of speech produced per second. On AWS EC2 c8a.xlarge (AMD EPYC 9R45, 2026-12-20), the worker read 20 sentences (144.6 s) in the same voice with Q8_0 at `int8`. These are medians of three runs, excluding loading. The CPU cap approximates Muse's allowance.

| Model | Decoder | 4 threads | 2 threads, 150% CPU |
|---|---|---:|---:|
| MF | `original` | 23.2 | 9.7 |
| MF | `fast-24k` | 41.6 | 18.0 |
| PDD2 | `original` | 29.1 | 12.2 |
| PDD2 | `fast-24k` | 65.1 | 29.1 |
| PDD2 | `w384-48k` | 62.0 | 27.2 |
| PDD4 | `fast-24k` | 41.7 | 18.0 |
| PDD4 | `w384-48k` | 40.4 | 17.2 |

Fast Decoder finishes a sentence in one pass. For a quick start to playback, PDD2 with `w384-48k` sent the first audio sooner. See [timings and recognition errors](docs/accuracy.md#fast-decoder-の速度と聞き取りの誤り).

`--precision` chooses the precision of the DiT's and the codec's matrix products. `int8`, the default, is the fastest and takes the least memory. `f32` gives the speech closest to the official implementation. Against `f32`, `int8` and `bf16` sound like another take of the same sentence, as easy to make out. On x86 every precision runs with AVX-512F/BW/VL or AVX2. `int8` runs several times faster on a CPU with AVX512_VNNI, and on a Xeon with AMX under Linux, `int8` and `bf16` multiply on AMX. With AVX2, `int8` runs about 1.3 times as fast as `f32`, and `bf16` no faster than `f32`. On ARM, `int8` runs faster with dotprod or i8mm.

For the precision comparison below, we used a GCP c4d-highcpu-4 (AMD EPYC 9B45, 4 vCPUs, 20 sentences, about 150 s of speech, 2026-12-17). Compare speeds within the same machine.

| | `f32` | `bf16` | `int8` |
|---|---|---|---|
| v5-Small-MF, 4 steps, 4 threads | 3.65 | 6.68 | 11.9 |
| v5-Small, 40 steps, 4 threads | 0.412 | 0.756 | 1.35 |
| v5-Small, 16 steps, 4 threads | 0.941 | 1.72 | 3.08 |
| v5-Small-MF, capped at 1.5 CPUs, 2 threads | 2.71 | 4.85 | 8.43 |
| CER heard by qwen3-asr-1.7b, MF / v5-Small | 1.74% / 1.00% | 1.91% / 1.00% | 1.16% / 0.91% |
| Peak memory, MF | 1.7 GiB | 1.6 GiB | 0.9 GiB |

The PDD models and the distilled decoders were measured on the same VM at `int8` too. v5-Small-MF's numbers are the `int8` column above.

| `int8` | 4 threads | Capped at 1.5 CPUs, 2 threads | CER |
|---|---|---|---|
| PDD4 | 11.9 | 8.44 | 1.91% |
| PDD4, `--codec-decoder w768-48k` | 17.8 | 12.9 | 2.07% |
| PDD4, `--codec-decoder w384-48k` | 20.8 | 15.1 | 1.99% |
| PDD2 | 15.2 | 10.7 | 1.41% |

speech.cpp's worker on the same CPU made 0.374 with v5-Small-MF and 0.094 with v5-Small at 40 steps. [docs/accuracy.md](docs/accuracy.md) has the checks against the official implementation (in Japanese).

## Documentation

- [docs/options.md](docs/options.md): the commands' and the requests' options, and how to choose a precision
- [docs/worker.md](docs/worker.md): the worker's protocol
- [docs/serve.md](docs/serve.md): using it as OpenAI's speech API
- [docs/accuracy.md](docs/accuracy.md): the checks against the official implementation, and how speed is measured
- [AGENTS.md](AGENTS.md): the design and the working rules, for developers

## License

irodori-cpu's code is under the Apache License 2.0 ([LICENSE](LICENSE)).

The model files are the conversions [speech.cpp](https://github.com/nyosegawa/speech.cpp) put on Hugging Face. Each holds Aratako's [Irodori-TTS v5-Small](https://huggingface.co/Aratako/Irodori-TTS-v5-Small) or [v5-Small-MF](https://huggingface.co/Aratako/Irodori-TTS-v5-Small-MF), or DeNA's [4-step PDD model](https://huggingface.co/dena-ai/Irodori-TTS-v5-Small-PDD-4step) or [2-step one](https://huggingface.co/dena-ai/Irodori-TTS-v5-Small-PDD-2step), with the codec [Semantic-DACVAE-Japanese-32dim](https://huggingface.co/Aratako/Semantic-DACVAE-Japanese-32dim) and the text encoders. The PDD files also hold DeNA's distilled [decoders](https://huggingface.co/dena-ai/Semantic-DACVAE-Japanese-32dim-Distilled-Decoder) of the codec. All are under the MIT License. The optional [Fast Decoder](https://huggingface.co/Aratako/Semantic-DACVAE-Japanese-32dim-Fast-Decoder) comes directly from Aratako under the MIT License.

Irodori-TTS comes with ethical restrictions. Imitating a person's voice without their consent and making speech to mislead are forbidden. Read the model cards before use.
