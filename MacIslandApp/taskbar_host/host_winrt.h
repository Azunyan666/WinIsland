#pragma once

// 任务栏宿主使用系统自带的 Windows.UI.Xaml（与 explorer.exe 相同的一套 XAML），
// 因此只需要 Windows SDK 里的 C++/WinRT 头文件。

#include <guiddef.h>
#include <Unknwn.h>
#include <windows.h>

// windows.h 把 GetCurrentTime 定义成宏，XAML 的 C++/WinRT 头里也有同名成员，
// 不先撤销会在每个翻译单元里刷 C4002。
#ifdef GetCurrentTime
#undef GetCurrentTime
#endif

#include <winrt/base.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.Graphics.Effects.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Shapes.h>

namespace wf = winrt::Windows::Foundation;
namespace wfn = wf::Numerics;
namespace wus = winrt::Windows::System;
namespace wge = winrt::Windows::Graphics::Effects;
namespace wuc = winrt::Windows::UI::Composition;
namespace wux = winrt::Windows::UI::Xaml;
namespace wuxh = wux::Hosting;
namespace wuxm = wux::Media;
namespace wuxs = wux::Shapes;
