/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Keys: the physical key from its scancode, AltGr told from Control, and the
 * modifiers as they are now. */
#include "fluxion_platform_win_internal.h"

uint32_t fx__win_read_mods(win_impl *self) {
#define DOWN(vk) ((GetKeyState(vk) & 0x8000) != 0)
#define TOGGLED(vk) ((GetKeyState(vk) & 1) != 0)
    bool alt_graph = self->alt_graph && DOWN(VK_RMENU);
    uint32_t mods = 0;
    if (DOWN(VK_SHIFT)) mods |= FX_PLATFORM_MOD_SHIFT;
    if (DOWN(VK_RCONTROL) || (DOWN(VK_LCONTROL) && !alt_graph)) mods |= FX_PLATFORM_MOD_CONTROL;
    if (DOWN(VK_LMENU) || (DOWN(VK_RMENU) && !alt_graph)) mods |= FX_PLATFORM_MOD_ALT;
    if (DOWN(VK_LWIN) || DOWN(VK_RWIN)) mods |= FX_PLATFORM_MOD_SUPER;
    if (TOGGLED(VK_CAPITAL)) mods |= FX_PLATFORM_MOD_CAPS_LOCK;
    if (TOGGLED(VK_NUMLOCK)) mods |= FX_PLATFORM_MOD_NUM_LOCK;
    if (alt_graph) mods |= FX_PLATFORM_MOD_ALT_GRAPH;
    return mods;
#undef DOWN
#undef TOGGLED
}

/* Whether the left Control just seen is AltGr's: a right Alt of the same moment comes next. */
bool fx__win_right_alt_next(void) {
    MSG next;
    if (!PeekMessageW(&next, NULL, 0, 0, PM_NOREMOVE)) return false;
    bool key = next.message == WM_KEYDOWN || next.message == WM_SYSKEYDOWN || next.message == WM_KEYUP || next.message == WM_SYSKEYUP;
    return key && ((next.lParam >> 24) & 1) && next.wParam == VK_MENU && next.time == (DWORD)GetMessageTime();
}

uint32_t fx__win_scancode(WPARAM wparam, LPARAM lparam) {
    uint32_t raw = (uint32_t)((lparam >> 16) & 0xFF), extended = ((lparam >> 24) & 1) ? 0x100 : 0;
    if (raw) return raw | extended;
    uint32_t mapped = MapVirtualKeyW((UINT)(wparam & 0xFF), MAPVK_VK_TO_VSC);
    return mapped ? mapped | extended : 0;
}

fx_platform_key fx__win_key_from_scancode(uint32_t s) {
    static const int16_t low[0x77] = {
        [0x01] = 256, [0x02] = 49, [0x03] = 50, [0x04] = 51, [0x05] = 52, [0x06] = 53, [0x07] = 54, [0x08] = 55, [0x09] = 56, [0x0A] = 57,
        [0x0B] = 48, [0x0C] = 45, [0x0D] = 61, [0x0E] = 259, [0x0F] = 258, [0x10] = 'Q', [0x11] = 'W', [0x12] = 'E', [0x13] = 'R',
        [0x14] = 'T', [0x15] = 'Y', [0x16] = 'U', [0x17] = 'I', [0x18] = 'O', [0x19] = 'P', [0x1A] = 91, [0x1B] = 93, [0x1C] = 257,
        [0x1D] = 341, [0x1E] = 'A', [0x1F] = 'S', [0x20] = 'D', [0x21] = 'F', [0x22] = 'G', [0x23] = 'H', [0x24] = 'J', [0x25] = 'K',
        [0x26] = 'L', [0x27] = 59, [0x28] = 39, [0x29] = 96, [0x2A] = 340, [0x2B] = 92, [0x2C] = 'Z', [0x2D] = 'X', [0x2E] = 'C',
        [0x2F] = 'V', [0x30] = 'B', [0x31] = 'N', [0x32] = 'M', [0x33] = 44, [0x34] = 46, [0x35] = 47, [0x36] = 344, [0x37] = 332,
        [0x38] = 342, [0x39] = 32, [0x3A] = 280, [0x3B] = 290, [0x3C] = 291, [0x3D] = 292, [0x3E] = 293, [0x3F] = 294, [0x40] = 295,
        [0x41] = 296, [0x42] = 297, [0x43] = 298, [0x44] = 299, [0x45] = 282, [0x46] = 281, [0x47] = 327, [0x48] = 328, [0x49] = 329,
        [0x4A] = 333, [0x4B] = 324, [0x4C] = 325, [0x4D] = 326, [0x4E] = 334, [0x4F] = 321, [0x50] = 322, [0x51] = 323, [0x52] = 320,
        [0x53] = 330, [0x56] = 162, [0x57] = 300, [0x58] = 301, [0x64] = 302, [0x65] = 303, [0x66] = 304, [0x67] = 305, [0x68] = 306,
        [0x69] = 307, [0x6A] = 308, [0x6B] = 309, [0x6C] = 310, [0x6D] = 311, [0x6E] = 312, [0x76] = 313,
    };
    if (s < FX_COUNT(low)) return low[s] ? (fx_platform_key)low[s] : FX_PLATFORM_KEY_UNKNOWN;
    switch (s) {
    case 0x11C: return FX_PLATFORM_KEY_KP_ENTER;
    case 0x11D: return FX_PLATFORM_KEY_RIGHT_CONTROL;
    case 0x135: return FX_PLATFORM_KEY_KP_DIVIDE;
    case 0x137: return FX_PLATFORM_KEY_PRINT_SCREEN;
    case 0x138: return FX_PLATFORM_KEY_RIGHT_ALT;
    case 0x145: return FX_PLATFORM_KEY_PAUSE;
    case 0x147: return FX_PLATFORM_KEY_HOME;
    case 0x148: return FX_PLATFORM_KEY_UP;
    case 0x149: return FX_PLATFORM_KEY_PAGE_UP;
    case 0x14B: return FX_PLATFORM_KEY_LEFT;
    case 0x14D: return FX_PLATFORM_KEY_RIGHT;
    case 0x14F: return FX_PLATFORM_KEY_END;
    case 0x150: return FX_PLATFORM_KEY_DOWN;
    case 0x151: return FX_PLATFORM_KEY_PAGE_DOWN;
    case 0x152: return FX_PLATFORM_KEY_INSERT;
    case 0x153: return FX_PLATFORM_KEY_DELETE;
    case 0x15B: return FX_PLATFORM_KEY_LEFT_SUPER;
    case 0x15C: return FX_PLATFORM_KEY_RIGHT_SUPER;
    case 0x15D: return FX_PLATFORM_KEY_MENU;
    default: return FX_PLATFORM_KEY_UNKNOWN;
    }
}
