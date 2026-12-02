#pragma once

#include <string>
#include <sstream>

namespace web{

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
}