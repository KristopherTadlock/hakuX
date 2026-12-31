#include "native/hle/pagescan.h"
#include "hle_test.h"

#include <string.h>

/* Against the byte by byte answer: every start, end and place of one other
 * byte, the table at every alignment. */
static void test_skip(void)
{
    static _Alignas(8) uint8_t mem[64];
    for (unsigned al = 0; al < 8; al++) {
        uint8_t *t = mem + al;
        for (unsigned v = 0; v < 2; v++) {
            for (unsigned odd = 0; odd <= 40; odd++) {      /* 40: none */
                memset(mem, (int)v, sizeof(mem));
                if (odd < 40) {
                    t[odd] = odd & 1 ? 2 : (uint8_t)!v;
                }
                for (unsigned p = 0; p <= 40; p++) {
                    for (unsigned end = p; end <= 40; end++) {
                        const unsigned want = odd >= p && odd < end ? odd : end;
                        HT_CHECK(nc_page_skip(t, p, end, (uint8_t)v) == want);
                    }
                }
            }
        }
    }
}

/* What lies past the end is not looked at for the answer. */
static void test_past_end(void)
{
    static _Alignas(8) uint8_t t[16] = { 0, 0, 0, 1 };
    HT_EQ_INT((int)nc_page_skip(t, 0, 3, 0), 3);
    HT_EQ_INT((int)nc_page_skip(t, 0, 16, 0), 3);
    HT_EQ_INT((int)nc_page_skip(t, 4, 4, 0), 4);
    HT_EQ_INT((int)nc_page_skip(t, 9, 2, 0), 9);      /* a range outside the RAM */
}

int main(void)
{
    HT_RUN(test_skip);
    HT_RUN(test_past_end);
    HT_DONE();
}
