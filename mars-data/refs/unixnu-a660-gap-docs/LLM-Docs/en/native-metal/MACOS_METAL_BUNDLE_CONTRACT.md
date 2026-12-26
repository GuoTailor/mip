# macOS 27.3 `arm64e` Standalone Metal Bundle Linking and Interface Contract

> **Language**: [简体中文](../../native-metal/MACOS_METAL_BUNDLE_CONTRACT.md) | English

This document defines the discovery mechanism, private SPIs, kernel wire ABI, shader compilation libraries, and PAC symbol remapping required to build a standalone Metal Bundle on macOS 27.3 (`26C5035r`, `arm64e`) without `metal2vulkan-runtime` or `libvulkan_freedreno.dylib`.

## 1. Bundle Layout, Discovery, and Code Signing

macOS locates Metal plugins at `/Library/GPUBundles/<MetalPluginName>.bundle` using the `MetalPluginName` property exposed by `IOAcceleratorES`.

- **Executable**: `Contents/MacOS/<Executable>` must be an `arm64e` Mach-O (`MH_BUNDLE`, `cputype=0x0100000c`, `subtype&0xffffff=2`), stripped with `strip -x`. `otool -L` may reference only Apple system libraries and frameworks, never `libvulkan*` or `metal2vulkan-runtime`.
- **Required `Contents/Info.plist` keys**:
  - `CFBundlePackageType`: `BNDL`
  - `LSMinimumSystemVersion`: `27.0`
  - `NSPrincipalClass`: Device class inheriting from `IOGPUMetalDevice`
- **Entrypoint & discovery**: `+[IOGPUMetalDevice registerAcceleratorService:]` requires the principal class to inherit from `IOGPUMetalDevice` (linked with `-F $SDK/System/Library/PrivateFrameworks -framework IOGPU -framework IOKit`), with entrypoint `- (id)initWithAcceleratorPort:(unsigned)port`.
- **Code signing**: Sign with 4 KiB page size and include the executable CDHash in TrustCache (set `BUNDLE_ID` and `BUNDLE_PATH` to the target bundle identifier and path before running):
  ```sh
  codesign --force --sign - --pagesize 4096 --identifier "$BUNDLE_ID" "$BUNDLE_PATH"
  codesign --verify --strict "$BUNDLE_PATH"
  ```
- **Protocol conformance**: Clients (e.g., `MPSCommandBufferImageCache`) inspect objects via `conformsToProtocol:`. Declare conformance to all 19 protocols: `MTLBuffer`, `MTLTexture`, `MTLLibrary`, `MTLFunction`, `MTLComputePipelineState`, `MTLRenderPipelineState`, `MTLSamplerState`, `MTLDepthStencilState`, `MTLEvent`, `MTLSharedEvent`, `MTLFence`, `MTLCommandQueue`, `MTLCommandBuffer`, `MTLCommandEncoder`, `MTLComputeCommandEncoder`, `MTLRenderCommandEncoder`, `MTLBlitCommandEncoder`, `MTLHeap`, and `MTLBinaryArchive`.

## 2. Required Private SPIs for Desktop and System Frameworks

| Selector | Requirement and Observed Callers |
| --- | --- |
| `-[<MTLDevice> newLinearTextureWithDescriptor:offset:bytesPerRow:bytesPerImage:]` | High-frequency `WindowServer` calls (e.g., `BGRA8Unorm` linear textures) |
| `-[<MTLDevice> requiredLinearTextureBytesPerRowForDescriptor:]` | `AppKit` / `TextEdit` querying linear row-stride alignment |
| `-[<MTLDevice> newTextureWithDescriptor:iosurface:plane:]` | Zero-copy import of `BGRA8`, `RGBA16F`, and bi-planar YCbCr (`'420v'`, `'420f'`, `'x420'` P010) |
| `-[<MTLCommandBuffer> userDictionary]` | Must return a non-`nil` retained `NSMutableDictionary`; returning `nil` crashes `WindowServer` / `MPS` |
| `-[<MTLFunction> bitCodeHash]` | Returns a stable 32-byte digest (`const void *`) for stitched-library paths |
| `-[<MTLDevice> gpuCoreCount]` | Returns GPU core count (queried by `MPSCore`) |
| `setGPUPriority:` / `setBackgroundGPUPriority:` / `setResponsibleProcess:` / `makeAliasable` | IOGPU compatibility stubs for queues and resources |
| `supportsFamily:` | Report supported capabilities honestly; do not advertise unimplemented Apple imageblock tile pipelines |

## 3. Kernel Wire ABI Summary

