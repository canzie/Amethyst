#include "components/ui_object.h"
#include "components/common.h"
#include "components/extensions/ui_aspect_ratio_constraint.h"
#include "components/extensions/ui_drag_detector.h"
#include "components/extensions/ui_grid_layout.h"
#include "components/extensions/ui_list_layout.h"
#include "components/extensions/ui_size_constraint.h"
#include "components/extensions/ui_tooltip.h"
#include "components/input_interface.h"
#include "components/ui_layer.h"
#include "components/window.h"
#include "rendering/instance_data.h"
#include "utils/profiling.h"
#include <algorithm>

#include <cmath>
#include <cstdint>

namespace Amethyst {

UIObject::UIObject()
    : m_eventConsumptionFlags(INTERACTION_CATEGORY_HOVER | INTERACTION_CATEGORY_CLICK | INTERACTION_CATEGORY_MOVE)
{
    kind |= KIND_UI_OBJECT;

    // sane defaults so we can compare to the default struct
    // otherwise we need to force the user to copy the current struct all the time, or use optionals everywhere?
    m_uiObjProps.active = false;
    m_uiObjProps.anchorPoint = vec2(0.0f);
    m_uiObjProps.automaticSize = AutomaticSize::OFF;
    m_uiObjProps.clipsDescendants = true;
    m_uiObjProps.interactable = true;
    m_uiObjProps.layoutOrder = 0;
    m_uiObjProps.padding = UDim4{};
    m_uiObjProps.margin = UDim4{};
    m_uiObjProps.position = UDim2{};
    m_uiObjProps.size = UDim2{};
    m_uiObjProps.rotation = 0.0f;
    m_uiObjProps.scale = 1.0f;
    m_uiObjProps.visible = true;
    m_uiObjProps.zIndex = 1;
    m_uiObjProps.zindexBehavior = ZIndexBehavior::RELATIVE;

    m_baseStyle.backgroundColor = Color3{1.0f, 1.0f, 1.0f};
    m_baseStyle.backgroundTransparency = 0.0f;
    m_baseStyle.borderMode = BorderMode::INSET;
    m_baseStyle.borderPixelSize = 0.0f;
    m_baseStyle.borderColor = Color3{0.0f, 0.0f, 0.0f};
    m_baseStyle.borderTransparency = 0.0f;
    m_baseStyle.cornerRadius = 0.0f;
    m_baseStyle.thicknessScaling = ThicknessScaling::SCALED;

    // components resolve in their constructors against the theme installed now
    m_styleGeneration = Style::generation();
}

UIObject::~UIObject() {}

bool UIObject::setBaseProperties(BasePropertiesArgs props)
{
    if (props.padding.has_value()) {
        m_paddingPinned = true;
    }
    bool orderChanged = (props.zIndex.has_value() && props.zIndex.value() != m_uiObjProps.zIndex) ||
                        (props.zindexBehavior.has_value() && props.zindexBehavior.value() != m_uiObjProps.zindexBehavior);
    bool changed = m_uiObjProps.apply(props);
    if (changed) {
        markSubtreeDirty();
    }
    if (orderChanged) {
        markDrawOrderDirty();
    }
    return changed;
}

bool UIObject::setBaseStyleProperties(BaseStylePropertiesArgs style)
{
    bool changed = m_baseStyle.apply(style);
    if (changed) {
        markDirty();
    }
    return changed;
}

void UIObject::resolveStyle() {}

uint16_t UIObject::effectiveGuiState() const
{
    uint16_t s = m_guiState;
    if (!static_cast<bool>(m_uiObjProps.interactable) && m_part.part == ComponentPart::NONE) {
        s = static_cast<uint16_t>(s | GUI_STATE_DISABLED);
    }
    return s;
}

void UIObject::setGuiState(uint16_t state)
{
    if (state != m_guiState) {
        m_guiState = state;
        markDirty();
    }
}

void UIObject::resolveBaseStyle(ComponentType type)
{
    uint16_t state = effectiveGuiState();
    BaseStyleProperties resolved = Style::instance().getBaseStyle(type, getClasses(), state, m_part);
    if (m_baseStyle.apply(resolved)) {
        markDirty();
    }
    if (!m_paddingPinned) {
        UDim4 padding = Style::instance().getPadding(type, getClasses(), state, m_part);
        if (padding != m_uiObjProps.padding) {
            m_uiObjProps.padding = padding;
            markSubtreeDirty();
        }
    }
}

void UIObject::refreshStyleIfStale()
{
    uint16_t state = effectiveGuiState();
    uint64_t generation = Style::generation();
    if (state == m_lastResolvedGuiState && generation == m_styleGeneration) {
        return;
    }
    m_lastResolvedGuiState = state;
    m_styleGeneration = generation;
    resolveStyle();
}

void UIObject::updateEffectivePart()
{
    if (m_ownPart != ComponentPart::NONE) {
        m_part.part = m_ownPart;
        m_part.owner = m_ownPartOwner;
    } else {
        m_part.part = m_inheritedPart;
        m_part.owner = m_inheritedPartOwner;
    }
}

void UIObject::bindPart(ComponentPart part, std::optional<ComponentType> owner)
{
    m_ownPart = part;
    m_ownPartOwner = owner.value_or(defaultPartOwner(part));
    updateEffectivePart();
    resolveStyle();
    markDirty();
}

void UIObject::setInheritedStyle(std::span<const StyleKey> classes, ComponentPart part, ComponentType owner)
{
    bool sameClasses = std::ranges::equal(classes, m_part.inheritedClasses);
    if (sameClasses && part == m_inheritedPart && owner == m_inheritedPartOwner) {
        return;
    }
    m_part.inheritedClasses.assign(classes.begin(), classes.end());
    m_inheritedPart = part;
    m_inheritedPartOwner = owner;
    updateEffectivePart();
    resolveStyle();
    markDirty();
}

std::vector<StyleKey> UIObject::getEffectiveClasses() const
{
    std::vector<StyleKey> out = m_classes;
    for (StyleKey token : m_part.inheritedClasses) {
        if (std::ranges::find(out, token) == out.end()) {
            out.push_back(token);
        }
    }
    return out;
}

void UIObject::propagateClassesToChildren()
{
    std::vector<StyleKey> classes = getEffectiveClasses();
    for (auto &child : getChildren()) {
        if (auto *obj = child->asUiObject()) {
            obj->setInheritedStyle(classes, m_part.part, m_part.owner);
            obj->propagateClassesToChildren();
        }
    }
}

void UIObject::propagateGuiStateToChildren()
{
    for (auto &child : getChildren()) {
        if (auto *obj = child->asUiObject()) {
            obj->setGuiState(m_guiState);
            obj->propagateGuiStateToChildren();
        }
    }
}

void UIObject::addClass(std::string_view name)
{
    StyleKey token = Style::classToken(name);
    if (std::ranges::find(m_classes, token) != m_classes.end()) {
        return;
    }
    m_classes.push_back(token);
    Style::instance().registerClassName(token, name);
    resolveStyle();
    markDirty();
}

void UIObject::addClasses(std::span<const StyleKey> tokens)
{
    for (StyleKey token : tokens) {
        if (std::ranges::find(m_classes, token) == m_classes.end()) {
            m_classes.push_back(token);
        }
    }
    resolveStyle();
}

void UIObject::removeClass(std::string_view name)
{
    StyleKey token = Style::classToken(name);
    auto it = std::ranges::find(m_classes, token);
    if (it == m_classes.end()) {
        return;
    }
    m_classes.erase(it);
    resolveStyle();
    markDirty();
}

bool UIObject::hasClass(std::string_view name) const
{
    StyleKey token = Style::classToken(name);
    return std::ranges::find(m_classes, token) != m_classes.end();
}

void UIObject::setClasses(std::span<const std::string> names)
{
    m_classes.clear();
    for (const auto &name : names) {
        StyleKey token = Style::classToken(name);
        if (std::ranges::find(m_classes, token) == m_classes.end()) {
            m_classes.push_back(token);
            Style::instance().registerClassName(token, name);
        }
    }
    resolveStyle();
    markDirty();
}

void UIObject::setClasses(std::initializer_list<std::string_view> names)
{
    m_classes.clear();
    for (std::string_view name : names) {
        StyleKey token = Style::classToken(name);
        if (std::ranges::find(m_classes, token) == m_classes.end()) {
            m_classes.push_back(token);
            Style::instance().registerClassName(token, name);
        }
    }
    resolveStyle();
    markDirty();
}

void UIObject::setClasses(std::span<const StyleKey> tokens)
{
    m_classes.assign(tokens.begin(), tokens.end());
    resolveStyle();
    markDirty();
}

/**
 * @brief Rounds a rect onto whole pixels by its edges, so that two rects sharing an edge still meet exactly
 * @param position The rect's top-left corner, replaced with its rounded value
 * @param size The rect's extent, replaced with the distance between the rounded edges
 */
static float s_borderWidthInsideRect(const BaseStyleProperties &style)
{
    switch (style.borderMode) {
    case BorderMode::INSET:
        return style.borderPixelSize;
    case BorderMode::MIDDLE:
        return style.borderPixelSize * 0.5f;
    case BorderMode::NONE:
    case BorderMode::OUTLINE:
        return 0.0f;
    }
    return 0.0f;
}

vec4 UIObject::resolveContentInsets(vec2 size) const
{
    // padding is measured from the inner edge of the border, so children never cover it
    return m_uiObjProps.padding.resolve(size) + vec4(s_borderWidthInsideRect(m_baseStyle));
}

static void s_snapRectToPixels(vec2 &position, vec2 &size)
{
    float left = std::round(position.x);
    float top = std::round(position.y);
    float right = std::round(position.x + size.x);
    float bottom = std::round(position.y + size.y);
    position = {left, top};
    size = {right - left, bottom - top};
}

vec2 UIObject::resolveSize(vec2 parentSize) const
{
    vec2 size = m_uiObjProps.size.resolve(parentSize);

    vec4 m = m_uiObjProps.margin.resolve(parentSize);
    size -= vec2(m.w + m.y, m.x + m.z);
    size = applyAutomaticSize(size);

    if (!m_extensions.empty()) {
        if (const auto *sizeConstraint = getExtension<UISizeConstraint>()) {
            size = sizeConstraint->constrain(size);
        }
        if (const auto *arConstraint = getExtension<UIAspectRatioConstraint>()) {
            size = arConstraint->constrain(size);
        }
    }

    return size;
}

vec2 UIObject::applyAutomaticSize(vec2 size) const
{
    const AutomaticSize mode = m_uiObjProps.automaticSize;
    const bool fitsX = mode == AutomaticSize::X || mode == AutomaticSize::XY;
    const bool fitsY = mode == AutomaticSize::Y || mode == AutomaticSize::XY;
    if (!fitsX && !fitsY) {
        return size;
    }

    const vec4 insets = resolveContentInsets(size);
    const vec2 available(fitsX ? 0.0f : std::max(0.0f, size.x - insets.w - insets.y), fitsY ? 0.0f : std::max(0.0f, size.y - insets.x - insets.z));
    const vec2 content = automaticContentSize(available);
    if (fitsX) {
        size.x = std::max(size.x, content.x + insets.w + insets.y);
    }
    if (fitsY) {
        size.y = std::max(size.y, content.y + insets.x + insets.z);
    }
    return size;
}

vec2 UIObject::automaticContentSize(vec2 available) const
{
    // laid out children sit where the layout puts them, which it decides only after this object has its size
    if (const auto *listLayout = getExtension<UIListLayout>(); listLayout != nullptr && !listLayout->wraps) {
        return listLayout->measureNaturalContent(m_children, available);
    }

    vec2 extent(0.0f);
    for (const auto &child : m_children) {
        const UIObject *obj = child->asUiObject();
        if (obj == nullptr || !static_cast<bool>(obj->getBaseProperties().visible)) {
            continue;
        }

        const BaseProperties &props = obj->getBaseProperties();
        const vec4 m = props.margin.resolve(available);
        const vec2 outerSize = obj->resolveSize(available) + vec2(m.w + m.y, m.x + m.z);
        const vec2 topLeft = props.position.resolve(available) - props.anchorPoint * outerSize;
        extent = max(extent, topLeft + outerSize);
    }
    return extent;
}

void UIObject::computeAbsolutes(vec2 parentSize, vec2 parentPos, Degrees parentRotation)
{
    AM_PROFILE_FUNCTION();
    const vec2 previousPosition = absolutePosition;
    const vec2 previousSize = absoluteSize;
    const Degrees previousRotation = absoluteRotation;
    const float previousScale = absoluteScale;
    const vec2 previousScreenOffset = screenOffset;

    absoluteRotation = m_uiObjProps.rotation + parentRotation;
    absoluteSize = resolveSize(parentSize);

    // anchor against the size the object really takes, constraints included, plus its margin
    vec4 m = m_uiObjProps.margin.resolve(parentSize);
    vec2 outerSize = absoluteSize + vec2(m.w + m.y, m.x + m.z);
    const vec2 anchor = parentPos + m_uiObjProps.position.resolve(parentSize);
    absolutePosition = anchor - m_uiObjProps.anchorPoint * outerSize;
    absolutePosition += vec2(m.w, m.x);

    // the scale draws this node and its subtree larger around the anchor point after layout, so nothing above
    // changes with it: window = parent(anchor + (layout - anchor) * scale)
    inheritTransform();
    const float ownScale = m_uiObjProps.scale;
    screenOffset += absoluteScale * anchor * (1.0f - ownScale);
    absoluteScale *= ownScale;

    // a rotated quad has no axis-aligned edges to land on a pixel boundary, and snapping one makes it step as it turns
    if (absoluteRotation == 0.0f) {
        s_snapRectToPixels(absolutePosition, absoluteSize);
    }

    vec4 p = resolveContentInsets(absoluteSize);
    absoluteContentPosition = absolutePosition + vec2(p.w, p.x);
    absoluteContentSize = absoluteSize - vec2(p.w + p.y, p.x + p.z);

    // the parent assigns clipRect just before this call, so comparing it here is
    // what catches a clip change that leaves this object's own rect untouched
    const bool rectChanged = absolutePosition != previousPosition || absoluteSize != previousSize ||
                             absoluteRotation != previousRotation || absoluteScale != previousScale ||
                             screenOffset != previousScreenOffset;
    if (rectChanged || clipRect != m_appliedClipRect) {
        m_appliedClipRect = clipRect;
        markDirty();
    }
    if (rectChanged) {
        onAbsoluteRectChanged.fire();
    }
}

void UIObject::applyLayoutExtensions()
{
    if (m_extensions.empty()) {
        return;
    }
    if (auto *gridLayout = getExtension<UIGridLayout>()) {
        gridLayout->apply(m_children);
    } else if (auto *listLayout = getExtension<UIListLayout>()) {
        listLayout->apply(m_children);
    }
}

void UIObject::arrange()
{
    if (!(flags & (FLAG_DIRTY | FLAG_CHILD_DIRTY))) {
        return;
    }

    refreshStyleIfStale();

    applyLayoutExtensions();

    vec4 childClip = computeChildClipRect();
    for (auto &child : m_children) {
        if (auto *obj = child->asUiObject()) {
            obj->clipRect = childClip;
            obj->computeAbsolutes(absoluteContentSize, absoluteContentPosition, absoluteRotation);
            obj->arrange();
        } else if (auto *layer = child->asLayer()) {
            layer->arrange();
        }
    }
}

void UIObject::drawChildren(DrawContext &ctx)
{
    for (auto &child : m_children) {
        if (auto *obj = child->asUiObject()) {
            obj->draw(ctx);
        } else if (auto *layer = child->asLayer()) {
            layer->draw(ctx);
        }
    }
}

InstanceData UIObject::createInstanceData() const
{
    AM_PROFILE_FUNCTION();
    vec2 centerPos = absolutePosition + absoluteSize * 0.5f;

    InstanceData data{};
    data.translation = centerPos;
    data.scale = absoluteSize;
    data.clipRect = clipRect;
    data.setFillColor(Color4(m_baseStyle.backgroundColor, 1.0f - m_baseStyle.backgroundTransparency));
    data.setBorderColor(Color4(m_baseStyle.borderColor, 1.0f - m_baseStyle.borderTransparency));
    data.setRotation(radians(absoluteRotation));
    data.setBorderThickness(m_baseStyle.borderPixelSize);
    const uvec4 &radii = m_baseStyle.cornerRadius;
    data.setCornerRadii(vec4(static_cast<float>(radii.x), static_cast<float>(radii.y), static_cast<float>(radii.z), static_cast<float>(radii.w)),
                        absoluteSize);
    data.setPrimitiveType(PRIMITIVE_TRIANGLE);
    data.setBorderMode(m_baseStyle.borderMode);
    data.setBackgroundRepeat(m_baseStyle.backgroundRepeat, m_baseStyle.backgroundSize, m_baseStyle.backgroundStep,
                             m_baseStyle.backgroundPosition);
    data.zIndex = drawZ();
    data.setVisible(isVisible());
    return data;
}

void UIObject::mapToScreen(InstanceData &data) const
{
    data.transform(absoluteScale, screenOffset, m_baseStyle.thicknessScaling != ThicknessScaling::FIXED);
}

vec4 UIObject::computeChildClipRect() const
{
    if (!m_uiObjProps.clipsDescendants) {
        return clipRect;
    }
    vec4 myBounds = screenRect();
    vec4 clip = myBounds;
    if (clipRect != vec4(0.0f)) {
        clip = {max(clipRect.x, myBounds.x), max(clipRect.y, myBounds.y), min(clipRect.z, myBounds.z), min(clipRect.w, myBounds.w)};
    }
    // all-zero means "no clip" to the shader, so an empty clip at the origin must not collapse to it
    if (clip == vec4(0.0f)) {
        return {0.0f, 0.0f, -1.0f, -1.0f};
    }
    return clip;
}

void UIObject::propagate(InteractionCategory cat)
{
    m_eventConsumptionFlags &= ~cat;
    m_eventIgnoreFlags &= ~cat;
}

void UIObject::consume(InteractionCategory cat)
{
    m_eventConsumptionFlags |= cat;
    m_eventIgnoreFlags &= ~cat;
}

void UIObject::ignore(InteractionCategory cat)
{
    m_eventIgnoreFlags |= cat;
}

bool UIObject::ignores(InteractionCategory cat) const { return (m_eventIgnoreFlags & cat) != 0; }
bool UIObject::consumes(InteractionCategory cat) const { return (m_eventConsumptionFlags & cat) != 0 && !ignores(cat); }
bool UIObject::propagates(InteractionCategory cat) const { return (m_eventConsumptionFlags & cat) == 0 && !ignores(cat); }

Window *UIObject::getWindow()
{
    for (Instance *current = parent; current != nullptr; current = current->parent) {
        if (auto *window = current->as<Window>()) {
            return window;
        }
    }
    return nullptr;
}

const Window *UIObject::getWindow() const
{
    return const_cast<UIObject *>(this)->getWindow();
}

EventResult UIObject::onMouseEnter()
{
    if (auto *tooltip = getExtension<UITooltip>()) {
        tooltip->handleMouseEnter();
    }

    // state first so handlers see it; a handler may then destroy this node
    setGuiState(static_cast<uint16_t>(m_guiState | GUI_STATE_HOVERED));
    if (!onHoverChanged.fire(true)) {
        return EventResult::CONSUMED;
    }
    return consumes(INTERACTION_CATEGORY_HOVER) ? EventResult::CONSUMED : EventResult::PROPAGATE;
}

bool UIObject::isVisible() const
{
    if (!m_uiObjProps.visible || m_renderCulled) return false;
    if (!parent) return true;
    if (auto *obj = parent->asUiObject()) {
        return obj->isVisible();
    } else if (auto *layer = parent->asLayer()) {
        return layer->isVisible();
    }
    return true;
}

void UIObject::setRenderCulled(bool culled)
{
    if (m_renderCulled != culled) {
        m_renderCulled = culled;
        markSubtreeDirty();
    }
}

void UIObject::setDrawOrder(uint32_t order)
{
    if (m_drawOrder != order) {
        m_drawOrder = order;
        markDirty();
    }
}

EventResult UIObject::onMouseLeave()
{
    if (auto *tooltip = getExtension<UITooltip>()) {
        tooltip->handleMouseLeave();
    }

    // state first so handlers see it; a handler may then destroy this node
    setGuiState(static_cast<uint16_t>(m_guiState & ~GUI_STATE_HOVERED));
    if (!onHoverChanged.fire(false)) {
        return EventResult::CONSUMED;
    }
    return consumes(INTERACTION_CATEGORY_HOVER) ? EventResult::CONSUMED : EventResult::PROPAGATE;
}

EventResult UIObject::onMouseMoved(vec2 position)
{
    std::weak_ptr<bool> alive = aliveToken();
    if (auto *drag = getExtension<UIDragDetector>(); drag != nullptr) {
        drag->handleMouseMove(toScreen(position));
        if (!isAlive(alive)) {
            return EventResult::CONSUMED;
        }
    }
    if (auto *tooltip = getExtension<UITooltip>(); tooltip != nullptr) {
        tooltip->handleMouseMove(toScreen(position));
    }

    InputObject input{};
    input.type = InputType::MOUSE_MOVEMENT;
    input.state = InputState::CHANGE;
    input.position = {position.x, position.y, 0.0f};
    input.modifiers = InputInterface::getModifiers();
    return onInputChanged(input);
}

EventResult UIObject::onInputBegan(const InputObject &input)
{
    // Every step below can run user code that destroys this node; stop touching it if so and
    // report the event as handled so dispatch does not carry on into freed ancestors.
    std::weak_ptr<bool> alive = aliveToken();
    if (input.type == InputType::MOUSE_BUTTON_1) {
        if (auto *drag = getExtension<UIDragDetector>(); drag != nullptr) {
            drag->handleMouseDown(toScreen(vec2(input.position.x, input.position.y)));
            if (!isAlive(alive)) {
                return EventResult::CONSUMED;
            }
        }
    }
    if (!onInputBeganCb.fire(input) || !isAlive(alive)) {
        return EventResult::CONSUMED;
    }
    return consumes(INTERACTION_CATEGORY_CLICK) ? EventResult::CONSUMED : EventResult::PROPAGATE;
}

EventResult UIObject::onInputChanged(const InputObject &input)
{
    std::weak_ptr<bool> alive = aliveToken();
    if (!onInputChangedCb.fire(input) || !isAlive(alive)) {
        return EventResult::CONSUMED;
    }
    return consumes(INTERACTION_CATEGORY_MOVE) ? EventResult::CONSUMED : EventResult::PROPAGATE;
}

EventResult UIObject::handleMouseWheel(float amount, vec2 screenPoint)
{
    std::weak_ptr<bool> alive = aliveToken();
    const vec2 position = toLayout(screenPoint);
    InputObject input{};
    input.type = InputType::MOUSE_WHEEL;
    input.state = InputState::CHANGE;
    input.position = {position.x, position.y, 0.0f};
    input.delta = {0.0f, 0.0f, amount};
    input.modifiers = InputInterface::getModifiers();
    if (!onMouseWheelCb.fire(input) || !isAlive(alive)) {
        return EventResult::CONSUMED;
    }

    const EventResult result = amount > 0.0f ? onMouseScrollUp() : onMouseScrollDown();
    if (result == EventResult::CONSUMED || !isAlive(alive)) {
        return EventResult::CONSUMED;
    }
    return consumes(INTERACTION_CATEGORY_SCROLL) ? EventResult::CONSUMED : EventResult::PROPAGATE;
}

EventResult UIObject::onInputEnded(const InputObject &input)
{
    std::weak_ptr<bool> alive = aliveToken();
    if (input.type == InputType::MOUSE_BUTTON_1) {
        if (auto *drag = getExtension<UIDragDetector>(); drag != nullptr) {
            drag->handleMouseUp(toScreen(vec2(input.position.x, input.position.y)));
            if (!isAlive(alive)) {
                return EventResult::CONSUMED;
            }
        }
    }
    if (!onInputEndedCb.fire(input) || !isAlive(alive)) {
        return EventResult::CONSUMED;
    }
    return consumes(INTERACTION_CATEGORY_CLICK) ? EventResult::CONSUMED : EventResult::PROPAGATE;
}

} // namespace Amethyst
