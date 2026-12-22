/* The Linux port's rules that need no device: which output and which way up
 * (hw/xbox/hle/vk/kms_rules.h), which player each pad is
 * (native/app/pad_slots.h). */
#include "hle_test.h"
#include "hw/xbox/hle/vk/kms_rules.h"
#include "native/app/pad_slots.h"

static void outputs(void)
{
    HT_CHECK(kms_connector_is("HDMI-A-1", 11, 1));
    HT_CHECK(!kms_connector_is("HDMI-A-1", 11, 2));        /* the other port */
    HT_CHECK(!kms_connector_is("HDMI-A-1", 12, 1));        /* HDMI-B */
    HT_CHECK(!kms_connector_is("HDMI-A-10", 11, 1));
    HT_CHECK(kms_connector_is("DSI-1", 16, 1));
    HT_CHECK(kms_connector_is("DP-2", 10, 2));
    HT_CHECK(!kms_connector_is("DPI-1", 10, 1));           /* DP's name begins it */
    HT_CHECK(!kms_connector_is("DSI-", 16, 0));
    HT_CHECK(!kms_connector_is("DSI-1x", 16, 1));
    HT_CHECK(!kms_connector_is("", 16, 1));
    HT_CHECK(!kms_connector_is(NULL, 16, 1));
    HT_CHECK(!kms_connector_is("DSI-1", 99, 1));           /* a type newer than the list */
}

static void turns(void)
{
    /* Thimsy's fixtures (libthimsy-plane tests/fixtures/panel_rotation.txt) */
    HT_CHECK(kms_turn("0") == 0);
    HT_CHECK(kms_turn("90") == 3);
    HT_CHECK(kms_turn("180") == 2);
    HT_CHECK(kms_turn("270") == 1);                        /* the ARC-D's panel */
    HT_CHECK(kms_turn("-90") == 1);
    HT_CHECK(kms_turn("450") == 3);
    HT_CHECK(kms_turn("45") == 0);
    HT_CHECK(kms_turn("x") == 0);
    HT_CHECK(kms_turn("") == 0);
    HT_CHECK(kms_turn(NULL) == 0);
}

static void widths(void)
{
    HT_CHECK(kms_buffer_width(1920) == 1920);
    HT_CHECK(kms_buffer_width(480) == 480);
    HT_CHECK(kms_buffer_width(1366) == 1376);              /* a TV's: pitch 5504 */
}

static void pad_numbers(void)
{
    HT_CHECK(pad_phys_player("thimsy-padd/p2/x/usb-1") == 2);
    HT_CHECK(pad_phys_player("thimsy-padd/p4") == 4);
    HT_CHECK(pad_phys_player("thimsy-padd/p12/x") == 12);  /* past the console's four */
    HT_CHECK(pad_phys_player("thimsy-padd/x") == 0);
    HT_CHECK(pad_phys_player("usb-0000:00:14.0-1/input0") == 0);
    HT_CHECK(pad_phys_player("") == 0);
    HT_CHECK(pad_phys_player(NULL) == 0);
}

/* a picture's pixel to the scanout buffer and back (wsi_kms.c hle_kms_read) */
static void pixels(void)
{
    uint32_t bx, by, x, y;
    kms_pixel(1, 640, 480, 0, 0, &bx, &by);                /* the top left: the panel's top right */
    HT_CHECK(bx == 479 && by == 0);
    kms_pixel(3, 640, 480, 0, 0, &bx, &by);
    HT_CHECK(bx == 0 && by == 639);
    for (unsigned turn = 0; turn < 4; turn++) {
        kms_pixel(turn, 640, 480, 10, 20, &bx, &by);
        kms_pixel(4 - turn, turn & 1 ? 480 : 640, turn & 1 ? 640 : 480, bx, by, &x, &y);
        HT_CHECK(x == 10 && y == 20);
    }
}

#define AUTO { PAD_AUTO, "", "" }

static void players(void)
{
    const PadChoice automatic[PAD_SLOTS] = { AUTO, AUTO, AUTO, AUTO };
    HT_CHECK(pad_mask(NULL, 0) == 1);                      /* player 1 with no pad at all */
    /* an external pad connected before the built-in one gives player 1 up */
    PadDev two[2] = { { "u:x", false, 0, -1 }, { "u:own", true, 0, -1 } };
    pad_assign(automatic, two, 1);
    HT_CHECK(two[0].player == 0);
    pad_assign(automatic, two, 2);
    HT_CHECK(two[1].player == 0 && two[0].player == 1 && pad_mask(two, 2) == 3);
    /* Thimsy's numbers, free or taken; a fifth pad plays as none */
    PadDev five[5] = { { "u:own", true, 1, -1 }, { "u:a", false, 4, -1 }, { "u:b", false, 4, -1 },
                       { "u:c", false, 0, -1 }, { "u:d", false, 0, -1 } };
    pad_assign(automatic, five, 5);
    HT_CHECK(five[0].player == 0 && five[1].player == 3 && five[2].player == 1 && five[3].player == 2);
    HT_CHECK(five[4].player == -1 && pad_mask(five, 5) == 0xF);
    /* a pad that goes moves nobody else; the waiting one gets its place */
    memmove(&five[2], &five[3], 2 * sizeof(five[0]));
    pad_assign(automatic, five, 4);
    HT_CHECK(five[1].player == 3 && five[2].player == 2 && five[3].player == 1);
}

static void chosen_players(void)
{
    /* player 2 chose a pad, player 1 another's that isn't here, 3 none */
    const PadChoice c[PAD_SLOTS] = { { PAD_DEVICE, "u:gone", "Gone" }, { PAD_DEVICE, "u:own", "Built-in" },
                                     { PAD_OFF, "", "" }, AUTO };
    PadDev d[3] = { { "u:own", true, 0, 0 }, { "u:x", false, 1, -1 }, { "u:y", false, 3, -1 } };
    pad_assign(c, d, 3);
    HT_CHECK(d[0].player == 1);                            /* a choice comes before the built-in rule */
    HT_CHECK(d[1].player == 3 && d[2].player == -1);       /* the one automatic player left */
    HT_CHECK(pad_mask(d, 3) == 0xB);
}

int main(void)
{
    HT_RUN(outputs);
    HT_RUN(turns);
    HT_RUN(widths);
    HT_RUN(pixels);
    HT_RUN(pad_numbers);
    HT_RUN(players);
    HT_RUN(chosen_players);
    HT_DONE();
}
