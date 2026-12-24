#!/bin/bash
# gen_vtx_extra.sh out.h ID=rsp_tiny3d.elf [ID=elf ...]
# Generates extra native vertex-loop variants (used with make T3D_VTX_EXTRA=1). ID is any short name (e.g. the
# class number of tools/t3d/t3d_variants_gen.h). Needs mips64-elf-objcopy/nm in PATH.
set -e
OUT=$1; shift; H=$(dirname "$0"); : > "$OUT.tmp"; L=""
for a in "$@"; do id=${a%%=*}; elf=${a#*=}
  T3D_VTX_ID=$id python3 -I "$H/../ff7/gen_vtx.py" "$elf" "$OUT.part" >&2; cat "$OUT.part" >> "$OUT.tmp"; L="$L &t3d_vx${id}_desc,"
done
echo "#define T3D_VTX_EXTRA_LIST$L" >> "$OUT.tmp"; rm -f "$OUT.part"; mv "$OUT.tmp" "$OUT"
