#include "components/scrolling_frame.h"

#include "components/extensions/ui_grid_layout.h"
#include "components/extensions/ui_list_layout.h"
#include "components/frame.h"
#include "modules/style.h"
#include "rendering/draw_context.h"
#include "rendering/geometry_registry.h"

#include <algorithm>

namespace Amethyst {

// among the frame's children, so the bars draw over the content
static constexpr int32_t Z_SCROLLBAR = 100;
static constexpr int32_t Z_SCROLLBAR_THUMB = 101;

ScrollingFrame::ScrollingFrame()
{
    consume(INTERACTION_CATEGORY_SCROLL);
    m_sfProps.scrollAxis = ScrollAxis::Y;
    m_sfProps.scrollBarVisibility = ScrollBarVisibility::AUTO;
    m_sfProps.canvasSize = UDim2::fromScale(1.0f, 1.0f);
    m_sfProps.canvasPosition = UDim2::fromOffset(0.0f, 0.0f);
    m_sfProps.scrollBarColor = Color3{0.5f, 0.5f, 0.5f};
    m_sfProps.scrollBarTransparency = 0.0f;
    m_sfProps.scrollBarThickness = 14.0f;
    m_sfProps.scrollBarThumbColor = Color3{0.7f, 0.7f, 0.7f};
    m_sfProps.scrollBarThumbTransparency = 0.0f;
    m_sfProps.scrollSpeed = 30.0f;
    m_sfProps.elasticScrolling = false;

    resolveStyle();
}

ScrollingFrame::~ScrollingFrame()
{
    if (m_verticalBar != nullptr) {
        m_verticalBar->parent = nullptr;
    }
    if (m_verticalThumb != nullptr) {
        m_verticalThumb->parent = nullptr;
    }
    if (m_horizontalBar != nullptr) {
        m_horizontalBar->parent = nullptr;
    }
    if (m_horizontalThumb != nullptr) {
        m_horizontalThumb->parent = nullptr;
    }
}

void ScrollingFrame::resolveStyle()
{
    resolveBaseStyle(ComponentType::SCROLLING_FRAME);

    ScrollingFrameStyleProperties resolved =
        Style::instance().getScrollingFrameStyle(ComponentType::SCROLLING_FRAME, getClasses(), effectiveGuiState());
    if (m_sfProps.apply(resolved)) {
        markDirty();
    }
}

bool ScrollingFrame::setScrollingFrameProperties(const ScrollingFrameStylePropertiesArgs &props)
{
    bool changed = m_sfProps.apply(props);
    if (changed) {
        markDirty();
    }
    return changed;
}

vec2 ScrollingFrame::getScrollFraction() const
{
    return {
        m_maxScroll.x > 0.0f ? m_scrollOffset.x / m_maxScroll.x : 0.0f,
        m_maxScroll.y > 0.0f ? m_scrollOffset.y / m_maxScroll.y : 0.0f,
    };
}

void ScrollingFrame::setScrollOffset(vec2 offset)
{
    if (offset == m_scrollOffset) {
        return;
    }
    m_scrollOffset = offset;
    markDirty();
}

void ScrollingFrame::layoutChildren(vec2 &absCanvasSize, vec2 viewport)
{
    AutomaticSize acs = m_sfProps.automaticCanvasSize;
    bool autoCanvas = acs != AutomaticSize::NONE && acs != AutomaticSize::OFF;

    vec2 origin = absoluteContentPosition - m_scrollOffset;
    vec4 childClip = computeChildClipRect();

    for (auto &child : m_children) {
        auto *obj = child->asUiObject();
        if (obj == nullptr) {
            continue;
        }

        obj->clipRect = childClip;
        obj->computeAbsolutes(absCanvasSize, origin, absoluteRotation);
        obj->arrange();

        // a scaled child takes up the room it is drawn at, so its scale reaches the scroll range;
        // its own scale is the only one between its rect and this frame's layout space
        const vec4 drawn = obj->screenRect();
        const vec2 childMin = toLayout(vec2(drawn.x, drawn.y));
        const vec2 childSize = toLayout(vec2(drawn.z, drawn.w)) - childMin;

        if (autoCanvas) {
            vec2 childCanvasOffset = childMin - origin;
            if (acs == AutomaticSize::X || acs == AutomaticSize::XY) {
                absCanvasSize.x = std::max(absCanvasSize.x, childCanvasOffset.x + childSize.x);
            }
            if (acs == AutomaticSize::Y || acs == AutomaticSize::XY) {
                absCanvasSize.y = std::max(absCanvasSize.y, childCanvasOffset.y + childSize.y);
            }
        }

        vec2 childEffectivePos = childMin - absoluteContentPosition;
        bool inViewport = (childEffectivePos.x + childSize.x > 0.0f) && (childEffectivePos.x < viewport.x) &&
                          (childEffectivePos.y + childSize.y > 0.0f) && (childEffectivePos.y < viewport.y);
        obj->setRenderCulled(!inViewport);
    }
}

bool ScrollingFrame::clampScrollOffset()
{
    vec2 clamped = clamp(m_scrollOffset, vec2(0.0f), m_maxScroll);
    if (clamped == m_scrollOffset) {
        return false;
    }

    m_scrollOffset = clamped;
    return true;
}

void ScrollingFrame::arrange()
{
    if (!(flags & (FLAG_DIRTY | FLAG_CHILD_DIRTY))) {
        return;
    }
    refreshStyleIfStale();

    const vec2 fullViewport = absoluteContentSize;
    const bool barsEnabled = m_sfProps.scrollBarVisibility != ScrollBarVisibility::NEVER && isVisible();
    const bool always = m_sfProps.scrollBarVisibility == ScrollBarVisibility::ALWAYS;
    const bool scrollsVertically = m_sfProps.scrollAxis == ScrollAxis::Y || m_sfProps.scrollAxis == ScrollAxis::XY;
    const bool scrollsHorizontally = m_sfProps.scrollAxis == ScrollAxis::X || m_sfProps.scrollAxis == ScrollAxis::XY;

    // start from the bars the last arrange settled on, so a frame that keeps them lays its children out once,
    // laying out without them first would move every child on every arrange while a bar is showing
    bool needsVertical = barsEnabled && scrollsVertically && (always || m_needsVertical);
    bool needsHorizontal = barsEnabled && scrollsHorizontally && (always || m_needsHorizontal);

    vec2 absCanvasSize = layoutChildrenBesideBars(fullViewport, needsVertical, needsHorizontal);
    const bool settledVertical = barsEnabled && scrollsVertically && (always || m_maxScroll.y > 0.0f);
    const bool settledHorizontal = barsEnabled && scrollsHorizontally && (always || m_maxScroll.x > 0.0f);
    if (settledVertical != needsVertical || settledHorizontal != needsHorizontal) {
        needsVertical = settledVertical;
        needsHorizontal = settledHorizontal;
        absCanvasSize = layoutChildrenBesideBars(fullViewport, needsVertical, needsHorizontal);
    }

    m_needsVertical = needsVertical;
    m_needsHorizontal = needsHorizontal;
    m_absCanvasSize = absCanvasSize;
    arrangeScrollbars();
}

vec2 ScrollingFrame::layoutChildrenBesideBars(vec2 fullViewport, bool verticalBar, bool horizontalBar)
{
    const ScrollAxis axis = m_sfProps.scrollAxis;
    const bool reserved = m_sfProps.scrollBarVisibility == ScrollBarVisibility::AUTO_RESERVED;
    vec2 viewport = fullViewport;
    if (verticalBar || (reserved && (axis == ScrollAxis::Y || axis == ScrollAxis::XY))) {
        viewport.x -= m_sfProps.scrollBarThickness;
    }
    if (horizontalBar || (reserved && (axis == ScrollAxis::X || axis == ScrollAxis::XY))) {
        viewport.y -= m_sfProps.scrollBarThickness;
    }
    absoluteContentSize = viewport;
    applyLayoutExtensions();

    vec2 absCanvasSize = m_sfProps.canvasSize.resolve(viewport);
    layoutChildren(absCanvasSize, viewport);
    m_maxScroll = max(absCanvasSize - viewport, vec2(0.0f));

    // the children were placed at an offset taken before this canvas was measured, which a canvas
    // that has since shrunk can leave sitting past its own end
    if (clampScrollOffset()) {
        absCanvasSize = m_sfProps.canvasSize.resolve(viewport);
        layoutChildren(absCanvasSize, viewport);
    }
    return absCanvasSize;
}

void ScrollingFrame::draw(DrawContext &ctx)
{
    if (!(flags & (FLAG_DIRTY | FLAG_CHILD_DIRTY))) {
        return;
    }

    if (flags & FLAG_DIRTY) {
        InstanceData data = createInstanceData();
        data.setPrimitiveType(PRIMITIVE_RECT);

        pushData(ctx.geometry, data);
    }

    drawChildren(ctx);
    drawScrollbars(ctx);

    flags &= ~(FLAG_DIRTY | FLAG_CHILD_DIRTY);
}

void ScrollingFrame::arrangeScrollbars()
{
    vec2 viewport = absoluteContentSize;

    if (m_needsVertical) {
        if (m_verticalBar == nullptr) {
            m_verticalBar = makeScrollbarPart(Z_SCROLLBAR, "vertical bar");
        }
        if (m_verticalThumb == nullptr) {
            m_verticalThumb = makeScrollbarPart(Z_SCROLLBAR_THUMB, "vertical thumb");
        }

        float trackHeight = absoluteSize.y - (m_needsHorizontal ? m_sfProps.scrollBarThickness : 0.0f);
        // a canvas no taller than the viewport (ALWAYS with nothing to scroll) gets a thumb filling the track
        float thumbRatio = m_absCanvasSize.y > viewport.y ? viewport.y / m_absCanvasSize.y : 1.0f;
        float thumbHeight = trackHeight * thumbRatio;
        float scrollRatio = m_absCanvasSize.y > viewport.y ? m_scrollOffset.y / (m_absCanvasSize.y - viewport.y) : 0.0f;
        float thumbY = scrollRatio * (trackHeight - thumbHeight);

        m_verticalBar->setBaseStyleProperties({
            .backgroundColor = m_sfProps.scrollBarColor,
            .backgroundTransparency = m_sfProps.scrollBarTransparency,
        });
        m_verticalBar->clipRect = clipRect;
        m_verticalBar->computeAbsolutes(vec2(m_sfProps.scrollBarThickness, trackHeight),
                                        absolutePosition + vec2(absoluteSize.x - m_sfProps.scrollBarThickness, 0.0f),
                                        absoluteRotation);
        m_verticalBar->arrange();

        m_verticalThumb->setBaseStyleProperties({
            .backgroundColor = m_sfProps.scrollBarThumbColor,
            .backgroundTransparency = m_sfProps.scrollBarThumbTransparency,
        });
        m_verticalThumb->clipRect = clipRect;
        m_verticalThumb->computeAbsolutes(vec2(m_sfProps.scrollBarThickness, thumbHeight),
                                          absolutePosition + vec2(absoluteSize.x - m_sfProps.scrollBarThickness, thumbY),
                                          absoluteRotation);
        m_verticalThumb->arrange();
    } else {
        m_verticalBar.reset();
        m_verticalThumb.reset();
    }

    if (m_needsHorizontal) {
        if (m_horizontalBar == nullptr) {
            m_horizontalBar = makeScrollbarPart(Z_SCROLLBAR, "Horizontal Bar");
        }
        if (m_horizontalThumb == nullptr) {
            m_horizontalThumb = makeScrollbarPart(Z_SCROLLBAR_THUMB, "Horizontal Thumb");
        }

        float trackWidth = absoluteSize.x - (m_needsVertical ? m_sfProps.scrollBarThickness : 0.0f);
        float thumbRatio = m_absCanvasSize.x > viewport.x ? viewport.x / m_absCanvasSize.x : 1.0f;
        float thumbWidth = trackWidth * thumbRatio;
        float scrollRatio = m_absCanvasSize.x > viewport.x ? m_scrollOffset.x / (m_absCanvasSize.x - viewport.x) : 0.0f;
        float thumbX = scrollRatio * (trackWidth - thumbWidth);

        m_horizontalBar->setBaseStyleProperties({
            .backgroundColor = m_sfProps.scrollBarColor,
            .backgroundTransparency = m_sfProps.scrollBarTransparency,
        });
        m_horizontalBar->clipRect = clipRect;
        m_horizontalBar->computeAbsolutes(vec2(trackWidth, m_sfProps.scrollBarThickness),
                                          absolutePosition + vec2(0.0f, absoluteSize.y - m_sfProps.scrollBarThickness),
                                          absoluteRotation);
        m_horizontalBar->arrange();

        m_horizontalThumb->setBaseStyleProperties({
            .backgroundColor = m_sfProps.scrollBarThumbColor,
            .backgroundTransparency = m_sfProps.scrollBarThumbTransparency,
        });
        m_horizontalThumb->clipRect = clipRect;
        m_horizontalThumb->computeAbsolutes(vec2(thumbWidth, m_sfProps.scrollBarThickness),
                                            absolutePosition + vec2(thumbX, absoluteSize.y - m_sfProps.scrollBarThickness),
                                            absoluteRotation);
        m_horizontalThumb->arrange();
    } else {
        m_horizontalBar.reset();
        m_horizontalThumb.reset();
    }
}

std::unique_ptr<Frame> ScrollingFrame::makeScrollbarPart(int32_t zIndex, const char *partName)
{
    auto part = std::make_unique<Frame>();
    adoptPart(part.get());
    part->name = partName;
    part->setBaseProperties({.size = UDim2::fromScale(1.0f, 1.0f), .zIndex = zIndex});
    // the bars only show the scroll position; input goes to whatever lies under them
    part->ignore(INTERACTION_CATEGORY_ALL);
    return part;
}

void ScrollingFrame::collectDrawChildren(std::vector<Instance *> &out)
{
    UIObject::collectDrawChildren(out);
    for (Frame *part : {m_verticalBar.get(), m_verticalThumb.get(), m_horizontalBar.get(), m_horizontalThumb.get()}) {
        if (part != nullptr) {
            out.push_back(part);
        }
    }
}

void ScrollingFrame::drawScrollbars(DrawContext &ctx)
{
    if (m_verticalBar != nullptr) {
        m_verticalBar->draw(ctx);
    }
    if (m_verticalThumb != nullptr) {
        m_verticalThumb->draw(ctx);
    }
    if (m_horizontalBar != nullptr) {
        m_horizontalBar->draw(ctx);
    }
    if (m_horizontalThumb != nullptr) {
        m_horizontalThumb->draw(ctx);
    }
}

bool ScrollingFrame::scrollByWheel(float notches)
{
    bool vertical = m_sfProps.scrollAxis == ScrollAxis::Y || m_sfProps.scrollAxis == ScrollAxis::XY;
    float maxScroll = vertical ? m_maxScroll.y : m_maxScroll.x;
    if (maxScroll <= 0.0f) {
        return false;
    }

    float delta = -notches * m_sfProps.scrollSpeed;
    if (vertical) {
        m_scrollOffset.y = std::clamp(m_scrollOffset.y + delta, 0.0f, m_maxScroll.y);
    } else {
        m_scrollOffset.x = std::clamp(m_scrollOffset.x + delta, 0.0f, m_maxScroll.x);
    }
    markDirty();
    return true;
}

EventResult ScrollingFrame::onMouseScrollUp()
{
    return scrollByWheel(1.0f) ? EventResult::CONSUMED : EventResult::PROPAGATE;
}

EventResult ScrollingFrame::onMouseScrollDown()
{
    return scrollByWheel(-1.0f) ? EventResult::CONSUMED : EventResult::PROPAGATE;
}

} // namespace Amethyst
