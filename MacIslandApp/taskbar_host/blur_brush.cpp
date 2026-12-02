#include "blur_brush.h"

#include "effects.h"

XamlBlurBrush::XamlBlurBrush(wuc::Compositor compositor, float blurAmount,
                             wfn::float4 tint)
    : m_compositor(std::move(compositor)), m_blurAmount(blurAmount), m_tint(tint) {}

void XamlBlurBrush::OnConnected() {
    if (CompositionBrush()) return;
    try {
        auto backdrop = m_compositor.CreateBackdropBrush();

        auto blur = winrt::make_self<GaussianBlurEffect>();
        blur->Source = wuc::CompositionEffectSourceParameter(L"backdrop");
        blur->BlurAmount = m_blurAmount;

        auto flood = winrt::make_self<FloodEffect>();
        flood->Color = m_tint;

        auto composite = winrt::make_self<CompositeEffect>();
        composite->Sources.push_back(*blur);
        composite->Sources.push_back(*flood);
        composite->Mode = D2D1_COMPOSITE_MODE_SOURCE_OVER;

        auto factory = m_compositor.CreateEffectFactory(*composite);
        auto brush = factory.CreateBrush();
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
