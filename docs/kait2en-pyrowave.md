# Zenith-KAIT2EN: experimental PyroWave V1

**Scope:** isolated codec build and GPU baseline, not a streaming encoder yet.
This branch starts from the T2 recovery revision e79cf40. It does not modify
the Zenith binary, RPM, running service, VDD management or existing encoders.

## Dependency lock

- PyroWave: [a32b05e](https://github.com/Themaister/pyrowave/commit/a32b05e03d70826b19d4d11ff74fe166ed74371b)
- Granite: 53090429539bf3404250d18fe58db971f0907c04, the commit specified by upstream checkout_granite.sh.
- Volk and Vulkan headers: the Granite commit's gitlinks.
- Vulkan 1.3 and required feature/subgroup support must be validated on hardware.
- Includes e87453a rate-control correction, 819ba83 compiled shader update,
  and a32b05e Mali subgroup decode correction. No local bitstream modifications.

Build only using the isolated Fedora 45 GitHub Actions workflow. It builds
upstream shared C API, device validator, C API/interop test executables and a
small custom synthetic throughput/latency benchmark. No GPU is assumed in CI;
help invocations verify executable loading, not codec runtime correctness.

## Hardware validation (no root or install)

Extract the CI tar.gz in an empty user directory. From that directory:

```bash
lspci -nn | grep -Ei 'VGA|3D|Display'
./run pyrowave-device-validation --vid 1002 --pid 7340 --roundtrip --timeout 30
./run pyrowave-device-validation --vid 1002 --pid 7340 --external --timeout 30
for rate in 20 30 50 75 100; do
  ./run zenith-pyrowave-bench 1002 7340 "$rate" 300 || break
done
```

Use the actual PCI vendor/device IDs from lspci; 1002:7340 is an example.
Repeat with Intel's actual 8086 device ID if supported, not an assumed ID.
Run separately from gameplay/Zenith streaming at first; original charger,
unrestricted airflow, same balanced profile. If validation fails, collect
the output rather than changing drivers. Runtime library paths are scoped to
the process. The benchmark uses four precomputed 1080p NV12 synthetic frames,
30 warmup frames, then sequential CPU upload + GPU compute + packetization
at a per-frame bit budget corresponding to 60 FPS. Reports mean/p50/p95/p99/max
wall time and packetized payload size; not GPU-only time, not image quality,
network throughput, capture latency or end-to-end latency. The 8 KiB native
packet boundary is for the baseline, not a network MTU recommendation.
External handle validation alone does not prove DMA-BUF modifier or sync support.

## Integration plan / acceptance gates

1. Both GPU capability and CPU staging benchmark on real hardware. Compare
   adapter-specific feature failures and timings; CPU staging is a reference,
   not the desired production path.
2. Design isolated Linux backend using upstream C API. Audit Solarflare's
   src/pyrowave and Vibepollo's docs/linux/pyrowave.md and Linux core/encoder.
   Preserve upstream licenses and compatible protocol/bitstream versions.
3. Import KMS DMA-BUF images with actual format/modifier/plane metadata,
   matching device UUID/DRM node, explicit ownership and synchronization.
   Measure cross-GPU copies; use same-device compute when possible. Keep
   bounded queues and independent frame lifetimes. Do not advertise the codec
   until runtime device and capture validation succeeds.
4. Pick one explicitly compatible client/protocol first. Audit negotiation,
   format 3 bounds/indexes, record framing, packet/FEC sizing and loss recovery
   together. Intra-only frames need no legacy IDR recovery storm. Do not
   invent an incompatible protocol or change standard Moonlight clients.
5. LAN throughput and quality tests with real gameplay, fixed bitrate and
   content; then Headless/Extend/reconnect, 4:4:4, HDR, adaptive transport and
   Android client tests. Compare with T2/VAAPI, including CPU/GPU contention
   and thermal behavior. Keep high-bandwidth PyroWave opt-in.

No claim of hardware support, zero-copy streaming, HDR, or client compatibility
is made by V1. PyroWave's intended bandwidth is much higher than typical HEVC.
