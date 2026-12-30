// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "shaders.hpp"

#include <renderer.hpp>

#include <spt/games/shading.hpp>
#include <spt/treefile.hpp>

#include <GL/gl.h>
#include <osg/Array>
#include <osg/BlendFunc>
#include <osg/Camera>
#include <osg/CullSettings>
#include <osg/Depth>
#include <osg/GLExtensions>
#include <osg/Geometry>
#include <osg/GraphicsContext>
#include <osg/Group>
#include <osg/Image>
#include <osg/Math>
#include <osg/Matrixf>
#include <osg/Object>
#include <osg/PrimitiveSet>
#include <osg/Program>
#include <osg/RenderInfo>
#include <osg/Shader>
#include <osg/State>
#include <osg/StateAttribute>
#include <osg/StateSet>
#include <osg/Texture2D>
#include <osg/Texture>
#include <osg/Uniform>
#include <osg/Vec2f>
#include <osg/Vec3f>
#include <osg/Vec4f>
#include <osg/View>
#include <osg/Viewport>
#include <osg/ref_ptr>
#include <osgGA/EventQueue>
#include <osgGA/GUIEventAdapter>
#include <osgViewer/GraphicsWindow>
#include <osgViewer/Viewer>
#include <osgViewer/ViewerBase>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

USE_GRAPHICSWINDOW()

namespace SptViewer
{
    namespace
    {
        constexpr int sColourUnit = 0;
        constexpr int sNormalUnit = 1;
        constexpr int sCanopyPatternUnit = 2;
        constexpr int sCanopyMaskUnit = 3;

        enum Attribute : std::uint8_t
        {
            Position,
            TextureCoordinates,
            Normal,
            Tangent,
            Binormal,
            Shade,
            Canopy,
            Light = Normal,
            FogAmount = Tangent,
        };

        osg::Vec3f toOsg(const Spt::Vector3& vector)
        {
            return { vector.mX, vector.mY, vector.mZ };
        }

        osg::ref_ptr<osg::Texture2D> makeTexture(const Texture& levels)
        {
            constexpr std::size_t bytesPerPixel = 4;
            if (levels.empty())
                throw std::runtime_error("A texture has no levels");

            std::vector<std::uint8_t> pixels;
            osg::Image::MipmapDataType offsets;
            std::uint32_t width = levels.front().mWidth;
            std::uint32_t height = levels.front().mHeight;
            for (const Image& level : levels)
            {
                if (level.mWidth == 0 || level.mHeight == 0 || level.mWidth != width || level.mHeight != height
                    || level.mPixels.size() != std::size_t{ width } * height * bytesPerPixel)
                    throw std::runtime_error("A texture level has the wrong size");
                if (!pixels.empty())
                    offsets.push_back(static_cast<unsigned int>(pixels.size()));
                pixels.insert(pixels.end(), level.mPixels.begin(), level.mPixels.end());
                width = std::max(width / 2, 1U);
                height = std::max(height / 2, 1U);
            }

            auto* const imageData = new unsigned char[pixels.size()];
            std::ranges::copy(pixels, imageData);
            const osg::ref_ptr<osg::Image> image = new osg::Image;
            image->setImage(static_cast<int>(levels.front().mWidth), static_cast<int>(levels.front().mHeight), 1,
                GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, imageData, osg::Image::USE_NEW_DELETE);
            if (!offsets.empty())
                image->setMipmapLevels(offsets);

            osg::ref_ptr<osg::Texture2D> texture = new osg::Texture2D(image);
            texture->setWrap(osg::Texture::WRAP_S, osg::Texture::REPEAT);
            texture->setWrap(osg::Texture::WRAP_T, osg::Texture::REPEAT);
            texture->setFilter(
                osg::Texture::MIN_FILTER, offsets.empty() ? osg::Texture::LINEAR : osg::Texture::LINEAR_MIPMAP_LINEAR);
            texture->setFilter(osg::Texture::MAG_FILTER, osg::Texture::LINEAR);
            texture->setMaxAnisotropy(1);
            texture->setResizeNonPowerOfTwoHint(false);
            texture->setUseHardwareMipMapGeneration(false);
            texture->setUnRefImageDataAfterApply(true);
            return texture;
        }

