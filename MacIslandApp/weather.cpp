#include "weather.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

#include <algorithm>
#include <string>
#include <vector>

#include "http.h"

namespace {

std::string UrlEncodeUtf8(const std::wstring& text) {
    const std::string utf8 = mi::WideToUtf8(text);
    std::string result;
    result.reserve(utf8.size() * 3);
    static constexpr char hex[] = "0123456789ABCDEF";
    for (const unsigned char byte : utf8) {
        const bool plain = (byte >= 'A' && byte <= 'Z') || (byte >= 'a' && byte <= 'z') ||
                           (byte >= '0' && byte <= '9') || byte == '-' || byte == '_' ||
                           byte == '.' || byte == '~';
        if (plain) {
            result.push_back(static_cast<char>(byte));
        } else {
            result.push_back('%');
            result.push_back(hex[byte >> 4]);
            result.push_back(hex[byte & 0x0F]);
        }
    }
    return result;
}

int HexDigit(wchar_t ch) {
    if (ch >= L'0' && ch <= L'9') return ch - L'0';
    if (ch >= L'a' && ch <= L'f') return ch - L'a' + 10;
    if (ch >= L'A' && ch <= L'F') return ch - L'A' + 10;
    return -1;
}

// 解码 JSON 字符串转义（\" \\ \/ \b \f \n \r \t \uXXXX）。
// 目标是 UTF-16，🎮 这样的代理对会自然拼成两个码元。
std::wstring DecodeJsonString(const std::wstring& raw) {
    std::wstring result;
    result.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        const wchar_t ch = raw[i];
        if (ch != L'\\' || i + 1 >= raw.size()) {
            result.push_back(ch);
            continue;
        }
        const wchar_t escape = raw[++i];
        switch (escape) {
        case L'"': result.push_back(L'"'); break;
        case L'\\': result.push_back(L'\\'); break;
        case L'/': result.push_back(L'/'); break;
        case L'b': result.push_back(L'\b'); break;
        case L'f': result.push_back(L'\f'); break;
        case L'n': result.push_back(L'\n'); break;
        case L'r': result.push_back(L'\r'); break;
        case L't': result.push_back(L'\t'); break;
        case L'u': {
            if (i + 4 >= raw.size()) break;
            int value = 0;
            bool ok = true;
            for (int digit = 0; digit < 4; ++digit) {
                const int hex = HexDigit(raw[i + 1 + digit]);
                if (hex < 0) { ok = false; break; }
                value = value * 16 + hex;
            }
            if (ok) {
                result.push_back(static_cast<wchar_t>(value));
                i += 4;
            }
            break;
        }
        default: result.push_back(escape); break;
        }
    }
    return result;
}

std::wstring JsonValue(const std::wstring& json, const std::wstring& key) {
    const std::wstring token = L"\"" + key + L"\"";
    size_t position = json.find(token);
    if (position == std::wstring::npos) return L"";
    position = json.find(L':', position + token.size());
    if (position == std::wstring::npos) return L"";
    position = json.find_first_not_of(L" \t\r\n", position + 1);
    if (position == std::wstring::npos) return L"";
    if (json[position] == L'"') {
        size_t end = position + 1;
        while (end < json.size()) {
            if (json[end] == L'\\') { end += 2; continue; }
            if (json[end] == L'"') break;
            ++end;
        }
        if (end >= json.size()) return L"";
        return DecodeJsonString(json.substr(position + 1, end - position - 1));
    }
    const size_t end = json.find_first_of(L",}\r\n", position);
    return json.substr(position, end == std::wstring::npos ? end : end - position);
}

std::wstring WeatherDescription(int code) {
    if (code == 0) return L"晴朗";
    if (code <= 3) return L"多云";
    if (code == 45 || code == 48) return L"有雾";
    if (code >= 51 && code <= 67) return L"小雨";
    if (code >= 71 && code <= 77) return L"降雪";
    if (code == 85 || code == 86) return L"阵雪";
    if (code >= 80 && code <= 82) return L"阵雨";
    if (code >= 95) return L"雷雨";
    return L"天气已更新";
}

}  // namespace

namespace mi {

std::wstring QueryWeatherText(const std::wstring& city, bool autoLocate) {
    std::wstring result = L"天气数据暂不可用";
    try {
        std::wstring latitude;
        std::wstring longitude;
        std::wstring displayCity = city;
        if (autoLocate) {
            const std::wstring location =
                mi::HttpGetText(L"https://ipwho.is/", L"WinIsland/1.0");
            if (JsonValue(location, L"success") == L"true") {
                displayCity = JsonValue(location, L"city");
                if (displayCity.empty()) displayCity = JsonValue(location, L"region");
                latitude = JsonValue(location, L"latitude");
                longitude = JsonValue(location, L"longitude");
            }
        } else {
            const std::wstring geoUrl = L"https://geocoding-api.open-meteo.com/v1/search?name=" +
                mi::Utf8ToWide(UrlEncodeUtf8(city)) +
                L"&count=1&language=zh&format=json";
            const std::wstring geo =
                mi::HttpGetText(geoUrl, L"WinIsland/1.0");
            const size_t results = geo.find(L"\"results\"");
            if (results != std::wstring::npos) {
                const std::wstring place = geo.substr(results);
                latitude = JsonValue(place, L"latitude");
                longitude = JsonValue(place, L"longitude");
                displayCity = JsonValue(place, L"name");
            }
        }
        if (!latitude.empty() && !longitude.empty() && latitude != L"null" &&
            longitude != L"null") {
            const std::wstring forecastUrl = L"https://api.open-meteo.com/v1/forecast?latitude=" +
                latitude + L"&longitude=" + longitude +
                L"&current=temperature_2m,weather_code&timezone=auto";
            const std::wstring forecast =
                mi::HttpGetText(forecastUrl, L"WinIsland/1.0");
            const size_t current = forecast.find(L"\"current\"");
            const std::wstring currentValues = current == std::wstring::npos
                ? L"" : forecast.substr(current);
            const std::wstring temperature = JsonValue(currentValues, L"temperature_2m");
            const std::wstring code = JsonValue(currentValues, L"weather_code");
            if (!temperature.empty() && !code.empty()) {
                result = (displayCity.empty() ? L"当前位置" : displayCity) + L"  " +
                    temperature + L"°  " + WeatherDescription(_wtoi(code.c_str()));
            }
        }
    } catch (...) {
    }
    return result;
}

}  // namespace mi
