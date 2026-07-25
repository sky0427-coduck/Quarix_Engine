#include "engine.h"
#include <iostream>
#include <algorithm>

namespace Quarix {

    void Engine::registerModule(std::shared_ptr<IModule> module) {
        m_modules.push_back(std::move(module));
    }

    IModule* Engine::getModule(const std::string& name) {
        for (auto& m : m_modules) {
            if (m->name() == name) return m.get();
        }
        return nullptr;
    }

    bool Engine::init() {
        std::cout << "[Quarix] Initializing engine...\n";
        for (auto& m : m_modules) {
            std::cout << "[Quarix] Loading module: " << m->name() << " v" << m->version() << "\n";
            if (!m->init()) {
                std::cerr << "[Quarix] ERROR: Failed to init module: " << m->name() << "\n";
                return false;
            }
        }
        std::cout << "[Quarix] All modules loaded.\n";
        return true;
    }

    void Engine::shutdown() {
        for (auto it = m_modules.rbegin(); it != m_modules.rend(); ++it)
            (*it)->shutdown();
        m_modules.clear();
        std::cout << "[Quarix] Engine shut down.\n";
    }

    void Engine::printModules() const {
        std::cout << "[Quarix] Registered modules:\n";
        for (auto& m : m_modules)
            std::cout << "  - " << m->name() << " v" << m->version()
                      << (m->isActive() ? " [ACTIVE]" : " [INACTIVE]") << "\n";
    }

} // namespace Quarix
