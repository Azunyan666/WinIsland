#include "blur_brush.h"

#include "effects.h"

XamlBlurBrush::XamlBlurBrush(wuc::Compositor compositor, float blurAmount,
                             wfn::float4 tint, float noiseScale)
    : m_compositor(std::move(compositor)),
      m_blurAmount(blurAmount),
      m_tint(tint),
      m_noiseScale(noiseScale) {}

void XamlBlurBrush::OnConnected() {
    if (CompositionBrush()) return;
    try {
        auto backdrop = m_compositor.CreateBackdropBrush();

        auto blur = winrt::make_self<GaussianBlurEffect>();
        blur->Source = wuc::CompositionEffectSourceParameter(L"backdrop");
        blur->BlurAmount = m_blurAmount;

        auto flood = winrt::make_self<FloodEffect>();
        flood->Color = m_tint;

        const auto makeComposite = [&](bool withNoise) {
            auto composite = winrt::make_self<CompositeEffect>();
            composite->Sources.push_back(*blur);
            if (withNoise) {
                // 噪点层：分形噪声经颜色矩阵整体缩到 m_noiseScale（约 4%），
                // 以半透明方式叠在模糊层上面。
                auto turbulence = winrt::make_self<TurbulenceEffect>();
                auto matrix = winrt::make_self<ColorMatrixEffect>();
                matrix->Source = *turbulence;
                matrix->Matrix[0] = m_noiseScale;   // R
                matrix->Matrix[6] = m_noiseScale;   // G
                matrix->Matrix[12] = m_noiseScale;  // B
                matrix->Matrix[18] = m_noiseScale;  // A
                composite->Sources.push_back(*matrix);
            }
            composite->Sources.push_back(*flood);
            composite->Mode = D2D1_COMPOSITE_MODE_SOURCE_OVER;
            return composite;
        };

        wuc::CompositionEffectBrush brush{nullptr};
        try {
            auto composite = makeComposite(m_noiseScale > 0.0f);
            auto factory = m_compositor.CreateEffectFactory(*composite);
            brush = factory.CreateBrush();
        } catch (...) {
            // 噪点效果链被合成器拒绝时退回纯模糊 + 色调，避免整个亚克力
            // 变成透明。
            auto composite = makeComposite(false);
            auto factory = m_compositor.CreateEffectFactory(*composite);
            brush = factory.CreateBrush();
        }
        brush.SetSourceParameter(L"backdrop", backdrop);
        CompositionBrush(brush);
    } catch (...) {
        // 合成器拒绝自定义效果时保持空画笔，至少不留下不透明的系统底色。
        CompositionBrush(nullptr);
    }
}

void XamlBlurBrush::OnDisconnected() {
    if (const auto brush = CompositionBrush()) {
        brush.Close();
        CompositionBrush(nullptr);
    }
}
