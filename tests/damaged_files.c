/* The damaged files of the self-test on their own, for a sanitizer and 32-bit sizes (as in web builds). By hand, on Linux:
     gcc -m32 -g -O1 -fsanitize=address -std=gnu11 -DARC_HEADLESS_ONLY -Iinclude tests/damaged_files.c -lm -o build/damaged32 && build/damaged32 */
#define main arc__engine_main
#include "../src/arc.c"
#undef main
static int g_bad, g_all;
#define CHECK(c) do { g_all++; if (!(c)) { g_bad++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
#include "test_v1097_damaged.c"
#include "test_v1099_damaged.c"
arc_app arc_main(int argc, char **argv) { (void)argc; (void)argv; arc_app a; memset(&a, 0, sizeof a); return a; }
int main(void) { v1097_files(); v1099_files(); printf("damaged files: %d of %d checks passed\n", g_all - g_bad, g_all); return g_bad != 0; }
