// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "options.hpp"

#include "orbitcamera.hpp"
#include "scene.hpp"
#include "steadywind.hpp"
#include "vectors.hpp"

#include <spt/game.hpp>
#include <spt/games/referencerotation.hpp>
#include <spt/games/shading.hpp>
#include <spt/growtree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

namespace SptViewer
{
    namespace
    {
        constexpr float sAnyNumber = std::numeric_limits<float>::max();

        class Value
        {
        public:
            Value(std::string_view option, std::string_view text)
                : mOption(option)
                , mText(text)
            {
            }

            std::string_view getText() const { return mText; }

            [[noreturn]] void refuse(std::string_view expected) const
            {
                throw OptionError(
                    std::string(mOption).append(" needs ").append(expected).append(", not ").append(mText));
            }

            template <class Number>
            Number getNumber(Number lowest, Number highest, std::string_view expected) const
            {
                const std::optional<Number> number = parse<Number>(mText);
                if (!number.has_value() || !(*number >= lowest && *number <= highest))
                    refuse(expected);
                return *number;
            }

            template <std::size_t Count>
            std::array<float, Count> getNumbers(
                char separator, float lowest, float highest, std::string_view expected) const
            {
                std::array<float, Count> numbers{};
                std::string_view rest = mText;
                for (std::size_t i = 0; i < Count; ++i)
                {
                    const std::size_t end = i + 1 < Count ? rest.find(separator) : rest.size();
                    if (end == std::string_view::npos)
                        refuse(expected);
                    const std::optional<float> number = parse<float>(rest.substr(0, end));
                    if (!number.has_value() || !(*number >= lowest && *number <= highest))
                        refuse(expected);
                    numbers.at(i) = *number;
                    rest.remove_prefix(end < rest.size() ? end + 1 : end);
                }
                return numbers;
            }

            Spt::Vector3 getColour() const
            {
                constexpr float brightest = 100;
                return toVector(getNumbers<3>(',', 0, brightest, "a colour such as 1,0.9,0.8"));
            }

            Spt::Vector3 getVector() const
            {
                return toVector(getNumbers<3>(',', -sAnyNumber, sAnyNumber, "three numbers such as 0,0,1"));
            }

            std::optional<float> getShareOrFile() const
            {
                if (mText == "file")
                    return std::nullopt;
                return getNumber(0.f, 1.f, "a number from 0 to 1, or file");
            }

        private:
            template <class Number>
            static std::optional<Number> parse(std::string_view text)
            {
                Number number{};
                const std::from_chars_result result = std::from_chars(text.data(), text.data() + text.size(), number);
                if (result.ec != std::errc() || result.ptr != text.data() + text.size())
                    return std::nullopt;
                return number;
            }

            static Spt::Vector3 toVector(const std::array<float, 3>& numbers)
            {
                return { .mX = numbers[0], .mY = numbers[1], .mZ = numbers[2] };
            }

            std::string_view mOption;
            std::string_view mText;
        };

        Spt::Fog& getFog(Options& options)
        {
            std::optional<Spt::Fog>& fog = options.mFrame.mLight.mFog;
            if (!fog.has_value())
                fog = { .mRange = { .mStart = 0, .mEnd = 0 }, .mPower = 1, .mColour = {} };
            return *fog;
        }

        std::int32_t parseSeed(const Value& value)
        {
            if (value.getText() == "file")
                return Spt::sFileSeed;
            constexpr std::string_view expected = "a whole number other than 0, or file";
            const std::int32_t seed = value.getNumber(
                std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max(), expected);
            if (seed == Spt::sPickSeed)
                value.refuse(expected);
            return seed;
        }

        Spt::ReferenceRotation parseRotation(const Value& value)
        {
            return Spt::makeReferenceRotation(value.getVector() * (std::numbers::pi_v<float> / 180));
        }

        Spt::Vector3 parseDirection(const Value& value)
        {
            const Spt::Vector3 direction = value.getVector();
            const float length = getLength(direction);
            if (!(length > 0 && std::isfinite(length)))
                value.refuse("a direction such as 0,0,1");
            return { .mX = direction.mX / length, .mY = direction.mY / length, .mZ = direction.mZ / length };
        }

        struct Option
        {
            std::string_view mName;
            void (*mApply)(Options&, const Value&);
        };

