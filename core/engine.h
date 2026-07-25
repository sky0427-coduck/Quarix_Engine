#pragma once
#include "module.h"
#include <vector>
#include <memory>
#include <string>

// ============================================================
// Quarix Engine - Core Engine
// 모든 모듈을 관리하는 중앙 플랫폼
// ============================================================

namespace Quarix {

    class Engine {
    public:
        static Engine& get() {
            static Engine instance;
            return instance;
        }

        void registerModule(std::shared_ptr<IModule> module);
        IModule* getModule(const std::string& name);
        bool init();
        void shutdown();
        void printModules() const;

    private:
        Engine() = default;
        std::vector<std::shared_ptr<IModule>> m_modules;
    };

} // namespace Quarix
