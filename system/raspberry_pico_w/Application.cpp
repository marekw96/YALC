#include "Application.hpp"

#include "stringHelpers.hpp"

void saveApplicationState(Application& app)
{
    std::string data;
    data += "1\n"; //Storage version

    //v1
    data += (app.isAnimationEnabled?"enabled":"disabled");

    app.storage->store("/cfg/appState", data);
}

void readApplicationState(Application& app)
{
    auto data = app.storage->read_string("/cfg/appState");

    if(!data.empty()) {
        std::string_view rest(data);
        std::string version;

        if(!nextLine(rest, version))
            return;

        if(version == "1") {
            std::string isEnabled;
            if(!nextLine(rest, isEnabled))
                return;

            if(isEnabled == "enabled")
                app.isAnimationEnabled = true;
            else
                app.isAnimationEnabled = false;
        }
    }
}