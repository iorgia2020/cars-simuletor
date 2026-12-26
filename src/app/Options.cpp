#include "app/Options.h"
#include "core/Files.h"
#include <windows.h>
#include <shellapi.h>
#include <cstdio>
#include <cstdlib>

namespace gcs {

Options Options::parse() {
    Options o;
    int n = 0;
    LPWSTR* list = CommandLineToArgvW(GetCommandLineW(), &n);
    std::vector<std::string> a;
    for (int i = 1; list && i < n; i++) a.push_back(narrow(list[i]));
    LocalFree(list);
    auto splitCommands = [&](const std::string& text) {
        std::string line;
        for (char c : text + "\n") {
            if (c == '\n' || c == ';' || c == '\r') {
                size_t p = line.find_first_not_of(" \t");
                if (p != std::string::npos && line[p] != '#') o.script.push_back(line.substr(p));
                line.clear();
            } else {
                line += c;
            }
        }
    };
    for (size_t i = 0; i < a.size(); i++) {
        auto next = [&]() { return i + 1 < a.size() ? a[++i] : std::string(); };
        if (a[i] == "--size")
            sscanf(next().c_str(), "%dx%d", &o.width, &o.height);
        else if (a[i] == "--debug")
            o.debug = true;
        else if (a[i] == "--quiet")
            o.quiet = true;
        else if (a[i] == "--test")
            o.test = true;
        else if (a[i] == "--part")
            o.testPart = next();
        else if (a[i] == "--play")
            o.play = true;
        else if (a[i] == "--loading")
            o.loadingShot = next();
        else if (a[i] == "--adapter")
            o.adapter = atoi(next().c_str());
        else if (a[i] == "--save")
            o.saveFolder = next();
        else if (a[i] == "--map")
            o.map = next();
        else if (a[i] == "--shot")
            o.shot = next();
        else if (a[i] == "--film")
            o.film = next();
        else if (a[i] == "--sound")
            o.sound = next();
        else if (a[i] == "--frames")
            o.frames = atoi(next().c_str());
        else if (a[i] == "--skip")
            o.skip = atoi(next().c_str());
        else if (a[i] == "--step")
            o.step = float(atof(next().c_str()));
        else if (a[i] == "--script")
            splitCommands(files::readText(next()));
        else if (a[i] == "--do")
            splitCommands(next());
    }
    return o;
}

} // namespace gcs
