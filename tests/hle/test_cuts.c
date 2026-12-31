#include "hw/xbox/hle/cuts.h"
#include "hle_test.h"

static void test_names(void)
{
    HT_EQ_INT(hle_cuts_parse(NULL), 0);
    HT_EQ_INT(hle_cuts_parse(""), 0);
    HT_EQ_INT(hle_cuts_parse("shadows"), HLE_CUT_SHADOWS);
    HT_EQ_INT(hle_cuts_parse("reflections,glow"), HLE_CUT_REFLECTIONS | HLE_CUT_GLOW);
    HT_EQ_INT(hle_cuts_parse("light,shadowsx,,lights"), HLE_CUT_LIGHTS);
}

/* A face has a picture before any drawing of it is left out, all of one
 * frame's draws go the same way, and later one drawing in eight remains. */
static void test_env(void)
{
    HleCutEnv e = { 0 };
    unsigned drawn = 0;
    for (uint64_t swap = 0; swap < 80; swap++) {
        const bool out = hle_cut_env(&e, swap);
        HT_CHECK(hle_cut_env(&e, swap) == out && hle_cut_env(&e, swap) == out);
        HT_CHECK(swap > 1 || !out);
        drawn += !out;
    }
    HT_EQ_INT(drawn, 2 + 10);
}

int main(void)
{
    HT_RUN(test_names);
    HT_RUN(test_env);
    HT_DONE();
}
