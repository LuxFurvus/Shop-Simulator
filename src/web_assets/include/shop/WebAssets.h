#pragma once
#include <string>

namespace shop {
struct WebAsset {
    bool found = false;
    std::string contentType;
    std::string content;
};

class WebAssets {
public:
    static WebAsset Find(const std::string& path);
};
}
