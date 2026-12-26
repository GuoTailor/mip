p="/Users/mac/mars26-work/air-build/mesa-26.2.5/src/freedreno/common/freedreno_devices.py"
s=open(p).read()
old="""add_gpus([
        GPUId(660),
    ], A6xxGPUInfo(
        CHIP.A6XX,
        [a6xx_base, a6xx_gen4],"""
new="""add_gpus([
        GPUId(660),
    ], A6xxGPUInfo(
        CHIP.A6XX,
        [a6xx_base, a6xx_gen4, GPUProps(
            # Darwin on annibale: experiment, same as A830 below
            has_fs_tex_prefetch = False,
        )],"""
assert old in s, "pattern missing"
open(p,"w").write(s.replace(old,new,1))
print("patched")
