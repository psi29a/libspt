// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowinput.hpp"
#include "renderer.hpp"

#include <vsg/app/Window.h>
#include <vsg/ui/ApplicationEvent.h>
#include <vsg/ui/KeyEvent.h>
#include <vsg/ui/PointerEvent.h>
#include <vsg/ui/ScrollWheelEvent.h>
#include <vsg/ui/UIEvent.h>
#include <vsg/ui/WindowEvent.h>

#if defined(__unix__) && !defined(__ANDROID__)
#include <xcb/xcb.h>
#include <xcb/xproto.h>

#include <any>
#endif

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace SptViewer
{
    namespace
    {
        constexpr std::uint32_t sLeftButton = 1;

        std::optional<Key> asSpecialKey(vsg::KeySymbol symbol)
        {
            switch (symbol)
            {
                case vsg::KEY_Left:
                case vsg::KEY_KP_Left:
                    return Key::Left;
                case vsg::KEY_Right:
                case vsg::KEY_KP_Right:
                    return Key::Right;
                case vsg::KEY_Up:
                case vsg::KEY_KP_Up:
                    return Key::Up;
                case vsg::KEY_Down:
                case vsg::KEY_KP_Down:
                    return Key::Down;
                case vsg::KEY_Page_Up:
                case vsg::KEY_KP_Page_Up:
                    return Key::PageUp;
                case vsg::KEY_Page_Down:
                case vsg::KEY_KP_Page_Down:
                    return Key::PageDown;
                case vsg::KEY_Escape:
                    return Key::Escape;
                default:
                    return std::nullopt;
            }
        }

        std::optional<char> asLetter(vsg::KeySymbol symbol)
        {
            if (symbol >= vsg::KEY_A && symbol <= vsg::KEY_Z)
                return static_cast<char>(symbol - vsg::KEY_A + vsg::KEY_a);
            if (symbol >= vsg::KEY_Space && symbol <= vsg::KEY_Tilde)
                return static_cast<char>(symbol);
            if (symbol >= vsg::KEY_KP_Multiply && symbol <= vsg::KEY_KP_9)
                return static_cast<char>(symbol - vsg::KEY_KP_Multiply + vsg::KEY_Asterisk);
            return std::nullopt;
        }

        std::optional<KeyPress> asKeyPress(const vsg::KeyPressEvent& event)
        {
            const std::optional<char> letter = asLetter(event.keyModified);
            if (letter.has_value())
                return KeyPress{ .mKey = Key::Letter, .mLetter = *letter };
            const std::optional<Key> key = asSpecialKey(event.keyBase);
            if (key.has_value())
                return KeyPress{ .mKey = *key };
            return std::nullopt;
        }
    }

    void InputCollector::add(const vsg::UIEvents& events)
    {
        for (const auto& event : events)
        {
            if (const auto* key = event->cast<vsg::KeyPressEvent>())
            {
                if (const std::optional<KeyPress> press = asKeyPress(*key))
                    mInput.mKeys.push_back(*press);
            }
            else if (const auto* press = event->cast<vsg::ButtonPressEvent>())
            {
                if (press->button == sLeftButton)
                {
                    mPointerX = press->x;
                    mPointerY = press->y;
                }
            }
            else if (const auto* release = event->cast<vsg::ButtonReleaseEvent>())
            {
                if (release->button == sLeftButton)
                    dragTo(release->x, release->y);
            }
            else if (const auto* move = event->cast<vsg::MoveEvent>())
            {
                if ((move->mask & vsg::BUTTON_MASK_1) != 0)
                    dragTo(move->x, move->y);
            }
            else if (const auto* scroll = event->cast<vsg::ScrollWheelEvent>())
                mInput.mScrolled += scroll->delta.y;
            else if (event->cast<vsg::CloseWindowEvent>() != nullptr || event->cast<vsg::TerminateEvent>() != nullptr)
                mInput.mWantsToClose = true;
        }
    }

    Input InputCollector::take()
    {
        return std::exchange(mInput, {});
    }

    void InputCollector::dragTo(std::int32_t x, std::int32_t y)
    {
        mInput.mDragged.mX += static_cast<float>(x - mPointerX);
        mInput.mDragged.mY += static_cast<float>(y - mPointerY);
        mPointerX = x;
        mPointerY = y;
    }

    // VSG only sets a title when it makes the window
#if defined(__unix__) && !defined(__ANDROID__)
    void setWindowTitle(vsg::Window& window, const std::string& title)
    {
        auto* const connection = std::any_cast<xcb_connection_t*>(window.traits()->systemConnection);
        xcb_change_property(connection, XCB_PROP_MODE_REPLACE,
            std::any_cast<xcb_window_t>(window.traits()->nativeWindow), XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8,
            static_cast<std::uint32_t>(title.size()), title.data());
        xcb_flush(connection);
    }
#else
    void setWindowTitle(vsg::Window& /*window*/, const std::string& /*title*/) {}
#endif
}
