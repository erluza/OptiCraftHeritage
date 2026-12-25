#include "platform/Input.h"

#include "ps2/input/Ps2AnalogFilter.h"
#include "ps2/input/Ps2Input.h"
#include "ps2/input/Ps2PadState.h"
#include "ps2/input/Ps2UsbInput.h"

namespace
{
std::uint32_t mapTextButtons(unsigned short bits)
{
    std::uint32_t value = 0;
    if (bits & PS2_PAD_LEFT) value |= PLATFORM_TEXT_LEFT;
    if (bits & PS2_PAD_RIGHT) value |= PLATFORM_TEXT_RIGHT;
    if (bits & PS2_PAD_UP) value |= PLATFORM_TEXT_UP;
    if (bits & PS2_PAD_DOWN) value |= PLATFORM_TEXT_DOWN;
    if (bits & PS2_PAD_CROSS) value |= PLATFORM_TEXT_TYPE;
    if (bits & PS2_PAD_SQUARE) value |= PLATFORM_TEXT_BACK;
    if (bits & PS2_PAD_SELECT) value |= PLATFORM_TEXT_SPACE;
    if (bits & PS2_PAD_TRIANGLE) value |= PLATFORM_TEXT_SHIFT;
    if (bits & PS2_PAD_START) value |= PLATFORM_TEXT_ENTER;
    if (bits & PS2_PAD_CIRCLE) value |= PLATFORM_TEXT_CLOSE;
    if (bits & PS2_PAD_L1) value |= PLATFORM_TEXT_PREV_PAGE;
    if (bits & PS2_PAD_R1) value |= PLATFORM_TEXT_NEXT_PAGE;
    return value;
}
}

constexpr unsigned short kMappedTextButtonsMask =
    PS2_PAD_LEFT | PS2_PAD_RIGHT | PS2_PAD_UP | PS2_PAD_DOWN |
    PS2_PAD_CROSS | PS2_PAD_SQUARE | PS2_PAD_SELECT | PS2_PAD_TRIANGLE |
    PS2_PAD_START | PS2_PAD_CIRCLE | PS2_PAD_L1 | PS2_PAD_R1;

PlatformTextInputSnapshot platformTextInputSnapshot(int port)
{
    PlatformTextInputSnapshot out;
    const Ps2PadSnapshot& pad = ps2PadGetSnapshot(port);
    out.connected = pad.connected;
    out.held = mapTextButtons(pad.held);
    // Only clear the bits mapped above so unmapped triggers (L2/R2) remain
    // latched for screens that read them later in updateScreen().
    out.pressed = mapTextButtons(ps2PadConsumePressedMask(port, kMappedTextButtonsMask));
    return out;
}

PlatformGamepadSnapshot platformGamepadSnapshot(int port)
{
    PlatformGamepadSnapshot out;
    const Ps2PadSnapshot& pad = ps2PadGetSnapshot(port);
    out.connected = pad.connected;
    out.leftX = Ps2AnalogFilter::apply(pad.leftX);
    out.leftY = Ps2AnalogFilter::apply(pad.leftY);
    out.rightX = Ps2AnalogFilter::apply(pad.rightX);
    out.rightY = Ps2AnalogFilter::apply(pad.rightY);
    return out;
}

PlatformGamepadSnapshot platformRawGamepadSnapshot(int port)
{
    PlatformGamepadSnapshot out;
    const Ps2PadSnapshot& pad = ps2PadGetSnapshot(port);
    out.connected = pad.connected;
    out.leftX = pad.leftX;
    out.leftY = pad.leftY;
    out.rightX = pad.rightX;
    out.rightY = pad.rightY;
    return out;
}

int platformMenuPad()
{
    const int owner = ps2GetMenuOwnerPad();
    return owner >= 0 ? owner : ps2GetMenuPad();
}

bool platformMenuPointerActive()
{
    return true;
}

bool platformMenuMouseActive()
{
    return Ps2UsbInput::menuPointerActive();
}

bool platformMenuCursorVisible()
{
    return true;
}

void platformSetMenuCursor(int x, int y)
{
    Ps2Input::setMenuCursor(x, y);
}

// Real-keyboard presence signal for the on-screen keyboard (see Input.h):
// delegated to the USB input module, which time-stamps every key press.
bool platformUsbKeyboardTypingRecently(int windowMs)
{
    return Ps2UsbInput::keyboardTypedWithin(windowMs);
}

const PlatformKeyboardHints& platformKeyboardHints()
{
    static const PlatformKeyboardHints hints = {
        {
            "X:type  Sq:del  Tri:shift  Sel:space  Start:ok  O:close",
            "Right stick: move keyboard", nullptr
        }, 2
    };
    return hints;
}

const char* platformInputDebugLine()
{
    return "";
}

bool platformVideoResetComboHeld()
{
    constexpr unsigned short kResetChord =
        PS2_PAD_L1 | PS2_PAD_R1 | PS2_PAD_L2 | PS2_PAD_R2;
    for (int port = 0; port < 2; ++port)
    {
        const Ps2PadSnapshot& pad = ps2PadGetSnapshot(port);
        if (pad.connected && (pad.held & kResetChord) == kResetChord)
            return true;
    }
    return false;
}