        Texture makeSinglePixel(std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t alpha)
        {
            return { Image{ .mWidth = 1, .mHeight = 1, .mPixels = { red, green, blue, alpha } } };
        }

        class TextureUploads
        {
        public:
            TextureUploads()
                : mWhite(std::make_shared<Texture>(makeSinglePixel(255, 255, 255, 255)))
                , mFlat(std::make_shared<Texture>(makeSinglePixel(128, 128, 255, 0))) // Spt::sFlatNormalMap
            {
            }

            osg::Texture2D* getColour(const Material& material)
            {
                return get(material.mColour ? material.mColour : mWhite);
            }
            osg::Texture2D* getNormal(const Material& material)
            {
                return get(material.mNormal ? material.mNormal : mFlat);
            }
            osg::Texture2D* getCanopyPattern(const Material& material)
            {
                return get(material.mCanopyPattern ? material.mCanopyPattern : mWhite);
            }
            osg::Texture2D* getCanopyMask(const Material& material)
            {
                return get(material.mCanopyMask ? material.mCanopyMask : mWhite);
            }

        private:
            osg::Texture2D* get(const std::shared_ptr<const Texture>& texture)
            {
                osg::ref_ptr<osg::Texture2D>& uploaded = mUploaded[texture];
                if (!uploaded.valid())
                    uploaded = makeTexture(*texture);
                return uploaded.get();
            }

            std::shared_ptr<const Texture> mWhite;
            std::shared_ptr<const Texture> mFlat;
            std::map<std::shared_ptr<const Texture>, osg::ref_ptr<osg::Texture2D>> mUploaded;
        };

        osg::ref_ptr<osg::Program> makeProgram(const char* vertexShader, const char* fragmentShader)
        {
            osg::ref_ptr<osg::Program> program = new osg::Program;
            program->addShader(new osg::Shader(osg::Shader::VERTEX, vertexShader));
            program->addShader(new osg::Shader(osg::Shader::FRAGMENT, fragmentShader));
            program->addBindAttribLocation("position", Position);
            program->addBindAttribLocation("textureCoordinates", TextureCoordinates);
            return program;
        }

        osg::ref_ptr<osg::Program> makePerPixelProgram()
        {
            osg::ref_ptr<osg::Program> program = makeProgram(sPerPixelVertexShader, sPerPixelFragmentShader);
            program->addBindAttribLocation("normal", Normal);
            program->addBindAttribLocation("tangent", Tangent);
            program->addBindAttribLocation("binormal", Binormal);
            program->addBindAttribLocation("shade", Shade);
            program->addBindAttribLocation("canopyCoordinates", Canopy);
            return program;
        }

        osg::ref_ptr<osg::Program> makePerVertexProgram()
        {
            osg::ref_ptr<osg::Program> program = makeProgram(sPerVertexVertexShader, sPerVertexFragmentShader);
            program->addBindAttribLocation("light", Light);
            program->addBindAttribLocation("fogAmount", FogAmount);
            return program;
        }

        template <class Array, class GetValue>
        void copyInto(Array& array, const std::vector<Vertex>& vertices, const GetValue& getValue)
        {
            std::ranges::transform(vertices, array.begin(), getValue);
            array.dirty();
        }

        // The arrays of one part. Only what its shading reads is kept and sent
        class PartArrays
        {
        public:
            PartArrays(const Part& part, osg::Geometry& geometry)
                : mShading(part.mMaterial.mShading)
                , mPositions(add<osg::Vec3Array>(geometry, Position, part.mVertexCount))
                , mTextureCoordinates(add<osg::Vec2Array>(geometry, TextureCoordinates, part.mVertexCount))
            {
                if (mShading == Shading::PerPixel)
                {
                    mNormals = add<osg::Vec3Array>(geometry, Normal, part.mVertexCount);
                    mTangents = add<osg::Vec3Array>(geometry, Tangent, part.mVertexCount);
                    mBinormals = add<osg::Vec3Array>(geometry, Binormal, part.mVertexCount);
                    mShades = add<osg::FloatArray>(geometry, Shade, part.mVertexCount);
                    mCanopies = add<osg::Vec4Array>(geometry, Canopy, part.mVertexCount);
                }
                else
                {
                    mLights = add<osg::Vec3Array>(geometry, Light, part.mVertexCount);
                    mFogAmounts = add<osg::FloatArray>(geometry, FogAmount, part.mVertexCount);
                }
            }

