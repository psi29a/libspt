// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_VSG_WINDOWINPUT_HPP
#define SPTVIEWER_VSG_WINDOWINPUT_HPP

#include "renderer.hpp"

#include <vsg/app/Window.h>
#include <vsg/ui/UIEvent.h>

#include <cstdint>
#include <string>

namespace SptViewer
{
    class InputCollector
    {
    public:
        void add(const vsg::UIEvents& events);
        Input take();

    private:
        void dragTo(std::int32_t x, std::int32_t y);

        Input mInput;
        std::int32_t mPointerX = 0;
        std::int32_t mPointerY = 0;
    };

    void setWindowTitle(vsg::Window& window, const std::string& title);
}

#endif
