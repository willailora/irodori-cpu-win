// Modified in 2026 by willailora for the Windows (MSVC) and AVX2 build; see the Windows section of README.md.
#include "models.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <system_error>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "decoder-file.h"
#include "fast-decoder.h"
#include "gguf-writer.h"
#include "process.h"
#include "sha256.h"
#include "synthesizer.h"

namespace fs = std::filesystem;

namespace irodori {

// speech.cpp's tools/catalog/catalog.json at 3df264c for v5 and v5-mf and 039751a for PDD. Each file comes from the
// repository at the pinned revision and must have the SHA-256 given. Its default type is speech.cpp's too.
const std::vector<CatalogModel> & catalog() {
    static const std::vector<CatalogModel> models = {
        {"irodori-tts-v5-mf", "sakasegawa/Irodori-TTS-v5-Small-MF-GGUF", "6b7f6db8ff613a2c176af66abca74abef3164246", "q8_0",
         {{"q8_0", "Irodori-TTS-1.3B-MF-v5-Q8_0.gguf", 1647491296, "4f490910588f6ca63165a397c822f7435d438830bbcbb68b36682c96b163d507"},
          {"f16", "Irodori-TTS-1.3B-MF-v5-F16.gguf", 2727357792, "9e4bff4595942fd2ac24fbeb05aeb98a421fd46cafe9ec95dd7c20dbee298b9d"}}},
        {"irodori-tts-v5", "sakasegawa/Irodori-TTS-v5-Small-GGUF", "2ee8d8a2446038ea34ef09d55f5c0ad51251af33", "q8_0",
         {{"q8_0", "Irodori-TTS-1.3B-v5-Q8_0.gguf", 1658369632, "b7e32a22df96c0de6c720b8f1fefcb44e4f4f2660e8e55d1ca310e703ac6cda7"},
          {"f16", "Irodori-TTS-1.3B-v5-F16.gguf", 2747820800, "b24bd6f61a26f4e85e75b03581974c50c7fb933fd5397a311ffc23f3c4eada75"}}},
        {"irodori-tts-v5-pdd4", "sakasegawa/Irodori-TTS-v5-Small-PDD-4step-GGUF", "555e378bc9b97d75ea17888bfc2c03dcd256d479", "q8_0",
         {{"q8_0", "Irodori-TTS-1.3B-PDD-4step-v5-Q8_0.gguf", 1759757216, "33b87bec3b9bcc7d777b7ecdaebd2b987584883098e119949f9aaf40cb3ad25d"},
          {"f16", "Irodori-TTS-1.3B-PDD-4step-v5-F16.gguf", 2849323584, "bc472289b8f8222ed54980c2b4852696bf4addb71b70df8f77adfabf707f0b8a"}}},
        {"irodori-tts-v5-pdd2", "sakasegawa/Irodori-TTS-v5-Small-PDD-2step-GGUF", "e74afc94f947742e59ffbbcd85f5ce6c851b72a5", "q8_0",
         {{"q8_0", "Irodori-TTS-1.3B-PDD-2step-v5-Q8_0.gguf", 1759669920, "de80a83609274d9808ea59ddcafdf5ec6208b5e7c73aa273493a7b4250f59976"},
          {"f16", "Irodori-TTS-1.3B-PDD-2step-v5-F16.gguf", 2849159488, "56568efbfcd651d05cb5449ecc1e63df684b8d9e1b86f37ed097d4f1ae0f9475"}}},
    };
    return models;
}

std::string catalog_name(const Synthesizer & synth) {
    if (synth.fixed_steps()) return "irodori-tts-v5-pdd" + std::to_string(synth.default_steps());
    return synth.guided() ? "irodori-tts-v5" : "irodori-tts-v5-mf";
}

std::string info_name(const Gguf & model, const Synthesizer & synth) {
    return synth.fixed_steps() ? catalog_name(synth) : model.str("general.name");
}

namespace {

fs::path environment(const char * name) {
#ifdef _WIN32
    const wchar_t * value = _wgetenv(fs::u8path(name).c_str());
#else
    const char * value = std::getenv(name);
#endif
    return value ? fs::path(value) : fs::path();
}

struct Choice {
    const CatalogModel * model;
    const CatalogFile * file;
};

Choice choose(const std::string & argument) {
    const size_t colon = argument.find(':');
    const std::string name = argument.substr(0, colon);
    for (const CatalogModel & m : catalog()) {
        if (m.name != name) continue;
        const std::string type = colon == std::string::npos ? m.type : argument.substr(colon + 1);
        for (const CatalogFile & f : m.files) {
            if (f.type == type) return {&m, &f};
        }
        throw std::runtime_error(name + " has no type " + type + "; its types are q8_0 and f16");
    }
    std::string names;
    for (const CatalogModel & m : catalog()) names += (names.empty() ? "" : ", ") + m.name;
    throw std::runtime_error("\"" + argument + "\" is neither a model file, whose path ends in .gguf, nor a model: " + names);
}

fs::path path_of(const Choice & c) {
    std::string folder = c.model->repository;
    folder.replace(folder.find('/'), 1, "--");
    return model_dir() / folder / c.file->sha256 / c.file->file;
}

#ifdef _WIN32
// Leave the empty file in place so every waiter locks the same file. Closing the handle releases the lock.
class FileLock {
public:
    explicit FileLock(fs::path path) {
        path += L".lock";
        handle_ = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) throw std::runtime_error("cannot open " + path.u8string());
        OVERLAPPED at{};
        if (LockFileEx(handle_, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &at)) return;
        if (GetLastError() == ERROR_LOCK_VIOLATION) {
            std::fprintf(stderr, "waiting for another process holding %s\n", path.u8string().c_str());
            if (LockFileEx(handle_, LOCKFILE_EXCLUSIVE_LOCK, 0, 1, 0, &at)) return;
        }
        CloseHandle(handle_);
        throw std::runtime_error("cannot lock " + path.u8string());
    }
    ~FileLock() { CloseHandle(handle_); }
    FileLock(const FileLock &) = delete;
    FileLock & operator=(const FileLock &) = delete;

private:
    HANDLE handle_;
};
#else
// speech.cpp's lock beside the file, so that the two never fetch one file at once: flock() on FILE.lock, removed by its
// holder, and taken again when another process removed the one it waited on.
class FileLock {
public:
    explicit FileLock(const fs::path & file) : path_(file.string() + ".lock") {
        bool told = false;
        for (;;) {
            const int fd = ::open(path_.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
            if (fd < 0) throw std::runtime_error("cannot open " + path_ + ": " + std::generic_category().message(errno));
            if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
                if (!told) std::fprintf(stderr, "waiting for another process that fetches or removes %s\n", file.c_str());
                told = true;
                if (flock(fd, LOCK_EX) != 0) {
                    ::close(fd);
                    throw std::runtime_error("cannot lock " + path_);
                }
            }
            struct stat held, named;
            if (fstat(fd, &held) == 0 && stat(path_.c_str(), &named) == 0 && held.st_dev == named.st_dev && held.st_ino == named.st_ino) {
                fd_ = fd;
                return;
            }
            ::close(fd);
        }
    }
    ~FileLock() {
        ::unlink(path_.c_str());
        ::close(fd_);
    }
    FileLock(const FileLock &) = delete;
    FileLock & operator=(const FileLock &) = delete;

private:
    std::string path_;
    int fd_ = -1;
};
#endif

uint64_t size_or_zero(const fs::path & p) {
    std::error_code e;
    const uintmax_t size = fs::file_size(p, e);
    return e ? 0 : (uint64_t) size;
}

std::string megabytes(uint64_t bytes) {
    return std::to_string((bytes + 500000) / 1000000) + " MB";
}

std::string sha256_of(const fs::path & p) {
    std::ifstream in(p, std::ios::binary);
    std::vector<char> buffer(1 << 20);
    Sha256 hash;
    while (in.read(buffer.data(), (std::streamsize) buffer.size()) || in.gcount() > 0) hash.update(buffer.data(), (size_t) in.gcount());
    return hash.hex();
}

}  // namespace

