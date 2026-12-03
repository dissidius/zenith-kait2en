// SPDX-License-Identifier: GPL-3.0-or-later
// Isolated PyroWave hardware baseline; no Zenith transport or capture changes.
#include <vulkan/vulkan.h>
#include <pyrowave/pyrowave.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
constexpr int width = 1920, height = 1080, fps = 60, warmup = 30;
constexpr size_t boundary = 8192;
using clock_type = std::chrono::steady_clock;
void check(pyrowave_result result, const char *operation) {
    if (result != PYROWAVE_SUCCESS)
        throw std::runtime_error(std::string(operation) + ": " + std::to_string(static_cast<int>(result)));
}
struct Device {
    pyrowave_device handle{};
    ~Device() { if (handle) pyrowave_device_destroy(handle); }
};
struct Encoder {
    pyrowave_encoder handle{};
    ~Encoder() { if (handle) pyrowave_encoder_destroy(handle); }
};
unsigned number(const char *arg, int base, unsigned low, unsigned high) {
    size_t end = 0;
    std::string s(arg);
    auto n = std::stoul(s, &end, base);
    if (end != s.size() || n < low || n > high)
        throw std::runtime_error("invalid numeric argument: " + s);
    return static_cast<unsigned>(n);
}
double percentile(const std::vector<double> &sorted, unsigned p) {
    return sorted[(sorted.size() - 1) * p / 100];
}
void usage() {
    std::cout << "Usage: zenith-pyrowave-bench <vendor-hex> <device-hex> <Mbps> [frames]\n"
                 "Example: zenith-pyrowave-bench 1002 7340 50 300\n"
                 "1080p60 NV12 synthetic input; CPU upload + GPU encode + packetize.\n"
                 "No capture, transport, FEC, decoding or FPS pacing.\n";
}
}
int main(int argc, char **argv) {
    if (argc == 2 && std::string(argv[1]) == "--help") { usage(); return 0; }
    if (argc != 4 && argc != 5) { usage(); return 2; }
    try {
        const auto vendor = number(argv[1], 16, 1, 65535);
        const auto product = number(argv[2], 16, 1, 65535);
        const auto mbps = number(argv[3], 10, 10, 400);
        const auto frames = argc == 5 ? number(argv[4], 10, 30, 6000) : 300u;
        const size_t budget = uint64_t(mbps) * 1000000 / (8 * fps);
        Device dev;
        check(pyrowave_create_device_by_compat(vendor, product, nullptr, nullptr, nullptr,
                VK_QUEUE_GLOBAL_PRIORITY_MEDIUM, &dev.handle), "create selected Vulkan device");
        Encoder enc;
        pyrowave_encoder_create_info info{};
        info.device = dev.handle;
        info.width = width;
        info.height = height;
        info.chroma = PYROWAVE_CHROMA_SUBSAMPLING_420;
        check(pyrowave_encoder_create(&info, &enc.handle), "create encoder");
        // Precompute four reproducible textured frames, outside the timing window.
        // These are synthetic workload samples, not a game/image-quality benchmark.
        std::array<std::vector<uint8_t>, 4> samples;
        for (unsigned phase = 0; phase < samples.size(); ++phase) {
            auto &data = samples[phase];
            data.resize(size_t(width) * height * 3 / 2);
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x)
                    data[size_t(y) * width + x] = uint8_t(16 + ((x/3 + y/2 + ((x/32 ^ y/32) & 1)*63 + phase*29) % 220));
            const size_t offset = size_t(width) * height;
            for (int y = 0; y < height/2; ++y)
                for (int x = 0; x < width; x += 2) {
                    data[offset + size_t(y)*width + x] = uint8_t(32 + ((x/4 + y/3 + phase*17) % 192));
                    data[offset + size_t(y)*width + x + 1] = uint8_t(32 + ((x/7 + y/2 + phase*13) % 192));
                }
        }
        pyrowave_cpu_buffer input{};
        input.width = width;
        input.height = height;
        input.format = PYROWAVE_CPU_BUFFER_FORMAT_NV12;
        input.row_stride_in_bytes[0] = width;
        input.row_stride_in_bytes[1] = width;
        input.plane_size_in_bytes[0] = size_t(width)*height;
        input.plane_size_in_bytes[1] = size_t(width)*height/2;
        const pyrowave_rate_control rate{budget};
        std::vector<uint8_t> bitstream(budget + 2*boundary);
        std::vector<pyrowave_packet> packets;
        std::vector<double> times;
        times.reserve(frames);
        uint64_t total_bytes = 0, max_bytes = 0;
        for (unsigned i = 0; i < warmup + frames; ++i) {
            auto &sample = samples[i % samples.size()];
            input.data[0] = sample.data();
            input.data[1] = sample.data() + input.plane_size_in_bytes[0];
            const auto start = clock_type::now();
            check(pyrowave_encoder_encode_cpu(enc.handle, &input, &rate), "encode");
            size_t count = 0;
            check(pyrowave_encoder_compute_num_packets(enc.handle, boundary, &count), "compute packets");
            if (!count || count > bitstream.size()) throw std::runtime_error("invalid packet count");
            packets.resize(count);
            size_t written = count;
            check(pyrowave_encoder_packetize(enc.handle, packets.data(), boundary, &written,
                  bitstream.data(), bitstream.size()), "packetize");
            const auto stop = clock_type::now();
            if (!written || written > count) throw std::runtime_error("invalid written packet count");
            size_t bytes = 0;
            for (size_t j = 0; j < written; ++j) {
                const auto &p = packets[j];
                if (p.offset > bitstream.size() || p.size > bitstream.size()-p.offset)
                    throw std::runtime_error("packet outside bitstream");
                bytes += p.size;
            }
            if (i >= warmup) {
                times.push_back(std::chrono::duration<double, std::milli>(stop-start).count());
                total_bytes += bytes;
                max_bytes = std::max(max_bytes, uint64_t(bytes));
            }
        }
        std::sort(times.begin(), times.end());
        const double mean = std::accumulate(times.begin(), times.end(), 0.0) / times.size();
        std::cout << std::fixed << std::setprecision(3)
                  << "target_mbps=" << mbps << " frames=" << frames << " budget_bytes=" << budget
                  << " mean_ms=" << mean << " p50_ms=" << percentile(times,50)
                  << " p95_ms=" << percentile(times,95) << " p99_ms=" << percentile(times,99)
                  << " max_ms=" << times.back() << " payload_mbps_at_60fps="
                  << double(total_bytes)*8*fps/frames/1000000.0
                  << " max_packetized_frame_bytes=" << max_bytes << '\n';
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "PyroWave benchmark failed: " << e.what() << '\n';
        return 1;
    }
}
