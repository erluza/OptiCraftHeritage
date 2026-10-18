#pragma once
#ifdef PS2_PLATFORM

// Native USB keyboard and mouse for the PS2 port: the ps2kbd and ps2mouse
// drivers, spoken to through the EE-side libkbd/libmouse clients. The USB
// stack itself (usbd.irx) is only brought up when those drivers fail to load
// without it, so a console that already runs it -- any USB boot, where the
// launcher loaded it for mass: -- keeps its live stack untouched, while a
// disc/HDD boot gets it from data/irx on demand.
//
// Both devices are strictly additive to the pad path. The keyboard injects
// ordinary lwjgl key/char events -- the same queue the pad's synthetic keys and
// the on-screen keyboard feed -- while the keys the Controls screen has bound
// (WASD, Space, Shift, E, Q, C) are sent as the action they drive, so keyboard
// play follows the pad's bindings, and T asks for the chat (consumed by
// Minecraft::runTick, like the pad's SELECT + START). The mouse drives exactly
// the two paths the right stick already drives: the Ps2Pointer menu cursor
// while a screen is open, and lwjgl::Mouse motion deltas (the camera, read by
// EntityRenderer) while playing. There is never more than one cursor or one
// camera delta stream, so nothing has to arbitrate between the devices; the
// newest movement simply wins.
//
// Every failure mode degrades silently into "pad only": missing IRX files, a
// failed RPC bind, or no device plugged in at all.
namespace Ps2UsbInput
{
    // Off the boot-critical path: spawns a low-priority EE thread that loads
    // the IRX modules and binds the two RPC clients. Call once, from
    // Ps2Input::initialize().
    void initialize();

    // Per frame, from Ps2Input::poll. Never blocks on the devices and is a
    // no-op until the init thread has finished.
    void poll(bool inMenu);

    // True while a real key press arrived within the last `windowMs`
    // milliseconds. VirtualKeyboard uses it to let a physical keyboard own the
    // focused field without the on-screen panel covering the screen.
    bool keyboardTypedWithin(int windowMs);
}

#endif // PS2_PLATFORM
