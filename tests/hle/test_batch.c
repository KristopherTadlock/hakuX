#include "hw/xbox/hle/vk/batch_idx.h"
#include "hle_test.h"

/* Two quads drawn one by one: the second's indices follow the first's, moved
 * to where its vertices are; a list needs nothing between. */
static void test_lists(void)
{
    const uint16_t quad[6] = { 0, 1, 2, 0, 2, 3 };
    const uint32_t want[12] = { 0, 1, 2, 0, 2, 3, 9, 10, 11, 9, 11, 12 };
    uint32_t out[13] = { 0 }, max = 0;
    uint32_t n = hle_batch_put(out, quad, 0, 6, false, 3, &max);
    n += hle_batch_put(out + n, quad, 9, 6, true, 3, &max);
    HT_EQ_INT(n, 12);
    for (unsigned i = 0; i < 12; i++) {
        HT_EQ_INT(out[i], want[i]);
    }
    HT_EQ_INT(out[12], 0);
    HT_EQ_INT(max, 12);
}

/* Strips stay apart: a restart between them, none before the first. */
static void test_strips(void)
{
    uint32_t out[8] = { 0 }, max = 0;
    HT_EQ_INT(hle_batch_put(NULL, NULL, 0, 3, true, 4, NULL), 4);
    uint32_t n = hle_batch_put(out, NULL, 0, 3, false, 4, &max);
    n += hle_batch_put(out + n, NULL, 3, 3, true, 4, &max);
    HT_EQ_INT(n, 7);
    HT_EQ_INT(max, 5);
    HT_CHECK(out[3] == HLE_BATCH_RESTART && out[2] == 2 && out[4] == 3 && out[6] == 5);
}

int main(void)
{
    HT_RUN(test_lists);
    HT_RUN(test_strips);
    HT_DONE();
}
