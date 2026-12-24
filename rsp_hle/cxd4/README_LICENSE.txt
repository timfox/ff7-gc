Vendored: mupen64plus-rsp-cxd4 (Iconoclast's cxd4 RSP interpreter, mupen64plus port)
Source:   https://github.com/mupen64plus/mupen64plus-rsp-cxd4
Commit:   2a4a30094fdb9f593157cfec978c6560212752fd
License:  CC0 1.0 Universal (public domain dedication), see COPYING in this directory.
          Compatible with Cube64's GPL v2.

Files copied unmodified: COPYING, my_types.h, rsp.h, module.h, su.h, vu/*.c, vu/*.h, su.c (one patch, below).
Not vendored on purpose: module.c (host file I/O rsp_conf.bin, DLL exports, signal handlers, rand/time),
lto.c, osal_dynamiclib*, project files. They are replaced by ../cxd4_core.c (single translation unit,
like cxd4's own lto.c, so all cxd4 symbols stay in one object).

Local changes (Cube64):
 - su.c MT_SP_STATUS: removed the upstream "SET_INTR also sets HALT" line, because libdragon rspq
   syncpoints raise SET_INTR and keep executing.
 - ../cxd4_core.c: glue (ENDIAN_M=0 for PowerPC big-endian, no ARCH_MIN_SSE2, 8 MB RDRAM mask 0x7FFFFF,
   no file I/O, no rand(), DPC_END write calls processRDPList()).
