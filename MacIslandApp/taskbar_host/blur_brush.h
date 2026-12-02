#pragma once

// 真正的高斯模糊：把 Backdrop（任务栏后面的桌面内容）先做 GaussianBlur，
// 再叠一层半透明色调，作为 XAML 的 Brush 使用。
// 结构参考 TranslucentTB 的 ExplorerTAP（GPL-3.0）。

#include "host_winrt.h"

class XamlBlurBrush : public wuxm::XamlCompositionBrushBaseT<XamlBlurBrush> {
public:
    XamlBlurBrush(wuc::Compositor compositor, float blurAmount, wfn::float4 tint);

    void OnConnected();
    void OnDisconnected();

private:
    wuc::Compositor m_compositor{nullptr};
    float m_blurAmount;
    wfn::float4 m_tint;
};
