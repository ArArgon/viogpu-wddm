# yttrium kernel driver (vendored)

The parts of arehnman's yttrium-virtio-gpu that `viogpu3d.sys` is built from, imported unchanged from
https://github.com/arehnman/yttrium-virtio-gpu at tag `yttrium-experimental-2026-09-27` (b99d951a) in the import commit.

Kept: `viogpu/common`, `viogpu/shared` (headers), `viogpu/viogpu3d` (sources), `viogpu/viogpudo/viogpudo.h`, `VirtIO`
(without the WDF variant), `build/VirtIOTestCert.*` (yttrium's test-signing certificate) and the license files.
Dropped: MSBuild projects, batch scripts, packaging tools and the other virtio-win drivers. Removed after the import,
as the build never used them: the INX files and resource script (our driver package is `pkg/`). Also removed: the
legacy virtio PCI transport (`VirtIOPCILegacy.c`), since QEMU's virtio-gpu is a modern (virtio 1.0) device only.

Added later from the same tag, unchanged: `viogpu/viogpusc` (the `vgpusrv` service) and `viogpu/viogpuap` (the helper it
starts in each user session, which applies the resolution the host asks for, so the guest follows the viewer window),
with `shared/log.cpp` and `shared/pipe.cpp`, which they use. Without their MSBuild projects and batch scripts.

License, as upstream, per file: the virtio-win parts (`VirtIO`, `viogpu/common`, `viogpum.h`, ...) are BSD-3-Clause
(see the LICENSE files); yttrium's own viogpu3d files carry `SPDX-License-Identifier: MPL-2.0` headers. Our changes
to MPL files stay under MPL-2.0.

# natemu: the driver for Windows 7

This branch is Venera v0.2.5's `kmd/yttrium`, changed to run on plain 64-bit Windows 7 SP1 (WDDM 1.1) for Direct3D 11 through Neptune:

- interface version 0x2005, without the entry points and capabilities of Windows 8 and later;
- desktop surfaces are plain 2D resources copied by the processor, because natemu's GPU has no VirGL;
- host memory is mapped into a program through a memory descriptor list, which Windows 7 accepts;
- the desktop follows the size of the host's window (interrupt status, one large monitor mode, a freed surface that was still drawn, the helper's comparing of sizes).

`npt7/` is the user-mode stand-in between Windows 7 and Neptune's Direct3D driver. natemu's `tools/windows-driver` builds all of it.
