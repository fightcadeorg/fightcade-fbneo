# RageRecomp Atari GT interpreter

The sources in this directory come from RageRecomp v1.1.2 at commit `3951d78a2b96e1c80fb7f97137802a817df19d25`. The upstream license and third-party notices are in `LICENSE` and `NOTICE`. [Upstream source](https://github.com/thefixinhixon/RageRecomp/tree/3951d78a2b96e1c80fb7f97137802a817df19d25)

The import uses the portable 68EC020 and C31 interpreters. `fbneo_namespace.h` namespaces their exported symbols so they can coexist with FBNeo's CPU and device implementations. `rr_interpreter.c` dispatches directly to the C interpreters.

The two changes to the upstream core are an allocation check during video setup and a way to invalidate the cached program ROM checksum when a driver instance exits. FBNeo owns ROM loading, cabinet inputs, video and audio output, and save-state integration in `src/burn/drv/atari/d_atarigt.cpp`.

The driver IDs `primrage` and `primrageo` select the January 1995 and December 1994 arcade revisions 2.3, respectively. Supply the matching game ROM files in `primrage.zip` or `primrageo.zip`. For audio, supply the matching internal C31 boot ROM in the game archive, `tms32031.zip`, or `tms320c31.zip`. Use identical ROMs and the same emulator build on both peers.
