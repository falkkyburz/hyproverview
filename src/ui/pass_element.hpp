#pragma once

#include <hyprland/src/render/pass/PassElement.hpp>
#include <hyprland/src/helpers/memory/Memory.hpp>

class CCombinedOverview;

class CHyproPassElement : public IPassElement {
  public:
    CHyproPassElement(WP<CCombinedOverview> view, bool foreground) :
        m_view(view), m_foreground(foreground) {
        ;
    }
    ~CHyproPassElement() override = default;

    std::vector<UP<IPassElement>> draw(Render::CRenderContext& ctx) override;
    bool                          needsLiveBlur(Render::CRenderContext& ctx) override;
    bool                          needsPrecomputeBlur(Render::CRenderContext& ctx) override;
    std::optional<CBox>           boundingBox(Render::CRenderContext& ctx) override;
    CRegion                       opaqueRegion(Render::CRenderContext& ctx) override;
    bool                          requiresFullDamage(Render::CRenderContext& ctx) override;

    const char*                   passName() override {
        return "CHyproPassElement";
    }

    ePassElementType type() override {
        return EK_CUSTOM;
    }

  private:
    WP<CCombinedOverview> m_view;
    bool                  m_foreground = false;
};
