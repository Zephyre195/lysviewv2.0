/* counts the instructions per function, and simulates a Cortex-A9's data caches (32 KB, 4 ways, and 1 MB, 16 ways; lines of 32 bytes).
 * For programs with one thread. After QEMU 10 plugin API; test_arm.py builds and runs it. */
#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <qemu-plugin.h>
QEMU_PLUGIN_EXPORT int qemu_plugin_version = QEMU_PLUGIN_VERSION;
typedef struct { char name[64]; uint64_t insn, neon, branch, mem, m1, m2; } fn;
static GHashTable *fns; static fn *all[8192]; static int n_all;
static fn *get(const char *s) { fn *f = g_hash_table_lookup(fns, s); if (!f) { f = calloc(1, sizeof *f); strncpy(f->name, s, 63); g_hash_table_insert(fns, f->name, f); all[n_all++] = f; } return f; }
static uint32_t l1[256][4], l2[2048][16];
static int hit(uint32_t *set, int ways, uint32_t line) { for (int i = 0; i < ways; i++) if (set[i] == line) { memmove(set + 1, set, 4u * i); set[0] = line; return 1; } memmove(set + 1, set, 4u * (ways - 1)); set[0] = line; return 0; }
static void on_mem(unsigned v, qemu_plugin_meminfo_t info, uint64_t at, void *u)
{
  fn *f = u; f->mem++; uint32_t a = (uint32_t)at, b = a + (1u << qemu_plugin_mem_size_shift(info)) - 1;
  for (uint32_t l = a >> 5; l <= b >> 5; l++) if (!hit(l1[l & 255], 4, l + 1)) { f->m1++; if (!hit(l2[l & 2047], 16, l + 1)) f->m2++; }
}
typedef struct { fn *f; int n, neon, branch; } block;
static void on_block(unsigned v, void *u) { block *b = u; b->f->insn += b->n; b->f->neon += b->neon; b->f->branch += b->branch; }
static void on_tb(qemu_plugin_id_t id, struct qemu_plugin_tb *tb)
{
  size_t n = qemu_plugin_tb_n_insns(tb); block *b = calloc(1, sizeof *b); b->n = n;
  for (size_t i = 0; i < n; i++) {
    struct qemu_plugin_insn *in = qemu_plugin_tb_get_insn(tb, i); const char *s = qemu_plugin_insn_symbol(in);
    char key[80]; if (!s) { snprintf(key, sizeof key, "?%llx", (unsigned long long)qemu_plugin_insn_vaddr(in) >> 8 << 8); s = key; }
    fn *f = get(s); if (!i) b->f = f;
    unsigned char o[4] = {0}; qemu_plugin_insn_data(in, o, 4); unsigned h = o[0] | o[1] << 8;
    if ((h & 0xEF00) == 0xEF00 || (h & 0xFF10) == 0xF900 || (h & 0xEE00) == 0xEC00) b->neon++;
    if (i == n - 1) b->branch = 1;
    qemu_plugin_register_vcpu_mem_cb(in, on_mem, QEMU_PLUGIN_CB_NO_REGS, QEMU_PLUGIN_MEM_RW, f);
  }
  qemu_plugin_register_vcpu_tb_exec_cb(tb, on_block, QEMU_PLUGIN_CB_NO_REGS, b);
}
static int more(const void *a, const void *b) { const fn *x = *(fn **)a, *y = *(fn **)b; return x->insn < y->insn ? 1 : -1; }
static void done(qemu_plugin_id_t id, void *u)
{
  FILE *o = fopen(getenv("COST") ? getenv("COST") : "/dev/stderr", "w"); qsort(all, n_all, sizeof *all, more);
  for (int i = 0; i < n_all; i++) if (all[i]->insn) fprintf(o, "%s %llu %llu %llu %llu %llu %llu\n", all[i]->name, (unsigned long long)all[i]->insn, (unsigned long long)all[i]->neon, (unsigned long long)all[i]->branch, (unsigned long long)all[i]->mem, (unsigned long long)all[i]->m1, (unsigned long long)all[i]->m2);
  fclose(o);
}
QEMU_PLUGIN_EXPORT int qemu_plugin_install(qemu_plugin_id_t id, const qemu_info_t *info, int argc, char **argv)
{ fns = g_hash_table_new(g_str_hash, g_str_equal); qemu_plugin_register_vcpu_tb_trans_cb(id, on_tb); qemu_plugin_register_atexit_cb(id, done, 0); return 0; }