            void update(const std::vector<Vertex>& vertices)
            {
                if (vertices.size() != mPositions->size())
                    throw std::runtime_error("A part doesn't have as many vertices as in the model");

                copyInto(*mPositions, vertices, [](const Vertex& vertex) { return toOsg(vertex.mPosition); });
                copyInto(*mTextureCoordinates, vertices, [](const Vertex& vertex) {
                    return osg::Vec2f(vertex.mTextureCoordinates.mX, vertex.mTextureCoordinates.mY);
                });
                if (mShading == Shading::PerPixel)
                {
                    copyInto(*mNormals, vertices, [](const Vertex& vertex) { return toOsg(vertex.mNormal); });
                    copyInto(*mTangents, vertices, [](const Vertex& vertex) { return toOsg(vertex.mTangent); });
                    copyInto(*mBinormals, vertices, [](const Vertex& vertex) { return toOsg(vertex.mBinormal); });
                    copyInto(*mShades, vertices, [](const Vertex& vertex) { return vertex.mShade; });
                    copyInto(*mCanopies, vertices, [](const Vertex& vertex) {
                        const auto& [pattern, mask] = vertex.mCanopy;
                        return osg::Vec4f(pattern.mX, pattern.mY, mask.mX, mask.mY);
                    });
                }
                else
                {
                    copyInto(*mLights, vertices, [](const Vertex& vertex) { return toOsg(vertex.mLight); });
                    copyInto(*mFogAmounts, vertices, [](const Vertex& vertex) { return vertex.mFogAmount; });
                }
            }

        private:
            template <class Array>
            static osg::ref_ptr<Array> add(osg::Geometry& geometry, Attribute attribute, std::size_t vertexCount)
            {
                osg::ref_ptr<Array> array = new Array(static_cast<unsigned int>(vertexCount));
                geometry.setVertexAttribArray(attribute, array, osg::Array::BIND_PER_VERTEX);
                return array;
            }

            Shading mShading;
            osg::ref_ptr<osg::Vec3Array> mPositions;
            osg::ref_ptr<osg::Vec2Array> mTextureCoordinates;
            osg::ref_ptr<osg::Vec3Array> mNormals;
            osg::ref_ptr<osg::Vec3Array> mTangents;
            osg::ref_ptr<osg::Vec3Array> mBinormals;
            osg::ref_ptr<osg::FloatArray> mShades;
            osg::ref_ptr<osg::Vec4Array> mCanopies;
            osg::ref_ptr<osg::Vec3Array> mLights;
            osg::ref_ptr<osg::FloatArray> mFogAmounts;
        };

        struct DrawablePart
        {
            osg::ref_ptr<osg::Geometry> mGeometry;
            PartArrays mArrays;
        };

        DrawablePart makePart(const Part& part, TextureUploads& textures, osg::Program* program)
        {
            if (std::ranges::any_of(part.mTriangles, [&](std::uint32_t vertex) { return vertex >= part.mVertexCount; }))
                throw std::runtime_error("A triangle uses a vertex that its part doesn't have");

            const osg::ref_ptr<osg::Geometry> geometry = new osg::Geometry;
            geometry->setDataVariance(osg::Object::DYNAMIC);
            geometry->setCullingActive(false);
            geometry->setUseDisplayList(false);
            geometry->setUseVertexBufferObjects(true);
            geometry->addPrimitiveSet(
                new osg::DrawElementsUInt(GL_TRIANGLES, part.mTriangles.begin(), part.mTriangles.end()));

            osg::StateSet& state = *geometry->getOrCreateStateSet();
            state.setAttributeAndModes(program);
            state.setTextureAttribute(sColourUnit, textures.getColour(part.mMaterial));
            if (part.mMaterial.mShading == Shading::PerPixel)
            {
                state.setTextureAttribute(sNormalUnit, textures.getNormal(part.mMaterial));
                state.setTextureAttribute(sCanopyPatternUnit, textures.getCanopyPattern(part.mMaterial));
                state.setTextureAttribute(sCanopyMaskUnit, textures.getCanopyMask(part.mMaterial));
            }
            else
                state.setAttributeAndModes(
                    new osg::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA));
            return { .mGeometry = geometry, .mArrays = PartArrays(part, *geometry) };
        }

