#include "Application.hpp"

#include <sstream>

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
        std::istringstream str(data);
        std::string version;

        if(!std::getline(str, version))
            return;

        if(version == "1") {
            std::string isEnabled;
            if(!std::getline(str, isEnabled))
                return;

            if(isEnabled == "enabled")
                app.isAnimationEnabled = true;
            else
                app.isAnimationEnabled = false;
        }
    }
}