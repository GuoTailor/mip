#!/bin/bash
R="$HOME/wbuild/ios26/rootfs"
for rel in \
 System/Library/Frameworks/MetalPerformanceShaders.framework/Frameworks/MPSCore.framework/default.metallib \
 System/Library/Frameworks/MetalPerformanceShaders.framework/Frameworks/MPSImage.framework/default.metallib \
 System/Library/Frameworks/MetalPerformanceShaders.framework/Frameworks/MPSFunctions.framework/default.metallib \
 System/Library/PrivateFrameworks/RenderBox.framework/default.metallib \
 System/Library/PrivateFrameworks/RenderBox.framework/archive.metallib \
 System/Library/Frameworks/QuartzCore.framework/default.metallib; do
  f="$R/$rel"
  if [ -f "$f" ]; then
    sz=$(stat -c %s "$f"); gz=$(gzip -c -6 "$f" | wc -c); printf "%10d -> %9d  %s\n" "$sz" "$gz" "$rel"
  else echo "MISSING $rel"; fi
done
find "$R/System/Library/Frameworks/MetalPerformanceShaders.framework" -name "*.metallib" -exec stat -c "%s %n" {} \; 2>/dev/null
find "$R/System/Library/PrivateFrameworks/RenderBox.framework" -maxdepth 1 -name "*.metallib" -exec stat -c "%s %n" {} \; 2>/dev/null
du -sh "$R/System/Library/Frameworks/MetalPerformanceShaders.framework" "$R/System/Library/PrivateFrameworks/RenderBox.framework" 2>/dev/null
