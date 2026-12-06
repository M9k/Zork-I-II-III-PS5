/*
 * zork-I-II-III-ps5 - Link-only stub for libSceCommonDialog.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The public payload SDK has no stub for this system library. This file is
 * built into a shared object named libSceCommonDialog.sprx that only the
 * linker sees (scripts/build-ffpfsc.sh), so sceCommonDialogInitialize
 * becomes a system import of the app. It is never shipped. The same trick
 * as ProsperoStore's examples/system-keyboard (GPL-3.0).
 */

int sceCommonDialogInitialize(void)
{
    return 0;
}