- **`drivers/Adreno740/NativeAdrenoABI.h` (ABI v2)**:
  - Communicates over `AGXAccelerator` `0x4147` tunnel selector `0` (magic `0x4e544e4c`).
  - Core external methods (1–18): `Query=1`, `BoAlloc=2`, `BoMap=3`, `BoFree=4`, `Submit=5`, `WaitFence=6`, `GetTimestamp=7`, `GetStatus=8`, `SetMetadata=9`, `GetMetadata=10`, `CreateQueue=11`, `CloseQueue=12`, `BoCpuMap=13`, `BoCpuUnmap=14`, `GetDeviceInfo=15`, `BoImport=16`, `SetPriority=17`, `Note=18` (extended paths include Method 19 `SubmitManifest` and Method 20).
  - `NativeAdrenoAbiMaxBuffers = 128`.
- **`drivers/GopFramebuffer/NativeGOPWire.h` (v1)**:
  - Formats: `NGP_BGRX8888 = 1`, `NGP_RGBA16F_LINEAR = 2`, `NGP_RGBA16F_ENCODED = 3`.
  - Methods: `NGP_METHOD_MODE = 0`, `NGP_METHOD_PRESENT = 1`, `NGP_METHOD_WAIT_SWAP = 2`, `NGP_METHOD_COMPLETE_SWAP = 3`; client memory type `NGP_MEMORY_SCANOUT_RW = 1`.

## 4. Vulkan-Runtime-Free Shader Compilation Chain (Design Pending Verification)

Target shader compilation pipeline for the standalone native driver, not yet end-to-end verified in the native runtime:

| Stage | Target Component | Dependency Boundary and Notes |
| --- | --- | --- |
| `MSL / Stitched DAG → AIR` | System `/System/Library/PrivateFrameworks/MTLCompiler.framework/Versions/Current/MTLCompiler` (in-process `dlopen`) | Covers macOS 27.3 MSL 3.x and stitched function DAGs |
| `AIR / .metallib → SPIR-V` | `metal2vulkan-air` + `metal2vulkan` pure compiler crates (with `ash` disabled) | Decoupled from `metal2vulkan-runtime`, no Vulkan loader/Turnip dependency. `kits/AirNir` `Library.c` can be reused to parse `.metallib` containers, but its `Frontend.cpp` handles only 12 straight-line arithmetic ops (no compute/textures/control flow/atomics), insufficient for desktop and WebGPU |
| `SPIR-V → NIR → IR3` | Mesa `arm64e` static compiler archives (excluding `src/vulkan/**` and `libvulkan_freedreno.dylib`) | Link the 11 static archives below and expose raw IR3 bytecode plus reflection metadata through a C ABI shim |

Mesa static compiler archive list (set `MESA_ARM64E_BUILD` to the Mesa `arm64e` build directory and build targets via `ninja -C "$MESA_ARM64E_BUILD"`):

```text
src/compiler/spirv/libvtn.a
src/compiler/nir/libnir.a
src/compiler/libcompiler.a
src/freedreno/ir3/libfreedreno_ir3.a
src/freedreno/isa/libir3encode.a
src/freedreno/common/libfreedreno_common.a
src/freedreno/fdl/libfreedreno_layout.a
src/util/libmesa_util.a
src/c11/impl/libmesa_util_c11.a
src/util/libmesa_util_simd.a
src/util/blake3/libblake3.a
```

## 5. `arm64e` Rust PAC Callback Symbol Remapping (Design Pending Verification)

When linking a standalone native driver Rust `staticlib` on `arm64e` macOS, C callback function pointers registered by the Rust runtime are routed through `RustPacBoundary.c` wrappers for PAC signing. Run the following `llvm-objcopy` remapping after building `libnative_metal_v2_ffi.a` and implementing the corresponding PAC wrapper symbols:

```sh
llvm-objcopy \
  --redefine-sym=_pthread_create=_nmb_pac_pthread_create \
  --redefine-sym=__tlv_atexit=_nmb_pac_tlv_atexit \
  --redefine-sym=_atexit=_nmb_pac_atexit \
  --redefine-sym=___cxa_atexit=_nmb_pac_cxa_atexit \
  --redefine-sym=__dyld_register_func_for_add_image=_nmb_pac_dyld_register_func_for_add_image \
  --redefine-sym=__Unwind_Backtrace=_nmb_pac_Unwind_Backtrace \
  --redefine-sym=_dlsym=_nmb_pac_dlsym \
  libnative_metal_v2_ffi.a libnative_metal_v2_ffi_pac.a
```
