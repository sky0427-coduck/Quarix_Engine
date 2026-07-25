#pragma once
#include <string>

// ============================================================
// Quarix Engine - Module Base Interface
// 모든 엔진 모듈(HTML, CSS, JS, BLUSK)이 상속받는 기반 클래스
// ============================================================

namespace Quarix {

    class IModule {
    public:
        virtual ~IModule() = default;

        // 모듈 이름 반환 (예: "HTML", "CSS", "JS", "BLUSK")
        virtual const char* name() const = 0;

        // 모듈 버전
        virtual const char* version() const = 0;

        // 초기화 / 종료
        virtual bool init() = 0;
        virtual void shutdown() = 0;

        // 활성화 여부
        bool isActive() const { return m_active; }

    protected:
        bool m_active = false;
    };

} // namespace Quarix
