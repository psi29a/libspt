// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "options.hpp"
#include "renderer.hpp" // IWYU pragma: keep
#include "viewer.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string_view>
#include <thread>
#include <vector>

namespace
{
    std::vector<SptViewer::RendererChoice> listRenderers()
    {
        std::vector<SptViewer::RendererChoice> renderers;
#ifdef SPTVIEWER_HAS_OSG
        renderers.push_back({ .mName = "osg", .mMake = SptViewer::makeOsgRenderer });
#endif
#ifdef SPTVIEWER_HAS_VSG
        renderers.push_back({ .mName = "vsg", .mMake = SptViewer::makeVsgRenderer });
#endif
        return renderers;
    }

    void runWindow(const SptViewer::Options& options)
    {
        using Clock = std::chrono::steady_clock;
        constexpr std::chrono::duration<double> longestStep(0.25);
        constexpr std::chrono::microseconds shortestFrame(1'000'000 / 120);
        SptViewer::Viewer viewer(options, listRenderers(), std::cerr);
        Clock::time_point last = Clock::now();
        std::chrono::duration<double> elapsed(0);
        while (viewer.update(elapsed.count()))
        {
            std::this_thread::sleep_until(last + shortestFrame);
            const Clock::time_point now = Clock::now();
            elapsed = std::min<std::chrono::duration<double>>(now - last, longestStep);
            last = now;
        }
    }

    int run(const std::vector<std::string_view>& arguments)
    {
        const SptViewer::Options options = SptViewer::parseOptions(arguments);
        if (options.mWantsHelp)
        {
            std::cout << SptViewer::getHelp();
            return EXIT_SUCCESS;
        }
        if (options.mPicture.has_value() || options.mMesh.has_value() || options.mNif.has_value())
            return SptViewer::runBatch(options, listRenderers(), std::cerr) == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
        runWindow(options);
        return EXIT_SUCCESS;
    }
}

int main(int argc, char** argv)
{
    try
    {
        return run({ argv + 1, argv + argc });
    }
    catch (const SptViewer::OptionError& error)
    {
        std::cerr << "sptviewer: " << error.what() << "\nsptviewer --help lists the options\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << "sptviewer: " << error.what() << '\n';
    }
    return EXIT_FAILURE;
}
