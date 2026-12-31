#include "gnw_internal.h"

extern "C" {
#include "odroid_system.h"
#include "odroid_input.h"
#include "gnw_bridge.h"
}

#include "ol/common.h"

/*
 * G&W buttons → GBA-style virtual keys (see Lara::updateInput, __GNW__ branch):
 *   IK_A = Action, IK_B = Jump, IK_R = Walk, IK_SELECT = Inventory
 *   IK_L + IK_A = Weapon, IK_L + IK_B = Roll (Up + Down), IK_L + IK_R = Look
 *
 *   B            = Action (shoot, grab, switches, push/pull)
 *   A            = Jump / swim
 *   GAME         = Walk (hold)
 *   GAME + B     = Weapon draw/holster
 *   GAME + A     = Roll
 *   GAME + TIME  = Look (hold)
 *   TIME         = Inventory ring
 *   SELECT       = Walk (Zelda model)
 *   START        = Weapon draw/holster (Zelda model)
 *
 * PAUSE/SET belongs to the firmware (pause menu, and with A/B it saves and
 * loads the state), nothing is sent to the game while it is held.
 *
 * Firmware names: GAME = ODROID_INPUT_START, TIME = ODROID_INPUT_SELECT,
 * START = ODROID_INPUT_X, SELECT = ODROID_INPUT_Y.
 */
extern "C" void gnw_input_update(void)
{
    /* A or B pressed while GAME is held is a combo until released, whatever
     * button is released first. If it was already held (Lara hangs from a
     * ledge) it keeps its own function and GAME is just Walk. */
    static bool last_a = false, last_b = false;
    static bool combo_a = false, combo_b = false;

    odroid_gamepad_state_t joy;
    odroid_input_read_gamepad(&joy);

    if (joy.values[ODROID_INPUT_VOLUME]) {
        keys = 0;
        return;
    }

    bool a      = joy.values[ODROID_INPUT_A];
    bool b      = joy.values[ODROID_INPUT_B];
    bool game   = joy.values[ODROID_INPUT_START];
    bool time   = joy.values[ODROID_INPUT_SELECT];
    bool start  = joy.values[ODROID_INPUT_X];
    bool select = joy.values[ODROID_INPUT_Y];

    uint32_t k = 0;
    if (joy.values[ODROID_INPUT_UP])
        k |= IK_UP;
    if (joy.values[ODROID_INPUT_RIGHT])
        k |= IK_RIGHT;
    if (joy.values[ODROID_INPUT_DOWN])
        k |= IK_DOWN;
    if (joy.values[ODROID_INPUT_LEFT])
        k |= IK_LEFT;

    combo_a = a && (combo_a || (game && !last_a));
    combo_b = b && (combo_b || (game && !last_b));
    last_a = a;
    last_b = b;

    if (game && time) {
        k |= IK_L | IK_R;
    } else if (start || (game && combo_b)) {
        k |= IK_L | IK_A;
    } else if (game && combo_a) {
        k |= IK_L | IK_B;
    } else {
        if (b && !combo_b)
            k |= IK_A;
        if (a && !combo_a)
            k |= IK_B;
        if (game || select)
            k |= IK_R;
        if (time)
            k |= IK_SELECT;
    }

    keys = k;
}