        constexpr std::array sOptions{
            Option{ .mName = "--renderer",
                .mApply = [](Options& options, const Value& value) { options.mRenderer = value.getText(); } },
            Option{ .mName = "--game",
                .mApply =
                    [](Options& options, const Value& value) {
                        if (value.getText() == "oblivion")
                            options.mTree.mGame = Spt::Game::Oblivion;
                        else if (value.getText() == "fallout3")
                            options.mTree.mGame = Spt::Game::Fallout3;
                        else
                            value.refuse("oblivion or fallout3");
                    } },
            Option{ .mName = "--seed",
                .mApply = [](Options& options, const Value& value) { options.mTree.mSeed = parseSeed(value); } },
            Option{ .mName = "--branch-dimming",
                .mApply
                = [](Options& options, const Value& value) { options.mTree.mBranchDimming = value.getShareOrFile(); } },
            Option{ .mName = "--leaf-dimming",
                .mApply
                = [](Options& options, const Value& value) { options.mTree.mLeafDimming = value.getShareOrFile(); } },
            Option{ .mName = "--corner-bend",
                .mApply =
                    [](Options& options, const Value& value) {
                        options.mFrame.mLeaves.mCornerBend = value.getNumber(0.f, sAnyNumber, "a number from 0");
                    } },
            Option{ .mName = "--rock-speed",
                .mApply =
                    [](Options& options, const Value& value) {
                        options.mFrame.mLeaves.mRockSpeed = value.getNumber(-1000.f, 1000.f, "a number up to 1000");
                    } },
            Option{ .mName = "--rustle-speed",
                .mApply =
                    [](Options& options, const Value& value) {
                        options.mFrame.mLeaves.mRustleSpeed = value.getNumber(-1000.f, 1000.f, "a number up to 1000");
                    } },
            Option{ .mName = "--billboard-size",
                .mApply =
                    [](Options& options, const Value& value) {
                        const std::array<float, 2> size
                            = value.getNumbers<2>('x', 0, 1e6f, "a width and height such as 900x1200");
                        options.mFrame.mBillboardSize = { .mX = size[0], .mY = size[1] };
                    } },
            Option{ .mName = "--canopy-radius",
                .mApply =
                    [](Options& options, const Value& value) {
                        options.mCanopyRadius = value.getNumber(std::numeric_limits<std::int32_t>::min(),
                            std::numeric_limits<std::int32_t>::max(), "a whole number");
                    } },
            Option{ .mName = "--ground",
                .mApply =
                    [](Options& options, const Value& value) {
                        if (value.getText() == "none")
                            options.mFrame.mGround = Ground::None;
                        else if (value.getText() == "plain")
                            options.mFrame.mGround = Ground::Plain;
                        else if (value.getText() == "shade")
                            options.mFrame.mGround = Ground::WithCanopyShadow;
                        else
                            value.refuse("none, plain or shade");
                    } },
            Option{ .mName = "--trunk-capsule",
                .mApply =
                    [](Options& options, const Value& value) {
                        if (value.getText() != "show" && value.getText() != "hide")
                            value.refuse("show or hide");
                        options.mFrame.mShowsTrunkCapsule = value.getText() == "show";
                    } },
            Option{ .mName = "--hour",
                .mApply =
                    [](Options& options, const Value& value) {
                        options.mFrame.mHourOfDay = value.getNumber(0.f, 24.f, "a number from 0 to 24");
                        options.mSunGoesByTheHour = true;
                    } },
            Option{ .mName = "--textures",
                .mApply = [](Options& options, const Value& value) { options.mTextures = value.getText(); } },
            Option{ .mName = "--leaf-texture",
                .mApply = [](Options& options, const Value& value) { options.mLeafIcon = value.getText(); } },
            Option{ .mName = "--lod",
                .mApply =
                    [](Options& options, const Value& value) {
                        if (value.getText() == "auto")
                            options.mFrame.mLod = LodByDistance{};
                        else
                            options.mFrame.mLod
                                = FixedLod{ .mLod = value.getNumber(0u, 100u, "auto or a whole number from 0") };
                    } },
            Option{ .mName = "--lod-level",
                .mApply =
                    [](Options& options, const Value& value) {
                        options.mFrame.mLod = LodLevel{ .mLevel = value.getNumber(0.f, 1.f, "a number from 0 to 1") };
                    } },
            Option{ .mName = "--wind",
                .mApply =
                    [](Options& options, const Value& value) {
                        options.mWindSpeed = value.getNumber(0.f, 10.f, "a number from 0 to 10");
                    } },
            Option{ .mName = "--time",
                .mApply =
                    [](Options& options, const Value& value) {
                        options.mSeconds
                            = value.getNumber(0.f, SteadyWind::sLongestTime, "a number of seconds up to 3600");
                    } },
            Option{ .mName = "--yaw",
                .mApply =
                    [](Options& options, const Value& value) {
                        options.mYaw = value.getNumber(-360.f, 360.f, "a number of degrees from -360 to 360");
                    } },
            Option{ .mName = "--pitch",
                .mApply =
                    [](Options& options, const Value& value) {
                        options.mPitch = value.getNumber(-90.f, 90.f, "a number of degrees from -90 to 90");
                    } },
            Option{ .mName = "--field-of-view",
                .mApply =
                    [](Options& options, const Value& value) {
                        options.mVerticalFieldOfView = value.getNumber(1.f, 170.f, "a number of degrees from 1 to 170");
                    } },
            Option{ .mName = "--distance",
                .mApply =
                    [](Options& options, const Value& value) {
                        options.mDistance
                            = value.getNumber(OrbitCamera::sClosest, OrbitCamera::sFurthest, "a number above 0");
                    } },
            Option{ .mName = "--target",
                .mApply = [](Options& options, const Value& value) { options.mTarget = value.getVector(); } },
            Option{ .mName = "--rotation",
                .mApply
                = [](Options& options, const Value& value) { options.mFrame.mRotation = parseRotation(value); } },
            Option{ .mName = "--sun-direction",
                .mApply = [](Options& options,
                              const Value& value) { options.mFrame.mLight.mUnitVectorToSun = parseDirection(value); } },
            Option{ .mName = "--sun-colour",
                .mApply
                = [](Options& options, const Value& value) { options.mFrame.mLight.mSunColour = value.getColour(); } },
            Option{ .mName = "--sunrise-colour",
                .mApply = [](Options& options, const Value& value) { options.mSunriseColour = value.getColour(); } },
            Option{ .mName = "--sunset-colour",
                .mApply = [](Options& options, const Value& value) { options.mSunsetColour = value.getColour(); } },
            Option{ .mName = "--night-colour",
                .mApply = [](Options& options, const Value& value) { options.mNightColour = value.getColour(); } },
            Option{ .mName = "--ambient-colour",
                .mApply = [](Options& options,
                              const Value& value) { options.mFrame.mLight.mAmbientColour = value.getColour(); } },
            Option{ .mName = "--background",
                .mApply
                = [](Options& options, const Value& value) { options.mFrame.mLight.mBackground = value.getColour(); } },
            Option{ .mName = "--fog",
                .mApply =
                    [](Options& options, const Value& value) {
                        constexpr std::string_view expected = "a start and a larger end such as 500,4000";
                        const std::array<float, 2> range = value.getNumbers<2>(',', -1e9f, 1e9f, expected);
                        if (!(range[0] < range[1]))
                            value.refuse(expected);
                        getFog(options).mRange = { .mStart = range[0], .mEnd = range[1] };
                    } },
            Option{ .mName = "--fog-colour",
                .mApply = [](Options& options, const Value& value) { getFog(options).mColour = value.getColour(); } },
            Option{ .mName = "--fog-power",
                .mApply =
                    [](Options& options, const Value& value) {
                        getFog(options).mPower = value.getNumber(1e-3f, 1000.f, "a number above 0");
                    } },
            Option{ .mName = "--size",
                .mApply =
                    [](Options& options, const Value& value) {
                        const std::array<float, 2> size
                            = value.getNumbers<2>('x', 1, 8192, "a width and height such as 1280x720");
                        options.mWidth = static_cast<std::uint32_t>(size[0]);
                        options.mHeight = static_cast<std::uint32_t>(size[1]);
                    } },
            Option{ .mName = "--picture",
                .mApply = [](Options& options, const Value& value) { options.mPicture = value.getText(); } },
            Option{ .mName = "--mesh",
                .mApply = [](Options& options, const Value& value) { options.mMesh = value.getText(); } },
            Option{ .mName = "--nif",
                .mApply = [](Options& options, const Value& value) { options.mNif = value.getText(); } },
            Option{ .mName = "--nif-leaves",
                .mApply =
                    [](Options& options, const Value& value) {
                        if (value.getText() != "fixed" && value.getText() != "turning")
                            value.refuse("fixed or turning");
                        options.mNifLeaves = value.getText() == "fixed" ? NifLeaves::Fixed : NifLeaves::Turning;
                    } },
        };
    }

