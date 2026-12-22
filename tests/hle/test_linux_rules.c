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

static void pads(void)
{
    PadSlots s = {0};
    int moved;
    HT_CHECK(pad_slots_mask(&s) == 1);                     /* player 1 with no pad at all */
    /* an external pad seen before the built-in one gives player 1 up */
    HT_CHECK(pad_slot_add(&s, 10, false, 0, &moved) == 0 && moved == -1);
    HT_CHECK(pad_slot_add(&s, 11, true, 0, &moved) == 0 && moved == 1);
    HT_CHECK(pad_slot_of(&s, 10) == 1);
    HT_CHECK(pad_slots_mask(&s) == 3);
    /* the same pad again: where it was */
    HT_CHECK(pad_slot_add(&s, 10, false, 0, &moved) == 1 && moved == -1);
    /* Thimsy's number, taken or free */
    HT_CHECK(pad_slot_add(&s, 12, false, 4, &moved) == 3);
    HT_CHECK(pad_slot_add(&s, 13, false, 4, &moved) == 2);
    HT_CHECK(pad_slot_add(&s, 14, false, 5, &moved) == -1); /* a fifth */
    /* a pad that goes promotes nobody, and its number is free again */
    HT_CHECK(pad_slot_remove(&s, 10) == 1);
    HT_CHECK(pad_slot_of(&s, 13) == 2 && pad_slot_of(&s, 12) == 3);
    HT_CHECK(pad_slots_mask(&s) == 0xD);
    HT_CHECK(pad_slot_add(&s, 15, false, 0, &moved) == 1);
    HT_CHECK(pad_slot_remove(&s, 99) == -1);
    /* the built-in pad gone: player 1 stays plugged in, and is taken again */
    HT_CHECK(pad_slot_remove(&s, 11) == 0);
    HT_CHECK(pad_slots_mask(&s) == 0xF);
    HT_CHECK(pad_slot_add(&s, 16, true, 0, &moved) == 0 && moved == -1);
    /* the built-in one coming to a full table: player 1's pad is out */
    PadSlots f = {0};
    for (uint32_t i = 1; i <= 4; i++) {
        HT_CHECK(pad_slot_add(&f, i, false, 0, &moved) == (int)i - 1);
    }
    HT_CHECK(pad_slot_add(&f, 9, true, 0, &moved) == 0 && moved == -1);
    HT_CHECK(pad_slot_of(&f, 1) == -1);
}

int main(void)
{
    HT_RUN(outputs);
    HT_RUN(turns);
    HT_RUN(widths);
    HT_RUN(pad_numbers);
    HT_RUN(pads);
    HT_DONE();
}