        template <class Value>
        void setUniform(osg::StateSet& state, const char* name, osg::Uniform::Type type, const Value& value)
        {
            state.getOrCreateUniform(name, type)->set(value);
        }

        osg::ref_ptr<osg::StateSet> makeSceneState()
        {
            osg::ref_ptr<osg::StateSet> state = new osg::StateSet;
            state->setRenderBinDetails(0, "TraversalOrderBin"); // at the same depth, the first part wins
            state->setAttributeAndModes(new osg::Depth(osg::Depth::LESS, 0, 1, true));
            for (const int mode : { GL_CULL_FACE, GL_BLEND, GL_ALPHA_TEST, GL_LIGHTING, GL_DITHER, GL_MULTISAMPLE })
                state->setMode(static_cast<GLenum>(mode), osg::StateAttribute::OFF);
            setUniform(*state, "colourTexture", osg::Uniform::SAMPLER_2D, sColourUnit);
            setUniform(*state, "normalTexture", osg::Uniform::SAMPLER_2D, sNormalUnit);
            setUniform(*state, "canopyPattern", osg::Uniform::SAMPLER_2D, sCanopyPatternUnit);
            setUniform(*state, "canopyMask", osg::Uniform::SAMPLER_2D, sCanopyMaskUnit);
            return state;
        }

        void setLighting(osg::StateSet& state, const Lighting& lighting, const Spt::Vector3& camera)
        {
            setUniform(state, "cameraPosition", osg::Uniform::FLOAT_VEC3, toOsg(camera));
            setUniform(state, "ambientColour", osg::Uniform::FLOAT_VEC3, toOsg(lighting.mAmbientColour));
            setUniform(state, "unitVectorToSun", osg::Uniform::FLOAT_VEC3, toOsg(lighting.mUnitVectorToSun));
            setUniform(state, "sunColour", osg::Uniform::FLOAT_VEC3, toOsg(lighting.mSunColour));
            setUniform(state, "hasHighlights", osg::Uniform::BOOL, lighting.mHasHighlights);
            setUniform(state, "gloss", osg::Uniform::FLOAT, lighting.mGloss);
            setUniform(state, "sunHighlightFactor", osg::Uniform::FLOAT, lighting.mSunHighlightFactor);
            setUniform(state, "hasCanopyShadow", osg::Uniform::BOOL, lighting.mHasCanopyShadow);

            const Spt::Fog fog = lighting.mFog.value_or(Spt::Fog{});
            setUniform(state, "hasFog", osg::Uniform::BOOL, lighting.mFog.has_value());
            setUniform(state, "fogColour", osg::Uniform::FLOAT_VEC3, toOsg(fog.mColour));
            setUniform(state, "fogRange", osg::Uniform::FLOAT_VEC2, osg::Vec2f(fog.mRange.mStart, fog.mRange.mEnd));
            setUniform(state, "fogPower", osg::Uniform::FLOAT, fog.mPower);
        }

