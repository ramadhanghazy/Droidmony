#!/bin/sh
# builds RADV (radv-xclipse), Mesa's Vulkan driver for Samsung Exynos Xclipse GPUs (920, 530, 940, 540, 550, 950, 960), for HarmonyOS: output build/vulkan.radv.so
# Samsung's Xclipse GPUs use the sgpu DRM kernel driver (/dev/dri/renderD*, reporting "amdgpu"). The port used here is radv-xclipse
# (github.com/JimVulkan/radv-xclipse), fetched when building at the commit named below, with its two libdrm patches for sgpu.
# What HarmonyOS needs is added from ../mesa/mesa.patch, the same six common parts as for Mali.
#   sh drivers/xclipse/xclipse.sh
# Needed: what ../mesa/mesa.sh needs, git, pkg-config, glslangValidator, and patch. No LLVM or host shader compilers are needed.
set -e; cd "$(dirname "$0")"; H=$PWD; R=$(cd "$H/../.." && pwd); cd "$R"; . tools/env.sh; S=$(cd "$SYSROOT" && pwd); mkdir -p build/xclipse; W=$R/build/xclipse
RADV=27c7d7cb80bbba45b195c83b0cf7065bb415f9f7; DRM=libdrm-2.4.133
OC=$(dirname "$LLD")/rust-objcopy; mkdir -p "$W/bin" "$W/lib"; ln -sf "$LLD" "$W/bin/ld.lld"; cp drivers/mesa/gnuar "$W/bin/"; chmod 755 "$W/bin/gnuar"
get() { for i in 1 2 3; do git -C "$1" fetch -q --depth 1 $4 "$2" "$3" && return; sleep 15; done; return 1; }
export GIT_AUTHOR_NAME=msh GIT_AUTHOR_EMAIL=msh@localhost GIT_COMMITTER_NAME=msh GIT_COMMITTER_EMAIL=msh@localhost
if [ ! -d "$W/mesa" ]; then rm -rf "$W/mesa.new"; git init -q "$W/mesa.new"; get "$W/mesa.new" https://github.com/JimVulkan/radv-xclipse.git $RADV; git -C "$W/mesa.new" checkout -q $RADV
  # of the patch for Turnip and zink, what every driver needs here
  awk '/^diff /{ on=0; next } /^--- /{ on=$2 ~ /^a\/(meson\.build|src\/compiler\/spirv\/spirv_to_nir\.c|src\/util\/(compress|disk_cache_os|log)\.c|src\/vulkan\/runtime\/vk_device\.c)$/ } on' drivers/mesa/mesa.patch > "$W/common.patch"; [ "$(grep -c '^--- ' "$W/common.patch")" = 6 ] || { echo "mesa.patch no longer has the six parts that the Xclipse driver needs too"; exit 1; }; patch -s -p1 -d "$W/mesa.new" < "$W/common.patch"
  [ ! -f "$H/xclipse.patch" ] || patch -s -p1 -d "$W/mesa.new" < "$H/xclipse.patch"; mv "$W/mesa.new" "$W/mesa"; fi
quiet() { L=$W/$1.log; shift; "$@" > "$L" 2>&1 || { grep -E 'error|ERROR|FAILED|undefined' "$L" | head -40; tail -25 "$L"; exit 1; }; }
PKG=pkg-config; PKGDIR=$W/drm/lib/pkgconfig; . "$R/drivers/mesa/cross.sh"
sed -i "s/,'-DVK_USE_PLATFORM_OHOS'//g" "$W/cross.ini"
clang -target aarch64-linux-musl -O2 -fPIC -ffreestanding -c "$R/drivers/mali/libc.c" -o "$W/lib/libc_more.o"
"$MCXX" -target aarch64-linux-musl -nostdinc -nostdinc++ -isystem "$CXXDIR" -isystem "$CXXARCH" -isystem "$S/cl" -isystem "$S/include" -mno-outline-atomics -O2 -fPIC -fno-exceptions -fno-rtti -fvisibility=hidden -std=c++20 -Wno-everything -D_GNU_SOURCE -c "$H/cxx_aco.cc" -o "$W/lib/cxx_aco.o"
"$W/bin/gnuar" csr "$W/lib/libcxxshim.a" "$W/lib/cxx.o" "$W/lib/libc_more.o" "$W/lib/cxx_aco.o"
# libdrm with radv-xclipse's two patches for Samsung's sgpu kernel driver (MMR cache + handle table)
if [ ! -f "$PKGDIR/libdrm_amdgpu.pc" ]; then rm -rf "$W/libdrm" "$W/drmout"; git clone -q --depth 1 -b $DRM https://gitlab.freedesktop.org/mesa/libdrm.git "$W/libdrm"
  for p in libdrm-xclipse-mmr-cache.patch libdrm-xclipse-handle-table.patch; do patch -s -p1 -d "$W/libdrm" < "$W/mesa/subprojects/packagefiles/$p"; done
  quiet drm-setup meson setup "$W/drmout" "$W/libdrm" --cross-file "$W/cross.ini" --prefix="$W/drm" --libdir=lib -Dbuildtype=release -Ddefault_library=static -Dintel=disabled -Dradeon=disabled -Damdgpu=enabled -Dnouveau=disabled -Dvmwgfx=disabled -Domap=disabled -Dexynos=disabled -Dfreedreno=disabled -Dtegra=disabled -Dvc4=disabled -Detnaviv=disabled -Dcairo-tests=disabled -Dman-pages=disabled -Dvalgrind=disabled -Dtests=false -Dudev=false; quiet drm ninja -C "$W/drmout" install; fi
export PATH="$W/bin:$PATH"
[ -f "$W/out/build.ninja" ] || quiet setup meson setup "$W/out" "$W/mesa" --cross-file "$W/cross.ini" --wrap-mode=nodownload -Dbuildtype=release -Db_ndebug=true -Dplatforms= -Dgallium-drivers= -Dvulkan-drivers=amd -Dvulkan-layers= -Dopengl=false -Dgles1=disabled -Dgles2=disabled -Degl=disabled -Dglx=disabled -Dgbm=disabled -Dglvnd=disabled -Dllvm=disabled -Dlmsensors=disabled -Dperfetto=false -Dshader-cache=enabled -Dshader-cache-max-size=256M -Dzstd=disabled -Dzlib=disabled -Dexpat=disabled -Dxmlconfig=disabled -Dlibunwind=disabled -Dvalgrind=disabled -Dbuild-tests=false -Dvideo-codecs= -Dtools= -Dvulkan-icd-dir=x
quiet link ninja -C "$W/out" src/amd/vulkan/libvulkan_radeon.so
DYLD_LIBRARY_PATH=${OC%/lib/rustlib*}/lib LD_LIBRARY_PATH=${OC%/lib/rustlib*}/lib "$OC" --strip-unneeded "$W/out/src/amd/vulkan/libvulkan_radeon.so" "$R/build/vulkan.radv.so"; ls -la "$R/build/vulkan.radv.so"
# musl's library, which it was linked against, has these and HarmonyOS' has not: with one of them missing the driver is not loaded at all
N=$(ls /usr/bin/llvm-nm /usr/lib/llvm-*/bin/llvm-nm 2>/dev/null | head -1); if [ -n "$N" ] && "$N" -D --undefined-only "$R/build/vulkan.radv.so" | grep -E ' pthread_(cancel|setcancel)'; then echo "HarmonyOS' C library does not have these"; rm "$R/build/vulkan.radv.so"; exit 1; fi
