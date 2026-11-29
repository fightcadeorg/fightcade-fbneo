#include "fbneo_namespace.h"

#include "c31.h"
#include "cage.h"
#include "m68k.h"
#include "machine.h"
#include "rec.h"

void rec_run_main(void) {
    m68k_run();
}

void rec_run_dsp(void) {
    cage_slice_begin(mach.dsp.cycles);
    c31_run();
    cage_slice_end();
    cage_update();
}