        osg::ref_ptr<osg::GraphicsContext> makeContext(const Surface& surface)
        {
            constexpr auto largestSide = static_cast<std::uint32_t>(std::numeric_limits<int>::max());
            if (surface.mWidth == 0 || surface.mHeight == 0 || surface.mWidth > largestSide
                || surface.mHeight > largestSide)
                throw std::runtime_error("The picture's size can't be drawn");

            const char* const display = std::getenv("DISPLAY");
            if (display == nullptr || *display == '\0')
                throw NoGraphics("There is no X11 display");

            const osg::ref_ptr<osg::GraphicsContext::Traits> traits = new osg::GraphicsContext::Traits;
            traits->setScreenIdentifier(display);
            traits->setUndefinedScreenDetailsToDefaultScreen();
            constexpr int windowOffset = 50;
            traits->x = windowOffset;
            traits->y = windowOffset;
            traits->width = static_cast<int>(surface.mWidth);
            traits->height = static_cast<int>(surface.mHeight);
            constexpr unsigned int colourBits = 8;
            constexpr unsigned int depthBits = 24;
            traits->red = colourBits;
            traits->green = colourBits;
            traits->blue = colourBits;
            traits->alpha = colourBits;
            traits->depth = depthBits;
            traits->doubleBuffer = true;
            traits->vsync = surface.mIsWindow;
            traits->windowDecoration = surface.mIsWindow;
            traits->pbuffer = !surface.mIsWindow;
            traits->windowName = surface.mTitle;

            osg::ref_ptr<osg::GraphicsContext> context = osg::GraphicsContext::createGraphicsContext(traits);
            if (!context.valid() || !context->valid())
                throw NoGraphics("OpenGL can't be used on this display");
            // osgViewer halves what it asks for when the display doesn't have it
            if (traits->red < colourBits || traits->depth < depthBits)
                throw NoGraphics("The display has no 8-bit colours with a 24-bit depth buffer");
            if (!surface.mIsWindow
                && (std::cmp_not_equal(traits->width, surface.mWidth)
                    || std::cmp_not_equal(traits->height, surface.mHeight)))
                throw std::runtime_error("The picture is too large for this graphics card");
            return context;
        }

        class PixelReader : public osg::Camera::DrawCallback
        {
        public:
            void operator()(osg::RenderInfo& renderInfo) const override
            {
                const osg::Viewport& viewport = *renderInfo.getCurrentCamera()->getViewport();
                const osg::ref_ptr<osg::Image> pixels = new osg::Image;
                pixels->readPixels(0, 0, static_cast<int>(viewport.width()), static_cast<int>(viewport.height()),
                    GL_RGBA, GL_UNSIGNED_BYTE);
                mPixels = pixels;
            }

            Image takeImage() const
            {
                if (!mPixels.valid())
                    throw std::runtime_error("The picture couldn't be read");
                Image image{ .mWidth = static_cast<std::uint32_t>(mPixels->s()),
                    .mHeight = static_cast<std::uint32_t>(mPixels->t()),
                    .mPixels = {} };
                image.mPixels.reserve(mPixels->getTotalSizeInBytes());
                for (auto row = static_cast<unsigned int>(mPixels->t()); row-- > 0;)
                {
                    const unsigned char* const pixels = mPixels->data(0, row);
                    image.mPixels.insert(image.mPixels.end(), pixels, pixels + mPixels->getRowSizeInBytes());
                }
                return image;
            }

        private:
            mutable osg::ref_ptr<osg::Image> mPixels;
        };

        std::optional<KeyPress> toKeyPress(int key)
        {
            switch (key)
            {
                case osgGA::GUIEventAdapter::KEY_Left:
                    return KeyPress{ .mKey = Key::Left };
                case osgGA::GUIEventAdapter::KEY_Right:
                    return KeyPress{ .mKey = Key::Right };
                case osgGA::GUIEventAdapter::KEY_Up:
                    return KeyPress{ .mKey = Key::Up };
                case osgGA::GUIEventAdapter::KEY_Down:
                    return KeyPress{ .mKey = Key::Down };
                case osgGA::GUIEventAdapter::KEY_Page_Up:
                    return KeyPress{ .mKey = Key::PageUp };
                case osgGA::GUIEventAdapter::KEY_Page_Down:
                    return KeyPress{ .mKey = Key::PageDown };
                case osgGA::GUIEventAdapter::KEY_Escape:
                    return KeyPress{ .mKey = Key::Escape };
                default:
                    break;
            }
            if (key <= ' ' || key > '~')
                return std::nullopt;
            const char typed = static_cast<char>(key);
            const bool isCapital = typed >= 'A' && typed <= 'Z';
            return KeyPress{ .mKey = Key::Letter, .mLetter = isCapital ? static_cast<char>(typed - 'A' + 'a') : typed };
        }

