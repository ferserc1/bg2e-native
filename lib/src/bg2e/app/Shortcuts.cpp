/*
 *    business grade graphic engine (bg2 engine)
 *    Copyright (C) 2026  Fernando Serrano Carpena
 *
 *    This program is free software: you can redistribute it and/or modify
 *    it under the terms of the GNU General Public License as published by
 *    the Free Software Foundation, either version 3 of the License, or
 *    (at your option) any later version.
 *
 *    This program is distributed in the hope that it will be useful,
 *    but WITHOUT ANY WARRANTY; without even the implied warranty of
 *    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *    GNU General Public License for more details.
 *
 *    You should have received a copy of the GNU General Public License
 *    along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <bg2e/app/Shortcuts.hpp>
#include <bg2e/app/InputDelegate.hpp>
#include <bg2e/base/PlatformTools.hpp>

#include <algorithm>
#include <iostream>
#include <sstream>

namespace bg2e::app {
std::string Shortcuts::ShortcutData::getShortcutString() const
{
    std::stringstream ss;

    if (key != KeyEvent::KeyUnknown)
    {
        std::string sep;
        if (altModifier)
        {
            ss << "Alt";
            sep = "+";
        }
        if (shiftModifier)
        {
            ss << sep + "Shift";
            sep = "+";
        }
        if (cmdOrCtrlModifier)
        {
#if defined(__APPLE__)
            ss << sep << "Cmd";
#else
            ss << sep << "Ctrl";
#endif
            sep = "+";
        }
        if (ctrlModifier)
        {
            ss << sep << "Ctrl";
            sep = "+";
        }
        ss << sep << KeyEvent::keyName(key);
    }

    return ss.str();
}

Shortcuts::Chord Shortcuts::eventChord(const KeyEvent& event) const
{
    // SDL can supply a chord even when the modifier went down outside the window.
    if (event._native)
    {
        const auto mods = event._modifiers;
        return {event.key(), bool(mods & KMOD_ALT), bool(mods & KMOD_CTRL),
            bool(mods & KMOD_GUI), bool(mods & KMOD_SHIFT)};
    }
    return {event.key(), _altModifier, _ctrlModifier, _superModifier, _shiftModifier};
}

void Shortcuts::keyDown(const KeyEvent& evt)
{
    if (evt.isModifier())
    {
        switch (evt.key())
        {
        case KeyEvent::KeyLeftShift:
        case KeyEvent::KeyRightShift:
            _shiftModifier = true;
            break;
        case KeyEvent::KeyRightAlt:
        case KeyEvent::KeyLeftAlt:
            _altModifier = true;
            break;
        case KeyEvent::KeyLeftSuper:
        case KeyEvent::KeyRightSuper:
            _superModifier = true;
            break;
        case KeyEvent::KeyRightControl:
        case KeyEvent::KeyLeftControl:
            _ctrlModifier = true;
            break;
        default:
            break;
        }
    }
    else if (!evt._repeat)
    {
        const auto key = evt.key();
        std::erase_if(_pressedChords, [key](const Press& press)
        {
            return press.chord.key == key;
        });
        const Chord pressed = eventChord(evt);
        const Chord plain{key, false, false, false, false};
        if (pressed == plain)
        {
            return;
        }
        const auto bound = [&](const Chord& chord)
        {
            return std::ranges::find(_managedBindings, chord, &ManagedBinding::chord) != _managedBindings.end() ||
                std::ranges::any_of(_shortcutData, [&](const auto& shortcut)
                {
                    return effectiveChord(shortcut) == chord;
                });
        };
        if (bound(plain) && bound(pressed))
        {
            // While captured, resolve a modified chord with a competing plain
            // action immediately. Its release must never run the plain action.
            const bool immediate = InputDelegate::relativeMouseMode();
            _pressedChords.push_back({pressed, immediate});
            if (immediate)
            {
                dispatch(pressed);
            }
        }
    }
}

void Shortcuts::keyUp(const KeyEvent& evt)
{
    if (evt.isModifier())
    {
        switch (evt.key())
        {
        case KeyEvent::KeyLeftShift:
        case KeyEvent::KeyRightShift:
            _shiftModifier = false;
            break;
        case KeyEvent::KeyRightAlt:
        case KeyEvent::KeyLeftAlt:
            _altModifier = false;
            break;
        case KeyEvent::KeyLeftSuper:
        case KeyEvent::KeyRightSuper:
            _superModifier = false;
            break;
        case KeyEvent::KeyRightControl:
        case KeyEvent::KeyLeftControl:
            _ctrlModifier = false;
            break;
        default:
            break;
        }
    }
    else
    {
        const auto pressed = std::ranges::find_if(_pressedChords, [&](const Press& press)
        {
            return press.chord.key == evt.key();
        });
        if (pressed == _pressedChords.end())
        {
            dispatch(eventChord(evt));
            return;
        }
        const auto saved = *pressed;
        _pressedChords.erase(pressed);
        if (!saved.dispatched)
        {
            dispatch(saved.chord);
        }
    }
}

void Shortcuts::dispatch(const Chord& chord)
{
    for (const auto& sc : _shortcutData)
    {
        if (effectiveChord(sc) == chord)
        {
            sc.handler();
        }
    }
    if (!_managedOwner.expired())
    {
        const auto binding = std::ranges::find(_managedBindings, chord, &ManagedBinding::chord);
        if (binding != _managedBindings.end())
        {
            const auto handler = binding->handler;
            handler();
        }
    }
}

void Shortcuts::resetModifiers()
{
    _pressedChords.clear();
    _altModifier = false;
    _ctrlModifier = false;
    _superModifier = false;
    _shiftModifier = false;
}


void Shortcuts::addShortcutMapper(const ShortcutData& shortcut)
{
    _shortcutData.push_back(shortcut);
}

Shortcuts::Chord Shortcuts::effectiveChord(const ShortcutData& shortcut)
{
#if defined(__APPLE__)
    const bool ctrl = shortcut.ctrlModifier;
    const bool super = shortcut.cmdOrCtrlModifier;
#else
    const bool ctrl = shortcut.ctrlModifier || shortcut.cmdOrCtrlModifier;
    const bool super = false;
#endif
    return {shortcut.key, shortcut.altModifier, ctrl, super, shortcut.shiftModifier};
}

bool Shortcuts::matchShortcut(const KeyEvent::Key currentKey, const ShortcutData& sc) const
{
    return effectiveChord(sc) == Chord{currentKey, _altModifier, _ctrlModifier, _superModifier, _shiftModifier};
}

}
