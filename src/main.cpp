// Battle Zone Rampage - entry point.

#include "app/App.hpp"
#include "core/Log.hpp"

#include <exception>

int main(int argc, char** argv) {
    try {
        bzr::App app;
        return app.run(argc, argv);
    } catch (const std::exception& e) {
        bzr::log::error("Fatal error: ", e.what());
        return 1;
    }
}
