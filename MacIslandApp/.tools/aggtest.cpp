#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include "macisland_types.h"
#include <vector>
using namespace Gdiplus;
namespace {
std::vector<DockItem> Defaults() {
    return {
        { L"a", L"b", L"c", Color(255, 1, 2, 3), L'F' },
        { L"d", L"e", L"f", Color(255, 4, 5, 6), L'G' },
    };
}
}
int main() { return static_cast<int>(Defaults().size()); }