        class OsgRenderer : public Renderer
        {
        public:
            explicit OsgRenderer(const Surface& surface)
                : mContext(makeContext(surface))
                , mWindow(dynamic_cast<osgViewer::GraphicsWindow*>(mContext.get()))
                , mPerPixelProgram(makePerPixelProgram())
                , mPerVertexProgram(makePerVertexProgram())
                , mScene(new osg::Group)
                , mViewer(new osgViewer::Viewer)
            {
                mScene->setStateSet(makeSceneState());

                mViewer->setThreadingModel(osgViewer::ViewerBase::SingleThreaded);
                mViewer->setLightingMode(osg::View::NO_LIGHT);
                osg::Camera& camera = *mViewer->getCamera();
                camera.setGraphicsContext(mContext);
                camera.setViewport(0, 0, static_cast<int>(surface.mWidth), static_cast<int>(surface.mHeight));
                camera.setComputeNearFarMode(osg::CullSettings::DO_NOT_COMPUTE_NEAR_FAR);
                camera.setCullingMode(osg::CullSettings::NO_CULLING);
                camera.setClearColor(osg::Vec4f(0, 0, 0, 1));
                mViewer->setSceneData(mScene);
                mViewer->realize();
                compilePrograms();
            }

            OsgRenderer(const OsgRenderer&) = delete;
            OsgRenderer& operator=(const OsgRenderer&) = delete;

            // Closing the context only frees what the scene uses at that moment
            ~OsgRenderer() override
            {
                mPerPixelProgram->releaseGLObjects(mContext->getState());
                mPerVertexProgram->releaseGLObjects(mContext->getState());
            }

            void setModel(const Model& model) override
            {
                TextureUploads textures;
                std::vector<DrawablePart> parts;
                parts.reserve(model.mParts.size());
                for (const Part& part : model.mParts)
                    parts.push_back(makePart(part, textures,
                        part.mMaterial.mShading == Shading::PerPixel ? mPerPixelProgram.get()
                                                                     : mPerVertexProgram.get()));

                mParts = std::move(parts);
                mScene->removeChildren(0, mScene->getNumChildren());
                for (const DrawablePart& part : mParts)
                {
                    part.mGeometry->setNodeMask(0); // until the first frame brings its vertices
                    mScene->addChild(part.mGeometry);
                }
            }

            void draw(const Frame& frame) override
            {
                if (frame.mParts.size() != mParts.size())
                    throw std::runtime_error("A frame doesn't have as many parts as the model");
                for (std::size_t i = 0; i < mParts.size(); ++i)
                {
                    const DrawnPart& drawn = frame.mParts[i];
                    osg::Geometry& geometry = *mParts[i].mGeometry;
                    geometry.setNodeMask(drawn.mIsVisible ? ~0U : 0U);
                    if (!drawn.mIsVisible)
                        continue;
                    mParts[i].mArrays.update(drawn.mVertices);
                    osg::StateSet& state = *geometry.getStateSet();
                    setUniform(state, "alphaTest", osg::Uniform::FLOAT, drawn.mAlphaTest);
                    setUniform(state, "opacity", osg::Uniform::FLOAT, drawn.mOpacity);
                    setUniform(state, "mipmapBias", osg::Uniform::FLOAT, drawn.mMipmapBias);
                }
                setLighting(*mScene->getStateSet(), frame.mLighting, frame.mCamera.mPosition);
                setCamera(frame);
                render();
            }

            Image capture() override
            {
                const osg::ref_ptr<PixelReader> reader = new PixelReader;
                mViewer->getCamera()->setFinalDrawCallback(reader);
                render();
                mViewer->getCamera()->setFinalDrawCallback(nullptr);
                return reader->takeImage();
            }

            float getAspectRatio() const override
            {
                const osg::GraphicsContext::Traits& size = *mContext->getTraits();
                return static_cast<float>(std::max(size.width, 1)) / static_cast<float>(std::max(size.height, 1));
            }

            Input takeInput() override
            {
                Input input;
                if (mWindow == nullptr)
                    return input;
                mWindow->checkEvents();
                osgGA::EventQueue::Events events;
                mWindow->getEventQueue()->takeEvents(events);
                for (const auto& event : events)
                    if (const osgGA::GUIEventAdapter* const adapter = event->asGUIEventAdapter())
                        addTo(input, *adapter);
                return input;
            }

            void setTitle(const std::string& title) override
            {
                if (mWindow != nullptr)
                    mWindow->setWindowName(title);
            }

