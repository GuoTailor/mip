# macOS 27.3 `arm64e` 原生 Metal Bundle 链接与接口契约

> **Language**: 简体中文 | [English](../en/native-metal/MACOS_METAL_BUNDLE_CONTRACT.md)

本文档说明在 macOS 27.3（`26C5035r`，`arm64e`）上构建不依赖 `metal2vulkan-runtime` 与 `libvulkan_freedreno.dylib` 的独立 Metal Bundle 时，需要满足的发现机制、私有 SPI、内核 wire ABI、着色器编译库与 PAC 符号重映射契约。

## 1. Bundle 布局、发现与签名

macOS 通过 `IOAcceleratorES` 的 `MetalPluginName` 属性在 `/Library/GPUBundles/<MetalPluginName>.bundle` 查找 Metal 插件。

- **可执行文件**：`Contents/MacOS/<Executable>` 为 `arm64e` Mach-O（`MH_BUNDLE`，`cputype=0x0100000c`，`subtype&0xffffff=2`），执行 `strip -x`，`otool -L` 仅允许链接 Apple 系统库与框架，不包含 `libvulkan*` 或 `metal2vulkan-runtime`。
- **`Contents/Info.plist` 关键项**：
  - `CFBundlePackageType`: `BNDL`
  - `LSMinimumSystemVersion`: `27.0`
  - `NSPrincipalClass`: 继承自 `IOGPUMetalDevice` 的设备类
- **入口与发现**：`+[IOGPUMetalDevice registerAcceleratorService:]` 要求主类继承 `IOGPUMetalDevice`（链接 `-F $SDK/System/Library/PrivateFrameworks -framework IOGPU -framework IOKit`），入口方法为 `- (id)initWithAcceleratorPort:(unsigned)port`。
- **代码签名**：使用 4 KiB 页大小签名，并将可执行文件 CDHash 纳入 TrustCache（执行前设置 `BUNDLE_ID` 与 `BUNDLE_PATH` 为实际 Bundle ID 与路径）：
  ```sh
  codesign --force --sign - --pagesize 4096 --identifier "$BUNDLE_ID" "$BUNDLE_PATH"
  codesign --verify --strict "$BUNDLE_PATH"
  ```
- **协议声明**：客户端（如 `MPSCommandBufferImageCache`）通过 `conformsToProtocol:` 检查对象类型，需声明以下 19 项协议：`MTLBuffer`、`MTLTexture`、`MTLLibrary`、`MTLFunction`、`MTLComputePipelineState`、`MTLRenderPipelineState`、`MTLSamplerState`、`MTLDepthStencilState`、`MTLEvent`、`MTLSharedEvent`、`MTLFence`、`MTLCommandQueue`、`MTLCommandBuffer`、`MTLCommandEncoder`、`MTLComputeCommandEncoder`、`MTLRenderCommandEncoder`、`MTLBlitCommandEncoder`、`MTLHeap`、`MTLBinaryArchive`。

## 2. 桌面与系统框架必实现的私有 SPI

| 选择器 | 要求与实测调用场景 |
| --- | --- |
| `-[<MTLDevice> newLinearTextureWithDescriptor:offset:bytesPerRow:bytesPerImage:]` | `WindowServer` 高频调用（如 `BGRA8Unorm` 线性纹理） |
| `-[<MTLDevice> requiredLinearTextureBytesPerRowForDescriptor:]` | `AppKit` / `TextEdit` 等查询线性行跨度对齐 |
| `-[<MTLDevice> newTextureWithDescriptor:iosurface:plane:]` | 零拷贝导入 `BGRA8`、`RGBA16F` 及双平面 YCbCr（`'420v'`、`'420f'`、`'x420'` P010） |
| `-[<MTLCommandBuffer> userDictionary]` | 必须返回非 `nil` 的可持有 `NSMutableDictionary`，返回 `nil` 会导致 `WindowServer` / `MPS` 崩溃 |
| `-[<MTLFunction> bitCodeHash]` | 返回 32 字节稳定摘要（`const void *`），供 stitched-library 路径使用 |
| `-[<MTLDevice> gpuCoreCount]` | 返回核心数（`MPSCore` 查询） |
| `setGPUPriority:` / `setBackgroundGPUPriority:` / `setResponsibleProcess:` / `makeAliasable` | 队列与资源 IOGPU 兼容桩 |
| `supportsFamily:` | 如实上报支持的能力集，不虚报未实现的 Apple imageblock tile pipeline |

