# NX769J GPU and macOS bring-up

## Which code ran

The iOS 16.5 device history is in [DEVICE-EVIDENCE.md](DEVICE-EVIDENCE.md).
[Orange381's archive](https://github.com/Orange381/UniXNU-nx769j/blob/14dd5a6f7b7f839eee6a053000c5987e9aca08c0/docs/GPU-STATUS.md)
has a different build. Its last report describes successful client admission, plain
fences completing, a framed fence timing out at 3 of 4, and RPTR staying at 37.
The last WPTR instrumentation in that report did not run on the phone.

The archive starts at 81d95d8 without a shared Git ancestor. The integration uses
its framebuffer fill, CPU and touch logging controls, and clock and ARC checks.
The default canvas remains 1125 by 2436. Use `nx769j_canvas=fill` to test scaling,
`nx769j_log=1` for display logs and `nx769j-console=1` for CPU and touch reports.
Check all four touch corners and the gesture area. Keep the original identity,
GPU archive, policies and boot arguments. The archive's GpuPublish.cpp references
helpers such as native_adreno_ring_wptr absent from its checked-in driver patches.
Its user-client policy changes, executable replacements, CI jobs and partition
tools are outside this integration.

## Host test

Use the upstream UniXNU checkout with submodules next to this device checkout.
The iOS 16 patches need a compatible driver tree. These commands leave the
upstream submodule at its recorded revision. Run from the device checkout.

```sh
mkdir -p .cache
git -C ../UniXNU/drivers/Adreno740 worktree add --detach "$PWD/.cache/Adreno740" 76b488fe62149d1ebf59ad74d27ffb07f4a3df07
export NX769J_ADRENO_SOURCE="$PWD/.cache/Adreno740"
python3 scripts/check-nx769j-gpu.py
```

The test uses the real AdrenoPM4 encoder and NativeAdrenoRing with a software
register peer. Only the host copy of the preemption snapshot barrier is replaced.
On Windows use Python with ziglang 0.14.1 and add `--zig-wsl` for Ubuntu.
Add `--linux-inputs` to verify all pinned v6.16 files in .cache/adreno-source.
The kernel also needs all four vendor files and their hashes from
[scripts/data/nx769j-adreno-inputs.json](../scripts/data/nx769j-adreno-inputs.json).
Passing host tests does not qualify a kernel or image.

## One device experiment

After validating firmware, rollback and the boot configuration, keep a known
working CPU-rendered image. For a diagnostic build set `nx769j-gpu=10` and
`nx769j-ring-probe=1`. Keep zap enabled. No client or Metal bundle is needed.
This runs only after the existing CP memory test and zap transition. Mode 10
stops before publication. Mode 11 also refuses publication if the probe fails.

Both submissions use eight identical CP_NOP words in one boot. Each wait has
a 200 ms deadline. The plain submission must finish before the framed one starts.
Save both pairs of `NX769J GPU probe` lines, firmware hashes and boot ID.

| Observation | Next check |
| --- | --- |
| Nonzero kr, wait=4294967295 | Submission was rejected. No wait ran. Check ring ownership and space. |
| Plain fails | Recheck the common CP, memory and power path before changing framing. |
| current=0 or pending=1 | Check ring selection and deferred WPTR restoration. |
| WPTR readback differs from the new software pointer | Check the GPU power domain and AHB fence status. A read of deadbeef is an MMIO error sentinel. |
| WPTR matches, RPTR stays at the previous boundary | Capture CP fault, SMMU FSR, first packet and cache visibility. Register equality alone cannot prove execution. |
| RPTR advances, seen stays behind issued | Check the timestamp write address, mapping and CPU visibility. |
| Both complete | Test buffer fill and readback, clear, compute, then a small draw with a known pixel checksum before testing composition. |

The board initializes NativeAdrenoRingIo with a null fence_status callback.
At the tested revision writeWptr returns after the normal register write and
skips the optional AHB retry loop. The probe never forces a second write.
A timeout stops the sequence. Do not retry on an uncertain queue.

## macOS feasibility

Run `./unixnu status --json --os macos-27 -D ../UniXNU-NX769J` from UniXNU.
At core 2d8ccca this resolves arm64e, Mac17,11 and 26C5035r on XNU 12377.121.6.
The device still selects ios.config, the XNU 8796 patch set, chip ID 207,
the iOS root UUID and two windows. A successful status command is insufficient.

1. Verify EL1 and EL0 PAC execution and key access under the actual hypervisor
   on all enabled SM8650 cores. Record the 4 KiB translation and DMA results.
   The shared SM8550 source is a compatibility dependency. Keep the NX769J
   2+5+1 CPU descriptions and A750 resources.
2. Add a separate macOS defconfig and profile override for 26C5035r. Use
   macos.config and the matching arm64e and OS series. Rebase only required
   board changes against 12377. Use the Mac profile identity, root UUID and
   OS, SystemOS and App windows. Recalculate Data and payload space from the
   actual unit. Never reuse the iOS policies or a tablet partition layout.
3. Use a Mac with Xcode for SDK, seed and runtime steps. Verify firmware handoff,
   text console, storage and launchd before enabling acceleration. Preserve
   the existing iOS build as a control. No install image is produced here.
4. Requalify the A750 ring on the new kernel, then test the macOS NativeMetal
   bundle ABI, rendering and WindowServer presentation separately. The iOS
   Turnip test and sheng's A740 results cannot establish A750 macOS support.

See [arm64e requirements](https://unixnu.com/porting/arm64e),
[macOS profile](https://unixnu.com/porting/macos) and
[GPU bring-up](https://unixnu.com/porting/gpu).