fs::path model_dir() {
    const fs::path chosen = environment("SPEECH_MODEL_DIR");
    if (!chosen.empty()) {
        if (!chosen.is_absolute()) throw std::runtime_error("SPEECH_MODEL_DIR is " + chosen.u8string() + ", not an absolute path");
        return chosen;
    }
#ifdef _WIN32
    const fs::path local = environment("LOCALAPPDATA");
    if (!local.is_absolute()) throw std::runtime_error("set SPEECH_MODEL_DIR to an absolute path when LOCALAPPDATA is unavailable");
    return local / "speech.cpp" / "models";
#else
    const fs::path home = environment("HOME");
    if (home.empty()) throw std::runtime_error("HOME is not set, so there is no cache folder; set SPEECH_MODEL_DIR to a folder for the models");
#if defined(__APPLE__)
    return home / "Library" / "Caches" / "speech.cpp" / "models";
#else
    // The XDG Base Directory specification ignores a value that is not an absolute path.
    const fs::path xdg = environment("XDG_CACHE_HOME");
    return (xdg.is_absolute() ? xdg : home / ".cache") / "speech.cpp" / "models";
#endif
#endif
}

namespace {

// Local GGUF files can run without a cache directory, even with HOME (LOCALAPPDATA on Windows) unset.
bool has_model_dir() {
    const fs::path chosen = environment("SPEECH_MODEL_DIR");
#ifdef _WIN32
    return chosen.empty() ? !environment("LOCALAPPDATA").empty() : chosen.is_absolute();
#else
    return chosen.empty() ? !environment("HOME").empty() : chosen.is_absolute();
#endif
}

// The checkpoint stores each tensor uncompressed, with a ZIP header and padding between
// records. Fetch only the decoder, and verify the exact range before interpreting any bytes.
fs::path fast_decoder_file(bool fetch) {
    constexpr auto digest = "33e334342605e2ae3374aea0a0da0b47a51da34c9f883fe07278762a8584db35";
    constexpr auto url = "https://huggingface.co/Aratako/Semantic-DACVAE-Japanese-32dim-Fast-Decoder/resolve/"
                         "07a777cadedefe89c69a542abf3299b9f90e98c0/weights.pth";
    if (!fetch && !has_model_dir()) return {};
    const fs::path path = model_dir() / "Aratako--Semantic-DACVAE-Japanese-32dim-Fast-Decoder" / digest / "fast-24k.gguf";
    std::error_code error;
    if (fs::is_regular_file(path, error)) return path;
    if (!fetch) return {};
    fs::create_directories(path.parent_path());
    const FileLock lock(path);
    if (fs::is_regular_file(path)) return path;
    fs::path part = path;
    part += ".part";
    std::fprintf(stderr, "fetching fast-24k (37 MB) from %s\n", url);
    const auto fetched = run({"curl", "--fail", "--location", "--silent", "--show-error", "--speed-limit", "1024",
                              "--speed-time", "60", "--range", "109460032-146439495", "--output", part.u8string(), url}, false);
    if (fetched.code || size_or_zero(part) != 36979464 || sha256_of(part) != digest) {
        fs::remove(part);
        throw std::runtime_error("could not fetch and verify fast-24k; check curl and HTTP range support");
    }
    std::ifstream in(part, std::ios::binary);
    GgufWriter writer;
    writer.str("general.architecture", "irodori-lfm");
    writer.u32("speech.sample_rate", 24000);
    std::vector<char> data;
    for (const auto & w : fast_weights()) {
        data.resize(w.bytes());
        if (!in.read(data.data(), w.bytes())) throw std::runtime_error("short fast decoder record " + w.name);
        writer.tensor(w.name, data.data(), w.in, w.out);
        in.seekg(128, std::ios::cur);
    }
    in.close();
    writer.write(part.u8string());
    if (sha256_of(part) != "028131a0b7e32c63454a33122a89f585383e84fc6d8dac38aaa89472448ee257") {
        fs::remove(part);
        throw std::runtime_error("fast-24k conversion failed the GGUF SHA-256 check");
    }
    fs::rename(part, path);
    return path;
}

constexpr char kDistilledUrl[] = "https://huggingface.co/dena-ai/Semantic-DACVAE-Japanese-32dim-Distilled-Decoder";

// DeNA's distilled decoders as they published them: one safetensors file each, of F32 tensors.
struct Distilled {
    const char * name;
    int width, sample_rate;
    uint64_t size;
    const char * sha256;
};

constexpr Distilled kDistilled[] = {
    {"w768-24k", 768, 24000, 75885564, "e641adf608fa26b55074c3eea7e713e8987d0cd1d5ce23e46b74f823033ba28d"},
    {"w384-24k", 384, 24000, 24596068, "a98f9ec9cfe69da02fd3bd514d5e0d84deabd20798e9bcdff5a2685dbf72992e"},
    {"w768-48k", 768, 48000, 76475388, "92759e9fa37aa76af53c8c7d7c0267279af1edf7a513bef1258d45a17414dfa0"},
    {"w384-48k", 384, 48000, 24743524, "34bd29b01a67569952a1726b25d77bdc1575dd5c235c22763074f935f316d912"},
};

// Rewrites a published file, whose SHA-256 has been checked, into the names and the order that Codec reads: weights
// [width, out, in], and each snake's 1 / alpha beside its alpha. The header is JSON of a known form, so it is searched.
void convert_distilled(const Distilled & d, const fs::path & from, const fs::path & to) {
    std::string bytes(d.size, '\0');
    std::ifstream in(from, std::ios::binary);
    if (!in.read(bytes.data(), (std::streamsize) bytes.size())) throw std::runtime_error("cannot read " + from.u8string());
    uint64_t length = 0;
    std::memcpy(&length, bytes.data(), sizeof length);
    if (length > bytes.size() - sizeof length) throw std::runtime_error(from.u8string() + " is not a safetensors file");
    const std::string header = bytes.substr(sizeof length, length);
    const char * data = bytes.data() + sizeof length + length;
    const uint64_t left = bytes.size() - sizeof length - length;
    const auto take = [&](const std::string & name, uint64_t elements) {
        const size_t at = header.find("\"" + name + "\":{");
        const std::string key = "\"data_offsets\":[";
        const size_t offsets = at == std::string::npos ? at : header.find(key, at);
        if (offsets == std::string::npos) throw std::runtime_error(std::string(d.name) + " has no tensor " + name);
        const uint64_t begin = std::strtoull(header.c_str() + offsets + key.size(), nullptr, 10);
        if (begin > left || elements * sizeof(float) > left - begin) throw std::runtime_error(std::string(d.name) + "'s " + name + " runs past the file");
        std::vector<float> v(elements);
        std::memcpy(v.data(), data + begin, elements * sizeof(float));
        return v;
    };

    GgufWriter w;
    w.str("general.architecture", kDistilledArchitecture);
    w.str("general.name", d.name);
    w.str("general.license", "mit");
    w.str("general.source.url", kDistilledUrl);
    w.u32("speech.sample_rate", (uint32_t) d.sample_rate);
    w.u32("irodori-tts.latent_dim", 32);
    const std::string prefix = "codec.distilled." + std::string(d.name) + ".";
    const auto snake = [&](const std::string & from_name, const std::string & name, int channels) {
        std::vector<float> alpha = take(from_name + ".alpha", channels);
        w.tensor(prefix + name + ".alpha", alpha.data(), channels);
        for (float & a : alpha) a = 1.0f / (a + 1e-9f);
        w.tensor(prefix + name + ".inv_alpha", alpha.data(), channels);
    };
    const auto conv = [&](const std::string & from_name, const std::string & name, int64_t cin, int64_t cout, int64_t k, bool up = false) {
        // Published as [out, in, width], and a transposed convolution as [in, out, width].
        const std::vector<float> v = take(from_name + ".weight", cin * cout * k);
        std::vector<float> t(v.size());
        for (int64_t j = 0; j < k; j++) {
            for (int64_t o = 0; o < cout; o++) {
                for (int64_t i = 0; i < cin; i++) t[(j * cout + o) * cin + i] = v[(up ? i * cout + o : o * cin + i) * k + j];
            }
        }
        w.tensor(prefix + name + ".weight", t.data(), cin, cout, k);
        w.tensor(prefix + name + ".bias", take(from_name + ".bias", cout).data(), cout);
    };
    conv("projection", "in_proj", 32, 1024, 1);
    conv("intro", "conv_in", 1024, d.width, 7);
    int c = d.width;
    const std::vector<int64_t> rates = distilled_rates(d.sample_rate);
    for (size_t b = 0; b < rates.size(); b++) {
        const std::string block = "blocks." + std::to_string(b) + ".", blk = "blk." + std::to_string(b);
        snake(block + "0", blk + ".snake", c);
        conv(block + "1", blk + ".up", c, c / 2, 2 * rates[b], true);
        c /= 2;
        for (int j = 0; j < 3; j++) {
            const std::string layers = block + std::to_string(j + 2) + ".layers.", res = blk + ".res." + std::to_string(j);
            snake(layers + "0", res + ".snake1", c);
            conv(layers + "1", res + ".conv1", c, c, 7);
            snake(layers + "2", res + ".snake2", c);
            conv(layers + "3", res + ".conv2", c, c, 1);
        }
    }
    snake("post.0", "out_snake", c);
    conv("post.1", "conv_out", c, 1, 7);
    w.write(to.u8string());
}

fs::path distilled_file(const Distilled & d, bool fetch) {
    if (!fetch && !has_model_dir()) return {};
    const std::string name = d.name;
    const fs::path path = model_dir() / "dena-ai--Semantic-DACVAE-Japanese-32dim-Distilled-Decoder" / d.sha256 / (name + ".gguf");
    std::error_code error;
    if (fs::is_regular_file(path, error)) return path;
    if (!fetch) return {};
    fs::create_directories(path.parent_path());
    const FileLock lock(path);
    if (fs::is_regular_file(path)) return path;
    fs::path part = path, whole = path;
    part += ".safetensors.part";
    whole += ".part";
    const std::string url = kDistilledUrl + std::string("/resolve/6f0939ff6f9b87319d0d813390e1b08f8cdf64b1/") + name + "/model.safetensors";
    std::fprintf(stderr, "fetching %s (%s) from %s\n", d.name, megabytes(d.size).c_str(), url.c_str());
    const auto fetched = run({"curl", "--fail", "--location", "--silent", "--show-error", "--speed-limit", "1024", "--speed-time", "60",
                              "--output", part.u8string(), url}, false);
    if (fetched.code || size_or_zero(part) != d.size || sha256_of(part) != d.sha256) {
        fs::remove(part, error);
        throw std::runtime_error("could not fetch and verify " + name + " from " + url);
    }
    convert_distilled(d, part, whole);
    fs::remove(part, error);
    fs::rename(whole, path);
    return path;
}

}  // namespace

