#pragma once

// 真正的高斯模糊：把 Backdrop（任务栏后面的桌面内容）先做 GaussianBlur，
// 再叠一层半透明色调，作为 XAML 的 Brush 使用。noiseScale > 0 时再叠一层
// 极淡的分形噪点，用来模拟 Windows 亚克力的颗粒感。
// 结构参考 TranslucentTB 的 ExplorerTAP（GPL-3.0）。

#include "host_winrt.h"

class XamlBlurBrush : public wuxm::XamlCompositionBrushBaseT<XamlBlurBrush> {
public:
    XamlBlurBrush(wuc::Compositor compositor, float blurAmount, wfn::float4 tint,
                  float noiseScale = 0.0f);

    void OnConnected();
    void OnDisconnected();

private:
    wuc::Compositor m_compositor{nullptr};
    float m_blurAmount;
    wfn::float4 m_tint;
    float m_noiseScale;
};
