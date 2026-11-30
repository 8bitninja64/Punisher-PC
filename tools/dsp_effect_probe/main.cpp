/* Read-only title-image assessment using the actual pinned SDK decoder. */
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <iterator>
#include <chrono>
#include "audio_crosstalk.h"
#include "xdk/dsp_image.cpp"

static std::vector<uint8_t> guest_state;
namespace kernel {
uint32_t R32(uint32_t address) {
    if (address > guest_state.size() || guest_state.size() - address < 4) {
        std::fprintf(stderr, "Effect state read outside fixture: %08x\n", address); std::abort();
    }
    uint32_t value; std::memcpy(&value, guest_state.data() + address, 4); return value;
}
}
extern "C" {
void *effect_reference_create(const uint8_t *, size_t, const uint8_t *, size_t, uint32_t);
int effect_reference_frame(void *, const int32_t *, int32_t *, uint32_t *);
void effect_reference_destroy(void *);
uint32_t effect_reference_state_word(void *, uint32_t);
void effect_reference_transfers(void *, uint32_t *, uint32_t *);
}
static void require(bool condition, const char *why) {
    if (!condition) { std::fprintf(stderr, "%s\n", why); std::exit(2); }
}
static void save(const std::filesystem::path &path, const uint8_t *bytes, size_t count) {
    require(!std::filesystem::exists(path), "Refusing to overwrite an artifact");
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(bytes), count);
    require(bool(out), "Unable to write private effect artifact");
}
static void compare_crosstalk(const std::vector<uint8_t>& code, const std::vector<uint8_t>& state,
                             const std::filesystem::path& folder, bool bypass_integer) {
    std::ofstream report(folder / "crosstalk_comparison.json");
    report << "{\"cases\":[";
    uint64_t total_fixed_differences = 0;
    for (unsigned mode = 0; mode < 10; ++mode) {
        uint32_t flags = mode & 1 ? 2 : 0;
        guest_state = state;
        std::memcpy(guest_state.data() + 16, &flags, 4);
        void *reference = effect_reference_create(code.data(), code.size(), state.data(), state.size(), flags);
        dsp::Effect effect; effect.kind = dsp::Kind::Crosstalk; effect.state = 0;
        dsp::g_x.clear();
        PunisherCrosstalk fixed_state = {};
        uint32_t rng = 0x12345678, total_instructions = 0;
        double max_error_lsb = 0, sum_error_lsb = 0;
        uint64_t samples = 0, differing = 0, nonzero = 0, fixed_differing = 0, state_differing = 0;
        int64_t fixed_max_error = 0;
        for (unsigned frame = 0; frame < 32; ++frame) {
            int32_t input[1024] = {}, output[1024] = {}, fixed[1024];
            for (unsigned bin = 6; bin < 10; ++bin) {
                for (unsigned i = 0; i < 32; ++i) {
                    rng = rng * 1664525u + 1013904223u;
                    int32_t value = 0;
                    if (mode < 2) value = frame == 0 && i == bin - 6 ? 0x400000 : 0;
                    else if (mode < 4) value = (int32_t)(rng >> 8) - 0x800000;
                    else if (mode < 6) value = bin & 1 ? -0x700000 : 0x700000;
                    else value = (int32_t)(rng >> 8) - 0x800000;
                    input[bin * 32 + i] = value;
                }
            }
            if (mode >= 6) {
                const unsigned outputs[] = { 0, 1, 4, 5 };
                for (unsigned bin : outputs) for (unsigned i = 0; i < 32; ++i) {
                    rng = rng * 1664525u + 1013904223u;
                    input[bin * 32 + i] = mode < 8 ? (int32_t)(rng >> 8) - 0x800000 : (i & 1 ? -0x7fffff : 0x7fffff);
                }
            }
            std::memcpy(fixed, input, sizeof(input));
            for (unsigned bin = 0; bin < 32; ++bin) {
                auto &buffer = dsp::At(0x1400 + bin * 32);
                for (unsigned i = 0; i < 32; ++i) buffer[i] = float(input[bin * 32 + i]) / 8388608.0f;
            }
            uint32_t instructions = 0;
            require(effect_reference_frame(reference, input, output, &instructions) == 0, "DSP effect did not return");
            total_instructions += instructions;
            dsp::RunCrosstalk(effect, 32);
            const int32_t *fixed_in[] = { input + 6 * 32, input + 7 * 32, input + 8 * 32, input + 9 * 32 };
            int32_t *fixed_out[] = { fixed, fixed + 32, fixed + 4 * 32, fixed + 5 * 32 };
            if (!bypass_integer) punisher_crosstalk_process(&fixed_state, fixed_in, fixed_out, 32, flags != 0);
            // State layout verified from this image's executed loads/stores.
            for (unsigned pair = 0; pair < 2; ++pair) {
                for (unsigned side = 0; side < 2; ++side) {
                    const unsigned start = 13 + pair * 25 + side * 12;
                    for (unsigned i = 0; i < 11; ++i)
                        state_differing += (uint32_t(fixed_state.delay[pair][side][i]) & 0xffffff) != effect_reference_state_word(reference, start + i);
                    state_differing += (uint32_t(fixed_state.lowpass[pair][side]) & 0xffffff) != effect_reference_state_word(reference, start + 11);
                }
                state_differing += fixed_state.position[pair] != effect_reference_state_word(reference, 37 + pair * 25);
            }
            const unsigned outputs[] = { 0, 1, 4, 5 };
            for (unsigned bin : outputs) {
                const auto &buffer = dsp::At(0x1400 + bin * 32);
                for (unsigned i = 0; i < 32; ++i) {
                    double error = std::abs(double(buffer[i]) * 8388608.0 - output[bin * 32 + i]);
                    max_error_lsb = std::max(max_error_lsb, error); sum_error_lsb += error;
                    differing += error != 0; nonzero += output[bin * 32 + i] != 0; ++samples;
                    int64_t fixed_error = std::abs(int64_t(fixed[bin * 32 + i]) - output[bin * 32 + i]);
                    fixed_max_error = std::max(fixed_max_error, fixed_error); fixed_differing += fixed_error != 0;
                }
            }
        }
        effect_reference_destroy(reference);
        report << (mode ? "," : "") << "{\"mode\":" << mode << ",\"cross\":" << (flags ? "true" : "false")
               << ",\"samples\":" << samples << ",\"nonzero_reference\":" << nonzero
               << ",\"instructions\":" << total_instructions << ",\"differing_samples\":" << differing
               << ",\"max_error_lsb\":" << max_error_lsb << ",\"mean_error_lsb\":" << sum_error_lsb / samples
               << ",\"integer_differing_samples\":" << fixed_differing << ",\"integer_max_error_lsb\":" << fixed_max_error
               << ",\"integer_state_differences\":" << state_differing << "}";
        total_fixed_differences += fixed_differing + state_differing;
    }
    report << "]}\n";
    require(bool(report), "Failed to write effect comparison");
    report.flush();
    require(total_fixed_differences == 0, "Integer crosstalk candidate differs from DSP reference; see private comparison");
}
static void execute_reverb(const std::vector<uint8_t>& code, const std::vector<uint8_t>& initial_state,
                           const std::filesystem::path& folder, const char *state_path, const char *listener_path) {
    auto state = initial_state;
    if (state_path) {
        std::ifstream file(state_path, std::ios::binary);
        require(bool(file), "Cannot read supplied reverb state");
        state.assign(std::istreambuf_iterator<char>(file), {});
        require(state.size() == initial_state.size(), "Reverb state has wrong size");
    }
    void *reference = effect_reference_create(code.data(), code.size(), state.data(), state.size(), dsp::U32(state, 16));
    std::vector<int32_t> rendered;
    std::vector<float> sdk_rendered;
    dsp::Effect effect; effect.kind = dsp::Kind::Reverb; effect.state = 0;
    if (listener_path) {
        require(state_path != nullptr, "Listener comparison requires the matching converted state");
        std::ifstream file(listener_path, std::ios::binary);
        std::vector<uint8_t> listener((std::istreambuf_iterator<char>(file)), {});
        require(listener.size() == 48, "Listener must contain exactly 12 dwords");
        float params[12]; std::memcpy(params, listener.data(), 48);
        for (unsigned index : {0u, 1u, 5u, 7u}) params[index] = float(int32_t(dsp::U32(listener, index * 4)));
        for (float value : params) require(std::isfinite(value), "Non-finite listener parameter");
        dsp::g_reverb = dsp::Reverb(); dsp::g_reverb.Set(params);
        guest_state = state; dsp::g_x.clear();
    }
    uint64_t instructions_total = 0, nonzero = 0;
    uint64_t differing = 0, sdk_nonzero = 0;
    double max_error_lsb = 0, sum_square_error_lsb = 0;
    int32_t peak = 0;
    auto started = std::chrono::steady_clock::now();
    for (unsigned frame = 0; frame < 1024; ++frame) {
        int32_t input[1024] = {}, output[1024];
        if (frame == 0) input[10 * 32] = 0x400000; // the actual image's reverb input bin
        uint32_t instructions = 0;
        require(effect_reference_frame(reference, input, output, &instructions) == 0, "Reverb did not complete");
        instructions_total += instructions;
        if (listener_path) {
            for (unsigned bin = 0; bin < 32; ++bin) {
                auto &buffer = dsp::At(0x1400 + bin * 32);
                for (unsigned i = 0; i < 32; ++i) buffer[i] = float(input[bin * 32 + i]) / 8388608.0f;
            }
            dsp::RunReverb(effect, 32);
        }
        for (unsigned sample = 0; sample < 32; ++sample) for (unsigned bin = 6; bin < 10; ++bin) {
            int32_t v = output[bin * 32 + sample]; rendered.push_back(v);
            nonzero += v != 0; peak = std::max(peak, std::abs(v));
            if (listener_path) {
                float candidate = dsp::At(0x1400 + bin * 32)[sample];
                require(std::isfinite(candidate), "SDK reverb produced non-finite output");
                sdk_rendered.push_back(candidate);
                double error = double(candidate) * 8388608.0 - v;
                differing += std::abs(error) > 1; sdk_nonzero += std::abs(candidate) * 8388608.0 >= 1;
                max_error_lsb = std::max(max_error_lsb, std::abs(error)); sum_square_error_lsb += error * error;
            }
        }
    }
    uint32_t reads, writes;
    double elapsed_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    effect_reference_transfers(reference, &reads, &writes);
    effect_reference_destroy(reference);
    save(folder / "reverb_output.s24in32.bin", reinterpret_cast<const uint8_t *>(rendered.data()), rendered.size() * sizeof(int32_t));
    std::ofstream report(folder / "reverb_execution.json");
    report << "{\"frames\":1024,\"samples_per_channel\":32768,\"channels\":4,\"instructions\":" << instructions_total
           << ",\"scratch_reads\":" << reads << ",\"scratch_writes\":" << writes << ",\"nonzero_samples\":" << nonzero
           << ",\"peak_sample\":" << peak << ",\"elapsed_ms\":" << elapsed_ms
           << ",\"supplied_state\":" << (state_path ? "true" : "false") << "}\n";
    require(bool(report), "Cannot save reverb execution report");
    if (listener_path) {
        save(folder / "reverb_sdk_output.f32.bin", reinterpret_cast<const uint8_t *>(sdk_rendered.data()), sdk_rendered.size() * sizeof(float));
        std::ofstream comparison(folder / "reverb_comparison.json");
        comparison << "{\"samples\":" << rendered.size() << ",\"differing_over_one_lsb\":" << differing
                   << ",\"sdk_nonzero_over_one_lsb\":" << sdk_nonzero << ",\"max_error_lsb\":" << max_error_lsb
                   << ",\"rms_error_lsb\":" << std::sqrt(sum_square_error_lsb / rendered.size())
                   << ",\"initial_condition\":\"zero scratch and history; converted transfer applied before first frame\"}\n";
        require(bool(comparison), "Cannot save reverb comparison");
    }
}
int main(int argc, char **argv) {
    require(argc >= 3, "Usage: dsp_effect_probe IMAGE EXISTING_PRIVATE_OUTPUT_DIR [options]");
    bool compare = false, bypass = false, reverb = false;
    const char *reverb_state = nullptr;
    const char *reverb_listener = nullptr;
    for (int i = 3; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--compare-crosstalk") compare = true;
        else if (arg == "--bypass-integer") bypass = true;
        else if (arg == "--execute-reverb") reverb = true;
        else if (arg == "--reverb-state" && i + 1 < argc) reverb_state = argv[++i];
        else if (arg == "--reverb-listener" && i + 1 < argc) reverb_listener = argv[++i];
        else require(false, "Unknown effect-probe option");
    }
    std::ifstream file(argv[1], std::ios::binary);
    require(bool(file), "Cannot open image");
    const std::vector<uint8_t> img((std::istreambuf_iterator<char>(file)), {});
    require(img.size() >= 0x818 && img.size() <= 16 * 1024 * 1024, "Invalid image size");
    // These layout offsets come from the pinned SDK's 5849 layout.toml.
    const size_t table = 0x818 + (size_t(dsp::U32(img, 0x804)) + dsp::U32(img, 0x80c)) * 4;
    require(table <= img.size() && img.size() - table >= 8, "Descriptor table outside image");
    const uint32_t count = dsp::U32(img, table);
    require(count > 0 && count <= 64, "Invalid effect count");
    const size_t keys_at = table + 8 + size_t(count) * 32;
    require(keys_at <= img.size() && size_t(count) * 8 <= img.size() - keys_at, "Keys outside image");
    std::vector<uint8_t> keys(img.begin() + keys_at, img.begin() + keys_at + count * 8);
    const auto master = dsp::MasterKey();
    dsp::Decrypt(master.data(), keys.data(), keys.size());
    std::printf("{\"bytes\":%zu,\"table_offset\":%zu,\"effect_count\":%u,\"effects\":[", img.size(), table, count);
    for (uint32_t i = 0; i < count; ++i) {
        const size_t entry = table + 8 + i * 32;
        uint32_t code_at = dsp::U32(img, entry), code_bytes = dsp::U32(img, entry + 4);
        uint32_t state_at = dsp::U32(img, entry + 8), state_bytes = dsp::U32(img, entry + 12);
        require(code_at <= img.size() && code_bytes <= img.size() - code_at && code_bytes >= 8 && !(code_bytes % 4), "Invalid code extent");
        require(state_at <= img.size() && state_bytes <= img.size() - state_at && !(state_bytes % 4), "Invalid state extent");
        std::vector<uint8_t> code(img.begin() + code_at, img.begin() + code_at + code_bytes);
        dsp::Decrypt(&keys[i * 8], code.data(), code.size());
        uint64_t hash = dsp::CodeHash(code);
        unsigned invalid_high_bytes = 0;
        for (size_t w = 3; w < code.size(); w += 4) invalid_high_bytes += code[w] != 0;
        std::string name = "effect_" + std::to_string(i);
        const auto folder = std::filesystem::path(argv[2]);
        save(folder / (name + ".code.bin"), code.data(), code.size());
        save(folder / (name + ".state.bin"), img.data() + state_at, state_bytes);
        if (compare && dsp::KindOf(hash) == dsp::Kind::Crosstalk)
            compare_crosstalk(code, std::vector<uint8_t>(img.begin() + state_at, img.begin() + state_at + state_bytes), folder, bypass);
        if (reverb && dsp::KindOf(hash) == dsp::Kind::Reverb)
            execute_reverb(code, std::vector<uint8_t>(img.begin() + state_at, img.begin() + state_at + state_bytes), folder, reverb_state, reverb_listener);
        std::printf("%s{\"index\":%u,\"kind\":\"%s\",\"code_hash\":\"%016llx\",\"code_bytes\":%u,\"state_bytes\":%u,\"y_bytes\":%u,\"scratch_bytes\":%u,\"state_dsp_address\":%u,\"invalid_high_bytes\":%u}",
                    i ? "," : "", i, dsp::KindName(dsp::KindOf(hash)), (unsigned long long)hash,
                    code_bytes, state_bytes, dsp::U32(img, entry + 20), dsp::U32(img, entry + 28), dsp::U32(code, 4), invalid_high_bytes);
    }
    std::printf("]}\n");
    return 0;
}
