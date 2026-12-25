/* Add-on content (DLC and Switch 2 Edition data) and the original game for the PS5 runtime.
   lift.sh copies this file to host/ so the translator can see the HLEs below; build_game.py compiles it.
   Files are read straight from the .nup at /nup/romfs/@aocN (see scripts/runtime_patch.py). */
#include "hos.h"
#include <stdio.h>

extern const char *hos_romfs_dir;                        /* nn_fs.c */
int nup_romfs_aoc(int *out, int offset, int count);      /* nup_romfs.c (patched) */
void imp__ZN2nn2fs8MountRomEPKc(Ctx *c);                 /* nn_fs.c */
void pero_diag_start(void);                              /* diag_hle.c */

/* int nn::aoc::ListAddOnContent(int *indices, int offset, int count): the number filled in */
HLE(_ZN2nn3aoc16ListAddOnContentEPiii) {
    const int n = nup_romfs_aoc((int *)GP(ARG(0)), (int)ARG(1), (int)ARG(2));
    int dlc = 0; /* 1 and 2 = Expansion Pass, 3 = Switch 2 Edition data */
    for (int i = 0; i < n; i++) dlc |= ((int *)GP(ARG(0)))[i] < 3;
    fprintf(stderr, "[wild2] aoc: %d add-on contents, Expansion Pass (DLC): %s\n", n, dlc ? "yes" : "no");
    RET(n);
}

HLE(_ZN2nn2fs31QueryMountAddOnContentCacheSizeEPmi) { G64(ARG(0)) = 0x10000; RET(0); }

/* MountAddOnContent(name, index, cache, size). mount() in nn_fs.c is static, so borrow MountRom by switching the RomFS
   folder for a moment. Another MountRom at the same time could go wrong; the game only mounts during boot. */
HLE(_ZN2nn2fs17MountAddOnContentEPKciPvm) {
    char root[32];
    snprintf(root, sizeof root, "/nup/romfs/@aoc%d", (int)ARG(1));
    fprintf(stderr, "[wild2] aoc: %s: -> %s\n", (const char *)GP(ARG(0)), root);
    const char *base = hos_romfs_dir;
    hos_romfs_dir = root;
    imp__ZN2nn2fs8MountRomEPKc(c);   /* the mount name is still in ARG(0) */
    hos_romfs_dir = base;
}

/* MountRom(name, program index, cache, size): Switch 2 Edition mounts the original Switch 1 game as "conorig".
   content: is the edition's romfs, which has no System/Version.txt (see scripts/runtime_patch.py). */
HLE(_ZN2nn2fs8MountRomEPKciPvm) {
    fprintf(stderr, "[wild2] %s: -> original game\n", (const char *)GP(ARG(0)));
    pero_diag_start();
    const char *base = hos_romfs_dir;
    hos_romfs_dir = "/nup/romfs/@orig";
    imp__ZN2nn2fs8MountRomEPKc(c);
    hos_romfs_dir = base;
}

HLE(_ZN2nn2fs22QueryMountRomCacheSizeEPmi) { G64(ARG(0)) = 0x10000; RET(0); }
