#include "effects.h"

namespace {

HRESULT CreateFloatArrayProperty(const float* values, UINT count,
                                 ABI::Windows::Foundation::IPropertyValue** out) {
    auto property = wf::PropertyValue::CreateSingleArray(
                        winrt::array_view<const float>(values, values + count))
                        .as<ABI::Windows::Foundation::IPropertyValue>();
    *out = property.detach();
    return S_OK;
}

}  // namespace

// ---------------------------------------------------------------- GaussianBlur

HRESULT GaussianBlurEffect::GetEffectId(GUID* id) noexcept {
    if (!id) return E_INVALIDARG;
    *id = CLSID_D2D1GaussianBlur;
    return S_OK;
}

HRESULT GaussianBlurEffect::GetNamedPropertyMapping(
    LPCWSTR name, UINT* index, awge::GRAPHICS_EFFECT_PROPERTY_MAPPING* mapping) noexcept {
    if (!index || !mapping) return E_INVALIDARG;
    const std::wstring_view view(name);
    if (view == L"BlurAmount") {
        *index = D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION;
        *mapping = awge::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
    if (view == L"Optimization") {
        *index = D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION;
        *mapping = awge::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
    if (view == L"BorderMode") {
        *index = D2D1_GAUSSIANBLUR_PROP_BORDER_MODE;
        *mapping = awge::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
    return E_INVALIDARG;
}

HRESULT GaussianBlurEffect::GetPropertyCount(UINT* count) noexcept {
    if (!count) return E_INVALIDARG;
    *count = 3;
    return S_OK;
}

HRESULT GaussianBlurEffect::GetProperty(
    UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept try {
    if (!value) return E_INVALIDARG;
    switch (index) {
    case D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION:
        *value = wf::PropertyValue::CreateSingle(BlurAmount)
                     .as<ABI::Windows::Foundation::IPropertyValue>()
                     .detach();
        break;
    case D2D1_GAUSSIANBLUR_PROP_OPTIMIZATION:
        *value = wf::PropertyValue::CreateUInt32(static_cast<UINT32>(Optimization))
                     .as<ABI::Windows::Foundation::IPropertyValue>()
                     .detach();
        break;
    case D2D1_GAUSSIANBLUR_PROP_BORDER_MODE:
        *value = wf::PropertyValue::CreateUInt32(static_cast<UINT32>(BorderMode))
                     .as<ABI::Windows::Foundation::IPropertyValue>()
                     .detach();
        break;
    default:
        return E_BOUNDS;
    }
    return S_OK;
} catch (...) {
    return winrt::to_hresult();
}

HRESULT GaussianBlurEffect::GetSource(
    UINT index, awge::IGraphicsEffectSource** source) noexcept {
    if (!source) return E_INVALIDARG;
    if (index != 0) return E_BOUNDS;
    winrt::copy_to_abi(Source, *reinterpret_cast<void**>(source));
    return S_OK;
}

HRESULT GaussianBlurEffect::GetSourceCount(UINT* count) noexcept {
    if (!count) return E_INVALIDARG;
    *count = 1;
    return S_OK;
}

winrt::hstring GaussianBlurEffect::Name() { return m_name; }
void GaussianBlurEffect::Name(winrt::hstring name) { m_name = std::move(name); }

// ---------------------------------------------------------------- Flood

HRESULT FloodEffect::GetEffectId(GUID* id) noexcept {
    if (!id) return E_INVALIDARG;
    *id = CLSID_D2D1Flood;
    return S_OK;
}

HRESULT FloodEffect::GetNamedPropertyMapping(
    LPCWSTR name, UINT* index, awge::GRAPHICS_EFFECT_PROPERTY_MAPPING* mapping) noexcept {
    if (!index || !mapping) return E_INVALIDARG;
    if (std::wstring_view(name) == L"Color") {
        *index = D2D1_FLOOD_PROP_COLOR;
        *mapping = awge::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
    return E_INVALIDARG;
}

HRESULT FloodEffect::GetPropertyCount(UINT* count) noexcept {
    if (!count) return E_INVALIDARG;
    *count = 1;
    return S_OK;
}

HRESULT FloodEffect::GetProperty(
    UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept try {
    if (!value) return E_INVALIDARG;
    if (index != D2D1_FLOOD_PROP_COLOR) return E_BOUNDS;
    const float components[4] = {Color.x, Color.y, Color.z, Color.w};
    return CreateFloatArrayProperty(components, 4, value);
} catch (...) {
    return winrt::to_hresult();
}

HRESULT FloodEffect::GetSource(UINT, awge::IGraphicsEffectSource** source) noexcept {
    if (!source) return E_INVALIDARG;
    return E_BOUNDS;
}

HRESULT FloodEffect::GetSourceCount(UINT* count) noexcept {
    if (!count) return E_INVALIDARG;
    *count = 0;
    return S_OK;
}

winrt::hstring FloodEffect::Name() { return m_name; }
void FloodEffect::Name(winrt::hstring name) { m_name = std::move(name); }

// ---------------------------------------------------------------- Composite

HRESULT CompositeEffect::GetEffectId(GUID* id) noexcept {
    if (!id) return E_INVALIDARG;
    *id = CLSID_D2D1Composite;
    return S_OK;
}

HRESULT CompositeEffect::GetNamedPropertyMapping(
    LPCWSTR name, UINT* index, awge::GRAPHICS_EFFECT_PROPERTY_MAPPING* mapping) noexcept {
    if (!index || !mapping) return E_INVALIDARG;
    if (std::wstring_view(name) == L"Mode") {
        *index = D2D1_COMPOSITE_PROP_MODE;
        *mapping = awge::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
    return E_INVALIDARG;
}

HRESULT CompositeEffect::GetPropertyCount(UINT* count) noexcept {
    if (!count) return E_INVALIDARG;
    *count = 1;
    return S_OK;
}

HRESULT CompositeEffect::GetProperty(
    UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept try {
    if (!value) return E_INVALIDARG;
    if (index != D2D1_COMPOSITE_PROP_MODE) return E_BOUNDS;
    *value = wf::PropertyValue::CreateUInt32(static_cast<UINT32>(Mode))
                 .as<ABI::Windows::Foundation::IPropertyValue>()
                 .detach();
    return S_OK;
} catch (...) {
    return winrt::to_hresult();
}

HRESULT CompositeEffect::GetSource(
    UINT index, awge::IGraphicsEffectSource** source) noexcept try {
    if (!source) return E_INVALIDARG;
    winrt::copy_to_abi(Sources.at(index), *reinterpret_cast<void**>(source));
    return S_OK;
} catch (...) {
    return winrt::to_hresult();
}

HRESULT CompositeEffect::GetSourceCount(UINT* count) noexcept {
    if (!count) return E_INVALIDARG;
    *count = static_cast<UINT>(Sources.size());
    return S_OK;
}

winrt::hstring CompositeEffect::Name() { return m_name; }
void CompositeEffect::Name(winrt::hstring name) { m_name = std::move(name); }

// ---------------------------------------------------------------- Turbulence

HRESULT TurbulenceEffect::GetEffectId(GUID* id) noexcept {
    if (!id) return E_INVALIDARG;
    *id = CLSID_D2D1Turbulence;
    return S_OK;
}

HRESULT TurbulenceEffect::GetNamedPropertyMapping(
    LPCWSTR name, UINT* index, awge::GRAPHICS_EFFECT_PROPERTY_MAPPING* mapping) noexcept {
    if (!index || !mapping) return E_INVALIDARG;
    const std::wstring_view view(name);
    if (view == L"Offset") {
        *index = D2D1_TURBULENCE_PROP_OFFSET;
        *mapping = awge::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
    if (view == L"Size") {
        *index = D2D1_TURBULENCE_PROP_SIZE;
        *mapping = awge::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
    if (view == L"BaseFrequency") {
        *index = D2D1_TURBULENCE_PROP_BASE_FREQUENCY;
        *mapping = awge::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
    if (view == L"NumOctaves") {
        *index = D2D1_TURBULENCE_PROP_NUM_OCTAVES;
        *mapping = awge::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
    if (view == L"Seed") {
        *index = D2D1_TURBULENCE_PROP_SEED;
        *mapping = awge::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
    if (view == L"Noise") {
        *index = D2D1_TURBULENCE_PROP_NOISE;
        *mapping = awge::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
    if (view == L"Stitchable") {
        *index = D2D1_TURBULENCE_PROP_STITCHABLE;
        *mapping = awge::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
    return E_INVALIDARG;
}

HRESULT TurbulenceEffect::GetPropertyCount(UINT* count) noexcept {
    if (!count) return E_INVALIDARG;
    *count = 7;  // Offset / Size / BaseFrequency / NumOctaves / Seed / Noise / Stitchable
    return S_OK;
}

HRESULT TurbulenceEffect::GetProperty(
    UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept try {
    if (!value) return E_INVALIDARG;
    switch (index) {
    case D2D1_TURBULENCE_PROP_OFFSET: {
        const float components[2] = {Offset.x, Offset.y};
        return CreateFloatArrayProperty(components, 2, value);
    }
    case D2D1_TURBULENCE_PROP_SIZE: {
        const float components[2] = {Size.x, Size.y};
        return CreateFloatArrayProperty(components, 2, value);
    }
    case D2D1_TURBULENCE_PROP_BASE_FREQUENCY: {
        const float components[2] = {BaseFrequency.x, BaseFrequency.y};
        return CreateFloatArrayProperty(components, 2, value);
    }
    case D2D1_TURBULENCE_PROP_NUM_OCTAVES:
        *value = wf::PropertyValue::CreateUInt32(NumOctaves)
                     .as<ABI::Windows::Foundation::IPropertyValue>()
                     .detach();
        break;
    case D2D1_TURBULENCE_PROP_SEED:
        *value = wf::PropertyValue::CreateInt32(Seed)
                     .as<ABI::Windows::Foundation::IPropertyValue>()
                     .detach();
        break;
    case D2D1_TURBULENCE_PROP_NOISE:
        *value = wf::PropertyValue::CreateUInt32(Noise)
                     .as<ABI::Windows::Foundation::IPropertyValue>()
                     .detach();
        break;
    case D2D1_TURBULENCE_PROP_STITCHABLE:
        *value = wf::PropertyValue::CreateBoolean(Stitchable)
                     .as<ABI::Windows::Foundation::IPropertyValue>()
                     .detach();
        break;
    default:
        return E_BOUNDS;
    }
    return S_OK;
} catch (...) {
    return winrt::to_hresult();
}

HRESULT TurbulenceEffect::GetSource(UINT, awge::IGraphicsEffectSource** source) noexcept {
    if (!source) return E_INVALIDARG;
    return E_BOUNDS;
}

HRESULT TurbulenceEffect::GetSourceCount(UINT* count) noexcept {
    if (!count) return E_INVALIDARG;
    *count = 0;
    return S_OK;
}

winrt::hstring TurbulenceEffect::Name() { return m_name; }
void TurbulenceEffect::Name(winrt::hstring name) { m_name = std::move(name); }

// ---------------------------------------------------------------- ColorMatrix

HRESULT ColorMatrixEffect::GetEffectId(GUID* id) noexcept {
    if (!id) return E_INVALIDARG;
    *id = CLSID_D2D1ColorMatrix;
    return S_OK;
}

HRESULT ColorMatrixEffect::GetNamedPropertyMapping(
    LPCWSTR name, UINT* index, awge::GRAPHICS_EFFECT_PROPERTY_MAPPING* mapping) noexcept {
    if (!index || !mapping) return E_INVALIDARG;
    const std::wstring_view view(name);
    if (view == L"ColorMatrix") {
        *index = D2D1_COLORMATRIX_PROP_COLOR_MATRIX;
        *mapping = awge::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
    if (view == L"AlphaMode") {
        *index = D2D1_COLORMATRIX_PROP_ALPHA_MODE;
        *mapping = awge::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
    if (view == L"ClampOutput") {
        *index = D2D1_COLORMATRIX_PROP_CLAMP_OUTPUT;
        *mapping = awge::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
    return E_INVALIDARG;
}

HRESULT ColorMatrixEffect::GetPropertyCount(UINT* count) noexcept {
    if (!count) return E_INVALIDARG;
    *count = 3;  // ColorMatrix / AlphaMode / ClampOutput
    return S_OK;
}

HRESULT ColorMatrixEffect::GetProperty(
    UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept try {
    if (!value) return E_INVALIDARG;
    switch (index) {
    case D2D1_COLORMATRIX_PROP_COLOR_MATRIX:
        return CreateFloatArrayProperty(Matrix, 20, value);
    case D2D1_COLORMATRIX_PROP_ALPHA_MODE:
        *value = wf::PropertyValue::CreateUInt32(AlphaMode)
                     .as<ABI::Windows::Foundation::IPropertyValue>()
                     .detach();
        break;
    case D2D1_COLORMATRIX_PROP_CLAMP_OUTPUT:
        *value = wf::PropertyValue::CreateBoolean(ClampOutput)
                     .as<ABI::Windows::Foundation::IPropertyValue>()
                     .detach();
        break;
    default:
        return E_BOUNDS;
    }
    return S_OK;
} catch (...) {
    return winrt::to_hresult();
}

HRESULT ColorMatrixEffect::GetSource(
    UINT index, awge::IGraphicsEffectSource** source) noexcept {
    if (!source) return E_INVALIDARG;
    if (index != 0) return E_BOUNDS;
    winrt::copy_to_abi(Source, *reinterpret_cast<void**>(source));
    return S_OK;
}

HRESULT ColorMatrixEffect::GetSourceCount(UINT* count) noexcept {
    if (!count) return E_INVALIDARG;
    *count = 1;
    return S_OK;
}

winrt::hstring ColorMatrixEffect::Name() { return m_name; }
void ColorMatrixEffect::Name(winrt::hstring name) { m_name = std::move(name); }
