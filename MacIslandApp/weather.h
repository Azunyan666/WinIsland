#pragma once

#include <string>

namespace mi {

// 同步查询天气文案，会阻塞（内部发起 WinHTTP 请求），调用方应放到后台线程。
// city 为空且 autoLocate 为 true 时先按公网 IP 定位到城市。
// 返回值形如 "东莞  23.4°  多云"，失败时返回可显示的中文提示。
std::wstring QueryWeatherText(const std::wstring& city, bool autoLocate);

}  // namespace mi