    Options parseOptions(std::span<const std::string_view> arguments)
    {
        Options options;
        bool hasSunDirection = false;
        for (std::size_t i = 0; i < arguments.size(); ++i)
        {
            const std::string_view argument = arguments[i];
            if (argument == "--help" || argument == "-h")
            {
                options.mWantsHelp = true;
                return options;
            }
            if (!argument.starts_with("--"))
            {
                if (!options.mInput.empty())
                    throw OptionError("give one file or one folder, not also " + std::string(argument));
                options.mInput = argument;
                continue;
            }
            const std::span known(sOptions);
            const auto option = std::ranges::find(known, argument, &Option::mName);
            if (option == known.end())
                throw OptionError("there is no option " + std::string(argument));
            ++i;
            if (i == arguments.size() || arguments[i].empty())
                throw OptionError(std::string(argument) + " needs a value");
            option->mApply(options, Value(argument, arguments[i]));
            hasSunDirection = hasSunDirection || argument == "--sun-direction";
        }
        if (options.mInput.empty())
            throw OptionError("give a .spt, .dtl or .btt file, or a folder with them");
        if (const std::optional<Spt::Fog>& fog = options.mFrame.mLight.mFog;
            fog.has_value() && fog->mRange.mStart >= fog->mRange.mEnd)
            throw OptionError("--fog-colour and --fog-power need --fog too");
        if (hasSunDirection)
            options.mSunGoesByTheHour = false;
        return options;
    }