        private:
            void compilePrograms()
            {
                if (!mContext->isRealized() || !mContext->makeCurrent())
                    throw NoGraphics("OpenGL can't draw on this display");
                osg::State& state = *mContext->getState();
                constexpr float oldestShaderLanguage = 1.2F;
                const auto* const extensions = state.get<osg::GLExtensions>();
                if (!extensions->isGlslSupported || extensions->glslLanguageVersion < oldestShaderLanguage)
                    throw NoGraphics("OpenGL is too old on this computer");
                for (const osg::ref_ptr<osg::Program>& program : { mPerPixelProgram, mPerVertexProgram })
                {
                    program->compileGLObjects(state);
                    if (!program->getPCP(state)->isLinked())
                        throw std::runtime_error("OpenGL doesn't accept the viewer's shaders");
                }
                mContext->releaseContext();
            }

            void setCamera(const Frame& frame)
            {
                const osg::GraphicsContext::Traits& size = *mContext->getTraits();
                const int width = std::max(size.width, 1);
                const int height = std::max(size.height, 1);
                osg::Camera& camera = *mViewer->getCamera();
                camera.setViewport(0, 0, width, height);
                camera.setClearColor(osg::Vec4f(toOsg(frame.mBackground), 1));
                camera.setViewMatrix(osg::Matrixf(frame.mCamera.mWorldToEye.data()));
                camera.setProjectionMatrixAsPerspective(
                    osg::RadiansToDegrees(double{ frame.mCamera.mVerticalFieldOfView }),
                    double{ frame.mCamera.mAspectRatio }, frame.mCamera.mNear, frame.mCamera.mFar);
            }

            // Without osgViewer's event traversal, which closes the window by itself
            void render()
            {
                mViewer->advance();
                mViewer->updateTraversal();
                mViewer->renderingTraversals();
            }

            void addTo(Input& input, const osgGA::GUIEventAdapter& event)
            {
                const osg::Vec2f mouse(event.getX(), event.getY());
                switch (event.getEventType())
                {
                    case osgGA::GUIEventAdapter::KEYDOWN:
                        if (const std::optional<KeyPress> press = toKeyPress(event.getKey()))
                            input.mKeys.push_back(*press);
                        break;
                    case osgGA::GUIEventAdapter::PUSH:
                    case osgGA::GUIEventAdapter::DOUBLECLICK:
                    case osgGA::GUIEventAdapter::RELEASE:
                        mMouse = mouse;
                        break;
                    case osgGA::GUIEventAdapter::DRAG:
                        if ((event.getButtonMask() & osgGA::GUIEventAdapter::LEFT_MOUSE_BUTTON) != 0)
                        {
                            input.mDragged.mX += mouse.x() - mMouse.x();
                            input.mDragged.mY += mouse.y() - mMouse.y();
                        }
                        mMouse = mouse;
                        break;
                    case osgGA::GUIEventAdapter::SCROLL:
                        if (event.getScrollingMotion() == osgGA::GUIEventAdapter::SCROLL_UP)
                            input.mScrolled += 1;
                        else if (event.getScrollingMotion() == osgGA::GUIEventAdapter::SCROLL_DOWN)
                            input.mScrolled -= 1;
                        break;
                    case osgGA::GUIEventAdapter::CLOSE_WINDOW:
                    case osgGA::GUIEventAdapter::QUIT_APPLICATION:
                        input.mWantsToClose = true;
                        break;
                    default:
                        break;
                }
            }

            osg::ref_ptr<osg::GraphicsContext> mContext;
            osgViewer::GraphicsWindow* mWindow;
            osg::ref_ptr<osg::Program> mPerPixelProgram;
            osg::ref_ptr<osg::Program> mPerVertexProgram;
            osg::ref_ptr<osg::Group> mScene;
            std::vector<DrawablePart> mParts;
            osg::Vec2f mMouse;
            osg::ref_ptr<osgViewer::Viewer> mViewer; // the last member: it closes the context before the rest goes
        };
    }

    std::unique_ptr<Renderer> makeOsgRenderer(const Surface& surface)
    {
        return std::make_unique<OsgRenderer>(surface);
    }
}