fs::path decoder_file(const std::string & name, bool fetch) {
    if (name == kFastDecoder) return fast_decoder_file(fetch);
    for (const Distilled & d : kDistilled) {
        if (name == d.name) return distilled_file(d, fetch);
    }
    return {};
}

std::map<std::string, std::string> decoder_files(const std::string & wanted) {
    std::map<std::string, std::string> files;
    for (const std::string & name : separate_decoders()) {
        const fs::path path = decoder_file(name, name == wanted);
        if (!path.empty()) files[name] = path.u8string();
    }
    return files;
}

fs::path pull(const std::string & name) {
    if (const fs::path decoder = decoder_file(name, true); !decoder.empty()) return decoder;
    const Choice c = choose(name);
    const fs::path path = path_of(c);
    std::error_code e;
    if (fs::is_regular_file(path, e)) return path;
    fs::create_directories(path.parent_path(), e);
    if (e) throw std::runtime_error("cannot make the folder " + path.parent_path().u8string() + ": " + e.message());
    const FileLock lock(path);
    // A file is renamed into place only once it is whole and checked.
    if (fs::is_regular_file(path, e)) return path;

    const CatalogFile & file = *c.file;
    fs::path part = path;
    part += ".part";
    const std::string url = "https://huggingface.co/" + c.model->repository + "/resolve/" + c.model->revision + "/" + file.file;
    if (size_or_zero(part) > file.size) fs::remove(part, e);
    const uint64_t offset = size_or_zero(part);
    std::fprintf(stderr, "fetching %s, %s (%.2f GB), from %s into %s\n", name.c_str(), file.file.c_str(), file.size / 1e9, url.c_str(),
                 path.parent_path().u8string().c_str());
    if (offset > 0) std::fprintf(stderr, "resuming at %s of %s\n", megabytes(offset).c_str(), megabytes(file.size).c_str());
    if (offset < file.size) {
        // The system's curl, so that its certificates and proxies apply and this program links no TLS library; it
        // appends to the partial file from where it stops.
        if (!on_path("curl")) throw std::runtime_error("irodori-cpu fetches models with curl, which is not on PATH; install curl, or give a model file's path");
        std::vector<std::string> args = {"curl", "--fail", "--location", "--silent", "--show-error", "--speed-limit", "1024", "--speed-time", "60",
                                         "--continue-at", std::to_string(offset), "--output", part.u8string(), url};
        const auto started = std::chrono::steady_clock::now();
        Finished f;
        std::thread curl([&] { f = run(args, false); });
        std::atomic<bool> running{true};
        std::thread progress([&] {
            while (running) {
                std::this_thread::sleep_for(std::chrono::seconds(5));
                if (!running) break;
                const uint64_t done = size_or_zero(part);
                const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
                std::fprintf(stderr, "  %s of %s, %d%%, %.1f MB/s\n", megabytes(done).c_str(), megabytes(file.size).c_str(),
                             (int) (100 * done / file.size), (done - offset) / 1e6 / std::max(seconds, 1e-3));
            }
        });
        curl.join();
        running = false;
        progress.join();
        if (f.code != 0) {
            throw std::runtime_error("fetching " + url + " failed with curl's exit code " + std::to_string(f.code) + "; the same command resumes it");
        }
    }
    const uint64_t done = size_or_zero(part);
    if (done != file.size) {
        throw std::runtime_error("curl ended after " + std::to_string(done) + " of the file's " + std::to_string(file.size) + " bytes; the same command resumes it");
    }
    const std::string sha256 = sha256_of(part);
    if (sha256 != file.sha256) {
        fs::remove(part, e);
        throw std::runtime_error("the SHA-256 of the fetched " + file.file + " is " + sha256 + ", not " + file.sha256 + "; it was removed");
    }
    fs::rename(part, path, e);
    if (e) throw std::runtime_error("cannot rename " + part.u8string() + ": " + e.message());
    std::fprintf(stderr, "fetched %s and checked its SHA-256\n", name.c_str());
    return path;
}

std::string model_file(const std::string & argument) {
    if (argument.size() > 5 && argument.compare(argument.size() - 5, 5, ".gguf") == 0) return argument;
    const fs::path path = path_of(choose(argument));
    std::error_code e;
    return (fs::is_regular_file(path, e) ? path : pull(argument)).u8string();
}

}  // namespace irodori
