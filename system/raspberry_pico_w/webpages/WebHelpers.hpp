#pragma once

#include <string>
#include <sstream>

#include "Application.hpp"
#include "static/header.html.hpp"

namespace web{

static inline std::string replace(std::string_view source, std::string_view needle, std::string_view replacement) {
    if (needle.empty()) {
        return std::string(source);
    }

    std::string result;
    result.reserve(source.size());

    size_t pos = 0;
    size_t found = 0;

    while ((found = source.find(needle, pos)) != std::string_view::npos) {
        result.append(source.substr(pos, found - pos));
        result.append(replacement);
        pos = found + needle.size();
    }

    result.append(source.substr(pos));
    return result;
}

static inline std::string label_switch(std::string_view label, std::string_view name, bool enabled=false)
{
    std::stringstream ss;
    ss << label;
    ss << ": <input type=\"checkbox\" name=\"";
    ss << name;
    ss << "\"";
    if(enabled)
        ss << " checked";
    ss << ">";
    return ss.str();
}

static inline std::string label_text_input(std::string_view label, std::string_view name, std::string_view value = "")
{
    std::stringstream ss;
    ss << label;
    ss << ": <input type=\"text\" name=\"";
    ss << name;
    ss << "\" value=\"";
    ss << value;
    ss << "\">";
    return ss.str();
}

static inline std::string button(std::string_view name)
{
    std::stringstream ss;
    ss << "<button>" << name << "</button>";
    return ss.str();
}

static inline std::string url(std::string_view name, std::string_view url)
{
    std::stringstream ss;
    ss << "<a href=\"" << url << "\">" << name << "</a>";
    return ss.str();
}

static inline void printHeader(Response& response, Application& app)
{
    auto header_replaced = replace(header_html, "$IsAnimationEnabled", app.isAnimationEnabled ? "checked" : "");
    header_replaced = replace(header_replaced, "$brightnessValue", std::to_string(static_cast<int>(app.display->getBrightness())));
    printf("print-header %s\n", std::to_string(static_cast<int>(app.display->getBrightness())).c_str());
    response.write(header_replaced);
}
}