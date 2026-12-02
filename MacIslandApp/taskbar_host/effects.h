#pragma once

// Direct2D 效果以 Windows.Graphics.Effects 接口的形式交给 XAML 合成器。
// 结构参考 TranslucentTB 的 ExplorerTAP（GPL-3.0）中的 GaussianBlurEffect /
// FloodEffect / CompositeEffect，并针对 WinIsland 精简。首尾两个额外效果
// （Turbulence / ColorMatrix）用来给亚克力叠一层很淡的噪点颗粒。

#include "host_winrt.h"

#include <d2d1_1.h>
#include <d2d1effects.h>
#include <windows.graphics.effects.interop.h>

#include <string_view>
#include <vector>

namespace awge = ABI::Windows::Graphics::Effects;

struct GaussianBlurEffect
    : winrt::implements<GaussianBlurEffect, wge::IGraphicsEffect,
                        wge::IGraphicsEffectSource,
                        awge::IGraphicsEffectD2D1Interop> {
    HRESULT STDMETHODCALLTYPE GetEffectId(GUID* id) noexcept override;
    HRESULT STDMETHODCALLTYPE GetNamedPropertyMapping(
        LPCWSTR name, UINT* index,
        awge::GRAPHICS_EFFECT_PROPERTY_MAPPING* mapping) noexcept override;
    HRESULT STDMETHODCALLTYPE GetPropertyCount(UINT* count) noexcept override;
    HRESULT STDMETHODCALLTYPE GetProperty(
        UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept override;
    HRESULT STDMETHODCALLTYPE GetSource(
        UINT index, awge::IGraphicsEffectSource** source) noexcept override;
    HRESULT STDMETHODCALLTYPE GetSourceCount(UINT* count) noexcept override;

    winrt::hstring Name();
    void Name(winrt::hstring name);

    wge::IGraphicsEffectSource Source{nullptr};
    float BlurAmount = 3.0f;
    D2D1_GAUSSIANBLUR_OPTIMIZATION Optimization =
        D2D1_GAUSSIANBLUR_OPTIMIZATION_BALANCED;
    D2D1_BORDER_MODE BorderMode = D2D1_BORDER_MODE_SOFT;

private:
    winrt::hstring m_name = L"GaussianBlurEffect";
};

struct FloodEffect
    : winrt::implements<FloodEffect, wge::IGraphicsEffect,
                        wge::IGraphicsEffectSource,
                        awge::IGraphicsEffectD2D1Interop> {
    HRESULT STDMETHODCALLTYPE GetEffectId(GUID* id) noexcept override;
    HRESULT STDMETHODCALLTYPE GetNamedPropertyMapping(
        LPCWSTR name, UINT* index,
        awge::GRAPHICS_EFFECT_PROPERTY_MAPPING* mapping) noexcept override;
    HRESULT STDMETHODCALLTYPE GetPropertyCount(UINT* count) noexcept override;
    HRESULT STDMETHODCALLTYPE GetProperty(
        UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept override;
    HRESULT STDMETHODCALLTYPE GetSource(
        UINT index, awge::IGraphicsEffectSource** source) noexcept override;
    HRESULT STDMETHODCALLTYPE GetSourceCount(UINT* count) noexcept override;

    winrt::hstring Name();
    void Name(winrt::hstring name);

    wfn::float4 Color = {0.0f, 0.0f, 0.0f, 0.0f};

private:
    winrt::hstring m_name = L"FloodEffect";
};

struct CompositeEffect
    : winrt::implements<CompositeEffect, wge::IGraphicsEffect,
                        wge::IGraphicsEffectSource,
                        awge::IGraphicsEffectD2D1Interop> {
    HRESULT STDMETHODCALLTYPE GetEffectId(GUID* id) noexcept override;
    HRESULT STDMETHODCALLTYPE GetNamedPropertyMapping(
        LPCWSTR name, UINT* index,
        awge::GRAPHICS_EFFECT_PROPERTY_MAPPING* mapping) noexcept override;
    HRESULT STDMETHODCALLTYPE GetPropertyCount(UINT* count) noexcept override;
    HRESULT STDMETHODCALLTYPE GetProperty(
        UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept override;
    HRESULT STDMETHODCALLTYPE GetSource(
        UINT index, awge::IGraphicsEffectSource** source) noexcept override;
    HRESULT STDMETHODCALLTYPE GetSourceCount(UINT* count) noexcept override;

    winrt::hstring Name();
    void Name(winrt::hstring name);

    std::vector<wge::IGraphicsEffectSource> Sources;
    D2D1_COMPOSITE_MODE Mode = D2D1_COMPOSITE_MODE_SOURCE_OVER;

private:
    winrt::hstring m_name = L"CompositeEffect";
};

// 分形噪声发生器：作为亚克力的颗粒层。
struct TurbulenceEffect
    : winrt::implements<TurbulenceEffect, wge::IGraphicsEffect,
                        wge::IGraphicsEffectSource,
                        awge::IGraphicsEffectD2D1Interop> {
    HRESULT STDMETHODCALLTYPE GetEffectId(GUID* id) noexcept override;
    HRESULT STDMETHODCALLTYPE GetNamedPropertyMapping(
        LPCWSTR name, UINT* index,
        awge::GRAPHICS_EFFECT_PROPERTY_MAPPING* mapping) noexcept override;
    HRESULT STDMETHODCALLTYPE GetPropertyCount(UINT* count) noexcept override;
    HRESULT STDMETHODCALLTYPE GetProperty(
        UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept override;
    HRESULT STDMETHODCALLTYPE GetSource(
        UINT index, awge::IGraphicsEffectSource** source) noexcept override;
    HRESULT STDMETHODCALLTYPE GetSourceCount(UINT* count) noexcept override;

    winrt::hstring Name();
    void Name(winrt::hstring name);

    // 属性顺序与 d2d1effects.h 的 D2D1_TURBULENCE_PROP 一致：
    // Offset / Size / BaseFrequency / NumOctaves / Seed / Noise / Stitchable。
    wfn::float2 Offset = {0.0f, 0.0f};
    wfn::float2 Size = {0.0f, 0.0f};
    wfn::float2 BaseFrequency = {0.25f, 0.25f};
    UINT32 NumOctaves = 2;
    INT32 Seed = 0;
    UINT32 Noise = 0;  // D2D1_TURBULENCE_NOISE_FRACTAL_SUM
    bool Stitchable = false;

private:
    winrt::hstring m_name = L"TurbulenceEffect";
};

// 5x4 颜色矩阵：把噪点的 RGB 与 alpha 一起缩到很低，再叠到模糊层上。
struct ColorMatrixEffect
    : winrt::implements<ColorMatrixEffect, wge::IGraphicsEffect,
                        wge::IGraphicsEffectSource,
                        awge::IGraphicsEffectD2D1Interop> {
    HRESULT STDMETHODCALLTYPE GetEffectId(GUID* id) noexcept override;
    HRESULT STDMETHODCALLTYPE GetNamedPropertyMapping(
        LPCWSTR name, UINT* index,
        awge::GRAPHICS_EFFECT_PROPERTY_MAPPING* mapping) noexcept override;
    HRESULT STDMETHODCALLTYPE GetPropertyCount(UINT* count) noexcept override;
    HRESULT STDMETHODCALLTYPE GetProperty(
        UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept override;
    HRESULT STDMETHODCALLTYPE GetSource(
        UINT index, awge::IGraphicsEffectSource** source) noexcept override;
    HRESULT STDMETHODCALLTYPE GetSourceCount(UINT* count) noexcept override;

    winrt::hstring Name();
    void Name(winrt::hstring name);

    wge::IGraphicsEffectSource Source{nullptr};
    float Matrix[20] = {1, 0, 0, 0, 0,
                        0, 1, 0, 0, 0,
                        0, 0, 1, 0, 0,
                        0, 0, 0, 1, 0};
    UINT32 AlphaMode = 0;  // D2D1_COLORMATRIX_ALPHA_MODE_PREMULTIPLIED
    bool ClampOutput = true;

private:
    winrt::hstring m_name = L"ColorMatrixEffect";
};