## 3. 内核 Wire ABI 摘要

- **`drivers/Adreno740/NativeAdrenoABI.h`（ABI v2）**：
  - 通过 `AGXAccelerator` `0x4147` tunnel selector `0`（magic `0x4e544e4c`）通信。
  - 基础外部方法（1–18）：`Query=1`、`BoAlloc=2`、`BoMap=3`、`BoFree=4`、`Submit=5`、`WaitFence=6`、`GetTimestamp=7`、`GetStatus=8`、`SetMetadata=9`、`GetMetadata=10`、`CreateQueue=11`、`CloseQueue=12`、`BoCpuMap=13`、`BoCpuUnmap=14`、`GetDeviceInfo=15`、`BoImport=16`、`SetPriority=17`、`Note=18`（扩展路径包含 Method 19 `SubmitManifest` 与 Method 20）。
  - `NativeAdrenoAbiMaxBuffers = 128`。
- **`drivers/GopFramebuffer/NativeGOPWire.h`（v1）**：
  - 格式：`NGP_BGRX8888 = 1`、`NGP_RGBA16F_LINEAR = 2`、`NGP_RGBA16F_ENCODED = 3`。
  - 方法：`NGP_METHOD_MODE = 0`、`NGP_METHOD_PRESENT = 1`、`NGP_METHOD_WAIT_SWAP = 2`、`NGP_METHOD_COMPLETE_SWAP = 3`；客户端内存类型 `NGP_MEMORY_SCANOUT_RW = 1`。

## 4. 无 Vulkan 运行时依赖的着色器编译链（待验证设计）

以下为独立原生驱动方案的目标着色器编译链设计，尚未在端到端原生运行时中完成验证：

| 阶段 | 拟选组件 | 依赖边界与说明 |
| --- | --- | --- |
| `MSL / Stitched DAG → AIR` | 系统 `/System/Library/PrivateFrameworks/MTLCompiler.framework/Versions/Current/MTLCompiler`（进程内 `dlopen`） | 覆盖 macOS 27.3 MSL 3.x 与 stitched function DAG |
| `AIR / .metallib → SPIR-V` | `metal2vulkan-air` + `metal2vulkan` 纯编译器 crate（关闭 `ash`） | 与 `metal2vulkan-runtime` 解耦，无 Vulkan loader/Turnip 依赖。`kits/AirNir` 中的 `Library.c` 可复用解析 `.metallib` 容器，但其 `Frontend.cpp` 仅支持 12 个直线算术指令（无 compute/纹理/控制流/原子操作），不足以支撑桌面与 WebGPU |
| `SPIR-V → NIR → IR3` | Mesa `arm64e` 静态编译归档（不含 `src/vulkan/**` 与 `libvulkan_freedreno.dylib`） | 拟链接以下 11 个静态库并经待实现的 C ABI shim 返回原始 IR3 字节流与反射元数据 |

Mesa 静态编译归档清单（设置 `MESA_ARM64E_BUILD` 为 Mesa `arm64e` 构建目录后使用 `ninja -C "$MESA_ARM64E_BUILD"` 定向构建）：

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

## 5. `arm64e` Rust PAC 回调符号重映射（待验证设计）

在 `arm64e` macOS 上链接独立原生驱动的 Rust `staticlib` 时，Rust 运行时注册的 C 回调函数指针拟经 `RustPacBoundary.c` 包装层完成 PAC 签名中转。以下 `llvm-objcopy` 重映射步骤需在构建出 `libnative_metal_v2_ffi.a` 并配套实现对应 PAC 包装符号后执行：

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
