// Hotkey bindings and event matching shared by the macOS input controller and tests.
#pragma once

#import <Carbon/Carbon.h>
#import <Cocoa/Cocoa.h>

#include <cstdint>
#include <iterator>

namespace ProjectKey {

constexpr NSEventModifierFlags kHotkeyModifierMask =
    NSEventModifierFlagControl | NSEventModifierFlagOption | NSEventModifierFlagShift | NSEventModifierFlagCommand;

struct HotkeyBinding {
  uint16_t keyCode = 0;
  NSEventModifierFlags modifiers = 0;
};

struct ModifierKeyInfo {
  uint16_t keyCode;
  NSEventModifierFlags genericFlag;
  NSEventModifierFlags deviceMask;
  NSEventModifierFlags pairDeviceMask;
};

// Device-dependent modifier masks (IOKit NX_DEVICE*KEYMASK) to distinguish left/right keys.
constexpr ModifierKeyInfo kModifierKeyTable[] = {
    {kVK_Control, NSEventModifierFlagControl, 0x0001, 0x0001 | 0x2000},
    {kVK_RightControl, NSEventModifierFlagControl, 0x2000, 0x0001 | 0x2000},
    {kVK_Shift, NSEventModifierFlagShift, 0x0002, 0x0002 | 0x0004},
    {kVK_RightShift, NSEventModifierFlagShift, 0x0004, 0x0002 | 0x0004},
    {kVK_Command, NSEventModifierFlagCommand, 0x0008, 0x0008 | 0x0010},
    {kVK_RightCommand, NSEventModifierFlagCommand, 0x0010, 0x0008 | 0x0010},
    {kVK_Option, NSEventModifierFlagOption, 0x0020, 0x0020 | 0x0040},
    {kVK_RightOption, NSEventModifierFlagOption, 0x0040, 0x0020 | 0x0040},
};

inline const ModifierKeyInfo* FindModifierKey(uint16_t keyCode) {
  for (const auto& info : kModifierKeyTable) {
    if (info.keyCode == keyCode) return &info;
  }
  return nullptr;
}

inline bool IsModifierKeyCode(uint16_t keyCode) {
  return FindModifierKey(keyCode) != nullptr;
}

inline bool IsModifierKeyPressed(uint16_t keyCode, NSEventModifierFlags flags) {
  const ModifierKeyInfo* info = FindModifierKey(keyCode);
  if (!info) return false;
  if ((flags & info->pairDeviceMask) != 0) return (flags & info->deviceMask) != 0;
  // Synthetic test events may omit device-dependent side bits and set only generic flags.
  return (flags & info->genericFlag) != 0;
}

inline bool IsDefaultEmojiHotkey(HotkeyBinding binding) {
  return binding.keyCode == kVK_ANSI_Grave && (binding.modifiers & kHotkeyModifierMask) == NSEventModifierFlagShift;
}

inline bool MatchesShortcut(HotkeyBinding binding, uint16_t keyCode, NSEventModifierFlags flags) {
  if (IsModifierKeyCode(binding.keyCode)) return false;
  return keyCode == binding.keyCode && (flags & kHotkeyModifierMask) == (binding.modifiers & kHotkeyModifierMask);
}

inline bool MatchesDictationDown(HotkeyBinding binding, uint16_t keyCode, NSEventModifierFlags flags, bool isFlagsChanged) {
  NSEventModifierFlags wantMods = binding.modifiers & kHotkeyModifierMask;
  if (IsModifierKeyCode(binding.keyCode) && wantMods == 0) {
    if (!isFlagsChanged || keyCode != binding.keyCode) return false;
    const ModifierKeyInfo* info = FindModifierKey(keyCode);
    if (!info || !IsModifierKeyPressed(keyCode, flags)) return false;
    NSEventModifierFlags otherSideMask = info->pairDeviceMask & ~info->deviceMask;
    return (flags & kHotkeyModifierMask) == info->genericFlag && (flags & otherSideMask) == 0;
  }
  return !isFlagsChanged && keyCode == binding.keyCode && (flags & kHotkeyModifierMask) == wantMods;
}

inline bool MatchesDictationUp(HotkeyBinding binding, uint16_t keyCode, NSEventModifierFlags flags, bool isFlagsChanged) {
  NSEventModifierFlags wantMods = binding.modifiers & kHotkeyModifierMask;
  if (IsModifierKeyCode(binding.keyCode) && wantMods == 0) {
    return isFlagsChanged && keyCode == binding.keyCode && !IsModifierKeyPressed(keyCode, flags);
  }
  if (isFlagsChanged) return (flags & wantMods) != wantMods;
  return keyCode == binding.keyCode;
}

}  // namespace ProjectKey