    std::string_view getHelp()
    {
        return R"(sptviewer [options] <.spt, .dtl or .btt file, or folder with them>

Without --picture, --mesh and --nif it opens a window. A .dtl file is a block of Fallout 3's distant
trees and needs its TreeTypes.lst next to it. A .btt file is the same for Skyrim and needs its
worldspace's .lst. The options under Tree, --lod, --lod-level, --wind, --rotation, --ground and
--trunk-capsule do nothing to either, except --textures, and --hour nothing to Skyrim's.

Tree:
  --game oblivion|fallout3    whose rules to grow and move the tree by (oblivion)
  --seed N|file               the tree's seed (file)
  --branch-dimming N|file     from the tree record, 0 to 1 (0.5)
  --leaf-dimming N|file       from the tree record, 0 to 1 (0.7)
  --corner-bend N             from the tree record (0)
  --rock-speed N              from the tree record (1)
  --rustle-speed N            from the tree record (1)
  --billboard-size WxH        the tree record's BNAM (the grown tree's own size)
  --canopy-radius N           the tree record's CNAM, sixth value (0, which the games replace by 300)
  --textures FOLDER           a folder that has the game's Textures folder in it
  --leaf-texture NAME         the tree record's ICON, a file in Textures\Trees\Leaves

View:
  --renderer osg|vsg          the first one built in
  --lod auto|N                by distance, or always number N, 0 being the most detailed (auto)
  --lod-level N               the games' LOD level, from 1 (near) to 0 (far)
  --wind N                    the weather's wind speed (0.2)
  --time SECONDS              how long the wind has blown (0)
  --rotation X,Y,Z            the angles, in degrees, of the reference that places the tree (0,0,0)
  --ground none|plain|shade   flat land under the tree, plain or with the games' canopy shadow (none)
  --trunk-capsule hide|show   the shape that stops the player, for trees that get one (hide)
  --hour N                    the hour of the day at the start, 0 to 24, which the shadow sways by (12).
                              With it the sun is where the game has it at that hour, and has four
                              colours: --sun-colour is the day's
  --yaw DEGREES --pitch DEGREES --field-of-view DEGREES   (30, 10, 45)
  --distance N --target X,Y,Z what the camera orbits; both fit the tree by themselves
  --size WIDTHxHEIGHT         (1280x720)
  --sun-direction X,Y,Z       toward the sun, at any hour
  --sun-colour R,G,B --ambient-colour R,G,B --background R,G,B
  --sunrise-colour R,G,B --sunset-colour R,G,B --night-colour R,G,B   (with --hour)
  --fog START,END --fog-colour R,G,B --fog-power N

Output, without a window:
  --picture PATH              a PNG file, or a folder when the input is one
  --mesh PATH                 the grown mesh as text, or a folder when the input is one
  --nif PATH                  what the camera sees of the tree, at rest, as a mesh for Oblivion,
                              or a folder when the input is one
  --nif-leaves fixed|turning  as the camera sees them, or turning to the game's camera (fixed)

Keys:
  left, right    previous and next tree        up, down       next and previous seed
  f              the file's own seed           g              Oblivion or Fallout 3 rules
  page up, down  more and less detail          l              detail by distance
  + and -        more and less wind            p              pause the wind
  r              next renderer                 c              fit the camera to the tree
  s              save a picture                m              save the mesh
  h              ground: none, plain, shade    k              show or hide the trunk's capsule
  n              save a NIF
  mouse          drag to turn, wheel to zoom   q, escape      quit
)";
    }
}
