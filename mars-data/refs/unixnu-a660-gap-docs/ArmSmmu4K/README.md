# ArmSmmu4K

ARM SMMU translation with 4 KiB pages, 2 MiB L2 block descriptors, and 64 KiB L3 contiguous runs (bit 52) with partial-unmap splitting and single-pass leaf publishing.

Used by the GPU and storage SMMU paths.

Build and interface details: [documentation](https://unixnu.com/reference/components). Component sources and dependencies: [catalog](https://unixnu.com/reference/components).
