// Modified in 2026 by willailora for DeNA's decoders with every model; see the Windows section of README.md.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace irodori {

struct CatalogFile {
    std::string type, file;
    uint64_t size;
    std::string sha256;
};

struct CatalogModel {
    std::string name, repository, revision, type;
    std::vector<CatalogFile> files;
};

const std::vector<CatalogModel> & catalog();

class Synthesizer;
class Gguf;

std::string catalog_name(const Synthesizer & synth);

// The worker and options have always given the GGUF name of v5-Small and v5-Small-MF.
std::string info_name(const Gguf & model, const Synthesizer & synth);

// A model file's path: `argument` itself when it names a .gguf file, or the file of a catalog name NAME[:TYPE],
// fetched first unless it is in the model folder.
std::string model_file(const std::string & argument);

// The file of one of separate_decoders(); empty when not yet installed and fetch is false.
std::filesystem::path decoder_file(const std::string & name, bool fetch);

// The files of separate_decoders() at hand by name, `wanted` (or none of them) fetched first.
std::map<std::string, std::string> decoder_files(const std::string & wanted);

// Fetches NAME[:TYPE] or a decoder unless it is in the model folder, and returns its path.
std::filesystem::path pull(const std::string & name);

// speech.cpp's model folder, which the two share: SPEECH_MODEL_DIR, or speech.cpp/models in the user's cache folder.
std::filesystem::path model_dir();

}  // namespace irodori
